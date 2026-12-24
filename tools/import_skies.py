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

"""Night Sky Cycler Sky Importer (DESIGN.md tier 2): EVERY night sky of EVERY sky mod the user has, as skies of ours.

Why a tool and not the DLL: in game the virtual file system shows only the winning skyrimgalaxy.dds / skystars.dds
(the built-in "Your installed night sky"); every other mod, every disabled mod and every FOMOD option nobody picked
is invisible. This tool reads them at the source and gives each variant its own texture path, so all of them can be
cycled side by side with ours.

Scans (all, enabled or not):
  1. MO2 mod folders (our own NightSkyCycler* mods skipped)
  2. archives (.7z .zip .rar) in the MO2 downloads folder and the user's Downloads folder
  3. extracted folders in those download folders (e.g. a TexChoice generator unpacked by hand)
Recognised: textures/sky/skyrimgalaxy.dds (-> vanilla shape SkyrimGalaxy), textures/sky/skystars.dds (-> SkyrimStars),
a loose skystars.dds at an archive root, and 6096 "Ultra Hi-Res Galaxies" rawData/<variant>/<Name>.png (converted to
BC7 DDS here = what its TexChoice.exe does). Every folder that holds them is one variant (one FOMOD option);
resolution tiers (1K / 2K / 4K / 8K folders) count as one variant, the largest file wins. Identical files (MD5) found
in several places are imported once (an installed mod and its archive). A variant with only one layer leaves the
other one as installed. Reported but not imported: textures the SSE/VR stars mesh never uses (skynebula01, ...),
constellation overlays, moons, clouds.

Output: dist/NightSkyCycler-Imported (MO2 mod "Night Sky Cycler - Imported Skies"):
  textures/sky/NightSkyCycler/imported/<mod>/<variant>_galaxy.dds | _stars.dds   (copies, BC as shipped)
  SKSE/Plugins/NightSkyCycler/Skies/imported/<id>.json   pack "imported", license "local-only:<mod>" (never public)
  import_report.md                                       every source: imported / duplicate / skipped and why

usage: python import_skies.py [list=1] [mo2=<MO2 instance>] [mods=<dir>;<dir>] [downloads=<dir>;<dir>] [out=<dir>] ...
  list=1: report only, nothing extracted or written. Every path is an option (importer.ini next to this script, or
  key=value here): see importer_config.py. Session 17: also writes the MCM pages for the imported skies into the
  output mod (Night Sky Cycler's own skies from base_skies + the imported ones).
Archives are read with 7-Zip (single files streamed out; nothing in them is run).
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(os.path.dirname(HERE), "mcm"))   # repo layout: mcm/gen_config.py
import importer_config  # noqa: E402

# set from importer_config in main() (session 17: no fixed paths of the author's PC)
SEVENZ = ""
TEXCONV = ""
WORKDIR = ""
TEXREL = "textures\\sky\\NightSkyCycler\\imported"

LAYER = {"skyrimgalaxy.dds": "SkyrimGalaxy", "skystars.dds": "SkyrimStars"}
OTHER_SKY = re.compile(r"(constellation|masser|secunda|moon|cloud|sun|aurora|sovngarde|soulcairn|nebula|"
                       r"bloodmoon|storm|atmosphere)", re.I)
GENERIC = {"textures", "sky", "data", "payload", "main", "fomod", "00 core", "core", "options", "optional", "files"}
TIER = re.compile(r"^\d+k$", re.I)
ARCH_EXT = (".7z", ".zip", ".rar")


def slug(s, n=28):
    s = re.sub(r"[^a-z0-9]+", "_", s.lower()).strip("_")
    return s[:n].strip("_") or "x"


def mod_name_from_archive(fn):
    """'Nightsky via Silver V2.5-28893-2-5-1578020629.7z' -> 'Nightsky via Silver V2.5'; also the newer
    'Name 12345 1.0 2026-..T..Z xyz.7z' form."""
    base = re.sub(r"\.(7z|zip|rar)$", "", fn, flags=re.I)
    m = re.match(r"^(.*?)-\d{2,6}(-[\d-]*)?$", base) or re.match(r"^(.*?) \d{2,6} [\d.]+ \d{4}-\d\d-\d\dT", base)
    return (m.group(1) if m else base).strip(" -_")


def variant_label(prefix, mod):
    parts = [p for p in re.split(r"[\\/]", prefix) if p]
    keep = [p for p in parts if p.lower() not in GENERIC and not TIER.match(p) and slug(p) != slug(mod)]
    lab = " ".join(re.sub(r"^\d+[_ .-]+", "", p) for p in keep).strip()
    return lab


class Source:
    """One place sky files live: an MO2 mod folder, an archive, or an extracted folder."""

    def __init__(self, kind, path, mod):
        self.kind, self.path, self.mod = kind, path, mod
        self.files = []      # (inner path, size)

    def read(self, inner):
        if self.kind == "archive":
            r = subprocess.run([SEVENZ, "e", "-so", self.path, inner], capture_output=True)
            if r.returncode != 0 or not r.stdout:
                raise RuntimeError(f"7z could not stream {inner} from {self.path}")
            return r.stdout
        with open(os.path.join(self.path, inner), "rb") as f:
            return f.read()


def list_archive(path):
    r = subprocess.run([SEVENZ, "l", "-slt", "-ba", path], capture_output=True, text=True, errors="replace")
    out, cur = [], None
    for line in r.stdout.splitlines():
        if line.startswith("Path = "):
            cur = [line[7:], 0, False]
            out.append(cur)
        elif cur and line.startswith("Size = "):
            cur[1] = int(line[7:] or 0)
        elif cur and line.startswith("Attributes = ") and "D" in line[13:14]:
            cur[2] = True
    return [(p, s) for p, s, d in out if not d]


def walk(path):
    res = []
    for r, _, fs in os.walk(path):
        for f in fs:
            p = os.path.join(r, f)
            res.append((os.path.relpath(p, path), os.path.getsize(p)))
    return res


def is_sky_name(inner):
    low = inner.replace("\\", "/").lower()
    return "/textures/sky/" in "/" + low or low.count("/") == 0 and low.endswith(".dds") and "sky" in low \
        or low.endswith(".png") and "/rawdata/" in "/" + low


def is_ours(name):
    return re.sub(r"[ _-]", "", name.lower()).startswith("nightskycycler")


def gather(mod_dirs, src_dirs):
    srcs = []
    for mods in mod_dirs:
        if not os.path.isdir(mods):
            continue
        for d in sorted(os.listdir(mods)):
            p = os.path.join(mods, d)
            if os.path.isdir(p) and not is_ours(d):
                s = Source("mo2", p, d)
                s.files = [x for x in walk(p) if is_sky_name(x[0])]
                if s.files:
                    srcs.append(s)
    for dd in src_dirs:
        if not os.path.isdir(dd):
            continue
        names = [f for f in sorted(os.listdir(dd)) if not is_ours(f)]
        arcs = [os.path.join(dd, f) for f in names if f.lower().endswith(ARCH_EXT) and os.path.isfile(os.path.join(dd, f))]
        with ThreadPoolExecutor(6) as ex:              # only the file lists are read
            listed = dict(zip(arcs, ex.map(list_archive, arcs)))
        for f in names:
            p = os.path.join(dd, f)
            if p in listed:
                lst = listed[p]
                s = Source("archive", p, mod_name_from_archive(f))
                s.files = [x for x in lst if is_sky_name(x[0])]
                if s.files:
                    srcs.append(s)
            elif os.path.isdir(p) and os.path.isdir(os.path.join(p, "rawData")):   # unpacked generator (6096)
                s = Source("folder", p, mod_name_from_archive(f))
                s.files = [x for x in walk(p) if is_sky_name(x[0])]
                if s.files:
                    srcs.append(s)
    return srcs


def variants(src, report):
    """-> list of dict(mod, label, layers={layer: (inner, size, kind)}) for one source."""
    groups = {}
    other = 0
    for inner, size in src.files:
        norm = inner.replace("\\", "/")
        low = norm.lower()
        base = low.rsplit("/", 1)[-1]
        if low.endswith(".png"):
            if "/rawdata/" in "/" + low and not base.endswith("_preview.png") and "/temp/" not in low:
                parent = norm.rsplit("/", 2)[-2]
                groups.setdefault((parent, ""), {})["SkyrimGalaxy"] = (inner, size, "png")
            continue
        if base in LAYER:
            i = low.find("textures/sky/")
            prefix = norm[:i] if i >= 0 else ""
            parts = [p for p in prefix.split("/") if p]
            tier_key = "/".join(p for p in parts if not TIER.match(p))
            g = groups.setdefault((tier_key, ""), {})
            lay = LAYER[base]
            if lay not in g or g[lay][1] < size:          # largest resolution tier wins
                g[lay] = (inner, size, "dds")
        elif OTHER_SKY.search(base):
            other += 1
        else:
            report.append(f"  - unknown sky file, skipped: {inner}")
    if other:
        report.append(f"  - {other} other sky files left out (moons, clouds, auroras, sun, constellations)")
    # STR-style mods keep galaxy and stars in sibling option trees (Main/Nebula/4K, Main/Stars/bigandsmall/4K):
    # each tree is its own variant, which is what we want (one sky per option).
    out = []
    for (prefix, _), layers in sorted(groups.items()):
        out.append(dict(mod=src.mod, label=variant_label(prefix, src.mod), layers=layers, src=src))
    return out


def md5(b):
    return hashlib.md5(b).hexdigest()


def png_to_dds(data, outdir, name):
    os.makedirs(outdir, exist_ok=True)
    png = os.path.join(outdir, name + ".png")
    with open(png, "wb") as f:
        f.write(data)
    from PIL import Image  # noqa: E402
    Image.MAX_IMAGE_PIXELS = None
    w, h = Image.open(png).size
    tw = min(w, 8192)
    th = max(1, round(h * tw / w))
    r = subprocess.run([TEXCONV, "-nologo", "-y", "-f", "BC7_UNORM", "-m", "0", "-w", str(tw), "-h", str(th),
                        "-o", outdir, png], capture_output=True, text=True)
    os.remove(png)
    dds = os.path.join(outdir, name + ".dds")
    if r.returncode != 0 or not os.path.exists(dds):
        raise RuntimeError("texconv failed: " + r.stdout[-300:])
    with open(dds, "rb") as f:
        b = f.read()
    os.remove(dds)
    return b, f"{w}x{h} png -> {tw}x{th} BC7"


def vanilla_galaxy(cfg):
    """the game's own skyrimgalaxy.dds (for stars-only variants), read once from the BSA into the work folder"""
    p = os.path.join(cfg["work"], "templates", "skyrimgalaxy.dds")
    if not os.path.exists(p):
        import bsa_extract  # noqa: E402
        bsa_extract.extract(cfg["skyrim_data"], os.path.dirname(p), ["textures\\sky\\skyrimgalaxy.dds"])
    return p


def write_mcm(cfg, out):
    """MCM pages for Night Sky Cycler's own skies + the imported ones (this mod's copy wins over the main mod's)"""
    import gen_config as G  # noqa: E402
    dirs = [cfg["base_skies"], os.path.join(out, "SKSE", "Plugins", "NightSkyCycler", "Skies")]
    if not os.path.isdir(cfg["base_skies"]):
        print(f"  (no base_skies folder {cfg['base_skies']}: the MCM pages list the imported skies only)")
    mcm = G.build(G.load_skies(dirs))
    cdir = os.path.join(out, "MCM", "Config", "NightSkyCycler")
    os.makedirs(cdir, exist_ok=True)
    with open(os.path.join(cdir, "config.json"), "w", encoding="utf-8") as f:
        json.dump(mcm, f, indent=2, ensure_ascii=False)
    G.write_ini(__import__("pathlib").Path(cdir, "settings.ini"))
    G.write_translations(__import__("pathlib").Path(out, "Interface", "Translations", "NightSkyCycler_english.txt"))
    print(f"  MCM pages written ({len(mcm['pages'])} pages)")


def main():
    global SEVENZ, TEXCONV, WORKDIR
    a = dict(x.split("=", 1) for x in sys.argv[1:] if "=" in x)
    if a.get("src"):                      # old name of downloads=
        sys.argv.append("downloads=" + a["src"])
    cfg = importer_config.load()
    problems = importer_config.check(cfg)
    if problems:
        raise SystemExit("Sky Importer cannot start:\n  - " + "\n  - ".join(problems))
    SEVENZ, TEXCONV, WORKDIR = cfg["sevenzip"], cfg["texconv"], cfg["work"]
    listing = cfg["list"]
    out = cfg["out"]
    src_dirs = cfg["downloads"]
    srcs = gather(cfg["mods"], src_dirs)
    # archives first (they carry the FOMOD option names), installed mod folders last (mostly duplicates)
    srcs.sort(key=lambda s: {"archive": 0, "folder": 1, "mo2": 2}[s.kind])
    report = ["# Night Sky Cycler: imported skies", "",
              "Sources scanned: mod folders " + ", ".join(cfg["mods"]) + "; downloads " + ", ".join(src_dirs), ""]
    seen = {}            # md5 -> sky id that already has this texture
    seen_path = {}       # md5 -> its texture path in our mod
    aliases = {}         # sky id -> other mods that ship the identical files
    skies = []
    used_ids = set()
    tex_root = os.path.join(out, *TEXREL.split("\\"))
    sky_dir = os.path.join(out, "SKSE", "Plugins", "NightSkyCycler", "Skies", "imported")
    if not listing:
        for d in (tex_root, sky_dir):
            if os.path.isdir(d):
                shutil.rmtree(d)
            os.makedirs(d)
    for s in srcs:
        rep = []
        vs = variants(s, rep)
        report.append(f"## {s.mod}  ({s.kind}: {os.path.basename(s.path)})")
        for v in vs:
            lay_txt = ", ".join(f"{k}={i}" for k, (i, _, _) in v["layers"].items())
            if listing:
                report.append(f"- variant '{v['label'] or '(main)'}': {lay_txt}")
                continue
            ms, sl = slug(s.mod, 32), slug(v["label"], 32) if v["label"] else "main"
            sid = f"imp_{ms}_{sl}" if v["label"] else f"imp_{ms}"
            n = 2
            while sid in used_ids:
                sid = f"imp_{ms}_{sl}{n}"
                n += 1
            layers, notes, dup_of = {}, [], []
            blobs = {}
            for lay, (inner, size, kind) in v["layers"].items():
                try:
                    data = s.read(inner)
                    h = md5(data)                # of the SOURCE bytes (a png is converted only once)
                    if h in seen:
                        dup_of.append(seen[h])
                        blobs[lay] = (None, h)
                        continue
                    if kind == "png":
                        data, note = png_to_dds(data, os.path.join(WORKDIR, "png"), f"{sid}_{lay}")
                        notes.append(note)
                except Exception as ex:      # one bad file must not stop the rest
                    rep.append(f"  - FAILED {inner}: {ex}")
                    continue
                blobs[lay] = (data, h)
            if not blobs:
                continue
            if len(dup_of) == len(blobs):   # every layer already imported (same files elsewhere)
                report.append(f"- variant '{v['label'] or '(main)'}': duplicate of {', '.join(sorted(set(dup_of)))}")
                if s.kind == "archive" and len(set(dup_of)) == 1:   # another mod ships the same sky: credit it too
                    owner = next(k for k in skies if k["id"] == dup_of[0])
                    if slug(s.mod)[:12] not in slug(owner["name"]):
                        aliases.setdefault(owner["id"], []).append(s.mod)
                continue
            md = os.path.join(tex_root, ms)
            os.makedirs(md, exist_ok=True)
            for lay, (data, h) in blobs.items():
                if data is None:                   # this layer was imported before: share that copy
                    layers[lay] = seen_path[h]
                    continue
                fn = f"{sl}_{'galaxy' if lay == 'SkyrimGalaxy' else 'stars'}.dds"
                with open(os.path.join(md, fn), "wb") as f:
                    f.write(data)
                layers[lay] = f"{TEXREL}\\{ms}\\{fn}"
                seen.setdefault(h, sid)
                seen_path.setdefault(h, layers[lay])
            name = f"{s.mod}: {v['label']}" if v["label"] else s.mod
            if set(layers) == {"SkyrimStars"}:
                name += " (stars only)"
            elif set(layers) == {"SkyrimGalaxy"}:
                name += " (galaxy only)"
            sky = dict(id=sid, name=name, pack="imported", tags=["imported"], license=f"local-only:{slug(s.mod)}",
                       layers=layers)
            with open(os.path.join(sky_dir, sid + ".json"), "w") as f:
                json.dump(sky, f, indent=1)
            used_ids.add(sid)
            skies.append(sky)
            mb = sum(len(d) for d, _ in blobs.values() if d is not None) / 2 ** 20
            report.append(f"- **{sid}** = '{name}': {lay_txt} ({mb:.0f} MB{'; ' + '; '.join(notes) if notes else ''})")
        report += rep
        report.append("")
    for sky in skies:
        if sky["id"] in aliases:
            al = sorted(set(aliases[sky["id"]]))
            sky["name"] += " = " + " = ".join(al)
            with open(os.path.join(sky_dir, sky["id"] + ".json"), "w") as f:
                json.dump(sky, f, indent=1)
            report.append(f"- {sky['id']}: identical files also in {', '.join(al)}")
    report.append(f"**{len(skies)} skies imported.**" if not listing else "(list only)")
    txt = "\n".join(report) + "\n"
    if not listing:
        with open(os.path.join(out, "import_report.md"), "w", encoding="utf-8") as f:
            f.write(txt)
        import import_ring  # noqa: E402  (session 16b: every imported sky onto our ring mesh = our transitions)
        import_ring.convert(out, texconv=TEXCONV, van_gal=vanilla_galaxy(cfg), work=os.path.join(WORKDIR, "ring"))
        if skies:
            write_mcm(cfg, out)
    sys.stdout.buffer.write(txt.encode("utf-8", "replace"))


if __name__ == "__main__":
    main()
