// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/flight.hpp"

#include <cmath>
#include <iostream>
#include <sstream>

int main() {
  using namespace render;
  std::ostringstream log;
  log << "fa18-flight 1\n";
  write_sample(log, {10, 100, 200, 300, 0, 28720, 0, 17});
  write_sample(log, {14, 108, 204, 312, 0, 80, 0, 17});
  write_sample(log, {18, 108, 204, 312, 0, 80, 0, 48});
  Frame frame;
  const auto& eye = frame.camera;
  auto sample = [&](double f) {
    std::istringstream input(log.str());
    return sample_flight(input, f, frame);
  };
  if (sample(9) || sample(19) || sample(16) || !sample(10) || !sample(18)) return 1;
  // The shorter arc from 359 to 1 degrees passes through north.
  if (!sample(12) || frame.game_frame != 14 || std::abs(eye.x - 104) > 1e-6 || std::abs(eye.y - 1482) > 1e-6 ||
      std::abs(eye.z - 5426) > 1e-6 || std::abs(eye.rot[8] - 1) > 1e-6) return 1;

  terrain::Terrain source, loaded;
  source.far[2][4].polys.push_back({{{-100, 8}, {20, 8}, {20, -7}}});
  source.near[31][3].polys.push_back({{{1, 2}, {3, 4}, {5, 6}}});
  std::stringstream map;
  if (!write_terrain(map, source) || !read_terrain(map, loaded)) return 1;
  auto same = [](const terrain::Tile& a, const terrain::Tile& b) {
    return b.polys.size() == 1 && a.polys.front().v == b.polys.front().v;
  };
  if (!same(source.far[2][4], loaded.far[2][4]) || !same(source.near[31][3], loaded.near[31][3]))
    return 1;
  for (const char* row : {"N 32 0 3 1 2 3 4 5 6\nend", "F 0 0 3 1 2 3 4 5", "N 1 1 99999"}) {
    terrain::Terrain invalid;
    std::istringstream input(std::string("fa18-terrain 1\n") + row);
    if (read_terrain(input, invalid)) return 1;
  }
  std::cout << "PASS\n";
}
