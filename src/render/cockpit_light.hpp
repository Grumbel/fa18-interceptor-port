// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include <algorithm>
#include <cmath>

namespace render {

// Approximate relief for the flat cockpit art. Dimensions are fractions of
// the panel half-width. Seat axes point left, up and forward.
struct CockpitLight {
  float left, up, forward;

  static float visibility(float clearance) {
    // A soft edge keeps the shadow continuous across low-resolution rows.
    const float t = std::clamp(.5f + clearance * 8.f, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
  }

  float sunlight(float x, float depth) const {
    // Project the ray to the height of the side sills. Test the opening
    // without dividing by elevation, including in an inverted attitude.
    const float side = up - std::abs(x * up + (depth + .12f) * left);
    const float sky = visibility(up - .06f) * visibility(side);
    if (depth < 0.f) return sky * std::max(0.f, up); // upper glare shield

    // The face slopes back towards the pilot at the bottom, and the
    // outer instruments turn inwards. Trace past the overhanging lip.
    const float facing = .38f * up - forward;
    const float lip = depth * facing - .055f * up;
    const float diffuse = std::clamp((facing - .42f * x * left) * .9f, 0.f, 1.f);
    return sky * visibility(lip) * diffuse;
  }

  uint32_t shade(uint32_t colour, int column, int row, int panel_top) const {
    // Neutral paint only. Preserve luminous readouts, warning lights,
    // the attitude indicator and black instrument recesses.
    const unsigned grey = colour & 255;
    if (!grey || (colour & 0xffffff) != grey * 0x010101u) return colour;
    const float x = (159.5f - float(column)) / 160.f;
    const float depth = (float(row - panel_top) + .5f) / 135.f;
    const float sun = sunlight(x, depth);
    auto channel = [grey, sun](float ambient, float direct) {
      return uint32_t(std::min(255.f, float(grey) * (ambient + direct * sun) + .5f));
    };
    return (colour & 0xff000000u) | (channel(.71f, .86f) << 16) |
           (channel(.77f, .70f) << 8) | channel(.86f, .46f);
  }
};

} // namespace render
