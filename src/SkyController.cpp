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

#include "SkyController.h"

#include "Settings.h"

namespace NSC
{
	namespace
	{
		constexpr float kMinTransitionSeconds = 5.0f;   // session 12 (user): 5-10 s wanted; kMaxStripStep widens the front against bands
		constexpr float kMaxStripStep = 0.02f;          // max brightness difference between neighbouring strips
		constexpr float kHurrySeconds = 3.0f;           // a new request mid-transition finishes the running one this fast
		// session 17 (user): "decrease some of the star brightness and twinkling a bit for the default 1 setting".
		// MCM 1.00 = these; the old look = brightness 1.18, twinkle strength 1.13.
		constexpr float kStarBrightBase = 0.85f;        // our point stars (not the imported star layers)
		constexpr float kTwinkleBase = 0.90f;           // 0.75 was a bit too weak (user); the deepest level (45 %) shows briefly
		constexpr auto  kOffText = "Night Sky Cycler is OFF (see Switches)";  // MCM Tonight page: why Next does nothing
		constexpr float kSkySeenAlpha = 0.15f;          // star alpha above which the night sky counts as visible (timer, labels)

		// session 17: which of the 8 random star groups of a set stay (density) / twinkle (share). Two different
		// orders, so thinning and steadying do not pick the same stars.
		constexpr int kDensityRank[8] = { 3, 6, 0, 5, 2, 7, 1, 4 };
		constexpr int kTwinkleRank[8] = { 5, 1, 7, 3, 0, 4, 6, 2 };

		bool GroupOn(int a_group, float a_percent, const int (&a_rank)[8])
		{
			const int n = static_cast<int>(std::lround(a_percent / 12.5f));
			return a_rank[((a_group % 8) + 8) % 8] < n;
		}

		std::filesystem::path StatePath()
		{
			auto dir = logger::log_directory();
			return dir ? *dir / "NightSkyCycler.state" : std::filesystem::path{};
		}

		std::string Lower(std::string a_s)
		{
			std::ranges::transform(a_s, a_s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_s;
		}

		// splitmix64: stable across runs and platforms, so a given night always gets the same sky.
		std::uint64_t Mix(std::uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}

		std::vector<std::size_t> Shuffled(std::size_t n, std::uint64_t a_seed)
		{
			std::vector<std::size_t> v(n);
			for (std::size_t i = 0; i < n; ++i) {
				v[i] = i;
			}
			std::uint64_t s = a_seed;
			for (std::size_t i = n; i > 1; --i) {
				s = Mix(s);
				std::swap(v[i - 1], v[s % i]);
			}
			return v;
		}

		// HUD name of a sky: our own skies are listed as "SkyCycle - <Name>" in the MCM; the label drops the prefix (user)
		std::string DisplayName(const std::string& a_name)
		{
			static constexpr std::string_view kPre = "SkyCycle - ";
			return a_name.starts_with(kPre) ? a_name.substr(kPre.size()) : a_name;
		}

		// Session 18 (user: "how does favourite work with In order? make it work with random and sequential"):
		// the rotation cycle with favourites repeated. Each favourite appears round(weight) times per cycle (weight 1-4
		// from the MCM, 2 by default), its copies spread evenly round the cycle. In order keeps the list order and
		// inserts the extra copies at even distances; Random shuffles the whole cycle. Neither puts the same sky twice
		// in a row (also across the cycle boundary when a_prevLast is given).
		using T = const SkyDef*;
		std::vector<T> FavouriteCycle(const std::vector<T>& a_pool, const std::function<bool(T)>& a_isFav, float a_weight,
			bool a_shuffle, std::uint64_t a_seed, const T* a_prevLast)
		{
			const int  copies = std::clamp(static_cast<int>(std::lround(a_weight)), 1, 4);
			const auto n = a_pool.size();
			std::vector<std::pair<double, T>> keyed;
			for (std::size_t i = 0; i < n; ++i) {
				keyed.emplace_back(static_cast<double>(i), a_pool[i]);
				if (copies > 1 && a_isFav(a_pool[i])) {
					for (int j = 1; j < copies; ++j) {
						// +0.5: an extra copy never lands on a base position (stable order, no tie)
						keyed.emplace_back(std::fmod(i + j * static_cast<double>(n) / copies, static_cast<double>(n)) + 0.5, a_pool[i]);
					}
				}
			}
			std::ranges::stable_sort(keyed, {}, &std::pair<double, T>::first);
			std::vector<T> cycle;
			for (auto& [k, p] : keyed) {
				cycle.push_back(p);
			}
			const auto L = cycle.size();
			if (a_shuffle && L > 2) {
				// Random: walk the shuffled list, each step take the first entry that differs from the previous one; the
				// sky with the most copies left is taken first when waiting would force a repeat later.
				auto           perm = Shuffled(L, a_seed);
				std::vector<T> left;
				for (auto i : perm) {
					left.push_back(cycle[i]);
				}
				std::unordered_map<T, int> count;
				for (auto p : left) {
					++count[p];
				}
				std::vector<T> out;
				T              prev = nullptr;
				while (!left.empty()) {
					const int R = static_cast<int>(left.size());
					T         most = nullptr;
					for (auto p : left) {   // first in shuffled order among the most copies (deterministic)
						if (!most || count[p] > count[most]) {
							most = p;
						}
					}
					std::size_t pick = left.size();
					if (most && most != prev && 2 * count[most] > R) {
						pick = static_cast<std::size_t>(std::ranges::find(left, most) - left.begin());
					} else {
						for (std::size_t i = 0; i < left.size(); ++i) {
							if (left[i] != prev) {
								pick = i;
								break;
							}
						}
					}
					if (pick == left.size()) {
						pick = 0;   // only the previous sky is left: a repeat cannot be avoided
					}
					prev = left[pick];
					--count[prev];
					out.push_back(prev);
					left.erase(left.begin() + static_cast<std::ptrdiff_t>(pick));
				}
				cycle = std::move(out);
				// round boundary: the first sky must differ from the last one of the round before. The last entry is never
				// moved, so that round's last (computed without its own a_prevLast) stays the same.
				if (a_prevLast && cycle[0] == *a_prevLast) {
					for (std::size_t j = 1; j + 1 < L; ++j) {
						if (cycle[j] != cycle[0] && cycle[j] != cycle[1] && cycle[j - 1] != cycle[0] && cycle[j + 1] != cycle[0]) {
							std::swap(cycle[0], cycle[j]);
							break;
						}
					}
				}
				return cycle;
			}
			// In order: the extra copies are spread already; swap a rare clash with a later entry that fits
			for (int pass = 0; pass < 3 && L > 2; ++pass) {
				for (std::size_t i = 1; i < L; ++i) {
					if (cycle[i] != cycle[i - 1]) {
						continue;
					}
					for (std::size_t j = i + 2; j < L; ++j) {
						if (cycle[j] != cycle[i - 1] && cycle[j] != cycle[i] && (i + 1 >= L || cycle[j] != cycle[i + 1]) &&
							cycle[j - 1] != cycle[i] && (j + 1 >= L || cycle[j + 1] != cycle[i])) {
							std::swap(cycle[i], cycle[j]);
							break;
						}
					}
				}
			}
			return cycle;
		}

		// Rotation as axis-angle (deg) + raw rows, for the sky-rotation study (HANDOFF session 7, step 2a).
		std::string RotText(const RE::NiMatrix3& m)
		{
			const auto& e = m.entry;
			const float tr = e[0][0] + e[1][1] + e[2][2];
			float c = std::clamp((tr - 1.0f) * 0.5f, -1.0f, 1.0f);
			float ang = std::acos(c);
			float ax = e[2][1] - e[1][2], ay = e[0][2] - e[2][0], az = e[1][0] - e[0][1];
			float n = std::sqrt(ax * ax + ay * ay + az * az);
			if (n > 1e-6f) { ax /= n; ay /= n; az /= n; }
			return std::format("ang {:.2f} axis ({:.3f} {:.3f} {:.3f}) rows [{:.4f} {:.4f} {:.4f}|{:.4f} {:.4f} {:.4f}|{:.4f} {:.4f} {:.4f}]",
				ang * 57.29578f, ax, ay, az, e[0][0], e[0][1], e[0][2], e[1][0], e[1][1], e[1][2], e[2][0], e[2][1], e[2][2]);
		}

		struct StarsUpdate
		{
			static void thunk(RE::Stars* a_this, RE::Sky* a_sky, float a_arg2)
			{
				func(a_this, a_sky, a_arg2);
				SkyController::Get().OnStarsUpdate(a_this);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		class InputSink final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			static InputSink* Get()
			{
				static InputSink sink;
				return &sink;
			}

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				auto& st = Settings::Get();
				if (!a_event || (st.keyNext == 0 && st.keyPrevious == 0 && st.keyPause == 0)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				// session 11 review: own press edges. ButtonEvent::IsDown() is "pressed and held time 0"; on this
				// VR input path a held key kept firing (the sky stepped back 5x a second while F7 was held).
				for (auto e = *a_event; e; e = e->next) {
					if (e->GetEventType() != RE::INPUT_EVENT_TYPE::kButton || e->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
						continue;
					}
					auto       btn = static_cast<RE::ButtonEvent*>(e);
					const auto code = btn->GetIDCode();
					if (code >= down.size()) {
						continue;
					}
					if (!btn->IsPressed()) {
						down[code] = false;
						continue;
					}
					if (down[code]) {
						continue;  // still held: no repeat
					}
					down[code] = true;
					if (code != st.keyNext && code != st.keyPrevious && code != st.keyPause) {
						continue;
					}
					// session 12: no time debounce (it dropped real fast presses); the edge test above stops key repeat
					if (auto ui = RE::UI::GetSingleton(); ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME))) {
						logger::info("hotkey {} ignored (a menu or the console is open)", code);
						continue;
					}
					if (code == st.keyNext) {
						SkyController::Get().RequestNext("hotkey");
					} else if (code == st.keyPrevious) {
						SkyController::Get().RequestPrevious("hotkey");
					} else {
						logger::info("hotkey: pause/resume auto-cycle");
						SkyController::Get().TogglePause();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			std::array<bool, 256>                                  down{};
		};

		void ForEachGeometry(RE::NiAVObject* a_obj, const std::function<void(RE::BSGeometry*)>& a_fn)
		{
			if (!a_obj) {
				return;
			}
			if (auto geom = a_obj->AsGeometry(); geom) {
				a_fn(geom);
				return;
			}
			if (auto node = a_obj->AsNode(); node) {
				for (auto& child : node->GetChildren()) {
					ForEachGeometry(child.get(), a_fn);
				}
			}
		}
	}

	void SkyController::Install()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Stars[0] };
		StarsUpdate::func = vtbl.write_vfunc(0x3, StarsUpdate::thunk);
		logger::info("hooked Stars::Update");
		if (auto input = RE::BSInputDeviceManager::GetSingleton(); input) {
			input->AddEventSink(InputSink::Get());
			auto& st = Settings::Get();
			logger::info("hotkeys: next={} previous={} pause={} (0 = off); timed change {}s (0 = by nights)", st.keyNext, st.keyPrevious,
				st.keyPause, st.RealCycleSeconds());
		}
	}

	void SkyController::AttachMeshes(RE::NiNode* a_root)
	{
		meshNodes.clear();  // nodes of an older root die with it
		std::vector<std::string> paths;
		for (auto& sky : SkyLibrary::Get().Skies()) {
			if (!sky.mesh.empty() && std::ranges::find(paths, sky.mesh) == paths.end()) {
				paths.push_back(sky.mesh);
			}
		}
		for (auto& path : paths) {
			RE::NiPointer<RE::NiNode>             model;
			RE::BSModelDB::DBTraits::ArgsType     args{};
			auto err = RE::BSModelDB::Demand(path.c_str(), model, args);
			if (!model) {
				err = RE::BSModelDB::Demand(("meshes\\" + path).c_str(), model, args);
			}
			if (!model) {
				logger::error("mesh failed to load: {} (error {})", path, static_cast<int>(err));
				continue;
			}
			auto clone = model->Clone();
			auto node = clone ? clone->AsNode() : nullptr;
			if (!node) {
				logger::error("mesh clone failed: {}", path);
				continue;
			}
			RE::NiPointer<RE::NiNode> keep{ node };
			node->SetAppCulled(true);
			a_root->AttachChild(node, true);
			RE::NiUpdateData ud;
			node->Update(ud);
			meshNodes.emplace(path, keep);
			logger::info("attached mesh {} ('{}', {} children)", path, node->name.c_str(), node->GetChildren().size());
		}
	}

	void SkyController::Capture(RE::NiNode* a_root)
	{
		// The sky can be rebuilt (e.g. worldspace change). Drop our refs on the old shapes first.
		// The textures on them belong to the shader properties: the engine releases those with the shapes (see Assign).
		const auto released = shapes.size();
		shapes.clear();
		meshNodes.clear();
		capturedRoot.reset();
		if (released) {
			// 0.9.3: every texture must still hold our cache's ref here; 0 or a huge number = a ref-count bug
			std::string refs;
			for (auto& [path, tex] : cache) {
				refs += std::format(" {}={}", path.substr(path.find_last_of('\\') + 1), tex->GetRefCount());
			}
			logger::info("sky rebuilt: {} old shapes released, texture refs{}", released, refs);
		}
		cache.clear();
		trans = {};  // a rebuilt sky ends any transition (its strips are gone)
		vstarTex[0].clear();
		vstarTex[1].clear();
		capturedRoot.reset(a_root);
		applied = nullptr;
		appliedSlot = INT64_MIN;

		AttachMeshes(a_root);

		auto collect = [&](RE::NiAVObject* a_obj, const std::string& a_mesh) {
			ForEachGeometry(a_obj, [&](RE::BSGeometry* a_geom) {
				auto prop = a_geom->GetGeometryRuntimeData().shaderProperty.get();
				if (!prop) {
					return;
				}
				auto rtti = prop->GetRTTI();
				if (!rtti) {
					return;
				}
				const std::string_view type{ rtti->GetName() };
				ShapeSlot slot;
				slot.geometry = a_geom;
				slot.name = Lower(a_geom->name.c_str());
				slot.mesh = a_mesh;
				{  // trailing number = animation group (NSC_Stars3 -> 3, NSC_Gleam11 -> 11)
					auto k = slot.name.size();
					while (k > 0 && std::isdigit(static_cast<unsigned char>(slot.name[k - 1]))) {
						--k;
					}
					if (k < slot.name.size() && slot.name.size() - k < 4) {
						slot.group = std::stoi(slot.name.substr(k));
					}
				}
				// session 12: nsc_gal<letter><digit> = strip set A, B, C, D.. (NSC_Galaxy of older kits is no strip)
				if (!a_mesh.empty() && slot.name.size() > 8 && slot.name.starts_with("nsc_gal") && slot.name[7] >= 'a' &&
					slot.name[7] <= 'h' && std::isdigit(static_cast<unsigned char>(slot.name[8]))) {
					slot.strip = slot.name[7] - 'a' + 1;
				}
				if (type == "BSSkyShaderProperty"sv) {
					slot.property = static_cast<RE::BSSkyShaderProperty*>(prop);
					slot.original.reset(slot.property->pBaseTexture);
				} else if (type == "BSEffectShaderProperty"sv && !a_mesh.empty()) {
					slot.effect = static_cast<RE::BSEffectShaderProperty*>(prop);
				} else {
					return;
				}
				shapes.push_back(std::move(slot));
			});
		};
		// vanilla shapes: children of the root that are not our meshes
		for (auto& child : a_root->GetChildren()) {
			if (!child) {
				continue;
			}
			bool ours = false;
			for (auto& [path, node] : meshNodes) {
				ours = ours || child.get() == node.get();
			}
			if (!ours) {
				collect(child.get(), "");
			}
		}
		if (auto g = a_root->AsGeometry(); g) {
			collect(a_root, "");
		}
		for (auto& [path, node] : meshNodes) {
			collect(node.get(), path);
		}

		logger::info("captured {} shapes", shapes.size());
		for (auto& s : shapes) {
			if (s.property) {
				auto& c = s.property->kBlendColor;
				logger::info("  {}shape '{}' sky shader, texture '{}', blendColor ({:.2f} {:.2f} {:.2f} {:.2f}), type {}",
					s.mesh.empty() ? "" : "[" + s.mesh + "] ", s.name, s.original ? s.original->name.c_str() : "<none>",
					c.red, c.green, c.blue, c.alpha, static_cast<std::uint32_t>(s.property->uiSkyObjectType.underlying()));
			} else {
				auto m = s.effect->GetMaterial();
				logger::info("  [{}] shape '{}' effect shader, baseColorScale {:.2f}, controller {}", s.mesh, s.name,
					m ? m->baseColorScale : -1.0f, s.effect->GetControllers() ? "yes" : "no");
			}
		}
	}

	std::vector<const SkyDef*> SkyController::Eligible() const
	{
		auto&                      st = Settings::Get();
		std::vector<const SkyDef*> out;
		for (auto& s : SkyLibrary::Get().Skies()) {
			if (s.id != "nsc_starsonly" && st.IsPackEnabled(s.pack) && st.IsSkyEnabled(s.id)) {
				out.push_back(&s);
			}
		}
		// the installed sky comes last: as the first entry it was all a new user saw at first ("the mod does nothing")
		std::ranges::stable_partition(out, [](const SkyDef* a_s) { return a_s->id != "installed"; });
		return out;
	}

	std::int64_t SkyController::DaySlot() const
	{
		auto&        st = Settings::Get();
		auto         calendar = RE::Calendar::GetSingleton();
		const double days = calendar ? static_cast<double>(calendar->GetDaysPassed()) : 0.0;
		if (st.debugCycleHours > 0.0f) {
			return static_cast<std::int64_t>(std::floor(days * 24.0 / st.debugCycleHours));
		}
		// +0.5: the "night" runs noon to noon, so the swap happens at midday when no stars are visible.
		return static_cast<std::int64_t>(std::floor((days + 0.5) / st.nightsPerSky));
	}

	// With a timed change (seconds / minutes) the rotation moves only through the timer and Next / Previous, never with
	// the in-game date: otherwise every new day skips a sky nobody saw. The slot last shown is kept in a small file in
	// the SKSE log folder, so the next game session goes on from there too (nothing goes into the save).
	bool SkyController::TimedRotation() const
	{
		auto& st = Settings::Get();
		return st.mode != Mode::kFixed && st.RealCycleSeconds() > 0.0f && st.debugCycleHours <= 0.0f;
	}

	void SkyController::KeepPlace()
	{
		const bool timed = TimedRotation();
		const auto day = DaySlot();
		if (!lastDaySlot) {
			if (std::int64_t slot = 0; timed && !held.load() && std::ifstream(StatePath()) >> slot) {
				userOffset.fetch_add(static_cast<int>(slot - day));
				savedSlot = slot;
				logger::info("rotation: continues at slot {} (last session)", slot);
			}
		} else if (timed && !held.load() && day != *lastDaySlot) {  // held: Hold(false) folds the days in
			userOffset.fetch_add(static_cast<int>(*lastDaySlot - day));
			logger::info("rotation: date changed (day slot {} -> {}), sky order stays where it was", *lastDaySlot, day);
		}
		lastDaySlot = day;
	}

	void SkyController::SavePlace(std::int64_t a_slot)
	{
		if (!TimedRotation() || savedSlot == a_slot) {
			return;
		}
		savedSlot = a_slot;
		if (std::ofstream f(StatePath(), std::ios::trunc); !(f << a_slot << '\n')) {
			logger::warn("rotation: could not save the place in the sky order");
		}
	}

	const SkyDef* SkyController::Choose(std::int64_t& a_slotOut, bool a_commit) const
	{
		auto& st = Settings::Get();
		auto& lib = SkyLibrary::Get();
		auto  installed = lib.Find("installed");

		auto calendar = RE::Calendar::GetSingleton();
		const double days = calendar ? static_cast<double>(calendar->GetDaysPassed()) : 0.0;

		// session 11 review: the hold freezes only the day-based part of the rotation until it is clicked off, so
		// Next / Previous keep working while held (before, Choose returned the held sky, silently summed the
		// presses, and the hold ended at the next day boundary = exactly when the rotation changes anyway).
		(void)a_commit;
		(void)days;
		const std::int64_t base = held.load() ? heldBase.load() : DaySlot();
		const std::int64_t slot = base + userOffset.load();
		a_slotOut = slot;

		if (!st.enabled) {
			return installed;
		}
		// session 24: nothing allowed = our stars without any image (the lore-friendly sky), not the installed sky
		auto starsOnly = lib.Find("nsc_starsonly");
		auto fallback = starsOnly ? starsOnly : installed;
		auto pool = Eligible();
		if (st.mode == Mode::kFixed) {
			// session 24: a fixed sky that was unticked (or its family) no longer sticks; the rotation takes over
			auto f = lib.Find(st.fixedSky);
			if (f && std::ranges::find(pool, f) != pool.end()) {
				// session 24: Next / Previous step from the fixed sky (they did nothing before = "stuck")
				static std::string fixedSeen;
				static int         fixedBase = 0;
				if (fixedSeen != st.fixedSky) {
					fixedSeen = st.fixedSky;
					fixedBase = userOffset.load();
				}
				const auto n0 = static_cast<std::int64_t>(pool.size());
				const auto i0 = static_cast<std::int64_t>(std::ranges::find(pool, f) - pool.begin());
				return pool[static_cast<std::size_t>((((i0 + userOffset.load() - fixedBase) % n0) + n0) % n0)];
			}
			if (pool.empty()) {
				return fallback;
			}
			return pool[static_cast<std::size_t>(((slot % static_cast<std::int64_t>(pool.size())) + static_cast<std::int64_t>(pool.size())) % static_cast<std::int64_t>(pool.size()))];
		}
		if (pool.empty()) {
			return fallback;
		}
		const auto pmod = [](std::int64_t a, std::int64_t m) { return ((a % m) + m) % m; };
		const auto isFav = [&](const SkyDef* p) { return st.IsFavourite(p->id); };

		if (st.mode == Mode::kSequential || st.mode == Mode::kRandom) {
			// one cycle = every allowed sky once + the favourites' extra copies (FavouriteCycle)
			if (st.mode == Mode::kSequential) {
				auto       cycle = FavouriteCycle(pool, isFav, st.favouriteWeight, false, 0, nullptr);
				const auto L = static_cast<std::int64_t>(cycle.size());
				return cycle[static_cast<std::size_t>(pmod(slot, L))];
			}
			auto       first = FavouriteCycle(pool, isFav, st.favouriteWeight, false, 0, nullptr);
			const auto L = static_cast<std::int64_t>(first.size());
			const auto cyc = slot >= 0 ? slot / L : (slot - L + 1) / L;
			auto       prev = FavouriteCycle(pool, isFav, st.favouriteWeight, true, Mix(st.seed ^ static_cast<std::uint64_t>(cyc - 1)), nullptr);
			auto       cycle = FavouriteCycle(pool, isFav, st.favouriteWeight, true, Mix(st.seed ^ static_cast<std::uint64_t>(cyc)),
					  L > 1 ? &prev.back() : nullptr);
			return cycle[static_cast<std::size_t>(pmod(slot, L))];
		}
		const auto n = static_cast<std::int64_t>(pool.size());

		switch (st.mode) {

		case Mode::kPositional:
			{
				std::string target;
				if (auto pc = RE::PlayerCharacter::GetSingleton(); pc) {
					if (auto ws = pc->GetWorldspace(); ws) {
						std::string id = ws->GetFormEditorID() ? ws->GetFormEditorID() : "";
						if (id.empty() && ws->GetName()) {
							id = ws->GetName();
						}
						std::ranges::transform(id, id.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
						if (auto it = st.positions.find("world_" + id); it != st.positions.end()) {
							target = it->second;
						}
					}
				}
				if (target.empty()) {
					if (auto it = st.positions.find("default"); it != st.positions.end()) {
						target = it->second;
					}
				}
				if (!target.empty()) {
					if (auto f = lib.Find(target); f && std::ranges::find(pool, f) != pool.end()) {  // session 24: family must be on too
						return f;
					}
					std::vector<const SkyDef*> fam;
					for (auto p : pool) {
						if (p->pack == target) {
							fam.push_back(p);
						}
					}
					if (!fam.empty()) {
						return fam[static_cast<std::size_t>(pmod(slot, static_cast<std::int64_t>(fam.size())))];
					}
				}
				// no match: shuffled order like Random
				auto perm = Shuffled(pool.size(), Mix(st.seed ^ static_cast<std::uint64_t>(slot / n)));
				return pool[perm[static_cast<std::size_t>(pmod(slot, n))]];
			}

		case Mode::kPureRandom:
			{
				auto pick = [&](std::int64_t a_slot) -> std::size_t {
					double total = 0.0;
					std::vector<double> w(pool.size());
					for (std::size_t i = 0; i < pool.size(); ++i) {
						w[i] = (st.IsFavourite(pool[i]->id) ? st.favouriteWeight : 1.0) * (pool[i]->HasTag("rare") ? st.fantasyRarity : 1.0);
						total += w[i];
					}
					if (total <= 0.0) {
						return static_cast<std::size_t>(pmod(a_slot, n));
					}
					double r = (Mix(st.seed ^ 0xA5A5u ^ Mix(static_cast<std::uint64_t>(a_slot))) >> 11) * (1.0 / 9007199254740992.0) * total;
					for (std::size_t i = 0; i < w.size(); ++i) {
						if ((r -= w[i]) < 0.0) {
							return i;
						}
					}
					return w.size() - 1;
				};
				return pool[pick(slot)];
			}

		case Mode::kSeasonal:
			{
				const std::uint32_t month = calendar ? std::min<std::uint32_t>(calendar->GetMonth(), 11) : 0;
				auto pick = [&](std::int64_t a_slot) -> std::size_t {
					double total = 0.0;
					std::vector<double> w(pool.size());
					for (std::size_t i = 0; i < pool.size(); ++i) {
						w[i] = pool[i]->seasons[month] * (pool[i]->HasTag("rare") ? st.fantasyRarity : 1.0) *
							(st.IsFavourite(pool[i]->id) ? st.favouriteWeight : 1.0);
						total += w[i];
					}
					if (total <= 0.0) {
						return static_cast<std::size_t>(pmod(a_slot, n));
					}
					double r = (Mix(st.seed ^ Mix(static_cast<std::uint64_t>(a_slot))) >> 11) * (1.0 / 9007199254740992.0) * total;
					for (std::size_t i = 0; i < w.size(); ++i) {
						if ((r -= w[i]) < 0.0) {
							return i;
						}
					}
					return w.size() - 1;
				};
				auto i = pick(slot);
				if (n > 1 && i == pick(slot - 1)) {  // no same sky two nights running
					i = pick(slot + 0x10000);
				}
				return pool[i];
			}

		case Mode::kRandom:
		default:
			{
				// Shuffled cycle: each enabled sky once per cycle, no back-to-back repeat across cycles.
				const auto cycle = static_cast<std::uint64_t>(slot >= 0 ? slot / n : (slot - n + 1) / n);
				const auto pos = static_cast<std::size_t>(pmod(slot, n));
				auto       perm = Shuffled(pool.size(), Mix(st.seed ^ cycle));
				if (n > 1) {
					auto prev = Shuffled(pool.size(), Mix(st.seed ^ (cycle - 1)));
					if (perm.front() == prev.back()) {
						std::swap(perm[0], perm[1]);
					}
				}
				return pool[perm[pos]];
			}
		}
	}

	RE::NiSourceTexture* SkyController::LoadTexture(const std::string& a_path)
	{
		if (auto it = cache.find(a_path); it != cache.end()) {
			return static_cast<RE::NiSourceTexture*>(it->second.get());
		}
		RE::NiPointer<RE::NiTexture> tex;
		RE::BSShaderManager::GetTexture(a_path.c_str(), true, tex, false);
		if (!tex) {
			// Some code paths expect a Data\ prefix; try once more before giving up.
			RE::BSShaderManager::GetTexture(("data\\" + a_path).c_str(), true, tex, false);
		}
		if (!tex) {
			logger::error("texture failed to load: {}", a_path);
			return nullptr;
		}
		auto rtti = tex->GetRTTI();
		if (!rtti || std::string_view(rtti->GetName()) != "NiSourceTexture"sv) {
			logger::error("texture is not a NiSourceTexture: {}", a_path);
			return nullptr;
		}
		cache.emplace(a_path, tex);
		return static_cast<RE::NiSourceTexture*>(tex.get());
	}

	void SkyController::Assign(ShapeSlot& a_slot, RE::NiSourceTexture* a_tex)
	{
		if (!a_tex || a_slot.property->pBaseTexture == a_tex) {
			return;
		}
		// pBaseTexture is a smart pointer in the engine (CommonLib declares it raw): ~BSSkyShaderProperty releases it. So
		// the property owns the one ref we add, and we release only the ref of what we replace. Up to 0.9.2 we also
		// released our texture ourselves when the sky was rebuilt = one release too many per shape: the star atlas was
		// freed while the game still used it, and the next load of stars_s16.nif crashed (SkyrimVR.exe+12CEAE0).
		auto old = a_slot.property->pBaseTexture;
		a_tex->IncRefCount();
		a_slot.property->pBaseTexture = a_tex;
		if (old) {
			old->DecRefCount();  // the installed sky's texture stays alive via `original`
		}
	}

	float SkyController::GroupWave(int a_group, float a_speed) const
	{
		// 0..1, each group on its own frequency and phase (two incommensurate sines: no visible loop)
		const float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - twinkleStart).count();
		const float g = static_cast<float>(a_group);
		const float w = 6.2831853f * a_speed;
		const float a = 0.5f + 0.5f * std::sin(t * w * (1.0f + 0.137f * g) + 2.3f * g);
		const float b = 0.5f + 0.5f * std::sin(t * w * 0.618f * (1.0f + 0.071f * g) + 4.1f * g);
		return std::clamp(0.7f * a + 0.3f * b, 0.0f, 1.0f);
	}

	void SkyController::PlanFront(const SkyDef& a_to, int a_groups)
	{
		// session 10 (user test): only the rgb fader, only slow. alpha banded, cut (hard swap) looked horrible.
		auto d = a_to.transition;
		if (Settings::Get().transitionStyle == 1) {  // MCM "Soft fade": the whole sky at once, no front
			d.style = "fade";
			d.front = 1.0f;
			d.flare = 0.0f;
		}
		if (d.fader != "rgb") {
			logger::info("transition: fader '{}' not supported any more, using rgb", d.fader);
			d.fader = "rgb";
		}
		// session 11: the MCM duration applies to every sky (the sky.json "seconds" was overriding it)
		trans.seconds = std::max(kMinTransitionSeconds, Settings::Get().transitionSeconds);
		trans.hurried = false;
		// key 0..1 per group: the order in which strips change
		const int          n = a_groups;
		std::vector<float> key(n, 0.0f), z(n, 0.0f);
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.strip == 1 && s.group < n) {
				z[s.group] = s.geometry->worldBound.center.z - s.geometry->parent->world.translate.z;
			}
		}
		for (int g = 0; g < n; ++g) {
			const float u = n > 1 ? static_cast<float>(g) / static_cast<float>(n - 1) : 0.0f;
			if (d.style == "fade") {
				key[g] = 0.0f;
			} else if (d.style == "wipe_back") {
				key[g] = 1.0f - u;
			} else if (d.style == "rise" || d.style == "set" || d.style == "split") {
				// session 10: by arc distance from the highest strip (even steps). Keying by height made steps up to
				// 3x larger on the steep flanks of the ring = the visible bands of pd16 (set).
				const auto top = static_cast<int>(std::ranges::max_element(z) - z.begin());
				int dist = std::abs(g - top);
				dist = std::min(dist, n - dist);
				const float k = static_cast<float>(dist) / std::max(1.0f, n / 2.0f);
				key[g] = d.style == "rise" ? 1.0f - k : k;  // rise: from the horizon up; set / split: from the top down
			} else if (d.style == "dissolve") {
				key[g] = static_cast<float>(Mix(0xD155u + g) >> 11) * (1.0f / 9007199254740992.0f);
			} else {
				key[g] = u;
			}
		}
		// session 10: the front is widened until neighbouring strips differ by <= kMaxStripStep in brightness
		// (smoothstep max slope 1.5: step = dkey * span / front * 1.5). Neighbours along the ring, wrap included
		// except for the plain wipes (their 0/1 junction is at the horizon end of the ring).
		float dmax = 0.0f;
		const bool wrapNb = d.style != "wipe" && d.style != "wipe_back";
		for (int g = 0; g < n; ++g) {
			if (g + 1 < n || wrapNb) {
				dmax = std::max(dmax, std::abs(key[g] - key[(g + 1) % n]));
			}
		}
		if (d.style != "dissolve" && dmax > 0.0f) {
			const float need = 1.0f / (1.0f + kMaxStripStep / (1.5f * dmax));
			if (need > d.front) {
				logger::info("transition: front {:.2f} -> {:.2f} (max key step {:.3f}, strip step <= {:.0f}%)", d.front, need, dmax,
					kMaxStripStep * 100.0f);
				d.front = std::min(need, 1.0f);
			}
		}
		trans.def = d;
		const float span = std::max(0.0f, 1.0f - d.front);
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.strip && s.group < n) {
				s.delay = key[s.group] * span;
			}
		}
	}

	void SkyController::StartTransition(const SkyDef& a_to, RE::NiPointer<RE::NiTexture> a_from)
	{
		std::vector<ShapeSlot*> a, b;
		int                     n = 0;
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip) {
				if (s.strip == 1) {
					a.push_back(&s);
					n = std::max(n, s.group + 1);
				} else if (s.strip == 2) {
					b.push_back(&s);
				}
				s.hold = 1.0f;
			}
		}
		if (a.empty() || !a_from) {
			return;
		}
		if (b.empty()) {
			logger::warn("transition: mesh has no NSC_GalB strips, instant switch");
			return;
		}
		trans.to.reset(a.front()->property->pBaseTexture);
		trans.from = a_from;
		trans.in = 2;
		trans.layered = false;
		PlanFront(a_to, n);
		const auto& d = trans.def;
		for (auto* p : a) {
			Assign(*p, static_cast<RE::NiSourceTexture*>(a_from.get()));
		}
		for (auto* p : b) {
			p->geometry->SetAppCulled(false);
		}
		trans.start = std::chrono::steady_clock::now();
		trans.active = true;
		logger::info("transition -> [{}]: style {} fader {} {:.0f}s front {:.2f} flare {:.2f}, {} strips (from '{}' to '{}')", a_to.id,
			d.style, d.fader, trans.seconds, d.front, d.flare, n, a_from->name.c_str(), trans.to ? trans.to->name.c_str() : "?");
	}

	void SkyController::EndTransition()
	{
		if (!trans.active) {
			return;
		}
		trans.active = false;
		for (auto& s : shapes) {
			if (s.strip == 1 && trans.to) {
				Assign(s, static_cast<RE::NiSourceTexture*>(trans.to.get()));
				s.geometry->SetAppCulled(false);
			} else if (s.strip >= 2) {
				s.geometry->SetAppCulled(true);
			}
			s.hold = 1.0f;
		}
		trans.in = 2;
		trans.layered = false;
		trans.from.reset();
		trans.to.reset();
		trans.fromSky = nullptr;
		trans.hurried = false;
		logger::info("transition done");
	}

	void SkyController::HurryTransition()
	{
		if (!trans.active || trans.hurried) {
			return;
		}
		// keep the progress u where it is and finish the rest in kHurrySeconds: u = (now - start) / seconds
		const auto  now = std::chrono::steady_clock::now();
		const float u = std::clamp(std::chrono::duration<float>(now - trans.start).count() / trans.seconds, 0.0f, 1.0f);
		const float rest = std::max(0.05f, 1.0f - u);
		trans.seconds = kHurrySeconds / rest;
		trans.start = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(u * trans.seconds));
		trans.hurried = true;
		logger::info("transition: new request at {:.0f}% -> finishing this one in {:.0f} s, then the next sky arrives", u * 100.0f,
			kHurrySeconds);
	}

	bool SkyController::LayerTransition(const SkyDef& a_to)
	{
		// session 12 (user: next/previous "does not respond well"): a request mid-transition starts at once. Every
		// visible strip keeps the weight it shows now (hold) and fades out from there while the new image arrives
		// on a free strip set (C, D..). Additive sky shader: the sum stays continuous, nothing jumps.
		int nsets = 0, n = 0;
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip) {
				nsets = std::max(nsets, s.strip);
				n = std::max(n, s.group + 1);
			}
		}
		std::vector<float> peak(nsets + 1, 0.0f);
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip && !s.geometry->GetAppCulled()) {
				bool cut = false;
				s.hold = TransitionFactor(s, cut);
				peak[s.strip] = std::max(peak[s.strip], s.hold);
			}
		}
		int newSet = 0;
		for (int k = 1; k <= nsets && !newSet; ++k) {
			if (k != trans.in && peak[k] < 0.004f) {
				newSet = k;  // culled, or faded out completely
			}
		}
		if (!newSet) {
			logger::info("transition: all {} strip sets in use", nsets);
			return false;
		}
		// keep every image that still shows alive across Apply (it releases the previous sky's textures)
		std::vector<std::pair<ShapeSlot*, RE::NiPointer<RE::NiTexture>>> keep;
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip && s.strip != newSet && peak[s.strip] >= 0.004f) {
				keep.emplace_back(&s, RE::NiPointer<RE::NiTexture>(s.property->pBaseTexture));
			}
		}
		Apply(a_to);  // all strips -> a_to's image, sets >= 2 culled
		for (auto& [p, t] : keep) {
			Assign(*p, static_cast<RE::NiSourceTexture*>(t.get()));
			p->geometry->SetAppCulled(false);
		}
		ShapeSlot* first = nullptr;
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip) {
				if (s.strip == newSet) {
					s.geometry->SetAppCulled(false);
					first = first ? first : &s;
				} else if (peak[s.strip] < 0.004f) {
					s.geometry->SetAppCulled(true);
					s.hold = 0.0f;
				}
			}
		}
		trans.to.reset(first ? first->property->pBaseTexture : nullptr);
		trans.from.reset();
		trans.fromSky = nullptr;
		trans.in = newSet;
		trans.layered = true;
		PlanFront(a_to, n);
		trans.start = std::chrono::steady_clock::now();
		trans.active = true;
		std::string w;
		for (int k = 1; k <= nsets; ++k) {
			w += std::format(" {}={:.2f}", static_cast<char>('A' + k - 1), k == newSet ? 0.0f : peak[k]);
		}
		logger::info("transition (layered) -> [{}] on set {}: style {} {:.0f}s front {:.2f}, outgoing peaks{}", a_to.id,
			static_cast<char>('A' + newSet - 1), trans.def.style, trans.seconds, trans.def.front, w);
		return true;
	}

	void SkyController::ReverseTransition(const SkyDef& a_to)
	{
		// Going back to the sky we came from: run the same transition backwards from where it is now, so nothing
		// jumps. Strip progress p = smooth((u - d) / f); with d' = span - d and u' = 1 - u, p' = 1 - p exactly.
		const auto  now = std::chrono::steady_clock::now();
		const float u = std::clamp(std::chrono::duration<float>(now - trans.start).count() / trans.seconds, 0.0f, 1.0f);
		auto        oldTo = trans.to;      // the image that was arriving: now the one that leaves
		const auto* oldToSky = applied;
		const float span = std::max(0.0f, 1.0f - trans.def.front);
		Apply(a_to);                       // every strip -> a_to's textures (= the image we came from); B culled
		std::vector<ShapeSlot*> a;
		for (auto& s : shapes) {
			if (s.mesh == a_to.mesh && s.property && s.strip) {
				s.delay = span - s.delay;
				if (s.strip == 1) {
					a.push_back(&s);
				} else if (s.strip == 2) {
					s.geometry->SetAppCulled(false);
				}
			}
		}
		if (a.empty() || !oldTo) {
			EndTransition();
			return;
		}
		trans.to.reset(a.front()->property->pBaseTexture);
		trans.from = oldTo;
		trans.fromSky = oldToSky;
		for (auto* p : a) {
			Assign(*p, static_cast<RE::NiSourceTexture*>(oldTo.get()));
		}
		trans.start = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>((1.0f - u) * trans.seconds));
		logger::info("transition reversed at {:.0f}% -> back to [{}] (smooth, no jump)", u * 100.0f, a_to.id);
	}

	float SkyController::TransitionFactor(const ShapeSlot& a_slot, bool& a_cutDone) const
	{
		// progress p of this strip (smoothstep over its front); the arriving set shows p (+ flare mid-fade), every
		// other visible set fades from the weight it had when this transition began (hold; 1 for a plain A -> B)
		const float u = std::chrono::duration<float>(std::chrono::steady_clock::now() - trans.start).count() / trans.seconds;
		float p = std::clamp((u - a_slot.delay) / std::max(trans.def.front, 0.02f), 0.0f, 1.0f);
		a_cutDone = p >= 0.5f;
		p = p * p * (3.0f - 2.0f * p);
		if (a_slot.strip != trans.in) {
			return a_slot.hold * (1.0f - p);
		}
		return p + trans.def.flare * std::sin(3.14159265f * p);
	}

	float SkyController::AnimWave(const SkyDef::Anim& a_anim, int a_group, float a_speedScale) const
	{
		if (a_anim.wave == SkyDef::Anim::Wave::kTwinkle) {
			return GroupWave(a_group, a_anim.speed * a_speedScale);
		}
		const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - twinkleStart).count();
		const double x = static_cast<double>(a_anim.speed * a_speedScale) * t - static_cast<double>(a_anim.phase) * a_group;
		return static_cast<float>(0.5 + 0.5 * std::sin(6.283185307179586 * x));
	}

	void SkyController::UpdateOurShapes(RE::Stars* a_stars)
	{
		// The reference for fading: the vanilla stars shape. Whatever the engine writes into its blend colour each
		// frame, our sky-shader shapes copy (times the animation factor). Effect shapes fade via baseColorScale.
		const ShapeSlot* ref = nullptr;
		for (auto& s : shapes) {
			if (s.mesh.empty() && s.property && s.name.starts_with("skyrimstars")) {
				ref = &s;
				break;
			}
		}
		auto& st = Settings::Get();
		const bool logNow = st.verbose && std::chrono::steady_clock::now() - lastAnimLog > std::chrono::seconds(5);
		std::string animMsg;
		std::vector<const SkyDef::Anim*> logged;
		int nThinned = 0, nSteady = 0, nStarShapes = 0;
		for (auto& s : shapes) {
			if (s.mesh.empty() || !applied || s.mesh != applied->mesh) {
				continue;
			}
			if (s.effect) {
				if (auto m = s.effect->GetMaterial(); m) {
					m->baseColorScale = 2.2f * a_stars->alpha * DipFactor();  // calibration: in-game ~2.2 x texture (USER-BRIEF 4)
				}
				continue;
			}
			if (!s.property) {
				continue;
			}
			const SkyDef::Anim* an = nullptr;
			for (auto& x : applied->anims) {
				if (s.name.starts_with(x.shapes)) {
					an = &x;
					break;
				}
			}
			const bool ourStar = s.name.starts_with("nsc_stars");
			if (an && an->isTwinkle && (!st.twinkle || (ourStar && !GroupOn(s.group, st.twinkleShare, kTwinkleRank)))) {
				// steady star: back to the full-brightness level (it kept the last twinkle level before session 17)
				nSteady += ourStar && st.twinkle ? 1 : 0;
				if (an->mode == SkyDef::Anim::Mode::kLevels && !an->levelTextures.empty()) {
					if (auto t = LoadTexture(an->levelTextures[0]); t) {
						Assign(s, t);
					}
				}
				an = nullptr;
			} else if (an && !an->isTwinkle && (!st.animations || st.animMode == 0 || !st.IsFamilyAnimated(applied->pack))) {
				an = nullptr;
			}
			// MCM scaling: [Anim] iMode (subtle 1.0 / lively 1.6) x fSpeed; [Twinkle] fDepth for the twinkle entry
			const float modeScale = st.animMode == 2 ? 1.6f : 1.0f;
			const float speedScale = an && !an->isTwinkle ? st.animSpeed * modeScale : 1.0f;  // twinkle untouched (user: perfect)
			RE::NiColorA c = ref ? EngineBlend(*ref) : RE::NiColorA{ 1, 1, 1, a_stars->alpha };
			std::string what;
			if (an) {
				const float f = AnimWave(*an, s.group, speedScale);
				const float tw = st.twinkleDepth * kTwinkleBase;
				const float depth = std::clamp(an->depth * (an->isTwinkle ? tw : modeScale), 0.0f, 1.0f);
				const float k = 1.0f - depth * f;
				if (an->mode == SkyDef::Anim::Mode::kAlpha) {
					c.alpha *= k;
					what = std::format("alpha x{:.2f}", k);
				} else if (an->mode == SkyDef::Anim::Mode::kRgb) {
					c.red *= k;
					c.green *= k;
					c.blue *= k;
					what = std::format("rgb x{:.2f}", k);
				} else if (!an->levelTextures.empty()) {
					// session 17: [Twinkle] fDepth now also scales the levels twinkle (it only scaled blendcolor before)
					const auto n = an->levelTextures.size();
					const float fl = an->isTwinkle ? std::clamp(f * tw, 0.0f, 1.0f) : f;
					const auto i = std::min<std::size_t>(n - 1, static_cast<std::size_t>(fl * n));
					if (auto t = LoadTexture(an->levelTextures[i]); t) {
						Assign(s, t);
					}
					what = std::format("level {}/{}", i, n);
				}
				if (logNow && std::ranges::find(logged, an) == logged.end()) {
					logged.push_back(an);
					animMsg += std::format(" | {} f {:.2f} {} blend ({:.2f} {:.2f} {:.2f} {:.2f})", s.name, f, what, c.red, c.green,
						c.blue, c.alpha);
				}
			}
			if (trans.active && s.strip) {
				bool cut = false;
				const float k = TransitionFactor(s, cut);
				if (trans.def.fader == "alpha") {
					c.alpha *= std::min(k, 1.0f);
				} else if (trans.def.fader == "rgb") {
					c.red *= k;
					c.green *= k;
					c.blue *= k;
				} else if (s.strip == 1 && cut) {  // cut: A strip swaps to the new image when its front passes
					if (auto t = trans.to ? static_cast<RE::NiSourceTexture*>(trans.to.get()) : nullptr; t) {
						Assign(s, t);
					}
				}
			}
			// session 16b: star layers cross-fade (our stars <-> imported star textures on the vanilla-sphere copies)
			float sw = -1.0f;
			if (s.name.starts_with("nsc_vstars")) {
				sw = starW[s.name.back() == 'a' ? 1 : 2];
			} else if (s.name.starts_with("nsc_stars")) {
				sw = starW[0];
			}
			if (sw >= 0.0f) {
				// session 17 density: nsc_starsm* = mag 6.5-8.5 catalogue stars, nsc_stars8..15 = specks; nsc_stars0..7
				// (naked eye) always stay
				bool thinned = false;
				if (s.name.starts_with("nsc_starsm")) {
					thinned = !GroupOn(s.group, st.starShare, kDensityRank);
				} else if (ourStar && s.group >= 8) {
					thinned = !GroupOn(s.group, st.speckShare, kDensityRank);
				}
				s.geometry->SetAppCulled(sw <= 0.0f || thinned);
				if (ourStar) {
					++nStarShapes;
					nThinned += thinned ? 1 : 0;
				}
				const float k = Smooth(std::clamp(sw, 0.0f, 1.0f));
				c.red *= k;
				c.green *= k;
				c.blue *= k;
			}
			// MCM brightness: rgb scale (the same path as the rgb fader, which works on these shaders)
			float bright = 1.0f;
			if (s.strip || s.name.starts_with("nsc_gal")) {
				bright = st.brightness;
			} else if (ourStar || s.name.starts_with("nsc_y_")) {
				bright = st.starBrightness * kStarBrightBase;
			} else if (s.name.starts_with("nsc_vstars")) {
				bright = st.starBrightness;  // imported star layers: 1.00 = as their mod made them
			}
			const float dk = DipFactor();  // session 16: fade for switches to / from imported skies
			c.red *= bright * dk;
			c.green *= bright * dk;
			c.blue *= bright * dk;
			s.property->kBlendColor = c;
		}
		if (nStarShapes && (nThinned != lastThinned || nSteady != lastSteady)) {
			lastThinned = nThinned;
			lastSteady = nSteady;
			logger::info("stars: {} of {} star shapes hidden by density ({:.1f}% / faint {:.1f}%), {} steady (twinkle share {:.1f}%)",
				nThinned, nStarShapes, st.starShare, st.speckShare, nSteady, st.twinkleShare);
		}
		if (logNow) {
			lastAnimLog = std::chrono::steady_clock::now();
			if (!animMsg.empty()) {
				logger::info("anim: stars alpha {:.2f}{}", a_stars->alpha, animMsg);
			}
		}
		if (Settings::Get().verbose) {
			const auto now = std::chrono::steady_clock::now();
			if (now - lastFadeLog > std::chrono::seconds(5)) {
				lastFadeLog = now;
				std::string msg = std::format("fade: stars alpha {:.2f}", a_stars->alpha);
				for (auto& s : shapes) {
					if (s.property && (s.name.starts_with("skyrimstars") || s.name.starts_with("skyrimgalaxy") || s.name == "nsc_stars0" || s.name == "nsc_galaxy")) {
						auto& c = s.property->kBlendColor;
						msg += std::format(" | {} ({:.2f} {:.2f} {:.2f} {:.2f}){}", s.name, c.red, c.green, c.blue, c.alpha,
							s.geometry->GetAppCulled() ? " culled" : "");
					}
				}
				logger::info("{}", msg);
			}
		}
	}

	void SkyController::PlanStars(const SkyDef& a_sky)
	{
		std::string vtex;
		for (auto& [prefix, path] : a_sky.layers) {
			if (prefix.starts_with("nsc_vstars")) {
				vtex = path;
			}
		}
		bool ownHidden = false;
		for (auto& h : a_sky.hide) {
			ownHidden = ownHidden || std::string_view("nsc_stars0").starts_with(h);
		}
		starT[0] = ownHidden ? 0.0f : 1.0f;
		int pick = -1;
		if (!vtex.empty()) {
			for (int k = 0; k < 2; ++k) {
				if (vstarTex[k] == vtex && starW[k + 1] > 0.0f) {
					pick = k;  // already showing (or fading): keep it
				}
			}
			if (pick < 0) {
				pick = starW[1] <= starW[2] ? 0 : 1;
				if (starW[pick + 1] > 0.0f) {
					logger::info("stars: both star copies in use, copy {} restarts from 0", pick ? 'B' : 'A');
				}
				starW[pick + 1] = 0.0f;
				vstarTex[pick] = vtex;
				if (auto t = LoadTexture(vtex); t) {
					const char tag = pick ? 'b' : 'a';
					for (auto& s : shapes) {
						if (s.property && s.mesh == a_sky.mesh && s.name.size() == 11 && s.name.starts_with("nsc_vstars") && s.name.back() == tag) {
							Assign(s, t);
						}
					}
				}
			}
		}
		for (int k = 0; k < 2; ++k) {
			starT[k + 1] = k == pick ? 1.0f : 0.0f;
		}
		if (!starsAnimate) {
			std::copy(std::begin(starT), std::end(starT), std::begin(starW));
		}
		logger::info("stars: own {:.0f}, copy A {:.0f} '{}', copy B {:.0f} '{}'{}", starT[0], starT[1], vstarTex[0], starT[2], vstarTex[1],
			starsAnimate ? " (cross-fade)" : " (at once)");
	}

	void SkyController::StepStars(float a_dt)
	{
		const float step = std::clamp(a_dt, 0.0f, 0.1f) / std::max(kMinTransitionSeconds, Settings::Get().transitionSeconds);
		for (int i = 0; i < 3; ++i) {
			starW[i] = starT[i] > starW[i] ? std::min(starT[i], starW[i] + step) : std::max(starT[i], starW[i] - step);
		}
	}

	bool SkyController::NeedsDip(const SkyDef* a_from, const SkyDef* a_to)
	{
		// our strip transitions need both skies on the same mesh of ours; anything else (imported = vanilla shapes,
		// the installed sky, another pack's mesh) gets the dip fade instead of a hard cut
		return a_from && a_to && (a_from->mesh.empty() || a_to->mesh.empty() || a_from->mesh != a_to->mesh);
	}

	RE::NiColorA SkyController::EngineBlend(const ShapeSlot& a_slot) const
	{
		// what the engine wrote (dawn / dusk fade), not our dip-scaled copy of it
		const auto& c = a_slot.property->kBlendColor;
		const auto& w = a_slot.lastWritten;
		const bool  ours = a_slot.haveBase && c.red == w.red && c.green == w.green && c.blue == w.blue && c.alpha == w.alpha;
		return ours ? a_slot.baseBlend : c;
	}

	void SkyController::UpdateDip(float a_dt, bool a_hidden)
	{
		const float rate = 2.0f / std::max(dip.seconds, 1.0f);  // half the time out, half in
		const float dt = std::clamp(a_dt, 0.0f, 0.1f);          // menu / loading gaps do not jump the fade
		if (dip.target && dip.target != applied) {
			dip.level -= dt * rate;
			if (dip.level <= 0.0f) {
				dip.level = 0.0f;
				EndTransition();
				Apply(*dip.target);
				appliedSlot = dip.slot;
				logger::info("dip fade: dark, swapped to [{}], fading in", dip.target->id);
			}
		} else {
			dip.level += dt * rate;
			if (dip.level >= 1.0f) {
				dip.level = 1.0f;
				dip.active = false;
				logger::info("dip fade done ({})", applied ? applied->id : "?");
			}
		}
		if (Settings::Get().verbose && std::chrono::steady_clock::now() - lastTransLog > std::chrono::seconds(1)) {
			lastTransLog = std::chrono::steady_clock::now();
			logger::info("dip fade: level {:.2f} k {:.2f} -> [{}]{}", dip.level, DipFactor(), dip.target ? dip.target->id : "?",
				a_hidden ? " (hidden)" : "");
		}
	}

	void SkyController::WriteVanillaFade()
	{
		// vanilla sky shapes (imported skies show on them): rgb x dip factor on top of what the engine wrote. When
		// no dip runs, our last write is undone once, so the engine's value stands as before.
		const float k = DipFactor();
		for (auto& s : shapes) {
			if (!s.mesh.empty() || !s.property) {
				continue;
			}
			auto&      c = s.property->kBlendColor;
			const auto base = EngineBlend(s);
			if (!dip.active) {
				if (s.haveBase) {
					c = base;
					s.haveBase = false;
				}
				continue;
			}
			s.baseBlend = base;
			s.haveBase = true;
			c = RE::NiColorA{ base.red * k, base.green * k, base.blue * k, base.alpha };
			s.lastWritten = c;
		}
	}

	bool SkyController::Apply(const SkyDef& a_sky)
	{
		std::unordered_map<std::string, RE::NiPointer<RE::NiTexture>> keep;
		std::size_t changed = 0;

		// mesh visibility: our mesh for this sky on, other meshes off; vanilla shapes in "hide" culled
		for (auto& [path, node] : meshNodes) {
			node->SetAppCulled(path != a_sky.mesh);
		}
		if (!a_sky.mesh.empty() && !meshNodes.contains(a_sky.mesh)) {
			logger::warn("sky '{}': its mesh {} is not attached", a_sky.id, a_sky.mesh);
		}

		for (auto& s : shapes) {
			if (s.mesh.empty() || s.mesh == a_sky.mesh) {
				bool hide = s.strip >= 2;  // transition-layer strips only show during a transition
				for (auto& h : a_sky.hide) {
					hide = hide || s.name.starts_with(h);
				}
				s.geometry->SetAppCulled(hide);
			}
			if (!s.property) {
				continue;  // effect shapes keep the textures in their NIF
			}
			if (s.name.starts_with("nsc_vstars")) {
				continue;  // session 16b: two copies, PlanStars picks which one shows the new star texture
			}
			RE::NiSourceTexture* target = static_cast<RE::NiSourceTexture*>(s.original.get());
			for (auto& [prefix, path] : a_sky.layers) {
				if (s.name.starts_with(prefix)) {
					if (auto t = LoadTexture(path); t) {
						target = t;
						keep.emplace(path, cache[path]);
					}
					break;
				}
			}
			if (target && s.property->pBaseTexture != target) {
				Assign(s, target);
				++changed;
			}
		}
		for (auto& an : a_sky.anims) {
			for (auto& path : an.levelTextures) {
				if (LoadTexture(path)) {
					keep.emplace(path, cache[path]);
				}
			}
		}
		PlanStars(a_sky);
		for (auto& t : vstarTex) {  // both copies' textures stay alive while either may still be fading
			if (!t.empty() && cache.contains(t)) {
				keep.emplace(t, cache[t]);
			}
		}
		cache = std::move(keep);  // releases textures of the previous sky (VRAM stays at one sky)

		applied = &a_sky;
		{
			std::scoped_lock l(nameLock);
			currentName = a_sky.name;
			currentId = a_sky.id;
		}
		std::string animText;
		for (auto& an : a_sky.anims) {
			static constexpr const char* kModes[] = { "blendcolor", "blendrgb", "levels" };
			animText += std::format(" '{}' {} {} depth {:.2f} speed {:.3f} phase {:.3f} ({} levels);", an.shapes,
				kModes[static_cast<int>(an.mode)], an.wave == SkyDef::Anim::Wave::kSine ? "sine" : "twinkle", an.depth, an.speed,
				an.phase, an.levelTextures.size());
		}
		logger::info("sky -> [{}] {} ({} shapes changed, mesh '{}', license {}) anims:{}", a_sky.id, a_sky.name, changed,
			a_sky.mesh, a_sky.license, animText.empty() ? " none" : animText);
		if (a_sky.id != labelShownId) {   // shown by OnStarsUpdate once the stars are visible (bNotifySwitch)
			labelPendingId = a_sky.id;
			labelPendingText = "Sky: " + DisplayName(a_sky.name);
		} else {
			labelPendingId.clear();
		}
		return true;
	}

	void SkyController::OnStarsUpdate(RE::Stars* a_stars)
	{
		if (!a_stars || !a_stars->stars) {
			return;
		}
		std::scoped_lock lock(StateLock());
		auto root = a_stars->stars.get();
		if (root != capturedRoot.get()) {
			Capture(root);
			forceApply.store(true);
		}
		if (shapes.empty()) {
			return;
		}

		if (rescan.exchange(false)) {  // ReloadSkies(): the sky list is rebuilt here, on the thread that uses it
			applied = nullptr;
			SkyLibrary::Get().Load();
			logger::info("skies rescanned: {} defined", SkyLibrary::Get().Skies().size());
			forceApply.store(true);
		}

		if (pauseToggles.exchange(0) % 2) {  // HUD calls stay on the main thread
			paused = !paused;
			lastRealSwitch = std::chrono::steady_clock::now();
			RE::SendHUDMessage::ShowHUDMessage(paused ? "Sky cycle paused" : "Sky cycle resumed");
			logger::info("auto-cycle {}", paused ? "paused" : "resumed");
		}
		// session 23b (user): indoors = no cycling, no transitions, no labels (the sky is not seen; a change waits)
		const bool indoors = [] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto cell = pc ? pc->GetParentCell() : nullptr;
			return cell && cell->IsInteriorCell();
		}();
		KeepPlace();
		const bool  seen = a_stars->alpha > kSkySeenAlpha && !indoors;
		const auto  tickNow = std::chrono::steady_clock::now();
		const float frameDt = std::chrono::duration<float>(tickNow - lastTick).count();
		{
			// Timed change (MCM "Change the sky every N seconds / minutes"). Counts only while this hook runs (a gap
			// over 1 s = menu, loading or pause: not counted) and only while no transition runs, so every sky stays
			// fully visible for the chosen time. By day and indoors the timer stands still and goes on from the same
			// second when the sky is back (user: no sky may pass unseen).
			const auto  now = tickNow;
			const float dt = frameDt;
			lastTick = now;
			const float secs = Settings::Get().mode == Mode::kFixed ? 0.0f : Settings::Get().RealCycleSeconds();
			if (secs <= 0.0f || !Settings::Get().enabled || paused || held.load() || trans.active || dip.active) {  // session 24: Keep this sky stops the timer too
				cycleElapsed = 0.0f;
			} else {
				// "Unseen" swaps: the next sky is already chosen and waits for the day, so the timer waits too
				const bool   unseen = Settings::Get().transition == Transition::kInvisible;
				std::int64_t s = 0;
				if (seen && dt > 0.0f && dt < 1.0f && !(unseen && Choose(s) != applied)) {
					cycleElapsed += dt;
				}
				if (cycleElapsed >= secs && Eligible().size() < 2) {
					cycleElapsed = 0.0f;  // session 24: one sky or none allowed (stars only): nothing to change to
				} else if (cycleElapsed >= secs) {
					cycleElapsed = 0.0f;
					lastRealSwitch = now;
					logger::info("timed change: {:.0f} s passed", secs);
					if (unseen) {
						userOffset.fetch_add(1);  // no forced re-apply: that would cut to the new sky in plain view
					} else {
						RequestNext("auto-cycle");
					}
				}
			}
		}

		std::int64_t slot = 0;
		const SkyDef* want = Choose(slot);
		if (!want) {
			return;
		}

		const bool force = forceApply.exchange(false);
		const bool hidden = a_stars->alpha <= 0.01f || indoors;
		const auto tmode = Settings::Get().transition;
		const bool immediate = tmode != Transition::kInvisible;

		if (trans.active && std::chrono::steady_clock::now() - trans.start > std::chrono::duration<float>(trans.seconds)) {
			EndTransition();
		}
		if (dip.active) {
			dip.target = want;  // a new request mid-fade just changes where it goes
			dip.slot = slot;
			if (force || hidden) {
				logger::info("dip fade: {} -> applied at once", force ? "forced re-apply" : "stars not visible");
				dip.active = false;
			} else {
				UpdateDip(frameDt, hidden);
			}
		} else if (want != applied && !force && !hidden && tmode == Transition::kVisible && NeedsDip(applied, want)) {
			dip = { true, want, 1.0f, std::max(kMinTransitionSeconds, Settings::Get().transitionSeconds), slot };
			logger::info("dip fade: [{}] -> [{}] over {:.0f} s (fade out, swap, fade in)", applied->id, want->id, dip.seconds);
		}
		if (!dip.active && want != applied && (force || hidden || immediate)) {
			// animated arrival: same mesh, stars visible; keep the old ring texture alive across Apply
			const bool animate = tmode == Transition::kVisible && !hidden && applied && applied->mesh == want->mesh;
			starsAnimate = animate;
			if (animate && trans.active) {
				// session 11 review: a request mid-transition used to snap the running one to its end (the sky
				// jumped to the arriving image, then faded to the next = "previous goes somewhere else").
				if (want == trans.fromSky && !trans.layered) {
					ReverseTransition(*want);
					appliedSlot = slot;
				} else if (LayerTransition(*want)) {
					appliedSlot = slot;  // session 12: one press = one step, starting at once
				} else {
					HurryTransition();  // no free strip set (older kits: A/B only): starts when this one is done
				}
			} else {
				RE::NiPointer<RE::NiTexture> from;
				const SkyDef*                prev = applied;
				EndTransition();
				if (animate) {
					for (auto& s : shapes) {
						if (s.strip == 1 && s.mesh == want->mesh && s.property) {
							from.reset(s.property->pBaseTexture);
							break;
						}
					}
				} else if (applied && tmode == Transition::kVisible) {
					logger::info("switch without transition ({})", hidden ? "stars not visible" : (applied->mesh != want->mesh ? "other mesh" : "?"));
				}
				Apply(*want);
				appliedSlot = slot;
				if (prev && prev != want) {
					cycleElapsed = 0.0f;  // a sky swapped in by day gets its full time at night
				}
				if (from) {
					StartTransition(*want, from);
					trans.fromSky = prev;
				}
			}
		}
		if (want == applied) {
			SavePlace(slot);
		}
		if (trans.active && Settings::Get().verbose && std::chrono::steady_clock::now() - lastTransLog > std::chrono::seconds(2)) {
			lastTransLog = std::chrono::steady_clock::now();
			std::string msg = std::format("transition t {:.1f}s/{:.0f}",
				std::chrono::duration<float>(std::chrono::steady_clock::now() - trans.start).count(), trans.seconds);
			for (auto& s : shapes) {
				if (s.strip && (s.group == 0 || s.group == 24) && !s.geometry->GetAppCulled()) {
					bool cut = false;
					msg += std::format(" | {} delay {:.2f} k {:.2f} blend ({:.2f} {:.2f} {:.2f} {:.2f}) tex '{}'", s.name, s.delay,
						TransitionFactor(s, cut), s.property->kBlendColor.red, s.property->kBlendColor.green,
						s.property->kBlendColor.blue, s.property->kBlendColor.alpha,
						s.property->pBaseTexture ? s.property->pBaseTexture->name.c_str() : "?");
				}
			}
			logger::info("{}", msg);
		}

		starsAnimate = false;
		StepStars(frameDt);
		UpdateOurShapes(a_stars);
		WriteVanillaFade();

		if (Settings::Get().verbose) {
			const auto now = std::chrono::steady_clock::now();
			if (now - lastRotLog > std::chrono::seconds(2)) {
				lastRotLog = now;
				auto cal = RE::Calendar::GetSingleton();
				std::string msg = std::format("rot: days {:.4f} hour {:.3f} ts {:.0f}",
					cal ? cal->GetDaysPassed() : -1.0f, cal ? cal->GetHour() : -1.0f, cal ? cal->GetTimescale() : -1.0f);
				if (auto sr = a_stars->root.get(); sr) {
					msg += " | starsObj.root local " + RotText(sr->local.rotate) + " world " + RotText(sr->world.rotate);
				}
				msg += " | stars local " + RotText(root->local.rotate) + " world " + RotText(root->world.rotate);
				for (auto& [path, node] : meshNodes) {
					if (!node->GetAppCulled()) {
						msg += " | ours world " + RotText(node->world.rotate);
						break;
					}
				}
				logger::info("{}", msg);
			}
		}

		// session 18 (user): "Sky: <name>" on every sky change, once the stars are visible (a daytime swap shows at dusk)
		if (!labelPendingId.empty() && applied == want && want && want->id == labelPendingId && seen) {
			if (Settings::Get().notifySwitch) {
				RE::SendHUDMessage::ShowHUDMessage(labelPendingText.c_str());
				notifiedSlot = appliedSlot;   // no second "tonight" message for the same sky
				logger::info("label: {}", labelPendingText);
			}
			labelShownId = labelPendingId;
			labelPendingId.clear();
		}

		// "Tonight's sky" notice the first time the stars fade in for this sky.
		if (Settings::Get().notify && applied == want && seen && notifiedSlot != appliedSlot) {
			notifiedSlot = appliedSlot;
			std::string msg = want->lore.empty() ? DisplayName(want->name) : want->lore;
			RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
		}
	}

	void SkyController::Hold(bool a_hold)
	{
		std::scoped_lock lock(StateLock());
		if (a_hold && !held.load()) {
			heldBase.store(DaySlot());
		} else if (!a_hold && held.load()) {
			// keep the sky that shows now: fold the frozen day offset into the user offset
			userOffset.fetch_add(static_cast<int>(heldBase.load() - DaySlot()));
		}
		held.store(a_hold);
		logger::info("hold tonight: {} (sky stays: {})", a_hold, CurrentSkyId());
	}

	void SkyController::RequestNext(std::string_view a_source)
	{
		if (!Settings::Get().enabled) {
			logger::info("request: next sky (from {}) ignored, Night Sky Cycler is switched off", a_source);
			return;
		}
		const int off = userOffset.fetch_add(1) + 1;
		forceApply.store(true);
		logger::info("request: next sky (from {}, offset {}{})", a_source, off,
			"");
	}

	void SkyController::RequestPrevious(std::string_view a_source)
	{
		if (!Settings::Get().enabled) {
			logger::info("request: previous sky (from {}) ignored, Night Sky Cycler is switched off", a_source);
			return;
		}
		const int off = userOffset.fetch_sub(1) - 1;
		forceApply.store(true);
		logger::info("request: previous sky (from {}, offset {}{})", a_source, off,
			"");
	}

	std::string SkyController::TargetSkyName() const
	{
		std::scoped_lock lock(StateLock());
		std::int64_t     slot = 0;
		auto             s = Choose(slot, false);
		return !Settings::Get().enabled ? std::string(kOffText) : s ? s->name : std::string{};
	}

	std::string SkyController::CurrentSkyName() const
	{
		std::scoped_lock l(StateLock(), nameLock);
		return !Settings::Get().enabled && currentId == "installed" ? std::string(kOffText) : currentName;
	}

	std::string SkyController::CurrentSkyId() const
	{
		std::scoped_lock l(nameLock);
		return currentId;
	}
}
