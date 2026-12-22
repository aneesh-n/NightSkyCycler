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

"""Paths for the Sky Importer (import_skies.py, import_ring.py), so it runs on any PC (session 17, beta package).

Order (later wins): built-in auto-detection -> importer.ini next to the scripts -> key=value on the command line.
Keys (all optional except one source of sky mods):
  mo2          MO2 instance folder (the one holding mods/ and downloads/): scans <mo2>/mods and <mo2>/downloads
  mods         more mod folders, ';' separated (e.g. the Vortex staging folder; each sub-folder = one mod)
  downloads    more download folders with sky-mod archives, ';' separated (default: your Downloads folder)
  skyrim_data  the game's Data folder (for the vanilla galaxy, read from 'Skyrim - Textures*.bsa'); auto: Steam
  sevenzip     7z.exe (auto: Program Files\\7-Zip)
  texconv      texconv.exe (auto: next to the scripts, then PATH)
  out          the output mod folder (default: <MO2>/mods/Night Sky Cycler - Imported Skies when MO2 is found, else <scripts>/output/...)
  work         temporary folder (default: <scripts>/work)
  base_skies   Night Sky Cycler's own sky list, for the MCM pages (default: <scripts>/base_skies)
"""
import configparser
import glob
import importlib.util
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
INI = os.path.join(HERE, "importer.ini")


def _steam_libraries():
    roots = []
    try:
        import winreg
        for hive, key in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam"),
                          (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    for name in ("SteamPath", "InstallPath"):
                        try:
                            roots.append(winreg.QueryValueEx(k, name)[0])
                        except OSError:
                            pass
            except OSError:
                pass
    except ImportError:
        pass
    libs = []
    for r in roots:
        vdf = os.path.join(r, "steamapps", "libraryfolders.vdf")
        libs.append(r)
        if os.path.exists(vdf):
            libs += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', open(vdf, encoding="utf-8", errors="replace").read())]
    return list(dict.fromkeys(os.path.normpath(x) for x in libs))


def _find_data():
    for lib in _steam_libraries():
        for game in ("SkyrimVR", "Skyrim Special Edition"):
            d = os.path.join(lib, "steamapps", "common", game, "Data")
            if glob.glob(os.path.join(d, "Skyrim - Textures*.bsa")):
                return d
    return ""


def _split(v):
    return [x.strip().strip('"') for x in v.split(";") if x.strip()] if v else []


def _find_mo2():
    """the MO2 instance this importer is installed in (<MO2>/mods/<importer mod>/...), else "" """
    d = HERE
    for _ in range(6):
        up = os.path.dirname(d)
        if os.path.basename(d).lower() == "mods" and (os.path.exists(os.path.join(up, "ModOrganizer.ini"))
                                                     or os.path.exists(os.path.join(up, "ModOrganizer.exe"))):
            return up
        if up == d:
            break
        d = up
    return ""


def load(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    cli = dict(x.split("=", 1) for x in argv if "=" in x)
    ini = {}
    if os.path.exists(INI):
        cp = configparser.ConfigParser()
        cp.read(INI, encoding="utf-8")
        if cp.has_section("paths"):
            ini = {k: v.strip().strip('"') for k, v in cp.items("paths") if v.strip()}
    get = lambda k, d="": cli.get(k) or ini.get(k) or d   # noqa: E731
    c = {"mo2": get("mo2") or _find_mo2()}
    c["mods"] = ([os.path.join(c["mo2"], "mods")] if c["mo2"] else []) + _split(get("mods"))
    dl = ([os.path.join(c["mo2"], "downloads")] if c["mo2"] else []) + _split(get("downloads"))
    c["downloads"] = dl or [os.path.join(os.path.expanduser("~"), "Downloads")]
    c["skyrim_data"] = get("skyrim_data") or _find_data()
    c["sevenzip"] = get("sevenzip") or next((p for p in (r"C:\Program Files\7-Zip\7z.exe", r"C:\Program Files (x86)\7-Zip\7z.exe")
                                              if os.path.exists(p)), shutil.which("7z") or "")
    c["texconv"] = get("texconv") or next((p for p in (os.path.join(HERE, "texconv.exe"),) if os.path.exists(p)),
                                          shutil.which("texconv") or "")
    # session 24: straight into MO2's mods folder when MO2 is known (no copying by hand, never MO2's Overwrite)
    c["out"] = get("out", os.path.join(c["mo2"], "mods", "Night Sky Cycler - Imported Skies") if c["mo2"]
                   else os.path.join(HERE, "output", "Night Sky Cycler - Imported Skies"))
    c["work"] = get("work", os.path.join(HERE, "work"))
    c["base_skies"] = get("base_skies", os.path.join(HERE, "base_skies"))
    c["list"] = cli.get("list") == "1"
    return c


def check(c, need_texconv=True):
    """-> list of problems a user can fix (printed before anything runs)"""
    p = []
    if not c["mods"] and not any(os.path.isdir(d) for d in c["downloads"]):
        p.append("no sky-mod source: set mo2= (MO2 instance folder), mods= or downloads= in importer.ini")
    for d in c["mods"] + ([c["mo2"]] if c["mo2"] else []):
        if not os.path.isdir(d):
            p.append(f"folder not found: {d}")
    if not c["sevenzip"] or not os.path.exists(c["sevenzip"]):
        p.append("7-Zip not found: install it (7-zip.org) or set sevenzip= to 7z.exe")
    if need_texconv and (not c["texconv"] or not os.path.exists(c["texconv"])):
        p.append("texconv.exe not found: download it from Microsoft, https://github.com/microsoft/DirectXTex/releases/latest "
                 f"(under Assets), and put it in this folder: {HERE}")
    if importlib.util.find_spec("PIL") is None:
        p.append(f'Pillow not found: open a command prompt and run  "{sys.executable}" -m pip install pillow')
    if not c["list"] and (not c["skyrim_data"] or not glob.glob(os.path.join(c["skyrim_data"], "Skyrim - Textures*.bsa"))):
        p.append("Skyrim Data folder not found (needed for the vanilla galaxy): set skyrim_data= to <game>\\Data")
    return p


if __name__ == "__main__":
    cfg = load()
    for k, v in cfg.items():
        print(f"{k:12} {v}")
    print("problems:", check(cfg) or "none")
