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

"""Imported skies onto OUR mesh, so they get the same slow transitions as our skies.

Galaxy layer: the vanilla SkyrimGalaxy shape shows the texture 3 times around the sky (120 deg each). Our ring shows it
ONCE: at its own size (120 deg), at the spot where our own galaxies and nebulae sit (l = 65 deg), with both ends fading
out. The images tile sideways, so each one is first rolled to bring its brightest object (galaxy, nebula, planet) to the
middle. Same V mapping as the vanilla shape, picture in alpha like our rings. Stars-only variants get the vanilla
galaxy (extracted from Skyrim - Textures*.bsa by bsa_extract.py).
Star layer: NSC_VStarsA/B (copies of the vanilla star sphere, same UVs); a galaxy-only variant names the installed
textures\\sky\\skystars.dds. By default the DLL shows our catalogue stars instead (MCM: Our stars on imported skies).

usage: python import_ring.py [out=<imported mod folder>] [texconv=..] [skyrim_data=..]  (paths: importer_config.py)
(import_skies.py runs this at the end of every import.)
"""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageChops

# set by convert() (session 17: paths come from importer_config, none of the author's PC)
TEXCONV = ""
WORK = ""
MESH = "sky\\NightSkyCycler\\stars_s16.nif"
W, H = 16384, 4096
CENTRE, SPAN, FADE = 65, 120, 20      # deg along the ring: middle of the image, its width, the soft end on each side
WORKERS = 4                           # rings made at the same time (about 0.7 GB of memory each)
HIDE = ["skyrimgalaxy", "skyrimstars", "constellation", "nsc_stars", "nsc_y_"]
TRANSITIONS = [dict(style="wipe", fader="rgb", seconds=25, flare=0.25), dict(style="rise", fader="rgb", seconds=25),
               dict(style="set", fader="rgb", seconds=25), dict(style="split", fader="rgb", seconds=25, front=0.5)]
Image.MAX_IMAGE_PIXELS = None


def focus_shift(im):
    """columns from the image's middle to its brightest region (rgb x alpha, smoothed over ~24 deg, wrapping round)"""
    n = 360
    small = im.resize((n, 90), Image.BOX)
    lum, alpha = small.convert("L").load(), small.getchannel("A").load()
    col = [sum(lum[x, y] * alpha[x, y] for y in range(90)) for x in range(n)]
    g = [math.exp(-0.5 * (d / 36) ** 2) for d in range(-108, 109)]
    smooth = [sum(g[d + 108] * col[(x + d) % n] for d in range(-108, 109)) for x in range(n)]
    return round((max(range(n), key=smooth.__getitem__) / n - 0.5) * im.width)


def place_once(im):
    """the galaxy texture -> our ring: one copy, its brightest object in the middle, soft ends"""
    pw, fw = round(W * SPAN / 360), round(W * FADE / 360)
    im = ImageChops.offset(im, -focus_shift(im), 0)
    chans = [c.resize((pw, H), Image.LANCZOS) for c in im.split()]     # per channel: no alpha premultiply
    window = Image.new("L", (pw, 1))
    window.putdata([round(255 * (0.5 - 0.5 * math.cos(math.pi * min(1.0, (min(x, pw - 1 - x) + 0.5) / fw)))) for x in range(pw)])
    chans[3] = ImageChops.multiply(chans[3], window.resize((pw, H)))
    ring = Image.new("RGBA", (W, H))
    ring.paste(Image.merge("RGBA", chans), (round(W * (CENTRE + 180 - SPAN / 2) / 360), 0))
    return ring


def ring_dds(src_dds, out_dds):
    tmp = tempfile.mkdtemp(dir=WORK)           # own folder: rings of different mods share file names
    try:
        r = subprocess.run([TEXCONV, "-nologo", "-y", "-ft", "png", "-m", "1", "-f", "R8G8B8A8_UNORM", "-o", tmp, src_dds],
                           capture_output=True, text=True)
        png = os.path.join(tmp, os.path.basename(src_dds)[:-4] + ".png")
        if r.returncode or not os.path.exists(png):
            raise RuntimeError(f"texconv decode failed {src_dds}: {r.stdout[-300:]}")
        im = Image.open(png).convert("RGBA")
        name = os.path.join(tmp, os.path.basename(out_dds)[:-4] + ".png")
        place_once(im).save(name, compress_level=1)
        r = subprocess.run([TEXCONV, "-nologo", "-y", "-f", "BC7_UNORM", "-m", "0", "-o", os.path.dirname(out_dds), name],
                           capture_output=True, text=True)
        if r.returncode or not os.path.exists(out_dds):
            raise RuntimeError(f"texconv BC7 failed {out_dds}: {r.stdout[-300:]}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return f"{im.width}x{im.height} -> one copy on {W}x{H}"


def convert(kit, texconv, van_gal, work):
    global TEXCONV, WORK
    TEXCONV, WORK = texconv, work
    os.makedirs(WORK, exist_ok=True)
    sky_dir = os.path.join(kit, "SKSE", "Plugins", "NightSkyCycler", "Skies", "imported")
    done, jobs, todo = {}, {}, []              # done: source galaxy path -> ring texture path
    files = sorted(f for f in os.listdir(sky_dir) if f.endswith(".json"))
    with ThreadPoolExecutor(WORKERS) as pool:
        for k, f in enumerate(files):
            p = os.path.join(sky_dir, f)
            with open(p) as fh:
                sky = json.load(fh)
            lay = {x.lower(): v for x, v in sky.get("layers", {}).items()}
            if "nsc_gal" in lay:
                print(f"  {sky['id']}: already on the ring")
                continue
            gal = lay.get("skyrimgalaxy")
            src = os.path.join(kit, *gal.split("\\")) if gal else van_gal
            if src not in done:
                rel = (gal[:-len("_galaxy.dds")] if gal and gal.endswith("_galaxy.dds") else
                       "textures\\sky\\NightSkyCycler\\imported\\vanilla\\vanilla") + "_ring.dds"
                out = os.path.join(kit, *rel.split("\\"))
                os.makedirs(os.path.dirname(out), exist_ok=True)
                done[src] = rel
                jobs[src] = pool.submit(ring_dds, src, out)
            todo.append((k, p, sky, lay, src))
        for src, job in jobs.items():
            print(f"  {job.result()}: {done[src]}", flush=True)
            if src != van_gal:
                os.remove(src)                 # the vanilla-mesh copy is no longer used (re-import rebuilds it)
    for k, p, sky, lay, src in todo:
        sky.update(mesh=MESH, hide=HIDE, transition=TRANSITIONS[k % len(TRANSITIONS)],
                   layers={"NSC_Gal": done[src], "NSC_VStars": lay.get("skyrimstars", "textures\\sky\\skystars.dds")})
        with open(p, "w") as fh:
            json.dump(sky, fh, indent=1)
    print(f"  {len(files)} imported skies on the ring mesh ({len(done)} ring textures)")


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import import_skies  # noqa: E402
    import importer_config  # noqa: E402
    c = importer_config.load()
    convert(c["out"], c["texconv"], import_skies.vanilla_galaxy(c), os.path.join(c["work"], "ring"))
