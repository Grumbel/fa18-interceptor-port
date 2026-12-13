// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "native/terrain.hpp"
#include "render/display_list.hpp"

#include <iosfwd>

namespace render {

// Simulation fields only. Position is absolute, in world units.
struct ObjectSample {
  int slot, model;
  int32_t x, y, z;
  int16_t pitch, heading, bank;
  uint32_t animation = 0;
};

struct FlightSample {
  uint64_t frame;
  int32_t x, y, z;
  int16_t pitch, heading, bank;
  int seat;
  std::vector<ObjectSample> objects{};
  int player_slot = -1, player_model = 0;
  uint32_t phase = 0, player_animation = 0;
};

MovingObject object_pose(const ObjectSample& a, const std::vector<ObjectSample>& other, double t);
void write_sample(std::ostream& out, const FlightSample& sample);
bool sample_flight(std::istream& in, double frame, Frame& out, bool chase = false);
bool write_terrain(std::ostream& out, const terrain::Terrain& terrain);
bool read_terrain(std::istream& in, terrain::Terrain& terrain);

}  // namespace render
