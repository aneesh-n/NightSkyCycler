# Build NightSkyCycler.dll (Release, SE+AE+VR) into dist\NightSkyCycler\SKSE\Plugins.
#   powershell -ExecutionPolicy Bypass -File build.ps1 [-Clean] [-Jobs 12]
param([switch]$Clean, [int]$Jobs = 12)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (-not $env:VCPKG_ROOT) { $env:VCPKG_ROOT = [Environment]::GetEnvironmentVariable('VCPKG_ROOT', 'User') }
if (-not $env:VCPKG_ROOT) { $env:VCPKG_ROOT = 'C:\Modding\vcpkg' }
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$env:VCPKG_MAX_CONCURRENCY = "$Jobs"
if ($Clean -and (Test-Path build)) { Remove-Item -Recurse -Force build }
cmake --preset release
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset release -j $Jobs
exit $LASTEXITCODE
