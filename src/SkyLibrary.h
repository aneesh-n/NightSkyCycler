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

#include <shared_mutex>

// Sky definitions are data, not code: every *.json under Data/SKSE/Plugins/NightSkyCycler/Skies/ is read at
// startup. A file holds one sky object or an array of them. Adding a sky never needs a new DLL.
//
// {
//   "id": "nsc_aetherial_01",            unique, lower case
//   "name": "Aetherial Tide",            shown in the MCM / notification
//   "pack": "aetherial",                 MCM pack checkbox (bPack_<pack>)
//   "tags": ["fantasy"],                 "realistic" | "fantasy" | "rare" | ...
//   "lore": "Magnus' light pours...",    optional notification text
//   "layers": {                          shape name (prefix match) in the stars mesh -> texture
//     "SkyrimGalaxy": "textures\\sky\\NightSkyCycler\\aetherial\\galaxy_01.dds",
//     "SkyrimStars":  "textures\\sky\\NightSkyCycler\\common\\stars_fine.dds"
//   },
//   "seasons": [1,1,1,1,1,1,1,1,1,1,1,1] optional weight per month (Morning Star .. Evening Star)
//   "license": "own" | "local-only:<mod>"  release gate (local-only skies never go in a public build)
//   "mesh": "sky\\NightSkyCycler\\stars_nsc.nif"  Phase B: our own star mesh (path under meshes\). The DLL attaches
//                                         it under the Stars node while this sky is active; "layers" can then name its
//                                         shapes (NSC_Galaxy, NSC_Stars...). Vanilla shapes in "hide" are culled
//                                         (default with a mesh: skyrimgalaxy, skyrimstars).
//   "hide": ["skyrimgalaxy", "skyrimstars"]
//   "groupTwinkle": { "shapes": "NSC_Stars", "mode": "blendcolor" | "levels", "depth": 0.5, "speed": 0.4,
//                     "levels": ["...atlas.dds", "...atlas_l1.dds"] }   twinkle per star group (shape name digit =
//                                         group): blendcolor scales the shader colour alpha, levels swaps textures
//   "animate": [ { "shapes": "NSC_Glow", "mode": "blendcolor" | "blendrgb" | "levels", "wave": "twinkle" | "sine",
//                  "depth": 1.0, "speed": 0.05, "phase": 0.125, "levels": [...] }, ... ]
//                                         session 9 (DESIGN 9d): any number of animated shape sets. Wave value f in
//                                         0..1 per shape (trailing number = group): twinkle = two incommensurate
//                                         sines per group; sine = 0.5 + 0.5 sin(2 pi (speed t - phase group)), so a
//                                         phase step makes a wave travel across the groups. blendcolor: alpha x
//                                         (1 - depth f); blendrgb: rgb x (1 - depth f); levels: texture
//                                         levels[f x n] (levels[0] = brightest). First matching entry wins.
//   "transition": { "style": "wipe", "fader": "rgb", "seconds": 20, "front": 0.35, "flare": 0.2 }
//                                         how this sky ARRIVES with iTransition=2. Needs a mesh whose ring is split
//                                         into strips NSC_GalA<k> (shown) + NSC_GalB<k> (the incoming image, culled
//                                         when idle), k = 0..n-1 along the ring. Map both with one layer "NSC_Gal".
//   "hide" also culls shapes of our own mesh (prefix match), so one mesh can carry every sky's extras.
// }
//
// A sky whose layer textures are not installed is skipped (logged), so definitions for optional
// third-party skies can ship without their textures.
namespace NSC
{
	struct SkyDef
	{
		std::string                                      id;
		std::string                                      name;
		std::string                                      pack;
		std::vector<std::string>                         tags;
		std::string                                      lore;
		std::vector<std::pair<std::string, std::string>> layers;  // shape prefix (lower) -> texture path
		std::string                                      license;
		std::string                                      mesh;    // meshes-relative path, lower case ("" = vanilla mesh)
		std::vector<std::string>                         hide;    // vanilla shape prefixes culled while active
		struct Anim
		{
			enum class Mode { kAlpha, kRgb, kLevels };
			enum class Wave { kTwinkle, kSine };
			std::string              shapes;          // shape prefix (lower); empty = off
			Mode                     mode{ Mode::kAlpha };
			Wave                     wave{ Wave::kTwinkle };
			float                    depth{ 0.5f };
			float                    speed{ 0.4f };
			float                    phase{ 0.0f };   // sine: cycles of delay per group
			bool                     isTwinkle{ false };  // from "groupTwinkle" (MCM twinkle switch)
			std::vector<std::string> levelTextures;
		};
		std::vector<Anim>                                anims;   // groupTwinkle first, then "animate"
		struct TransitionDef
		{
			std::string style{ "wipe" };   // wipe | wipe_back | rise | set | split | dissolve
			std::string fader{ "rgb" };    // alpha | rgb | cut (cut = hard texture swap per strip, no fader needed)
			float       seconds{ 0.0f };   // 0 = Settings [Transition] fSeconds
			float       front{ 0.35f };    // width of the soft front, fraction of the duration
			float       flare{ 0.0f };     // rgb: extra light on the arriving strip at mid-fade (0.3 = +30 %)
		} transition;                                             // how THIS sky arrives (iTransition=2)
		std::array<float, 12>                            seasons{ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
		bool                                             builtinInstalled{ false };  // "the sky you already have"

		bool HasTag(std::string_view a_tag) const { return std::ranges::find(tags, a_tag) != tags.end(); }
	};

	class SkyLibrary
	{
	public:
		static SkyLibrary& Get()
		{
			static SkyLibrary lib;
			return lib;
		}

		void Load();
		const std::vector<SkyDef>& Skies() const { return skies; }
		const SkyDef*              Find(std::string_view a_id) const;
		// thread-safe copies for Papyrus (VM thread) while Load() may run on the render thread (ReloadSkies)
		std::pair<std::string, std::string> IdNameAt(std::size_t a_index) const;
		std::string                         PackOf(std::string_view a_id) const;
		std::size_t                         Count() const;

		static bool        ResourceExists(const std::string& a_path);
		static std::string NormalizeTexturePath(std::string a_path);

	private:
		std::vector<SkyDef>       skies;
		mutable std::shared_mutex mtx;  // Load() swaps under a unique lock; Papyrus readers take a shared one
	};
}
