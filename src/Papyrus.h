// Night Sky Cycler
// Copyright (C) 2026 NightSkyCycler authors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
// License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
// version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
// This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
// warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
// You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
// <https://www.gnu.org/licenses/>.

#pragma once

// Native functions for the MCM script (script name "NightSkyCycler"):
//   string Function GetCurrentSkyName() global native
//   string Function GetCurrentSkyId() global native
//   Function NextSky() global native
//   Function PreviousSky() global native
//   Function ReloadSettings() global native     ; MCM Helper OnSettingChange -> re-read the INI
//   int    Function GetSkyCount() global native
//   string Function GetCurrentFamily() / GetSkyIdAt(int) / GetSkyNameAt(int) / GetVersion() global native
//   Function HoldTonight(bool) / ReloadSkies() global native ; bool Function IsHeld() global native
namespace NSC::Papyrus
{
	bool Register(RE::BSScript::IVirtualMachine* a_vm);
}
