// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/flight.hpp"
#include "render/rotation.hpp"

#include <cmath>
#include <istream>
#include <ostream>
#include <string>

namespace render {

void write_sample(std::ostream& out, const FlightSample& s) {
  out << s.frame << ' ' << s.x << ' ' << s.y << ' ' << s.z << ' '
      << s.pitch << ' ' << s.heading << ' ' << s.bank << ' ' << s.seat << '\n';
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

bool sample_flight(std::istream& in, double frame, Frame& out) {
  std::string header;
  if (!std::getline(in, header) || header != "fa18-flight 1" || !std::isfinite(frame)) return false;
  FlightSample a{}, b{};
  bool first = true;
  while (in >> std::ws) {
    if (in.peek() == '-' ||
        !(in >> b.frame >> b.x >> b.y >> b.z >> b.pitch >> b.heading >> b.bank >> b.seat))
      return false;
    if (b.seat < 0 || b.seat > 255 || (!first && b.frame <= a.frame)) return false;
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
      out.camera = forward_view(a, b, t);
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
