; Night Sky Cycler
; Copyright (C) 2026 NightSkyCycler authors
; SPDX-License-Identifier: GPL-3.0-or-later
;
; This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
; License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
; version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
; This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
; warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
; You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
; <https://www.gnu.org/licenses/>.

Scriptname NightSkyCycler Hidden
{Natives of the Night Sky Cycler SKSE plugin (NightSkyCycler.dll). All are global: NightSkyCycler.NextSky().}

; ---- registered by src/Papyrus.cpp today ----
string Function GetCurrentSkyName() Global Native
string Function GetCurrentSkyId() Global Native
Function NextSky() Global Native
Function PreviousSky() Global Native
; Re-reads Data\SKSE\Plugins\NightSkyCycler.ini + Data\MCM\Settings\NightSkyCycler.ini and re-applies the sky.
Function ReloadSettings() Global Native
int Function GetSkyCount() Global Native

; ---- MCM v2 natives (all registered by src/Papyrus.cpp) ----
; Family (sky.json "pack") of the sky GetTargetSkyName names, e.g. "galaxies".
string Function GetCurrentFamily() Global Native
; Index access to the loaded skies (0 .. GetSkyCount()-1), for the "Always show" menu. Id is lower case.
string Function GetSkyIdAt(int a_index) Global Native
string Function GetSkyNameAt(int a_index) Global Native
; "Keep this sky": true = the nightly rotation pauses until HoldTonight(false); Next / Previous still work.
Function HoldTonight(bool a_hold) Global Native
bool Function IsHeld() Global Native
; Rescan Skies\*.json (and textures\sky\NightSkyCycler\custom\*.json), then ReloadSettings.
Function ReloadSkies() Global Native
; Plugin version (from CMakeLists.txt) for the credits line. Doubles as the probe: the function does not exist in an old DLL.
string Function GetVersion() Global Native
; Writes a line to NightSkyCycler.log ("mcm: <text>").
Function Log(string a_msg) Global Native
; Name of the sky the rotation wants now (= what arrives once the game runs again, e.g. after the menu closes).
string Function GetTargetSkyName() Global Native
string Function GetTargetSkyId() Global Native
; User values that differ from the defaults (MCM\Config\NightSkyCycler\settings.ini): "<key>:<Section>=<default>".
string[] Function GetChangedSettings() Global Native
; Ends "Keep this sky", the timer pause and the Next / Previous steps of "Always the same" and "By place".
Function ResetSession() Global Native
; Hotkeys: the plugin records the next key press itself (also while a menu is open). Result: 0 = still waiting, 1 = Escape.
Function StartKeyCapture() Global Native
Function StopKeyCapture() Global Native
int Function GetCapturedKey() Global Native
string Function GetKeyName(int a_code) Global Native
; "By place": the place the player is in ("Whiterun hold", or the worldspace outside Tamriel).
string Function GetPlace() Global Native
