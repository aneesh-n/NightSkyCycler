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

#include "KeyCapture.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <chrono>

namespace NSC::KeyCapture
{
	namespace
	{
		std::mutex                            lock;
		bool                                  waiting = false;
		std::uint32_t                         result = 0;
		std::chrono::steady_clock::time_point since;

		// the buttons that click in the menu: left mouse button, gamepad A
		constexpr std::uint32_t kLeftMouse = 256, kGamepadA = 276;
	}

	void Start()
	{
		std::scoped_lock l(lock);
		waiting = true;
		result = 0;
		since = std::chrono::steady_clock::now();
		logger::info("hotkey: waiting for a key");
	}

	void Stop()
	{
		std::scoped_lock l(lock);
		waiting = false;
	}

	std::uint32_t Result()
	{
		std::scoped_lock l(lock);
		return result;
	}

	bool Offer(std::uint32_t a_code)
	{
		std::scoped_lock l(lock);
		if (!waiting || a_code == 0 || a_code == kLeftMouse || a_code == kGamepadA ||
			std::chrono::steady_clock::now() - since < std::chrono::milliseconds(200)) {  // the click that started it
			return false;
		}
		waiting = false;
		result = a_code;
		logger::info("hotkey: got key {} ({})", a_code, Name(a_code));
		return true;
	}

	std::string Name(std::uint32_t a_code)
	{
		static constexpr std::array kPad{ "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS", "LB", "RB", "A", "B", "X", "Y", "LT", "RT" };
		if (a_code == 0) {
			return "None";
		}
		if (a_code >= 266 && a_code < 266 + kPad.size()) {
			return std::format("Gamepad {}", kPad[a_code - 266]);
		}
		if (a_code == 264 || a_code == 265) {
			return a_code == 264 ? "Mouse wheel up" : "Mouse wheel down";
		}
		if (a_code >= 256) {
			return std::format("Mouse {}", a_code - 255);
		}
		// DirectInput code: the low 7 bits are the scan code, the high bit marks an extended key
		wchar_t    wide[64]{};
		const LONG param = static_cast<LONG>(((a_code & 0x7F) << 16) | ((a_code & 0x80) ? 1u << 24 : 0u));
		char       utf8[192]{};
		if (GetKeyNameTextW(param, wide, 64) > 0 &&
			WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, static_cast<int>(sizeof(utf8)), nullptr, nullptr) > 1) {
			return utf8;
		}
		return std::format("Key {}", a_code);
	}
}
