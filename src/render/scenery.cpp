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
namespace {

// Types 39-41 use $34b9e for the deck. The nearest model capture
// contains only the piers. The last two detail levels draw the same
// longitudinal edges separately ($34aa8 and $34a3c), with one segment
// per slope. Pair them in model coordinates before projecting anything.
bool add_bridge_deck(mesh_viewer::Model& model) {
  using mesh_viewer::Prim;
  using mesh_viewer::Vec3;
  auto& levels = model.lods;
  if (levels.size() < 3) return false;
  auto& near = levels.front();
  const auto& left = levels.back();
  const auto& right = levels[levels.size() - 2];
  if (left.scale_shift != near.scale_shift || right.scale_shift != near.scale_shift ||
      left.prims.empty() || right.prims.size() < left.prims.size()) return false;
  auto same = [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
  auto difference = [](Vec3 a, Vec3 b) { return Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; };
  std::vector<Prim> deck;
  for (size_t i = 0; i < left.prims.size(); ++i) {
    const auto& a = left.prims[i];
    const auto& b = right.prims[i];
    if (a.kind != Prim::Line || b.kind != Prim::Line || a.v.size() != 2 || b.v.size() != 2)
      return false;
    const Vec3 width = difference(b.v[0], a.v[0]);
    if (width.y || (!width.x && !width.z) || !same(width, difference(b.v[1], a.v[1])))
      return false;
    if (i && (!same(left.prims[i - 1].v[1], a.v[0]) || !same(right.prims[i - 1].v[1], b.v[0])))
      return false;
    Prim face;
    face.colour = 3;  // $8040, $0003 in each bridge list
    face.v = {a.v[0], b.v[0], b.v[1], a.v[1]};
    deck.push_back(std::move(face));
    deck.push_back(a);
    deck.push_back(b);
  }
  // Opposite facing lists repeat the same row of supports.
  std::set<std::tuple<int, int, int, int, int, int>> seen;
  for (const auto& pier : near.prims) {
    if (pier.kind != Prim::Line || pier.v.size() != 2) return false;
    const auto a = pier.v[0], b = pier.v[1];
    if (seen.emplace(a.x, a.y, a.z, b.x, b.y, b.z).second) deck.push_back(pier);
  }
  near.prims = std::move(deck);
  return true;
}

}  // namespace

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
          const bool low_bridge = t >= 39 && t <= 41;
          const bool hill = t == 42 || t == 70 || t == 88;
          if (!bridge && !low_bridge && !hill && !(building && include_buildings) &&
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
  for (auto& model : models) {
    for (int type : model.types) {
      if (type < 39 || type > 41) continue;
      if (std::none_of(placements.begin(), placements.end(),
                       [type](const Placement& b) { return b.type == type; })) continue;
      if (!add_bridge_deck(model)) {
        err = "inconsistent bridge edges for type " + std::to_string(type);
        return false;
      }
      break;
    }
  }
  return set_scenery(std::move(placements), mapped, models, haze, err);
}

}  // namespace render
