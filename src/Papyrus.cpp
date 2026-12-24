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

#include "Papyrus.h"

#include "KeyCapture.h"
#include "Settings.h"
#include "SkyController.h"
#include "SkyLibrary.h"

namespace NSC::Papyrus
{
	namespace
	{
		constexpr auto kScript = "NightSkyCycler"sv;

		RE::BSFixedString GetCurrentSkyName(RE::StaticFunctionTag*) { return SkyController::Get().CurrentSkyName(); }
		RE::BSFixedString GetCurrentSkyId(RE::StaticFunctionTag*) { return SkyController::Get().CurrentSkyId(); }
		void NextSky(RE::StaticFunctionTag*) { SkyController::Get().RequestNext("mcm"); }
		void PreviousSky(RE::StaticFunctionTag*) { SkyController::Get().RequestPrevious("mcm"); }
		void ReloadSettings(RE::StaticFunctionTag*)
		{
			SkyController::Get().ReloadSettings();
		}
		std::int32_t GetSkyCount(RE::StaticFunctionTag*) { return static_cast<std::int32_t>(SkyLibrary::Get().Count()); }
		RE::BSFixedString GetCurrentFamily(RE::StaticFunctionTag*)
		{
			return SkyLibrary::Get().PackOf(SkyController::Get().TargetSkyId());
		}
		RE::BSFixedString GetSkyIdAt(RE::StaticFunctionTag*, std::int32_t a_index)
		{
			return a_index >= 0 ? SkyLibrary::Get().IdNameAt(static_cast<std::size_t>(a_index)).first : std::string{};
		}
		RE::BSFixedString GetSkyNameAt(RE::StaticFunctionTag*, std::int32_t a_index)
		{
			return a_index >= 0 ? SkyLibrary::Get().IdNameAt(static_cast<std::size_t>(a_index)).second : std::string{};
		}
		void HoldTonight(RE::StaticFunctionTag*, bool a_hold) { SkyController::Get().Hold(a_hold); }
		bool IsHeld(RE::StaticFunctionTag*) { return SkyController::Get().IsHeld(); }
		void ReloadSkies(RE::StaticFunctionTag*)
		{
			SkyController::Get().ReloadSettings();
			SkyController::Get().RequestRescan();
		}
		RE::BSFixedString GetVersion(RE::StaticFunctionTag*) { return NSC_VERSION; }
		// session 11: the MCM script logs every event / button / value here (NightSkyCycler.log, prefix "mcm:")
		void Log(RE::StaticFunctionTag*, RE::BSFixedString a_msg) { logger::info("mcm: {}", a_msg.c_str()); }
		// the sky that shows once the game runs again (the menu pauses the sky update)
		RE::BSFixedString GetTargetSkyName(RE::StaticFunctionTag*) { return SkyController::Get().TargetSkyName(); }
		RE::BSFixedString GetTargetSkyId(RE::StaticFunctionTag*) { return SkyController::Get().TargetSkyId(); }
		std::vector<RE::BSFixedString> GetChangedSettings(RE::StaticFunctionTag*)
		{
			std::vector<RE::BSFixedString> out;
			for (auto& s : Settings::ChangedFromDefault()) {
				out.emplace_back(s);
			}
			return out;
		}
		RE::BSFixedString GetPlace(RE::StaticFunctionTag*) { return SkyController::Get().PlaceName(); }
		void StartKeyCapture(RE::StaticFunctionTag*) { KeyCapture::Start(); }
		void StopKeyCapture(RE::StaticFunctionTag*) { KeyCapture::Stop(); }
		std::int32_t GetCapturedKey(RE::StaticFunctionTag*) { return static_cast<std::int32_t>(KeyCapture::Result()); }
		RE::BSFixedString GetKeyName(RE::StaticFunctionTag*, std::int32_t a_code)
		{
			return KeyCapture::Name(a_code > 1 ? static_cast<std::uint32_t>(a_code) : 0);
		}
		void ResetSession(RE::StaticFunctionTag*) { SkyController::Get().ResetSession(); }
	}

	bool Register(RE::BSScript::IVirtualMachine* a_vm)
	{
		a_vm->RegisterFunction("GetCurrentSkyName"sv, kScript, GetCurrentSkyName);
		a_vm->RegisterFunction("GetCurrentSkyId"sv, kScript, GetCurrentSkyId);
		a_vm->RegisterFunction("NextSky"sv, kScript, NextSky);
		a_vm->RegisterFunction("PreviousSky"sv, kScript, PreviousSky);
		a_vm->RegisterFunction("ReloadSettings"sv, kScript, ReloadSettings);
		a_vm->RegisterFunction("GetSkyCount"sv, kScript, GetSkyCount);
		a_vm->RegisterFunction("GetCurrentFamily"sv, kScript, GetCurrentFamily);
		a_vm->RegisterFunction("GetSkyIdAt"sv, kScript, GetSkyIdAt);
		a_vm->RegisterFunction("GetSkyNameAt"sv, kScript, GetSkyNameAt);
		a_vm->RegisterFunction("HoldTonight"sv, kScript, HoldTonight);
		a_vm->RegisterFunction("IsHeld"sv, kScript, IsHeld);
		a_vm->RegisterFunction("ReloadSkies"sv, kScript, ReloadSkies);
		a_vm->RegisterFunction("GetVersion"sv, kScript, GetVersion);
		a_vm->RegisterFunction("Log"sv, kScript, Log);
		a_vm->RegisterFunction("GetTargetSkyName"sv, kScript, GetTargetSkyName);
		a_vm->RegisterFunction("GetTargetSkyId"sv, kScript, GetTargetSkyId);
		a_vm->RegisterFunction("GetChangedSettings"sv, kScript, GetChangedSettings);
		a_vm->RegisterFunction("GetPlace"sv, kScript, GetPlace);
		a_vm->RegisterFunction("StartKeyCapture"sv, kScript, StartKeyCapture);
		a_vm->RegisterFunction("StopKeyCapture"sv, kScript, StopKeyCapture);
		a_vm->RegisterFunction("GetCapturedKey"sv, kScript, GetCapturedKey);
		a_vm->RegisterFunction("GetKeyName"sv, kScript, GetKeyName);
		a_vm->RegisterFunction("ResetSession"sv, kScript, ResetSession);
		logger::info("papyrus natives registered");
		return true;
	}
}
