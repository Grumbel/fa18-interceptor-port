// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstdint>

namespace animation {

// Discrete inputs to the polygon-list interpreter. Only fields read along
// a path participate in its condition. Facing is evaluated per instance.
enum Field : uint32_t {
  Damage = 0x0f, Gear = 0x70, Burner = 0x80, Phase = 0xf00,
  Hook = 0x7000, Back = 0x8000, Sequence = 0x70000
};

struct Condition {
  uint32_t mask = 0, value = 0;
  // Plane through the three inputs of $32b24, in local mesh coordinates.
  std::array<double, 4> plane{};
  auto operator<=>(const Condition&) const = default;

  bool visible(uint32_t state, double x, double y, double z) const {
    if ((mask & Back) && plane[0]*x + plane[1]*y + plane[2]*z <= plane[3]) state |= Back;
    return (state & mask) == value;
  }
};

}  // namespace animation
