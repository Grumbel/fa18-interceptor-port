// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <fstream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace render {

// Horizontal positions in world-file units. Dimensions in metres.
struct Building {
  double x, z, width, length, height, yaw;
  int wall, side, roof;
};

inline bool load_buildings(const std::string& path, std::vector<Building>& out, std::string& err) {
  std::ifstream file(path);
  std::vector<Building> parsed;
  std::string line;
  int number = 0;
  while (std::getline(file, line)) {
    ++number;
    std::istringstream row(line.substr(0, line.find('#')));
    if ((row >> std::ws).eof()) continue;
    Building b{};
    std::string extra;
    auto pen = [](int i) { return i >= 0 && i < 16; };
    auto size = [](double d) { return d > 0 && d <= 10000; };
    if (!(row >> b.x >> b.z >> b.width >> b.length >> b.height >> b.yaw
              >> b.wall >> b.side >> b.roof) || (row >> extra) ||
        !(b.x >= 0 && b.x < 2097152 && b.z >= 0 && b.z < 2097152) ||
        !size(b.width) || !size(b.length) || !size(b.height) ||
        !(std::abs(b.yaw) <= 360) || !pen(b.wall) || !pen(b.side) || !pen(b.roof)) {
      err = path + ":" + std::to_string(number) + ": invalid building";
      return false;
    }
    b.yaw *= std::numbers::pi / 180;
    parsed.push_back(b);
  }
  if (!file.eof() || file.bad()) {
    err = "cannot read " + path;
    return false;
  }
  out = std::move(parsed);
  return true;
}

}  // namespace render
