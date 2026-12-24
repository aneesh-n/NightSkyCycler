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

#include "SkyLibrary.h"

#include "Settings.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace NSC
{
	namespace
	{
		std::string Lower(std::string a_s)
		{
			std::ranges::transform(a_s, a_s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_s;
		}

		std::optional<SkyDef> Parse(const nlohmann::json& j, const std::string& a_file)
		{
			SkyDef d;
			d.id = Lower(j.value("id", ""s));
			if (d.id.empty()) {
				logger::warn("{}: sky without \"id\" ignored", a_file);
				return std::nullopt;
			}
			d.name = j.value("name", d.id);
			d.pack = Lower(j.value("pack", "custom"s));
			d.lore = j.value("lore", ""s);
			if (auto t = j.find("tags"); t != j.end() && t->is_array()) {
				for (auto& tag : *t) {
					if (tag.is_string()) {
						d.tags.push_back(Lower(tag.get<std::string>()));
					}
				}
			}
			if (auto l = j.find("layers"); l != j.end() && l->is_object()) {
				for (auto& [shape, tex] : l->items()) {
					if (tex.is_string()) {
						d.layers.emplace_back(Lower(shape), SkyLibrary::NormalizeTexturePath(tex.get<std::string>()));
					}
				}
			}
			d.license = Lower(j.value("license", "own"s));
			if (auto m = j.find("mesh"); m != j.end() && m->is_string()) {
				auto path = Lower(m->get<std::string>());
				std::ranges::replace(path, '/', '\\');
				if (path.starts_with("meshes\\")) {
					path.erase(0, 7);
				}
				d.mesh = path;
			}
			if (auto h = j.find("hide"); h != j.end() && h->is_array()) {
				for (auto& x : *h) {
					if (x.is_string()) {
						d.hide.push_back(Lower(x.get<std::string>()));
					}
				}
			} else if (!d.mesh.empty()) {
				d.hide = { "skyrimgalaxy", "skyrimstars" };
			}
			auto parseAnim = [&](const nlohmann::json& g, bool a_twinkle) {
				SkyDef::Anim an;
				an.isTwinkle = a_twinkle;
				an.shapes = Lower(g.value("shapes", ""s));
				const auto mode = Lower(g.value("mode", "blendcolor"s));
				an.mode = mode == "levels" ? SkyDef::Anim::Mode::kLevels : mode == "blendrgb" ? SkyDef::Anim::Mode::kRgb : SkyDef::Anim::Mode::kAlpha;
				an.wave = Lower(g.value("wave", "twinkle"s)) == "sine" ? SkyDef::Anim::Wave::kSine : SkyDef::Anim::Wave::kTwinkle;
				an.depth = g.value("depth", an.depth);
				an.speed = g.value("speed", an.speed);
				an.phase = g.value("phase", an.phase);
				if (auto lv = g.find("levels"); lv != g.end() && lv->is_array()) {
					for (auto& t : *lv) {
						if (t.is_string()) {
							an.levelTextures.push_back(SkyLibrary::NormalizeTexturePath(t.get<std::string>()));
						}
					}
				}
				if (!an.shapes.empty()) {
					d.anims.push_back(std::move(an));
				}
			};
			if (auto g = j.find("groupTwinkle"); g != j.end() && g->is_object()) {
				parseAnim(*g, true);
			}
			if (auto tr = j.find("transition"); tr != j.end() && tr->is_object()) {
				auto& t = d.transition;
				t.style = Lower(tr->value("style", t.style));
				t.fader = Lower(tr->value("fader", t.fader));
				t.seconds = tr->value("seconds", t.seconds);
				t.front = std::clamp(tr->value("front", t.front), 0.02f, 1.0f);
				t.flare = tr->value("flare", t.flare);
			}
			if (auto g = j.find("animate"); g != j.end() && g->is_array()) {
				for (auto& x : *g) {
					if (x.is_object()) {
						parseAnim(x, false);
					}
				}
			}
			if (auto s = j.find("seasons"); s != j.end() && s->is_array() && s->size() == 12) {
				for (std::size_t i = 0; i < 12; ++i) {
					d.seasons[i] = std::max(0.0f, (*s)[i].get<float>());
				}
			}
			if (d.layers.empty()) {
				logger::warn("{}: sky '{}' has no layers, ignored", a_file, d.id);
				return std::nullopt;
			}
			if (!d.mesh.empty() && !SkyLibrary::ResourceExists("meshes\\" + d.mesh)) {
				logger::info("sky '{}' skipped: mesh not installed: meshes\\{}", d.id, d.mesh);
				return std::nullopt;
			}
			for (auto& an : d.anims) {
				std::erase_if(an.levelTextures, [&](auto& a_t) {
					if (SkyLibrary::ResourceExists(a_t)) {
						return false;
					}
					logger::warn("sky '{}': animation level texture not installed: {}", d.id, a_t);
					return true;
				});
			}
			for (auto& [shape, tex] : d.layers) {
				if (!SkyLibrary::ResourceExists(tex)) {
					logger::info("sky '{}' skipped: texture not installed: {}", d.id, tex);
					return std::nullopt;
				}
			}
			return d;
		}
	}

	namespace
	{
		// MCM "Our stars on imported skies": an imported sky keeps its galaxy image and gets our catalogue stars and their
		// twinkle (taken from one of our skies on the same mesh) instead of its star texture on the vanilla star sphere.
		// A stars-only import (vanilla galaxy + its stars) is left alone: its stars are all it brings.
		void UseOwnStars(SkyDef& a_sky, const std::vector<SkyDef>& a_all)
		{
			const auto layer = [](const SkyDef& a_s, std::string_view a_prefix) {
				return std::ranges::find_if(a_s.layers, [&](auto& l) { return l.first.starts_with(a_prefix); });
			};
			const auto image = layer(a_sky, "nsc_gal");
			if (layer(a_sky, "nsc_vstars") == a_sky.layers.end() || image == a_sky.layers.end() ||
				image->second.contains("\\imported\\vanilla\\")) {
				return;
			}
			const auto ours = std::ranges::find_if(a_all, [&](const SkyDef& a_s) {
				return a_s.mesh == a_sky.mesh && layer(a_s, "nsc_stars") != a_s.layers.end();
			});
			if (ours == a_all.end()) {
				return;
			}
			std::erase_if(a_sky.layers, [](auto& l) { return l.first.starts_with("nsc_vstars"); });
			std::ranges::copy_if(ours->layers, std::back_inserter(a_sky.layers), [](auto& l) { return l.first.starts_with("nsc_stars"); });
			std::ranges::copy_if(ours->anims, std::back_inserter(a_sky.anims), [](auto& a) { return a.isTwinkle; });
			std::erase_if(a_sky.hide, [](auto& h) { return "nsc_stars0"sv.starts_with(h); });
		}
	}

	std::string SkyLibrary::NormalizeTexturePath(std::string a_path)
	{
		std::ranges::replace(a_path, '/', '\\');
		a_path = Lower(a_path);
		if (a_path.starts_with("data\\")) {
			a_path.erase(0, 5);
		}
		if (!a_path.starts_with("textures\\")) {
			a_path = "textures\\" + a_path;
		}
		return a_path;
	}

	bool SkyLibrary::ResourceExists(const std::string& a_path)
	{
		// Goes through the game's resource system, so loose files and BSA contents both count.
		RE::BSResourceNiBinaryStream stream(a_path);
		return stream.good();
	}

	void SkyLibrary::Load()
	{
		std::vector<SkyDef> fresh;  // built aside, swapped in under the lock (Papyrus reads on the VM thread)

		// Always available: whatever night sky the user already has installed (vanilla or a replacer).
		SkyDef installed;
		installed.id = "installed";
		installed.name = "Your installed night sky";
		installed.pack = "installed";
		installed.builtinInstalled = true;
		installed.tags = { "installed" };
		fresh.push_back(std::move(installed));

		const std::filesystem::path root{ "Data/SKSE/Plugins/NightSkyCycler/Skies" };
		std::error_code             ec;
		std::vector<std::filesystem::path> files;
		if (!std::filesystem::exists(root, ec)) {
			logger::warn("no sky folder at {}", root.string());
		} else for (auto& e : std::filesystem::recursive_directory_iterator(root, ec)) {
			if (e.is_regular_file() && Lower(e.path().extension().string()) == ".json") {
				files.push_back(e.path());
			}
		}
		std::ranges::sort(files);  // deterministic order => deterministic shuffles

		for (auto& f : files) {
			try {
				std::ifstream in(f);
				auto          j = nlohmann::json::parse(in, nullptr, true, true);  // allow comments
				auto          add = [&](const nlohmann::json& o) {
                    if (auto d = Parse(o, f.string()); d) {
                        // session 11 review: check the list being built (Find() looked at the OLD list, so
                        // ReloadSkies dropped every sky as a "duplicate")
                        if (std::ranges::any_of(fresh, [&](const SkyDef& a_s) { return a_s.id == d->id; })) {
                            logger::warn("duplicate sky id '{}' in {} ignored", d->id, f.string());
                            return;
                        }
                        fresh.push_back(std::move(*d));
                    }
				};
				if (j.is_array()) {
					for (auto& o : j) {
						add(o);
					}
				} else {
					add(j);
				}
			} catch (const std::exception& ex) {
				logger::error("bad sky file {}: {}", f.string(), ex.what());
			}
		}

		if (Settings::Get().importedOwnStars) {
			for (auto& s : fresh) {
				UseOwnStars(s, fresh);
			}
			// the installed sky: its own galaxy shape with our stars; "installed_off" = untouched, for the switched-off mod
			const auto inst = std::ranges::find(fresh, "installed"sv, &SkyDef::id);
			const auto ours = std::ranges::find_if(fresh, [](const SkyDef& a_s) {
				return !a_s.mesh.empty() && std::ranges::any_of(a_s.layers, [](auto& l) { return l.first.starts_with("nsc_stars"); });
			});
			if (inst != fresh.end() && ours != fresh.end()) {
				SkyDef off = *inst;
				off.id = "installed_off";
				inst->mesh = ours->mesh;
				inst->hide = { "skyrimstars", "nsc_gal", "nsc_y_" };
				std::ranges::copy_if(ours->layers, std::back_inserter(inst->layers), [](auto& l) { return l.first.starts_with("nsc_stars"); });
				std::ranges::copy_if(ours->anims, std::back_inserter(inst->anims), [](auto& a) { return a.isTwinkle; });
				fresh.push_back(std::move(off));
			}
		}

		{
			std::unique_lock l(mtx);
			skies.swap(fresh);
		}
		logger::info("sky library: {} skies", skies.size());
		for (auto& s : skies) {
			logger::info("  [{}] {} (pack {}, {} layers)", s.id, s.name, s.pack, s.layers.size());
		}
	}

	const SkyDef* SkyLibrary::Find(std::string_view a_id) const
	{
		for (auto& s : skies) {
			if (s.id == a_id) {
				return &s;
			}
		}
		return nullptr;
	}

	std::pair<std::string, std::string> SkyLibrary::IdNameAt(std::size_t a_index) const
	{
		std::shared_lock l(mtx);
		return a_index < skies.size() ? std::pair{ skies[a_index].id, skies[a_index].name } : std::pair<std::string, std::string>{};
	}

	std::string SkyLibrary::PackOf(std::string_view a_id) const
	{
		std::shared_lock l(mtx);
		auto s = Find(a_id);
		return s ? s->pack : std::string{};
	}

	std::size_t SkyLibrary::Count() const
	{
		std::shared_lock l(mtx);
		return skies.size();
	}
}
