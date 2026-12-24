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

#include "SkyLibrary.h"

namespace NSC
{
	// Runs on the main thread from the Stars::Update hook. It only changes textures on the existing star
	// shapes (and restores the originals); it never touches transforms, so Moons and Stars' rotation and any
	// weather mod keep working.
	class SkyController
	{
	public:
		static SkyController& Get()
		{
			static SkyController c;
			return c;
		}

		static void Install();

		void OnStarsUpdate(RE::Stars* a_stars);

		// Thread-safe requests (Papyrus / hotkeys / messaging). a_source is only for the log ("mcm", "hotkey", ...).
		void RequestReapply() { forceApply.store(true); }
		void RequestNext(std::string_view a_source) { Step(1, a_source); }
		void RequestPrevious(std::string_view a_source) { Step(-1, a_source); }
		void ReloadSettings();  // re-read the INI files; the sky that is up stays if it is still allowed
		void ResetSession();    // "Reset to defaults": ends Keep this sky, the timer pause and Next / Previous steps
		void TogglePause() { pauseToggles.fetch_add(1); }
		void RequestRescan() { rescan.store(true); forceApply.store(true); }  // reload Skies\*.json on the render thread
		// "keep this sky tonight": the automatic (day-based) rotation stops; Next / Previous still move the sky and
		// the hold keeps whatever they chose. Lasts until Hold(false) (not saved: a game restart ends it).
		void Hold(bool a_hold);
		bool IsHeld() const { return held.load(); }
		// The sky the rotation wants now (= what shows once the game runs again, e.g. after closing the MCM).
		// Papyrus thread: takes StateLock.
		std::string TargetSkyName() const;
		std::string TargetSkyId() const;
		std::string PlaceName() const;  // "By place": the hold (capital) or land the player is in

		std::string CurrentSkyName() const;
		std::string CurrentSkyId() const;

	private:
		struct ShapeSlot
		{
			RE::BSGeometry*               geometry{ nullptr };
			RE::BSSkyShaderProperty*      property{ nullptr };  // sky shader shapes (vanilla + our sky mesh)
			RE::BSEffectShaderProperty*   effect{ nullptr };    // effect shader shapes (our fx mesh)
			std::string                   name;      // lower case
			std::string                   mesh;      // our mesh path it belongs to, "" = vanilla
			int                           group{ 0 };  // trailing number of the name (animation group)
			RE::NiPointer<RE::NiTexture>  original;  // the installed sky's texture (kept alive)
			RE::NiColorA                  baseBlend{ 1, 1, 1, 1 };
			bool                          haveBase{ false };
			RE::NiColorA                  lastWritten{};
			int                           strip{ 0 };   // 1 = NSC_GalA<k> (current image), 2.. = NSC_GalB/C/D<k> (transition layers)
			float                         delay{ 0.0f };  // transition start of this strip, fraction of the duration
			float                         hold{ 1.0f };   // session 12: weight of an outgoing strip when this transition began
		};

		void              Capture(RE::NiNode* a_root);
		void              AttachMeshes(RE::NiNode* a_root);
		std::int64_t      DaySlot() const;  // the day-based rotation slot (no user offset)
		bool              TimedRotation() const;  // changes by real time (seconds / minutes), not by nights
		void              KeepPlace();            // timed: cancel date changes; first call: resume the last session's slot
		void              SavePlace(std::int64_t a_slot);
		const SkyDef*     Choose(std::int64_t& a_slotOut) const;
		void              Step(int a_dir, std::string_view a_source);
		void              KeepSky();
		void              UpdatePlace();
		std::vector<const SkyDef*> Eligible() const;
		bool              Apply(const SkyDef& a_sky);
		RE::NiSourceTexture* LoadTexture(const std::string& a_path);
		void              Assign(ShapeSlot& a_slot, RE::NiSourceTexture* a_tex);
		void              UpdateOurShapes(RE::Stars* a_stars);
		float             GroupWave(int a_group, float a_speed) const;
		float             AnimWave(const SkyDef::Anim& a_anim, int a_group, float a_speedScale = 1.0f) const;
		void              StartTransition(const SkyDef& a_to, RE::NiPointer<RE::NiTexture> a_from);
		void              EndTransition();
		void              ReverseTransition(const SkyDef& a_to);  // back to the sky we came from, from where it is now
		void              HurryTransition();                      // finish the running one in kHurrySeconds
		bool              LayerTransition(const SkyDef& a_to);    // session 12: start a_to now, over the running mix
		void              PlanFront(const SkyDef& a_to, int a_groups);  // style, front, duration, strip delays
		float             TransitionFactor(const ShapeSlot& a_slot, bool& a_cutDone) const;

		struct TransitionRun
		{
			bool                          active{ false };
			std::chrono::steady_clock::time_point start{};
			float                         seconds{ 20.0f };
			SkyDef::TransitionDef         def{};
			RE::NiPointer<RE::NiTexture>  from;   // the old sky's ring texture (kept alive while A strips show it)
			RE::NiPointer<RE::NiTexture>  to;     // the new sky's ring texture
			const SkyDef*                 fromSky{ nullptr };  // the sky we came from (reverse = smooth way back)
			bool                          hurried{ false };
			int                           in{ 2 };              // the strip set the arriving image shows on
			bool                          layered{ false };     // started over a running transition (no reverse)
		} trans;
		std::chrono::steady_clock::time_point lastTransLog{};

		// session 16: "dip" fade for switches our strips cannot animate (to / from / between imported skies =
		// vanilla shapes, or another mesh): every visible sky shape's rgb goes down to 0, the sky is swapped there,
		// then back up. level 1 = fully shown; it falls while target != applied and rises once swapped.
		struct DipRun
		{
			bool          active{ false };
			const SkyDef* target{ nullptr };
			float         level{ 1.0f };
			float         seconds{ 15.0f };  // whole out + in
			std::int64_t  slot{ 0 };
			const SkyDef* van{ nullptr };  // mix: the side with the game's own galaxy shape
			bool mix{ false };  // cross-fade our shapes <-> the installed sky's shapes; level = share of ours
		} dip;
		float DipFactor() const { return dip.active ? dip.level * dip.level * (3.0f - 2.0f * dip.level) : 1.0f; }
		void  UpdateDip(float a_dt, bool a_hidden);
		void  WriteVanillaFade();
		void UpdateMix(float a_dt);
		static int MixRank(const SkyDef* a_sky);
		void EndMix();

		// session 16b: star layers cross-fade. 0 = our catalogue stars (nsc_stars*), 1/2 = NSC_VStarsA/B (copies of the
		// vanilla star sphere: imported skies' star texture). Each weight moves to its target over the transition time,
		// so a sky change never cuts the star field (also when a new request comes mid-transition).
		float       starW[3]{ 1.0f, 0.0f, 0.0f };
		float       starT[3]{ 1.0f, 0.0f, 0.0f };
		std::string vstarTex[2];
		bool        starsAnimate{ false };  // set around Apply() on the animated paths; otherwise the weights snap
		void        PlanStars(const SkyDef& a_sky);
		void        StepStars(float a_dt);
		static float Smooth(float a_x) { return a_x * a_x * (3.0f - 2.0f * a_x); }
		RE::NiColorA EngineBlend(const ShapeSlot& a_slot) const;
		static bool NeedsDip(const SkyDef* a_from, const SkyDef* a_to);

		std::unordered_map<std::string, RE::NiPointer<RE::NiNode>> meshNodes;  // our attached meshes by path
		RE::NiPointer<RE::NiNode> capturedRoot;  // a ref: a freed root's address could be reused by the next one
		std::vector<ShapeSlot> shapes;
		std::unordered_map<std::string, RE::NiPointer<RE::NiTexture>> cache;  // active sky's textures

		const SkyDef*     applied{ nullptr };
		std::int64_t      appliedSlot{ INT64_MIN };
		std::int64_t      notifiedSlot{ INT64_MIN };
		std::string       labelShownId;   // session 18: "Sky: <name>" once per real change, when the stars show
		std::string       labelPendingId;
		std::string       labelPendingText;
		std::atomic<bool> forceApply{ true };
		std::atomic<int>  userOffset{ 0 };
		std::atomic<int>  stepOffset{ 0 };     // Next / Previous in "Always the same" and "By place"
		std::string       targetId;            // the sky last shown or asked for (KeepSky)
		std::string       placeWorld, placeHold, placeLand;  // "By place": worldspace, nearest hold capital, outermost worldspace
		int               lastMonth{ -1 };
		std::atomic<int>  pauseToggles{ 0 };
		std::atomic<bool> rescan{ false };
		std::atomic<bool> held{ false };
		std::atomic<std::int64_t> heldBase{ 0 };   // DaySlot() when the hold started
		std::optional<std::int64_t> lastDaySlot;   // DaySlot() at the previous update
		std::optional<std::int64_t> savedSlot;     // what the state file holds
		bool              paused{ false };
		std::chrono::steady_clock::time_point lastRealSwitch{ std::chrono::steady_clock::now() };
		std::chrono::steady_clock::time_point lastTick{ std::chrono::steady_clock::now() };
		float             cycleElapsed{ 0.0f };  // real seconds the current sky has been fully shown (timed change)
		std::chrono::steady_clock::time_point twinkleStart{ std::chrono::steady_clock::now() };
		std::chrono::steady_clock::time_point lastFadeLog{};
		std::chrono::steady_clock::time_point lastRotLog{};
		std::chrono::steady_clock::time_point lastAnimLog{};
		int lastThinned{ -1 };   // session 17: star groups hidden by the density settings (logged on change)
		int lastSteady{ -1 };    // star groups kept steady by the twinkle share
		mutable std::mutex nameLock;
		std::string        currentName{ "Your installed night sky" };
		std::string        currentId{ "installed" };
	};
}
