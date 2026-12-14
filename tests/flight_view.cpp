// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/cockpit_light.hpp"
#include "render/flight.hpp"
#include "render/free_camera.hpp"
#include "render/ground_detail.hpp"

#include <cmath>
#include <iostream>
#include <sstream>

int main() {
  using namespace render;
  // Mirror the light across the seat. The sill shadow must follow it.
  const CockpitLight left{.6f, .8f, 0}, right{-.6f, .8f, 0}, inverted{0, -1, 0};
  if (left.sunlight(.85f, .3f) != 0 || left.sunlight(-.85f, .3f) <= .3f ||
      left.sunlight(-.85f, .3f) != right.sunlight(.85f, .3f) ||
      left.sunlight(0, .01f) >= left.sunlight(0, .3f) ||
      inverted.sunlight(0, -.05f) != 0 || inverted.sunlight(0, .3f) != 0) return 1;

  std::ostringstream log;
  log << "fa18-flight 4\n";
  write_sample(log, {10, 100, 200, 300, 0, 28720, 0, 17,
                     {{3, -7, 100, 200, 300, 0, 28720, 0, 0xe0}, {4, -2, 20, 0, 0, 0, 0, 0}}, -1, 0, 9});
  write_sample(log, {14, 108, 204, 312, 0, 80, 0, 17,
                     {{4, -3, 500, 0, 0, 0, 0, 0}, {3, -7, 200, 300, 400, 0, 80, 0}}});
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

  if (frame.objects.size() != 2 || frame.phase != 9 || frame.objects[0].animation != 0xe0 || frame.objects[0].x != 150 ||
      std::abs(frame.objects[0].axes[8] - 1) > 1e-6 ||
      frame.objects[1].model != -2 || frame.objects[1].x != 20 ||
      !sample(14) || frame.objects[0].model != -3 || !sample(18) || !frame.objects.empty()) return 1;
  for (const char* row : {"17", "1 0 -17 0 0 0 0 0 0", "2 1 -1 0 0 0 0 0 0 1 -2 0 0 0 0 0 0"}) {
    std::istringstream invalid(std::string("fa18-flight 2\n1 0 0 0 0 0 0 17 ") + row);
    if (sample_flight(invalid, 1, frame)) return 1;
  }

  std::istringstream chase("fa18-flight 3\n1 0 0 0 0 0 0 17 0 -5 0\n3 0 0 200 0 0 0 17 0 -5 0");
  if (!sample_flight(chase, 2, frame, true) || !eye.external || frame.objects.size() != 1 ||
      frame.objects[0].model != -5 || frame.objects[0].z != 100 ||
      std::abs(eye.y / kUnitsPerMetre - 9) > 1e-5 ||
      std::abs((eye.z - 100) / kUnitsPerMetre + 42) > 1e-5) return 1;
  std::istringstream duplicate("fa18-flight 3\n1 0 0 0 0 0 0 17 0 -5 1 0 -7 0 0 0 0 0 0");
  if (sample_flight(duplicate, 1, frame)) return 1;

  // Positive camera X points left. A right turn followed by forward
  // motion therefore decreases world X. Diagonal speed stays constant.
  Camera start;
  start.y = 100 * kUnitsPerMetre;
  FreeCamera spectator(start);
  spectator.look(7200, 0);
  spectator.move(1, 0, 0, 50);
  if (std::abs(spectator.eye.x / kUnitsPerMetre + 50) > 1e-4 ||
      std::abs(spectator.eye.z) > 1e-4) return 1;
  spectator.move(0, 1, 1, 20);
  if (std::abs(std::hypot(spectator.eye.y - start.y, spectator.eye.z) / kUnitsPerMetre - 20) > 1e-4)
    return 1;
  spectator.look(0, 14400);
  spectator.move(1, 0, 0, 200);
  if (spectator.eye.y != kUnitsPerMetre || spectator.eye.rot[7] > -0.99f) return 1;

  // The same patch repeats at the next grid origin. It changes shape
  // at altitude 128, becomes a dot above 512 and vanishes at the ceiling.
  GroundDetail detail;
  detail.distance.fill(1);
  for (auto& band : detail.bands) {
    band.radius = 2;
    band.marks.push_back({100, 100, -16});
  }
  std::stringstream encoded;
  detail.write(encoded);
  std::string tag;
  GroundDetail decoded;
  if (!(encoded >> tag) || tag != "detail" || !decoded.read(encoded)) return 1;
  auto mark = [&](int height) {
    int result = 0;
    decoded.visit(2048 * 256 + 0.5, height * 256, 0, 2048,
                  [&](double, double, int width) { result = width; },
                  [&](double x, double, const auto& corners, int scale) {
                    if (x == 25599.5 && &corners == &decoded.corners[height <= 128 ? 3 : 2])
                      result = scale;
                  });
    return result;
  };
  if (mark(128) != 32 || mark(129) != 256 || mark(512) != 256 ||
      mark(513) != 2 || mark(2048) != 2 || mark(2049) != 0) return 1;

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
