// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "model_animation.hpp"
#include "native/game_state.hpp"
#include "render/flight.hpp"

#include <algorithm>

namespace render {

// The mission installs a template into each live type slot. The player's
// draw routine can change, so match the model and LOD pointers instead.
inline int scenario_model(const gamestate::Scenario& o, const gamestate::Reader& read) {
  for (int i = 0; i < 16; ++i) {
    const uint32_t entry = 0x35f54 + 20u * uint32_t(i);
    if (o.model_base == read(entry + 4, 4) && o.lod_list == read(entry + 8, 4))
      return -(i + 1);
  }
  return 0;
}

inline uint32_t model_state(const gamestate::Scenario& o, const gamestate::Reader& read) {
  const uint32_t record = 0x5b47c + 512u * uint32_t(o.index);
  const uint32_t parts = read(record + 124, 1);
  const uint32_t damage = parts & 15;
  const uint32_t gear = std::min(parts & 0x70, 0x60u);
  const int timer = int16_t(read(record + 76, 2));
  // Draw entries $36a26 and $36ac6 use the same countdown bands.
  uint32_t sequence = timer >= 5 ? 0 : timer >= 3 ? 1 : timer >= 1 ? 2 : timer < 0 ? 4 : 3;
  if (!timer && damage && read(0x36094 + 20u * uint32_t(o.index), 4) == 0x36ac6) sequence = 5;
  return (damage <= 6 ? damage : 0) | gear | ((o.flags2 & 8) ? animation::Burner : 0u) |
         (std::min(read(0x5ab3f, 1) & 127, 5u) << 12) | (sequence << 16);
}

inline std::vector<ObjectSample> sample_objects(const gamestate::GameState& state,
                                                const gamestate::Reader& read,
                                                bool show_player) {
  std::vector<ObjectSample> objects;
  for (const auto& o : state.scenario) {
    if ((o.flags0 & 0x8040) != 0x40 || (!show_player && o.index == state.player)) continue;
    if (const int model = scenario_model(o, read))
      objects.push_back({o.index, model, o.pos.x, o.pos.y, o.pos.z, o.pitch, o.heading, o.bank, model_state(o, read)});
  }
  return objects;
}

}  // namespace render
