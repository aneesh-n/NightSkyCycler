# Building Night Sky Cycler

Everything needed is in this source package. Source code of the libraries is in `extern/` and `deps/`; the remaining
small libraries (spdlog, DirectXMath, DirectXTK, rapidcsv, xbyak, SimpleIni, nlohmann/json) are fetched by vcpkg at the
versions pinned by `builtin-baseline` in `vcpkg.json`.

## NightSkyCycler.dll

Needs Visual Studio 2022 Build Tools (C++ desktop workload, CMake, Ninja), git, and vcpkg
(https://github.com/microsoft/vcpkg) with the environment variable `VCPKG_ROOT` set to its folder.

In an "x64 Native Tools Command Prompt for VS 2022", in this folder:

    cmake --preset release -DFETCHCONTENT_SOURCE_DIR_COMMONLIB_SHARED=%CD%/deps/commonlib-shared -DFETCHCONTENT_SOURCE_DIR_HDE64=%CD%/deps/minhook
    cmake --build --preset release

Leave out the two `-D` options and CMake downloads the same versions itself. The result is
`dist/NightSkyCycler/SKSE/Plugins/NightSkyCycler.dll`; copy it over the one in the installed mod.

CommonLibSSE-NG is v20.3.0 (commit 97305fa8b05d74f30ed8e53e584954b727f67629), unmodified, from
https://github.com/alandtse/CommonLibSSE-NG. Its few .ps1/.cmd helper scripts (formatting, update) are left out because
Nexus Mods does not accept script files in uploads; the build does not use them.

## MCM

- `mcm/scripts/source/*.psc`: compile with the Papyrus compiler from the Creation Kit. They need the script sources of
  MCM Helper (https://github.com/Exit-9B/MCM-Helper) and SkyUI (https://github.com/schlangster/skyui).
- `mcm/gen_config.py [Skies folder]` writes config.json, settings.ini and the translation file.
- `mcm/build_esl.py` writes NightSkyCycler.esp.

## Sky Importer

Plain Python, nothing to build: `tools/*.py`, `beta/importer/` and `mcm/gen_config.py`.
