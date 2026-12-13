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

enum class Layer { Ground, Road, Pavement, Markings, Structure };

inline Layer layer_for(int type) {
  if ((type >= 20 && type <= 26) || (type >= 82 && type <= 85)) return Layer::Ground;
  if (type == 89 || type == 90 || (type >= 93 && type <= 116)) return Layer::Road;
  switch (type) {
    case 30: case 56: case 57: case 79: return Layer::Pavement;
    case 27: case 28: case 29: case 31: case 43: case 44: case 50:
    case 52: case 53: case 54: case 55: case 58: case 59:
    case 60: case 61: case 62: case 63: case 64: case 65:
    case 66: case 67: case 68: case 69: case 77: case 78:
    case 80: case 81: return Layer::Markings;
    default: return Layer::Structure;
  }
}

// Horizontal positions in world-file units. Dimensions in metres.
struct Placement {
  double x, z, width, length, height, yaw;
  int wall, side, roof;
  int type = 0;  // 0 for a box, otherwise a static object table index
};

inline bool load_placements(const std::string& path, std::vector<Placement>& out, std::string& err) {
  std::ifstream file(path);
  std::vector<Placement> parsed;
  std::string line;
  int number = 0;
  while (std::getline(file, line)) {
    ++number;
    std::istringstream row(line.substr(0, line.find('#')));
    if ((row >> std::ws).eof()) continue;
    Placement b{};
    std::string extra;
    auto pen = [](int i) { return i >= 0 && i < 16; };
    auto size = [](double d) { return d > 0 && d <= 10000; };
    bool valid;
    if (row.peek() == 'm') {
      std::string keyword;
      valid = (row >> keyword >> b.type >> b.x >> b.z >> b.yaw) &&
              keyword == "model" && b.type >= 17 && b.type <= 117;
    } else {
      valid = (row >> b.x >> b.z >> b.width >> b.length >> b.height >> b.yaw
                   >> b.wall >> b.side >> b.roof) &&
              size(b.width) && size(b.length) && size(b.height) &&
              pen(b.wall) && pen(b.side) && pen(b.roof);
    }
    if (!valid || (row >> extra) ||
        !(b.x >= 0 && b.x < 2097152 && b.z >= 0 && b.z < 2097152) ||
        !(std::abs(b.yaw) <= 360)) {
      err = path + ":" + std::to_string(number) + ": invalid scenery placement";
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
