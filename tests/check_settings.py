# Night Sky Cycler
# Copyright (C) 2026 NightSkyCycler authors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Every setting must reach the plugin, in every place it is written: MCM pages (mcm/gen_config.py), the shipped INI,
src/Settings.cpp (reading, limits), src/Settings.h (defaults) and the code that uses it.

usage: python tests/check_settings.py     (exit code 1 and a list when something does not fit)
"""
import configparser
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mcm"))
import gen_config as G  # noqa: E402

LISTS = {"Packs": "bPack_", "Skies": "bSky_", "Favourites": "bFav_"}     # one key per family / sky


def num(s):
    s = str(s).strip().rstrip("f")
    return {"true": 1.0, "false": 0.0}.get(s.lower()) if s.lower() in ("true", "false") else float(s)


def main():
    cpp, hdr = ((ROOT / "src" / f).read_text(encoding="utf-8") for f in ("Settings.cpp", "Settings.h"))
    users = "".join((ROOT / "src" / f).read_text(encoding="utf-8") for f in ("SkyController.cpp", "SkyLibrary.cpp", "Settings.cpp"))
    bad = []
    # what the DLL reads: "Section.Key" -> (member, limits)
    read = {}
    for line in cpp.splitlines():
        m = re.search(r's\.(\w+) = .*?Get\w*Value\("(\w+)", "(\w+)"', line)
        if m:
            lim = re.search(r"s\.\w+\)*, (-?[\d.]+)f?, (-?[\d.]+)f?\)", line)
            read[f"{m[2]}.{m[3]}"] = (m[1], tuple(map(float, lim.groups())) if lim else None)
    default = {}
    for key, (member, _) in read.items():
        m = re.search(rf"\b{member}\{{\s*([^}}]*?)\s*\}}", hdr)
        v = m[1] if m else None
        enum = re.search(rf"\b{v.split('::')[-1]} = (\d+)", hdr) if v and "::" in v else None
        default[key] = enum[1] if enum else v
        body = users.replace("s." + member + " =", "")
        if not re.search(rf"\b{member}\b", re.sub(r"(?m)^\s*s\.\w+ = .*$", "", body)):
            bad.append(f"{key}: read into '{member}' but never used")

    skies = {"galaxies": [("a", "A")], "imported": [("b", "B")]}
    cfg = G.build(skies)
    ids = [(c["id"], c["type"], c["valueOptions"]) for p in cfg["pages"] for c in p["content"]
           if "id" in c and not c["id"].endswith(":Runtime")]
    for sid, kind, opt in ids:
        key, sec = sid.split(":")
        if sec in LISTS:
            if not key.startswith(LISTS[sec]) or LISTS[sec].lower() not in cpp:
                bad.append(f"{sid}: not read by the plugin")
            continue
        if f"{sec}.{key}" not in read:
            bad.append(f"{sid}: in the MCM but the plugin does not read it")
            continue
        member, lim = read[f"{sec}.{key}"]
        if num(opt["defaultValue"]) != num(default[f"{sec}.{key}"]):
            bad.append(f"{sid}: MCM default {opt['defaultValue']}, plugin default {default[f'{sec}.{key}']}")
        lo, hi = (opt["min"], opt["max"]) if kind == "slider" else (0, len(opt["options"]) - 1) if kind == "enum" else (0, 0)
        if kind in ("slider", "enum") and (lim is None or lo < lim[0] or hi > lim[1]):
            bad.append(f"{sid}: MCM range {lo}-{hi}, plugin limits {lim}")
        if G.defaults[(sec, key)] != opt["defaultValue"]:
            bad.append(f"{sid}: settings.ini default differs from the page")
    # the shipped INI: nothing unknown, same defaults
    ini = configparser.ConfigParser(strict=True, interpolation=None)
    ini.optionxform = str
    ini.read(ROOT / "data/SKSE/Plugins/NightSkyCycler.ini", encoding="utf-8")
    for sec in ini.sections():
        for k, v in ini.items(sec):
            if sec == "Packs":
                if num(v) != G.defaults.get((sec, k)):
                    bad.append(f"shipped INI {sec}.{k}={v}, MCM default {G.defaults.get((sec, k))}")
            elif f"{sec}.{k}" not in read:
                bad.append(f"shipped INI {sec}.{k}: the plugin does not read it")
            elif v and num(v) != (int(default[f"{sec}.{k}"].rstrip("u"), 16) if "0x" in default[f"{sec}.{k}"] else num(default[f"{sec}.{k}"])):
                bad.append(f"shipped INI {sec}.{k}={v}, plugin default {default[f'{sec}.{k}']}")
    others = set(re.findall(r'"(\w+)"sv', re.search(r"kOthers\{(.*?)\}", cpp)[1]))
    if others != G.OTHERS:
        bad.append(f"packs off by default: plugin {others}, MCM {G.OTHERS}")
    # the MCM script: every button function and every native exists
    psc = (ROOT / "mcm/scripts/source/NightSkyCyclerMCM.psc").read_text(encoding="utf-8")
    api = (ROOT / "mcm/scripts/source/NightSkyCycler.psc").read_text(encoding="utf-8")
    reg = (ROOT / "src/Papyrus.cpp").read_text(encoding="utf-8")
    for f in {c["action"]["function"] for p in cfg["pages"] for c in p["content"] if "action" in c}:
        if not re.search(rf"Function {f}\(", psc):
            bad.append(f"button function {f} is not in the script")
    for f in set(re.findall(r"NightSkyCycler\.(\w+)\(", psc)) | set(re.findall(r"Function (\w+)\(", api)):
        if f'RegisterFunction("{f}"' not in reg or not re.search(rf"Function {f}\(", api):
            bad.append(f"native {f} is not declared and registered")
    for sid in set(re.findall(r'"(\w+:\w+)"', psc)):
        key, sec = sid.split(":")
        if (sec, key) not in G.defaults:
            bad.append(f"script uses {sid}, which has no default in settings.ini")
    # hotkeys are set by the script: they need a default (Reset) and no keymap control (its prompt fails in VR)
    for k in ("iKeyNext", "iKeyPrevious", "iKeyPause"):
        if ("Debug", k) not in G.defaults or f'"{k}:Debug"' not in psc:
            bad.append(f"hotkey {k}: no default or not set by the script")
    if any(c["type"] == "keymap" for p in cfg["pages"] for c in p["content"]):
        bad.append("keymap control: SkyUI's key prompt does not work in VR, use hotkey()")
    bad += G.check(cfg)
    print(f"settings: {len(ids)} MCM controls, {len(read)} keys read by the plugin")
    print("\n".join("  PROBLEM " + b for b in bad) or "  all fit")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
