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

// Which sky comes when: plain functions without any game types.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace NSC
{
	inline std::int64_t PosMod(std::int64_t a, std::int64_t m) { return ((a % m) + m) % m; }

	// splitmix64: stable across runs and platforms, so a given night always gets the same sky.
	inline std::uint64_t Mix(std::uint64_t x)
	{
		x += 0x9E3779B97F4A7C15ull;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
		return x ^ (x >> 31);
	}

	inline std::vector<std::size_t> Shuffled(std::size_t n, std::uint64_t a_seed)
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

	// The rotation cycle with favourites repeated. Each favourite appears round(weight) times per cycle (weight 1-4
	// from the MCM, 2 by default), its copies spread evenly round the cycle. In order keeps the list order and
	// inserts the extra copies at even distances; Random shuffles the whole cycle. Neither puts the same sky twice
	// in a row (also across the cycle boundary when a_prevLast is given).
	template <class T>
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
			T              prev{};
			while (!left.empty()) {
				const int R = static_cast<int>(left.size());
				T         most{};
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

	inline constexpr std::size_t kNoIndex = static_cast<std::size_t>(-1);

	// Weighted pick from a hash; a_notA / a_notB are left out as long as something else remains (a_notB gives way first).
	inline std::size_t WeightedPick(const std::vector<double>& a_w, std::uint64_t a_hash, std::size_t a_notA = kNoIndex, std::size_t a_notB = kNoIndex)
	{
		double      total = 0.0;
		std::size_t allowed = 0;
		for (std::size_t i = 0; i < a_w.size(); ++i) {
			if (i != a_notA && i != a_notB) {
				total += a_w[i];
				++allowed;
			}
		}
		if (allowed == 0) {
			return a_notB != kNoIndex ? WeightedPick(a_w, a_hash, a_notA) : 0;
		}
		const bool  flat = total <= 0.0;  // every weight 0: all equally likely
		double      r = static_cast<double>(a_hash >> 11) * (1.0 / 9007199254740992.0) * (flat ? static_cast<double>(allowed) : total);
		std::size_t last = 0;
		for (std::size_t i = 0; i < a_w.size(); ++i) {
			if (i == a_notA || i == a_notB) {
				continue;
			}
			last = i;
			if ((r -= flat ? 1.0 : a_w[i]) < 0.0) {
				return i;
			}
		}
		return last;
	}

	// Weighted random order in which no sky comes twice in a row, computable for any slot: blocks of 32 slots start
	// with a free pick; each later pick avoids the one before it, and a block's last pick also avoids the next block's first.
	inline std::size_t WeightedNoRepeat(const std::vector<double>& a_w, std::uint64_t a_seed, std::int64_t a_slot)
	{
		constexpr std::int64_t kBlock = 32;
		const std::int64_t     pos = PosMod(a_slot, kBlock);
		const std::int64_t     start = a_slot - pos;
		const auto             hash = [&](std::int64_t a_s) { return Mix(a_seed ^ Mix(static_cast<std::uint64_t>(a_s))); };
		std::size_t            cur = WeightedPick(a_w, hash(start));
		for (std::int64_t i = 1; i <= pos; ++i) {
			const auto next = i == kBlock - 1 ? WeightedPick(a_w, hash(start + kBlock)) : kNoIndex;
			cur = WeightedPick(a_w, hash(start + i), cur, next);
		}
		return cur;
	}

	// "By place": the nine hold capitals (Tamriel map coordinates of their map markers / stables). The nearest one wins,
	// which follows the hold borders roughly; no location record is needed, so it also works in the wilds.
	struct HoldCapital
	{
		std::string_view name;
		float            x, y;
	};
	inline constexpr HoldCapital kHolds[] = {
		{ "whiterun", 18313.0f, -10665.0f }, { "falkreath", -30296.0f, -86284.0f }, { "markarth", -171097.0f, 6922.0f },
		{ "morthal", -38640.0f, 66734.0f }, { "solitude", -74344.0f, 96470.0f }, { "dawnstar", 30808.0f, 106138.0f },
		{ "winterhold", 109208.0f, 102864.0f }, { "windhelm", 135886.0f, 26101.0f }, { "riften", 173137.0f, -90912.0f }
	};

	inline int HoldIndex(std::string_view a_name)
	{
		for (int i = 0; i < static_cast<int>(std::size(kHolds)); ++i) {
			if (kHolds[i].name == a_name) {
				return i;
			}
		}
		return -1;
	}

	// a_current keeps its hold until another capital is clearly nearer (10 %), so the sky does not flip on a border
	inline int NearestHold(float a_x, float a_y, int a_current = -1)
	{
		const auto dist = [&](int i) { return std::hypot(kHolds[i].x - a_x, kHolds[i].y - a_y); };
		int        best = 0;
		for (int i = 1; i < static_cast<int>(std::size(kHolds)); ++i) {
			best = dist(i) < dist(best) ? i : best;
		}
		return a_current >= 0 && dist(best) > 0.9f * dist(a_current) ? a_current : best;
	}

	// The sky of a place: the holds are spread evenly over the list (all different from nine skies up), any other land
	// takes one by its name. a_step = Next / Previous.
	inline std::size_t PlaceSky(std::string_view a_hold, std::string_view a_world, std::size_t a_count, std::int64_t a_step)
	{
		const auto n = static_cast<std::int64_t>(a_count);
		const int  hold = HoldIndex(a_hold);
		std::int64_t base = 0;
		if (hold >= 0) {
			base = hold * n / static_cast<std::int64_t>(std::size(kHolds));
		} else {
			std::uint64_t h = 0;
			for (const char c : a_world) {
				h = Mix(h ^ static_cast<unsigned char>(c));
			}
			base = static_cast<std::int64_t>(h % static_cast<std::uint64_t>(n));
		}
		return static_cast<std::size_t>(PosMod(base + a_step, n));
	}
}
