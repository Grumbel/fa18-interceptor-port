// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "native/game_state.hpp"
#include "render/flight.hpp"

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

inline std::vector<ObjectSample> sample_objects(const gamestate::GameState& state,
                                                const gamestate::Reader& read,
                                                bool show_player) {
  std::vector<ObjectSample> objects;
  for (const auto& o : state.scenario) {
    if ((o.flags0 & 0x8040) != 0x40 || (!show_player && o.index == state.player)) continue;
    if (const int model = scenario_model(o, read))
      objects.push_back({o.index, model, o.pos.x, o.pos.y, o.pos.z, o.pitch, o.heading, o.bank});
  }
  return objects;
}

}  // namespace render
