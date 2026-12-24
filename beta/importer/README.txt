NIGHT SKY CYCLER - SKY IMPORTER
===============================

The Sky Importer is optional. It finds every night sky mod you have, enabled or not, including every option of
their installers, and turns each one into an extra sky for Night Sky Cycler. All of them then rotate together with the
Night Sky Cycler skies, with the same slow transitions.

It only reads your files. It never changes your mods or the game. Everything it makes goes into ONE new mod folder,
"Night Sky Cycler - Imported Skies". That mod contains copies of other authors' textures, so it is for your own game
only: never upload or share it.


1. WHAT YOU NEED
----------------
  - Python 3.10 or newer, 64-bit. The latest stable version from python.org is fine. During setup, tick "Add python.exe to PATH".
  - Pillow (an image library for Python). Open a command prompt and run:
        py -m pip install pillow
  - 7-Zip (7-zip.org), used to read mod archives. It is found automatically in Program Files.
  - texconv.exe, Microsoft's free texture converter. It is not included, so download it from Microsoft:
        https://github.com/microsoft/DirectXTex/releases/latest
    Under "Assets", click texconv.exe, then put it in this folder, next to "Sky Importer.py". (In MO2: right-click the
    importer in the left pane > Open in Explorer.)
  - Night Sky Cycler itself must be installed. The imported skies use its star mesh and DLL.


2. TELL IT WHERE YOUR MODS ARE
------------------------------
Open importer.ini in a text editor and fill in at least ONE of these lines:
  mo2 = C:\Modding\MO2                 your MO2 instance folder: the one that holds "mods" and "downloads"
  mods = D:\Vortex Mods\skyrimse       Vortex: the staging folder (Settings > Mods). You can list several
                                       folders, separated by ;
  downloads = C:\Users\you\Downloads   folders with sky-mod archives (.7z .zip .rar). You can list several,
                                       separated by ;
The rest is found automatically: 7-Zip, texconv, and the game's Data folder through Steam (Skyrim SE or VR). If the
game isn't found, set skyrim_data = <your game folder>\Data. You can also give any of these on the command line as
key=value; the command line wins over importer.ini.


3. RUN IT
---------
  1. Double-click "Sky Importer.py". It lists the skies it found and writes nothing yet. Check the list.
     If the file opens in a text editor instead, or nothing happens: click the address bar of this folder in Explorer,
     type cmd, press Enter, and run:   py "Sky Importer.py"
  2. Type y and press Enter to import them. This takes 5 to 30 minutes, depending on how many sky mods you have:
     every sky is resized to a 16K texture.
  3. The result is the mod "Night Sky Cycler - Imported Skies", along with import_report.md, which lists every
     source and why something was imported or skipped.
       MO2: if the importer is installed as an MO2 mod (or mo2 = is set), the result goes straight into your MO2
            "mods" folder. Nothing to copy. In MO2 press F5 to refresh, tick the new mod, and put it BELOW Night Sky
            Cycler in the left pane, so that it wins. Start "Sky Importer.py" by double-clicking it in Explorer, not
            from MO2's run list (from there the files would land in MO2's Overwrite).
       Otherwise it goes to the folder output\Night Sky Cycler - Imported Skies next to "Sky Importer.py".
            Vortex: zip that folder and install the zip, then set the rule "load after Night Sky Cycler".
     It carries its own MCM pages (Night Sky Cycler's skies + yours). That is why it has to win over Night Sky Cycler.
  4. In game, open Mod Configuration > Night Sky Cycler > Skies and tick "Other sky mods (imported)". It is off by
     default, so nothing imported shows until you do. Its own page has one box per imported sky.
     Imported skies get Night Sky Cycler's twinkling stars. To see the stars of the original mod instead, untick "Our
     stars on imported skies" on the Stars and look page.

Run it again whenever you add or remove a sky mod. It rebuilds the output folder from scratch.


4. IF SOMETHING GOES WRONG
--------------------------
  - "Sky Importer cannot start": the message says what is missing (texconv.exe, Pillow, 7-Zip or a folder). Install it,
    or fix the path in importer.ini.
  - A mod is missing from the list: it must contain textures\sky\skyrimgalaxy.dds or skystars.dds (the two night-sky
    files the game uses). Moons, clouds, auroras and constellation overlays are not night skies and are skipped
    (import_report.md says so).
  - Please send import_report.md and the text from the command window when you report a problem.


5. LICENSE
----------
  Copyright (C) 2026 NightSkyCycler authors. Free software under the GNU General Public License, version 3 or (at your
  option) any later version, WITHOUT ANY WARRANTY: see LICENSE.txt and GPL-EXCEPTIONS.txt. The .py files are the complete
  source code. This does not cover the skies you import: those textures belong to their authors.
