// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/flight.hpp"
#include "render/rotation.hpp"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

namespace render {

void write_sample(std::ostream& out, const FlightSample& s) {
  out << s.frame << ' ' << s.x << ' ' << s.y << ' ' << s.z << ' '
      << s.pitch << ' ' << s.heading << ' ' << s.bank << ' ' << s.seat << ' '
      << s.player_slot << ' ' << s.player_model << ' ' << s.objects.size();
  for (const auto& o : s.objects)
    out << ' ' << o.slot << ' ' << o.model << ' ' << o.x << ' ' << o.y << ' ' << o.z
        << ' ' << o.pitch << ' ' << o.heading << ' ' << o.bank;
  out << ' ' << s.phase << ' ' << s.player_animation;
  for (const auto& o : s.objects) out << ' ' << o.animation;
  out << '\n';
}

MovingObject object_pose(const ObjectSample& a, const std::vector<ObjectSample>& other, double t) {
  // Slot reuse and teleports are discontinuities.
  const auto match = std::find_if(other.begin(), other.end(), [&](const auto& n) {
    return a.slot == n.slot && a.model == n.model &&
           std::abs(double(a.x) - n.x) <= 1048576 && std::abs(double(a.y) - n.y) <= 1048576 &&
           std::abs(double(a.z) - n.z) <= 1048576;
  });
  const auto& b = match == other.end() ? a : *match;
  const auto rot = rotation::slerp(rotation::three_angles(a.pitch, a.heading, a.bank),
                                   rotation::three_angles(b.pitch, b.heading, b.bank), t);
  MovingObject o{a.slot, a.model, std::lerp(double(a.x), double(b.x), t),
                 std::lerp(double(a.y), double(b.y), t), std::lerp(double(a.z), double(b.z), t), {}};
  std::copy_n(rot.m, 9, o.axes.begin());
  o.animation = a.animation;
  return o;
}

namespace {
Camera forward_view(const FlightSample& a, const FlightSample& b, double t) {
  const auto rot = rotation::slerp(rotation::three_angles(a.pitch, a.heading, a.bank),
                                   rotation::three_angles(b.pitch, b.heading, b.bank), t);
  // The seat offset is in aircraft coordinates, in units of 256.
  // Rows of the world-to-view rotation are the aircraft axes in world space.
  const double up = 256.0 * (a.seat == 48 ? 1 : a.seat == 17 ? 5 : 4);
  const double forward = 256.0 * (a.seat == 48 ? -5 : a.seat == 17 ? 20 : 18);
  auto offset = [&](int axis) { return up * rot.m[3 + axis] + forward * rot.m[6 + axis]; };
  Camera eye;
  eye.x = std::lerp(double(a.x), double(b.x), t) + offset(0);
  eye.y = std::lerp(double(a.y), double(b.y), t) + offset(1);
  eye.z = std::lerp(double(a.z), double(b.z), t) + offset(2);
  for (size_t i = 0; i < 9; ++i) eye.rot[i] = float(rot.m[i]);
  eye.scale = {168.f / 256, 252.f / 256, 128.f / 256};
  return eye;
}
}  // namespace

bool sample_flight(std::istream& in, double frame, Frame& out, bool chase) {
  std::string header;
  if (!std::getline(in, header) || !std::isfinite(frame)) return false;
  const int version = header == "fa18-flight 1" ? 1 : header == "fa18-flight 2" ? 2 :
                      header == "fa18-flight 3" ? 3 : header == "fa18-flight 4" ? 4 : 0;
  if (!version || (chase && version < 3)) return false;
  FlightSample a{}, b{};
  bool first = true;
  while (in >> std::ws) {
    if (in.peek() == '-' ||
        !(in >> b.frame >> b.x >> b.y >> b.z >> b.pitch >> b.heading >> b.bank >> b.seat))
      return false;
    if (b.seat < 0 || b.seat > 255 || (!first && b.frame <= a.frame)) return false;
    if (version >= 3) {
      if (!(in >> b.player_slot >> b.player_model) || b.player_slot < -1 || b.player_slot >= 16 ||
          b.player_model > 0 || b.player_model < -16 || (b.player_slot < 0 && b.player_model))
        return false;
    }
    if (version >= 2) {
      int count;
      if (!(in >> count) || count < 0 || count > 16) return false;
      std::array<bool, 16> seen{};
      if (b.player_slot >= 0) seen[size_t(b.player_slot)] = true;
      b.objects.resize(size_t(count));
      for (auto& o : b.objects) {
        if (!(in >> o.slot >> o.model >> o.x >> o.y >> o.z >> o.pitch >> o.heading >> o.bank) ||
            o.slot < 0 || o.slot >= 16 || seen[size_t(o.slot)] || o.model >= 0 || o.model < -16)
          return false;
        seen[size_t(o.slot)] = true;
      }
    }
    if (version >= 4) {
      auto state = [&](uint32_t& v) { return (in >> v) && !(v & ~0x770ffu); };
      if (!(in >> b.phase) || b.phase > 15 || !state(b.player_animation)) return false;
      for (auto& o : b.objects) if (!state(o.animation)) return false;
    }
    if (double(b.frame) >= frame) {
      double t = 0;
      if (double(b.frame) == frame) {
        a = b;
      } else {
        if (first || a.seat != b.seat) return false;
        t = (frame - double(a.frame)) / double(b.frame - a.frame);
      }
      out = Frame{};
      out.game_frame = b.frame;
      out.phase = a.phase;
      out.camera = forward_view(a, b, t);
      for (const auto& o : a.objects) out.objects.push_back(object_pose(o, b.objects, t));
      if (chase) {
        if (!a.player_model || a.player_model != b.player_model || a.player_slot != b.player_slot)
          return false;
        auto& eye = out.camera;
        MovingObject player{a.player_slot, a.player_model,
                            std::lerp(double(a.x), double(b.x), t), std::lerp(double(a.y), double(b.y), t),
                            std::lerp(double(a.z), double(b.z), t), {}};
        std::copy(eye.rot.begin(), eye.rot.end(), player.axes.begin());
        player.animation = a.player_animation;
        out.objects.push_back(player);
        // Keep the debug camera in the aircraft frame through rolls.
        auto offset = [&](size_t i) {
          return kUnitsPerMetre * (9 * player.axes[i + 3] - 42 * player.axes[i + 6]);
        };
        eye.x = player.x + offset(0);
        eye.y = player.y + offset(1);
        eye.z = player.z + offset(2);
        eye.external = true;
        const double distance = std::hypot(42., 9.);
        for (size_t i = 0; i < 3; ++i) {
          const double up = player.axes[i + 3], forward = player.axes[i + 6];
          eye.rot[i + 3] = float((42 * up + 9 * forward) / distance);
          eye.rot[i + 6] = float((42 * forward - 9 * up) / distance);
        }
      }
      return true;
    }
    a = b;
    first = false;
  }
  return false;
}

// Only full-detail water polygons are needed. Keep tile identity so the
// backend can choose between the overlapping far and near grids.
bool write_terrain(std::ostream& out, const terrain::Terrain& terrain) {
  out << "fa18-terrain 1\n";
  auto grid = [&](char id, const auto& tiles, int n) {
    for (int r = 0; r < n; ++r)
      for (int c = 0; c < n; ++c)
        for (const auto& poly : tiles[r][c].polys) {
          out << id << ' ' << r << ' ' << c << ' ' << poly.v.size();
          for (auto [x, z] : poly.v) out << ' ' << x << ' ' << z;
          out << '\n';
        }
  };
  grid('N', terrain.near, 32);
  grid('F', terrain.far, 8);
  return bool(out << "end\n");
}

bool read_terrain(std::istream& in, terrain::Terrain& terrain) {
  std::string token;
  if (!std::getline(in, token) || token != "fa18-terrain 1") return false;
  size_t count = 0;
  while (in >> token) {
    if (token == "end") return count > 0 && (in >> std::ws).eof();
    const int size = token == "N" ? 32 : token == "F" ? 8 : 0;
    int r, c, n;
    if (!(in >> r >> c >> n) || r < 0 || r >= size || c < 0 || c >= size || n < 3 || n > 18)
      return false;
    auto& tile = size == 32 ? terrain.near[r][c] : terrain.far[r][c];
    if (tile.polys.size() >= 256) return false;
    auto& poly = tile.polys.emplace_back();
    for (int i = 0; i < n; ++i) {
      int64_t x, z;
      if (!(in >> x >> z)) return false;
      poly.v.emplace_back(x, z);
    }
    ++count;
  }
  return false;
}

}  // namespace render
