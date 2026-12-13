// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/gl_scene.hpp"
#include "render/ground_detail.hpp"
#include "render/buildings.hpp"
#include "native/mesh_viewer.hpp"
#include "native/world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <tuple>

namespace render {

namespace {

// Startup $397e8 fills three empty vertices per segment. The distant
// draw list also exposes each endpoint pair as a pen-7 line.
void build_roads(mesh_viewer::Lod& lod) {
  using mesh_viewer::Prim;
  std::vector<Prim> surfaces;
  for (const auto& line : lod.prims) {
    if (line.kind != Prim::Line || line.colour != 7 || line.v.size() != 2) continue;
    const auto a = line.v[0], b = line.v[1];
    const int dx = b.x - a.x, dz = b.z - a.z;
    const int major = std::max(std::abs(dx), std::abs(dz));
    if (!major) continue;

    // $308cc with zero vertical component. Recreate the rounded Q14
    // length table at $30930 and the scale precision chosen by $39cb6.
    const int ratio = 256 * std::min(std::abs(dx), std::abs(dz)) / major;
    const int length = major * int(std::lround(64 * std::hypot(256, ratio))) >> 14;
    int numerator = 46, shift = 8;
    while (numerator <= length) {
      numerator *= 4;
      shift += 2;
    }
    const int scale = numerator * 256 / length;
    const int x = dx * scale >> shift, z = dz * scale >> shift;
    // The skew extends each end past the centreline to overlap joins.
    const int ux = (-88*x + 241*z) >> 8, uz = (-241*x - 88*z) >> 8;
    const int vx = (-88*x - 241*z) >> 8, vz = (241*x - 88*z) >> 8;
    surfaces.push_back({Prim::Poly, 8, 8, 0,
                        {{a.x + ux, 0, a.z + uz}, {a.x + vx, 0, a.z + vz},
                         {b.x - ux, 0, b.z - uz}, {b.x - vx, 0, b.z - vz}}});
  }
  auto next = surfaces.begin();
  for (auto& p : lod.prims) {
    if (next != surfaces.end() && p.kind == Prim::Poly && p.mask == 8 &&
        std::all_of(p.v.begin(), p.v.end(), [](const auto& v) { return !v.x && !v.z; }))
      p = std::move(*next++);
  }
}

}  // namespace

bool GlScene::load_ground_detail(const std::function<uint16_t(uint32_t)>& word) {
  GroundDetail detail;
  for (uint32_t i = 0; i < detail.distance.size(); i += 2) {
    const auto pair = word(0x3c510 + i);
    detail.distance[i] = uint8_t(pair >> 8);
    detail.distance[i + 1] = uint8_t(pair);
  }
  for (auto d : detail.distance)
    if (d < 1 || d > 9) return false;
  uint32_t at = 0x3cebc;
  auto next = [&]() {
    const auto value = int16_t(word(at));
    at += 2;
    return value;
  };
  for (auto& tri : detail.corners)
    for (auto& c : tri) c = next();
  at = 0x3c910;
  for (auto& band : detail.bands) {
    const int count = next();
    band.radius = next();
    if (count < 1 || count > 128 || band.radius < 1 || band.radius > 9) return false;
    for (int i = 0; i < count; ++i) {
      GroundDetail::Mark mark{next(), next(), next()};
      if (!mark.valid()) return false;
      band.marks.push_back(mark);
    }
  }
  if (at != 0x3cebc) return false;
  set_ground_detail(std::move(detail));
  return true;
}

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
          const bool bridge = t == 32 || t == 33 || t == 117;
          if (t < 20 || t > 117 || t == 22 || (building && !include_buildings)) continue;
          int32_t x, z;
          world::object_units(world::MapId(i), cell, obj, x, z);
          if (bridge) {
            if (i == world::Near) {
              near_spans.emplace_back(t, x, z);
            } else {
              // The far ramp (117) is rounded to a coarser grid. Keep
              // unrelated placements of the same type in edited maps.
              const int tolerance = t == 117 ? 256 : 64;
              bool duplicate = false;
              for (auto [type, nx, nz] : near_spans)
                if (type == t && std::abs(nx - x) <= tolerance && std::abs(nz - z) <= tolerance)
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
    models = mesh_viewer::load_models(exe, true);
  for (auto& model : models)
    if (!model.lods.empty() && layer_for(model.types.front()) == Layer::Road)
      build_roads(model.lods.front());
  return set_scenery(std::move(placements), mapped, models, haze, err);
}

}  // namespace render
