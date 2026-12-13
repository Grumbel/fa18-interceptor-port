// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/gl_scene.hpp"
#include "render/buildings.hpp"
#include "native/mesh_viewer.hpp"
#include "native/world.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <tuple>

namespace render {

bool GlScene::load_scenery(const std::string& path, const std::vector<uint8_t>& exe,
                            const world::World* map, bool include_buildings, bool haze,
                            std::string& err) {
  std::vector<Placement> placements;
  if (!path.empty() && !render::load_placements(path, placements, err)) return false;
  std::array<bool, 128> mapped{};
  if (map) {
    // The near and far maps describe the same bridge sections, with
    // slightly different rounded origins. Prefer the near placements.
    std::set<std::tuple<int, int32_t, int32_t>> seen;
    std::vector<std::tuple<int, int32_t, int32_t>> near_spans;
    for (int i = 0; i < world::kMaps; ++i) {
      for (const auto& cell : map->maps[i].cells) {
        for (const auto& obj : cell.objects) {
          const int t = obj.type;
          const bool building = (t >= 45 && t <= 48) || t == 73 || t == 74 ||
                                t == 86 || t == 87 || t == 91 || t == 92;
          const bool bridge = t == 32 || t == 33;
          const bool other_span = t >= 34 && t <= 41;
          const bool hill = t == 42 || t == 70 || t == 88;
          if (!bridge && !other_span && !hill && !(building && include_buildings) &&
              layer_for(t) == Layer::Structure)
            continue;
          int32_t x, z;
          world::object_units(world::MapId(i), cell, obj, x, z);
          if (bridge) {
            if (i == world::Near) {
              near_spans.emplace_back(t, x, z);
            } else {
              // Type 33's far origin differs by 64 map units. Keep
              // unrelated placements of the same type in edited maps.
              bool duplicate = false;
              for (auto [type, nx, nz] : near_spans)
                if (type == t && std::abs(nx - x) <= 64 && std::abs(nz - z) <= 64)
                  duplicate = true;
              if (duplicate) continue;
            }
          }
          if (!seen.emplace(t, x, z).second) continue;
          Placement b{};
          b.type = t;
          b.x = x;
          b.z = z;
          placements.push_back(b);
          mapped[size_t(t)] = true;
        }
      }
    }
    std::fprintf(stderr, "scenery: %zu mapped scenery objects, haze %s\n", seen.size(), haze ? "on" : "off");
  }
  std::vector<mesh_viewer::Model> models;
  if (std::any_of(placements.begin(), placements.end(), [](const Placement& b) { return b.type != 0; }))
    models = mesh_viewer::load_models(exe);
  return set_scenery(std::move(placements), mapped, models, haze, err);
}

}  // namespace render
