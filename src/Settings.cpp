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

#include "Settings.h"

#include <SimpleIni.h>

#include <map>

namespace NSC
{
	namespace
	{
		std::string Lower(std::string a_s)
		{
			std::ranges::transform(a_s, a_s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_s;
		}

		// 1 = Escape, -1 = none
		std::uint32_t KeyCode(long a_code) { return a_code > 1 ? static_cast<std::uint32_t>(a_code) : 0; }

		void ReadFile(Settings& s, const std::filesystem::path& a_path)
		{
			if (!std::filesystem::exists(a_path)) {
				return;
			}
			CSimpleIniA ini;
			ini.SetUnicode();
			if (ini.LoadFile(a_path.string().c_str()) < 0) {
				logger::warn("could not read {}", a_path.string());
				return;
			}

			s.enabled = ini.GetBoolValue("General", "bEnabled", s.enabled);
			s.mode = static_cast<Mode>(std::clamp<long>(ini.GetLongValue("General", "iMode", static_cast<long>(s.mode)), 0, 5));
			s.nightsPerSky = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("General", "iNightsPerSky", s.nightsPerSky)), 1, 30);
			s.changeUnit = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("General", "iChangeUnit", s.changeUnit)), 0, 2);
			s.everySeconds = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("General", "iEverySeconds", s.everySeconds)), 10, 3600);
			s.everyMinutes = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("General", "iEveryMinutes", s.everyMinutes)), 1, 1440);
			s.transition = static_cast<Transition>(std::clamp<long>(ini.GetLongValue("General", "iTransition", static_cast<long>(s.transition)), 0, 2));
			s.notify = ini.GetBoolValue("General", "bNotify", s.notify);
			s.fixedSky = Lower(ini.GetValue("General", "sFixedSky", s.fixedSky.c_str()));
			s.seed = static_cast<std::uint32_t>(ini.GetLongValue("General", "iSeed", static_cast<long>(s.seed)));

			s.fantasyRarity = static_cast<float>(ini.GetDoubleValue("Events", "fRareWeight", s.fantasyRarity));

			s.debugCycleHours = static_cast<float>(ini.GetDoubleValue("Debug", "fCycleHours", s.debugCycleHours));
			s.verbose = ini.GetBoolValue("Debug", "bVerbose", s.verbose);
			s.keyNext = KeyCode(ini.GetLongValue("Debug", "iKeyNext", static_cast<long>(s.keyNext)));
			s.keyPrevious = KeyCode(ini.GetLongValue("Debug", "iKeyPrevious", static_cast<long>(s.keyPrevious)));
			s.keyPause = KeyCode(ini.GetLongValue("Debug", "iKeyPause", static_cast<long>(s.keyPause)));
			s.notifySwitch = ini.GetBoolValue("Debug", "bNotifySwitch", s.notifySwitch);
			s.twinkle = ini.GetBoolValue("Twinkle", "bEnabled", s.twinkle);
			s.animations = ini.GetBoolValue("Anim", "bEnabled", s.animations);
			s.animMode = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("Anim", "iMode", s.animMode)), 0, 2);
			s.animSpeed = std::clamp(static_cast<float>(ini.GetDoubleValue("Anim", "fSpeed", s.animSpeed)), 0.25f, 3.0f);
			s.twinkleDepth = std::clamp(static_cast<float>(ini.GetDoubleValue("Twinkle", "fDepth", s.twinkleDepth)), 0.0f, 2.0f);
			s.favouriteWeight = std::clamp(static_cast<float>(ini.GetDoubleValue("Rotation", "fFavouriteWeight", s.favouriteWeight)), 1.0f, 4.0f);
			s.brightness = std::clamp(static_cast<float>(ini.GetDoubleValue("Look", "fBrightness", s.brightness)), 0.1f, 2.0f);
			s.importedOwnStars = ini.GetBoolValue("Imported", "bOwnStars", s.importedOwnStars);
			s.starBrightness = std::clamp(static_cast<float>(ini.GetDoubleValue("Stars", "fBrightness", s.starBrightness)), 0.1f, 2.0f);
			s.twinkleShare = std::clamp(static_cast<float>(ini.GetDoubleValue("Twinkle", "fShare", s.twinkleShare)), 0.0f, 100.0f);
			s.starShare = std::clamp(static_cast<float>(ini.GetDoubleValue("Stars", "fDensity", s.starShare)), 0.0f, 100.0f);
			s.speckShare = std::clamp(static_cast<float>(ini.GetDoubleValue("Stars", "fFaintDensity", s.speckShare)), 0.0f, 100.0f);
			s.transitionStyle = std::clamp<std::int32_t>(static_cast<std::int32_t>(ini.GetLongValue("Transition", "iStyle", s.transitionStyle)), 0, 1);
			s.transitionSeconds = std::clamp(static_cast<float>(ini.GetDoubleValue("Transition", "fSeconds", s.transitionSeconds)), 5.0f, 120.0f);

			// [Packs] bPack_<id>=1  /  [Skies] bSky_<id>=1
			CSimpleIniA::TNamesDepend keys;
			if (ini.GetAllKeys("Packs", keys)) {
				for (auto& k : keys) {
					std::string key = Lower(k.pItem);
					if (key.starts_with("bpack_")) {
						s.packs[key.substr(6)] = ini.GetBoolValue("Packs", k.pItem, true);
					}
				}
			}
			keys.clear();
			if (ini.GetAllKeys("Anim", keys)) {
				for (auto& k : keys) {
					std::string key = Lower(k.pItem);
					if (key.starts_with("banim_")) {
						s.animFamilies[key.substr(6)] = ini.GetBoolValue("Anim", k.pItem, true);
					}
				}
			}
			keys.clear();
			if (ini.GetAllKeys("Favourites", keys)) {
				for (auto& k : keys) {
					std::string key = Lower(k.pItem);
					if (key.starts_with("bfav_")) {
						s.favourites[key.substr(5)] = ini.GetBoolValue("Favourites", k.pItem, false);
					}
				}
			}
			keys.clear();
			if (ini.GetAllKeys("Positions", keys)) {
				for (auto& k : keys) {
					std::string key = Lower(k.pItem);
					if (key == "sdefault") {
						s.positions["default"] = Lower(ini.GetValue("Positions", k.pItem, ""));
					} else if (key.starts_with("shold_")) {
						s.positions["hold_" + key.substr(6)] = Lower(ini.GetValue("Positions", k.pItem, ""));
					} else if (key.starts_with("sworld_")) {
						s.positions["world_" + key.substr(7)] = Lower(ini.GetValue("Positions", k.pItem, ""));
					}
				}
			}
			keys.clear();
			if (ini.GetAllKeys("Skies", keys)) {
				for (auto& k : keys) {
					std::string key = Lower(k.pItem);
					if (key.starts_with("bsky_")) {
						s.skies[key.substr(5)] = ini.GetBoolValue("Skies", k.pItem, true);
					}
				}
			}
		}
	}

	std::recursive_mutex& StateLock()
	{
		static std::recursive_mutex m;
		return m;
	}

	namespace
	{
		// every key=value of both files (MCM values on top), for the "settings changed" log lines
		constexpr auto kShippedIni = "Data/SKSE/Plugins/NightSkyCycler.ini";
		constexpr auto kUserIni = "Data/MCM/Settings/NightSkyCycler.ini";
		constexpr auto kMcmDefaultsIni = "Data/MCM/Config/NightSkyCycler/settings.ini";

		std::map<std::string, std::string> Snapshot(std::initializer_list<const char*> a_paths = { kShippedIni, kUserIni })
		{
			std::map<std::string, std::string> out;
			for (const char* path : a_paths) {
				if (!std::filesystem::exists(path)) {
					continue;
				}
				CSimpleIniA ini;
				ini.SetUnicode();
				if (ini.LoadFile(path) < 0) {
					continue;
				}
				CSimpleIniA::TNamesDepend secs;
				ini.GetAllSections(secs);
				for (auto& sec : secs) {
					CSimpleIniA::TNamesDepend keys;
					ini.GetAllKeys(sec.pItem, keys);
					for (auto& k : keys) {
						out[std::string(sec.pItem) + "." + k.pItem] = ini.GetValue(sec.pItem, k.pItem, "");
					}
				}
			}
			return out;
		}
	}

	void Settings::Load()
	{
		std::scoped_lock lock(StateLock());
		static std::map<std::string, std::string> last;
		static bool                               first = true;
		auto                                      now = Snapshot();
		if (!first) {
			int n = 0;
			for (auto& [k, v] : now) {
				auto it = last.find(k);
				if (it == last.end() || it->second != v) {
					logger::info("settings changed: {} {} -> {}", k, it == last.end() ? "(unset)" : it->second, v);
					++n;
				}
			}
			for (auto& [k, v] : last) {
				if (!now.contains(k)) {
					logger::info("settings changed: {} {} -> (removed)", k, v);
					++n;
				}
			}
			if (n == 0) {
				logger::info("settings reloaded: nothing changed");
			}
		}
		first = false;
		last = std::move(now);

		*this = Settings{};
		ReadFile(*this, kShippedIni);
		ReadFile(*this, kUserIni);  // MCM Helper user values win
		logger::info("settings: enabled={} mode={} every {} nightsPerSky={} transition={} style={} seconds={:.0f} packs={} skyOverrides={} favourites={} anim={}x{:.2f} brightness image {:.2f} stars {:.2f} twinkle {} x{:.2f} {:.1f}% density {:.1f}%/{:.1f}% keys {}/{}/{}",
			enabled, static_cast<int>(mode), RealCycleSeconds() > 0.0f ? std::format("{:.0f}s", RealCycleSeconds()) : std::string("night(s)"), nightsPerSky, static_cast<int>(transition), transitionStyle, transitionSeconds, packs.size(),
			skies.size(), favourites.size(), animMode, animSpeed, brightness, starBrightness, twinkle, twinkleDepth, twinkleShare,
			starShare, speckShare, keyNext, keyPrevious, keyPause);
	}

	std::vector<std::string> Settings::ChangedFromDefault()
	{
		const auto same = [](const std::string& a, const std::string& b) {
			char *     ea = nullptr, *eb = nullptr;
			const auto x = std::strtod(a.c_str(), &ea), y = std::strtod(b.c_str(), &eb);
			const bool numbers = ea != a.c_str() && eb != b.c_str() && !*ea && !*eb;
			return numbers ? std::abs(x - y) < 1e-4 : a == b;
		};
		const auto               user = Snapshot({ kUserIni });
		std::vector<std::string> out;
		for (auto& [key, value] : Snapshot({ kMcmDefaultsIni })) {
			const auto dot = key.find('.');
			const auto section = key.substr(0, dot);
			if (section == "Runtime" || section == "Families") {
				continue;  // display strings
			}
			if (auto it = user.find(key); it != user.end() && !same(it->second, value)) {
				out.push_back(std::format("{}:{}={}", key.substr(dot + 1), section, value));
			}
		}
		logger::info("reset to defaults: {} settings differ from the defaults", out.size());
		return out;
	}

	bool Settings::IsPackEnabled(const std::string& a_pack) const
	{
		// skies of other mods are the player's choice: off until ticked, so the default rotation is our own set
		static constexpr std::array kOthers{ "installed"sv, "imported"sv, "custom"sv };
		auto it = packs.find(a_pack);
		return it != packs.end() ? it->second : std::ranges::find(kOthers, a_pack) == kOthers.end();
	}

	bool Settings::IsFavourite(const std::string& a_sky) const
	{
		auto it = favourites.find(a_sky);
		return it != favourites.end() && it->second;
	}

	bool Settings::IsFamilyAnimated(const std::string& a_family) const
	{
		auto it = animFamilies.find(a_family);
		return it == animFamilies.end() || it->second;
	}

	float Settings::RealCycleSeconds() const
	{
		if (debugCycleHours > 0.0f) {
			return 0.0f;  // [Debug] fCycleHours: by game hours
		}
		switch (changeUnit) {
		case 0:
			return static_cast<float>(everySeconds);
		case 1:
			return static_cast<float>(everyMinutes) * 60.0f;
		default:
			return 0.0f;
		}
	}

	bool Settings::IsSkyEnabled(const std::string& a_sky) const
	{
		auto it = skies.find(a_sky);
		return it == skies.end() || it->second;
	}
}
