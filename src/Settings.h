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

// User settings. Defaults ship in Data/SKSE/Plugins/NightSkyCycler.ini; MCM Helper writes the user's
// changes to Data/MCM/Settings/NightSkyCycler.ini, which is read on top. Nothing is stored in the save.
namespace NSC
{
	// One lock for everything the render thread (Stars::Update hook) and the Papyrus VM threads share: Settings,
	// the controller state and the sky list. The render thread holds it for each update; Papyrus natives take it
	// before they read or reload anything (session 11 review: ReloadSettings rebuilt Settings while the render
	// thread read it).
	std::recursive_mutex& StateLock();

	enum class Mode : std::int32_t
	{
		kRandom = 0,      // shuffled cycle: every enabled sky once before any repeats
		kSeasonal = 1,    // weighted by the in-game month (sky.json "seasons")
		kSequential = 2,  // fixed order
		kFixed = 3,       // always sFixedSky
		kPositional = 4,  // sky by place: [Positions] sDefault / sWorld_<worldspace> (sky id or family)
		kPureRandom = 5   // independent pick every night, repeats allowed
	};

	enum class Transition : std::int32_t
	{
		kInvisible = 0,  // swap only while the stars are not visible (day / interior / loading)
		kImmediate = 1,  // swap right away (debug)
		kVisible = 2     // swap right away, animated (sky.json "transition", DESIGN 9b) when the mesh has A/B strips
	};

	struct Settings
	{
		// [General]
		bool        enabled{ true };
		Mode        mode{ Mode::kSequential };   // release default: In order (user, session 9)
		std::int32_t nightsPerSky{ 1 };
		// "Change the sky every <n> <unit>" (user, session 16): iChangeUnit 0 = seconds (real, min 10), 1 = minutes
		// (real), 2 = nights (in-game, iNightsPerSky). Real time counts only while the night sky is visible (not by day,
		// indoors, in menus or loading) and starts after the running transition has finished.
		std::int32_t changeUnit{ 1 };
		std::int32_t everySeconds{ 30 };
		std::int32_t everyMinutes{ 1 };
		Transition  transition{ Transition::kVisible };  // user (session 11): visible transitions by default
		bool        notify{ false };
		std::string fixedSky{};
		std::uint32_t seed{ 0x5EEDu };

		// [Packs]  pack id -> enabled (all on by default; unknown packs default to on)
		std::unordered_map<std::string, bool> packs;
		// [Skies]  sky id -> enabled (per-sky override, default on)
		std::unordered_map<std::string, bool> skies;

		// [Events]
		float fantasyRarity{ 1.0f };  // weight multiplier for skies tagged "rare"

		// [Debug]
		float debugCycleHours{ 0.0f };    // >0: change sky every N game hours (test only)
		float debugCycleSeconds{ 0.0f };  // >0: change sky every N real seconds (test only; VR friendly)
		std::uint32_t keyNext{ 0 };       // DirectInput scan code, 0 = off (e.g. 78 = numpad +)
		std::uint32_t keyPrevious{ 0 };   // (e.g. 74 = numpad -)
		std::uint32_t keyPause{ 0 };      // toggles the fCycleSeconds auto-cycle (e.g. 55 = numpad *)
		bool  notifySwitch{ false };      // "Sky: <name>" HUD message on every sky change (session 23b: default off, user)
		bool  verbose{ false };

		// [Twinkle] per-group twinkle of our point stars (sky.json "groupTwinkle"); off = steady stars
		bool  twinkle{ true };
		float twinkleSpeed{ 1.0f };       // (unused since Phase B: speed is per sky in groupTwinkle)

		// [Anim] image animations (sky.json "animate", DESIGN 9d); off = still images
		bool  animations{ true };
		std::int32_t animMode{ 1 };         // [Anim] iMode: 0 off, 1 subtle, 2 lively (scales depth and speed)
		float animSpeed{ 1.0f };            // [Anim] fSpeed multiplier
		std::unordered_map<std::string, bool> animFamilies;  // [Anim] bAnim_<family>
		float twinkleDepth{ 1.0f };         // [Twinkle] fDepth multiplier on groupTwinkle depth (x kTwinkleBase)
		std::int32_t twinkleGroups{ 8 };    // [Twinkle] iGroups (read, not applied yet)
		float twinkleShare{ 100.0f };       // [Twinkle] fShare: % of our stars that twinkle (8 random groups per set; the rest steady)

		// [Rotation] / [Favourites]
		float favouriteWeight{ 2.0f };      // weight of skies with bFav_<id>=1 (session 18: 2 = a tick does something)
		std::unordered_map<std::string, bool> favourites;

		// [Look] fBrightness = rgb scale of the sky image (ring strips, NSC_Galaxy); the others are read, not applied
		float brightness{ 1.0f };
		float opacity{ 1.0f };
		float saturation{ 1.0f };
		float darkFloor{ 0.0f };

		// [Stars] fBrightness = rgb scale of our point stars (NSC_Stars*, NSC_Y_*); the others are read, not applied
		float starBrightness{ 1.0f };
		// session 17: % shown of the fainter catalogue stars (NSC_StarsM*, mag 6.5-8.5) and of the tiny speck stars
		// (NSC_Stars8..15); naked-eye stars (NSC_Stars0..7) always show. Steps of 12.5 % (8 random groups per set).
		float starShare{ 100.0f };          // [Stars] fDensity
		float speckShare{ 100.0f };         // [Stars] fFaintDensity
		std::int32_t starDensity{ 2 };
		std::int32_t starClarity{ 1 };
		bool  starSpikes{ true };
		bool  hideVanilla{ true };

		// [Transition] iStyle: 0 = each sky's own style (sky.json "transition"), 1 = soft fade of the whole sky at once
		std::int32_t transitionStyle{ 0 };
		// [Drift] iMode  /  [Custom]  /  [Compat]  (read, not applied yet; not in the MCM)
		std::int32_t driftMode{ 0 };
		bool  customScan{ true };
		bool  customSoftEdge{ true };
		bool  compatStarsOnly{ false };
		bool  compatOffOnCloudy{ false };

		// [Positions] (iMode 4): key (lower case "default" / "world_<name>" / "hold_<name>") -> sky id or family
		std::unordered_map<std::string, std::string> positions;

		// [Transition] visible transitions (iTransition=2)
		float transitionSeconds{ 20.0f };   // [Transition] fSeconds: duration of every visible transition (min 5)

		static Settings& Get()
		{
			static Settings s;
			return s;
		}

		void Load();
		bool IsPackEnabled(const std::string& a_pack) const;
		bool IsSkyEnabled(const std::string& a_sky) const;
		bool IsFavourite(const std::string& a_sky) const;
		bool IsFamilyAnimated(const std::string& a_family) const;
		// seconds of real time between automatic changes; 0 = by nights only
		float RealCycleSeconds() const;
	};
}
