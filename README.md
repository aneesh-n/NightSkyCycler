# Night Sky Cycler

A different night sky for Skyrim every night, or every few minutes: galaxies, nebulae and rivers of gas from real
Hubble, Webb and ESO images, set into a real Milky Way, with about 125,000 real stars that twinkle, and slow
transitions between skies. One SKSE plugin for Skyrim SE 1.5.97, AE 1.6.x and Skyrim VR.

**Download and instructions:** https://www.nexusmods.com/skyrimspecialedition/mods/204082

This repository holds the source code: the SKSE plugin (`src/`), the MCM (`mcm/`) and the optional Sky Importer
(`tools/` + `beta/importer/`). Every release on Nexus Mods is tagged here (`v<version>`). The sky textures are not in
this repository; they are in the downloads on Nexus Mods.

## Building

See [BUILDING.md](BUILDING.md). Clone with the library: `git clone --recursive <this repo>`.

## License

Copyright (C) 2026 NightSkyCycler authors.

The code is free software under the **GNU General Public License v3.0 or later** ([LICENSE](LICENSE)), with the
additional permissions in [GPL-EXCEPTIONS.md](GPL-EXCEPTIONS.md) (Modding Exception and GPL-3.0 Linking Exception, as
in CommonLibSSE-NG). It is built with [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG)
(GPL-3.0-or-later with the same exceptions), included as a submodule in `extern/`.

The sky images are adapted from public images by ESA/Hubble, ESA/Webb, ESO and NOIRLab (CC BY 4.0) and NASA's
Scientific Visualization Studio; full credit lines in [CREDITS.md](CREDITS.md).

The code was written with the help of an AI assistant (Claude, by Anthropic). The sky images are real telescope images,
not AI-generated.
