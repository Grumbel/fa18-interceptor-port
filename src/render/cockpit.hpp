// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <map>
#include <numbers>
#include <vector>

namespace render {

// Seat coordinates in metres, left/up/forward. Group opaque triangles by
// paint so the small details cost no extra draw calls.
struct Cockpit {
  struct Point {
    float x, y, z;
  };
  std::map<unsigned, std::vector<Point>> paint;

  void quad(unsigned colour, Point a, Point b, Point c, Point d) {
    auto& v = paint[colour];
    v.insert(v.end(), {a, b, c, a, c, d});
  }

  void box(unsigned colour, Point a, Point b) {
    const Point c{b.x, a.y, a.z}, d{a.x, a.y, b.z}, e{a.x, b.y, a.z};
    const Point f{b.x, b.y, a.z}, g{a.x, b.y, b.z}, h{b.x, a.y, b.z};
    quad(colour, e, f, b, g);
    quad(colour, a, c, h, d);
    const unsigned side = (colour & 0xfefefe) >> 1;
    quad(side, a, e, g, d);
    quad(side, c, f, b, h);
    quad(side, a, c, f, e);
    quad(side, d, h, b, g);
  }

  void build(float width, float bottom, float front) {
    paint.clear();
    constexpr unsigned rim = 0x38434b, panel = 0x202830, dark = 0x10151b;
    constexpr float rear = -.78f;
    // Footwell, instrument housing, aft bulkhead and seat.
    box(rim, {-.26f, -.71f, rear}, {.26f, -.42f, -.52f});
    box(panel, {-width, -1.1f, front}, {width, bottom * .48f, front + .12f});
    box(rim, {-width - .018f, bottom - .025f, front - .025f}, {width + .018f, bottom, front + .05f});
    box(rim, {-.56f, -1.1f, rear - .16f}, {.56f, -.29f, rear});
    box(0x515747, {-.24f, -.81f, -.38f}, {.24f, -.64f, .21f});
    box(0x40473c, {-.23f, -.68f, -.56f}, {.23f, -.15f, -.36f});
    box(panel, {-.115f, -.21f, -.62f}, {.115f, .03f, -.48f});
    // Stick and grip.
    box(rim, {-.02f, -1.f, .26f}, {.02f, -.51f, .3f});
    box(dark, {-.037f, -.53f, .24f}, {.037f, -.39f, .31f});
    box(0xba4428, {-.014f, -.39f, .25f}, {.014f, -.38f, .28f});
    for (float s : {-1.f, 1.f}) {
      const float x = s * .53f, w = s * width;
      quad(panel, {x, -1.1f, rear}, {x, -.29f, rear}, {w, bottom * .48f, front}, {w, -1.1f, front});
      quad(dark, {x, -1.f, rear}, {w, -1.f, front}, {0, -1.f, front}, {0, -1.f, rear});
      // Sill follows the panel out to its edge at all distance settings.
      quad(rim, {x, -.29f, rear}, {w, bottom * .48f, front}, {w + s * .08f, bottom * .48f - .01f, front},
           {x + s * .08f, -.30f, rear});
      box(panel, {s * .27f, -1.f, rear}, {s * .52f, -.44f, .42f});
      for (int i = 0; i < 4; ++i) {
        const float z = -.16f + .14f * float(i);
        box(rim, {s * .29f, -.44f, z}, {s * .48f, -.43f, z + .12f});
        for (int j = 0; j < 5; ++j) {
          const float p = s * (.305f + .035f * float(j));
          box(j == i ? 0xe9a33b : 0x9ca6a8, {p, -.43f, z + .03f}, {p + s * .015f, -.405f, z + .05f});
          box(dark, {p, -.43f, z + .075f}, {p + s * .02f, -.42f, z + .1f});
        }
      }
    }
    // Faceted windscreen bow with a recessed inner edge.
    auto arc = [=](int i, float r, float dz) -> Point {
      const float a = float(i) * std::numbers::pi_v<float> / 24;
      return {width * r * std::cos(a), bottom * .48f + .65f * r * std::sin(a),
              front - .26f * std::sin(a) + dz};
    };
    for (int i = 0; i < 24; ++i) {
      quad(rim, arc(i, 1, 0), arc(i + 1, 1, 0), arc(i + 1, 1.055f, 0), arc(i, 1.055f, 0));
      quad(dark, arc(i, 1, 0), arc(i + 1, 1, 0), arc(i + 1, 1, .04f), arc(i, 1, .04f));
    }
  }
};
}  // namespace render
