# Building Night Sky Cycler

Clone with the library: `git clone --recursive https://github.com/aneesh-n/NightSkyCycler`. To build the source of one
release, check out its tag (`v<version>`). The version number is only in `CMakeLists.txt`. The small libraries (spdlog,
DirectXMath, DirectXTK, rapidcsv, xbyak, SimpleIni, nlohmann/json) are fetched by vcpkg at the versions pinned by `builtin-baseline` in `vcpkg.json`.

## NightSkyCycler.dll

Needs Visual Studio 2022 Build Tools (C++ desktop workload, CMake, Ninja), git, and vcpkg
(https://github.com/microsoft/vcpkg) with the environment variable `VCPKG_ROOT` set to its folder.

In an "x64 Native Tools Command Prompt for VS 2022", in this folder:

    cmake --preset release
    cmake --build --preset release

`build.ps1` does the same from any PowerShell window. CMake downloads commonlib-shared and MinHook at the versions
CommonLibSSE-NG asks for. The result is
`dist/NightSkyCycler/SKSE/Plugins/NightSkyCycler.dll`; copy it over the one in the installed mod.

CommonLibSSE-NG (submodule in `extern/`) is v20.3.0 (commit 97305fa8b05d74f30ed8e53e584954b727f67629), unmodified, from
https://github.com/alandtse/CommonLibSSE-NG.

## MCM

- `mcm/scripts/source/*.psc`: compile with the Papyrus compiler from the Creation Kit. They need the script sources of
  MCM Helper (https://github.com/Exit-9B/MCM-Helper) and SkyUI (https://github.com/schlangster/skyui).
- `mcm/gen_config.py [Skies folder]` writes config.json, settings.ini and the translation file.
- `mcm/build_esl.py` writes NightSkyCycler.esp.

## Sky Importer

Plain Python, nothing to build: `tools/*.py`, `beta/importer/` and `mcm/gen_config.py`.
