// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <vector>

namespace render {

// The low-altitude ground texture at $3c1bc repeats around the nearest
// 2048-unit grid intersection. Each band has its own point density.
struct GroundDetail {
  struct Mark {
    int16_t x, z, kind;
    bool valid() const {
      return kind == 1 || kind == 2 || kind == -12 || kind == -16 || kind == -20;
    }
  };
  struct Band {
    int radius = 0;
    std::vector<Mark> marks;
  };
  std::array<Band, 3> bands;
  std::array<uint8_t, 1024> distance{};
  std::array<std::array<int16_t, 6>, 6> corners{};

  bool empty() const { return bands[0].marks.empty(); }

  bool read(std::istream& in) {
    for (auto& d : distance) {
      char c;
      if (!(in >> c) || c < '1' || c > '9') return false;
      d = uint8_t(c - '0');
    }
    for (auto& tri : corners)
      for (auto& c : tri)
        if (!(in >> c)) return false;
    for (auto& band : bands) {
      int n;
      if (!(in >> n >> band.radius) || n < 1 || n > 128 || band.radius < 1 || band.radius > 9)
        return false;
      band.marks.resize(size_t(n));
      for (auto& m : band.marks) {
        if (!(in >> m.x >> m.z >> m.kind) || !m.valid()) return false;
      }
    }
    return true;
  }

  void write(std::ostream& out) const {
    if (empty()) return;
    out << "detail\n";
    for (size_t i = 0; i < distance.size(); ++i) {
      out << int(distance[i]);
      if (i % 32 == 31) out << '\n';
    }
    for (const auto& tri : corners) {
      for (size_t i = 0; i < tri.size(); ++i) out << (i ? " " : "") << tri[i];
      out << '\n';
    }
    for (const auto& band : bands) {
      out << band.marks.size() << ' ' << band.radius << '\n';
      for (const auto& m : band.marks) out << m.x << ' ' << m.z << ' ' << m.kind << '\n';
    }
  }

  // Positions relative to the camera in world units. Use the original
  // integer bins for selection, retaining sub-unit motion for projection.
  void visit(double x, double y, double z, int ceiling, auto point, auto triangle) const {
    const double height = std::ceil(y / 256);
    if (empty() || height > ceiling) return;
    const bool near = height <= 128;
    const Band& band = bands[near ? 0 : height <= 224 ? 1 : 2];
    auto origin = [](double coord) {
      return std::floor((std::ceil(coord / 256) + 1024) / 2048) * 2048;
    };
    const double dx = origin(x) - x / 256, dz = origin(z) - z / 256;
    for (const auto& m : band.marks) {
      const double u = dx + m.x, v = dz + m.z;
      const int i = int(std::abs(std::floor(u))) / 256;
      const int j = int(std::abs(std::floor(v))) / 256;
      if (i >= 32 || j >= 32) continue;
      const int d = distance[size_t(32 * j + i)];
      if (d > band.radius) continue;
      if (m.kind < 0 && height <= 512 && d == 1) {
        // Negative kinds are frame offsets -12, -16 and -20. Each
        // selects two successive triangles, regular then near scale.
        const auto& tri = corners[size_t((-m.kind - 12) / 2 + int(near))];
        triangle(u * 256, v * 256, tri, near ? 32 : 256);
      } else {
        point(u * 256, v * 256, m.kind == 1 || m.kind == -12 ? 1 : 2);
      }
    }
  }
};

}  // namespace render
