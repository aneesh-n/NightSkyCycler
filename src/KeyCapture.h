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

// Hotkeys in the MCM: the plugin itself records the next key. SkyUI's own "press a key" prompt never answers in VR.
namespace NSC::KeyCapture
{
	void Start();
	void Stop();
	// 0 = still waiting, 1 = Escape (cancelled), else the SKSE key code
	std::uint32_t Result();
	// from the input sink, on every new press; true = the press was taken
	bool Offer(std::uint32_t a_code);
	// readable name of an SKSE key code in the player's keyboard layout ("F7", "Num +", "Mouse 4", "Gamepad LB")
	std::string Name(std::uint32_t a_code);
}
