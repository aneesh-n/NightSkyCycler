# Night Sky Cycler
# Copyright (C) 2026 NightSkyCycler authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
# You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
# <https://www.gnu.org/licenses/>.

"""Session 16b: imported skies onto OUR mesh, so they get the same strip transitions as our skies (user: "the 3rd
party ones should also use the same gradual transition").

Galaxy layer: the vanilla SkyrimGalaxy shape maps U = 0.5 + l/120 (the texture 3 times around the sky) and our ring
U = (l + 180)/360 with the same V (tools/build_mesh.py frame() / band_v). So ring texture = the imported galaxy tiled
3x across, resampled to 16384 x 4096: on our ring it lands exactly where it did on the vanilla mesh. Pixels are
copied as they are (RGBA, the picture-in-alpha convention our rings use too). Stars-only variants get the vanilla
galaxy (extracted from Skyrim - Textures5.bsa by tools/bsa_extract.py into assets/work/templates).
Star layer: shown on NSC_VStarsA/B (copies of the vanilla star sphere, same UVs); a galaxy-only variant keeps the
installed textures\\sky\\skystars.dds. Our own catalogue stars are hidden for imported skies.

usage: python import_ring.py [out=<imported mod folder>] [texconv=..] [skyrim_data=..]  (paths: importer_config.py)
(import_skies.py runs this at the end of every import.)
"""
import json
import os
import subprocess
import sys

from PIL import Image

# set by convert() (session 17: paths come from importer_config, none of the author's PC)
TEXCONV = ""
WORK = ""
MESH = "sky\\NightSkyCycler\\stars_s16.nif"
W, H = 16384, 4096
HIDE = ["skyrimgalaxy", "skyrimstars", "constellation", "nsc_stars", "nsc_y_"]
TRANSITIONS = [dict(style="wipe", fader="rgb", seconds=25, flare=0.25), dict(style="rise", fader="rgb", seconds=25),
               dict(style="set", fader="rgb", seconds=25), dict(style="split", fader="rgb", seconds=25, front=0.5)]
Image.MAX_IMAGE_PIXELS = None


def ring_dds(src_dds, out_dds):
    os.makedirs(WORK, exist_ok=True)
    r = subprocess.run([TEXCONV, "-nologo", "-y", "-ft", "png", "-f", "R8G8B8A8_UNORM", "-o", WORK, src_dds],
                       capture_output=True, text=True)
    png = os.path.join(WORK, os.path.basename(src_dds)[:-4] + ".png")
    if r.returncode or not os.path.exists(png):
        raise RuntimeError(f"texconv decode failed {src_dds}: {r.stdout[-300:]}")
    im = Image.open(png).convert("RGBA")
    w, h = im.size
    chans = []
    for c in im.split():                       # per channel: no alpha premultiply in the resample
        t = Image.new("L", (3 * w, h))
        for k in range(3):
            t.paste(c, (k * w, 0))
        chans.append(t.resize((W, H), Image.LANCZOS))
    os.remove(png)
    name = os.path.basename(out_dds)[:-4]
    tmp = os.path.join(WORK, name + ".png")
    Image.merge("RGBA", chans).save(tmp)
    r = subprocess.run([TEXCONV, "-nologo", "-y", "-f", "BC7_UNORM", "-m", "0", "-o", os.path.dirname(out_dds), tmp],
                       capture_output=True, text=True)
    os.remove(tmp)
    if r.returncode or not os.path.exists(out_dds):
        raise RuntimeError(f"texconv BC7 failed {out_dds}: {r.stdout[-300:]}")
    return f"{w}x{h} x3 -> {W}x{H}"


def convert(kit, texconv, van_gal, work):
    global TEXCONV, WORK
    TEXCONV, WORK = texconv, work
    VAN_GAL = van_gal
    sky_dir = os.path.join(kit, "SKSE", "Plugins", "NightSkyCycler", "Skies", "imported")
    done = {}                                  # source galaxy path -> ring texture path
    files = sorted(f for f in os.listdir(sky_dir) if f.endswith(".json"))
    for k, f in enumerate(files):
        p = os.path.join(sky_dir, f)
        sky = json.load(open(p))
        lay = {x.lower(): v for x, v in sky.get("layers", {}).items()}
        if "nsc_gal" in lay:
            print(f"  {sky['id']}: already on the ring")
            continue
        gal = lay.get("skyrimgalaxy")
        src = os.path.join(kit, *gal.split("\\")) if gal else VAN_GAL
        if src not in done:
            rel = (gal[:-len("_galaxy.dds")] if gal and gal.endswith("_galaxy.dds") else
                   "textures\\sky\\NightSkyCycler\\imported\\vanilla\\vanilla") + "_ring.dds"
            out = os.path.join(kit, *rel.split("\\"))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            note = ring_dds(src, out)
            done[src] = rel
            print(f"  {sky['id']}: {note} -> {rel}", flush=True)
            if gal:
                os.remove(src)                 # the vanilla-mesh copy is no longer used (re-import rebuilds it)
        sky.update(mesh=MESH, hide=HIDE, transition=TRANSITIONS[k % len(TRANSITIONS)],
                   layers={"NSC_Gal": done[src], "NSC_VStars": lay.get("skyrimstars", "textures\\sky\\skystars.dds")})
        json.dump(sky, open(p, "w"), indent=1)
    print(f"  {len(files)} imported skies on the ring mesh ({len(done)} ring textures)")


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import import_skies  # noqa: E402
    import importer_config  # noqa: E402
    c = importer_config.load()
    convert(c["out"], c["texconv"], import_skies.vanilla_galaxy(c), os.path.join(c["work"], "ring"))
