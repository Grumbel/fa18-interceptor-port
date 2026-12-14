// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ingo Ruhnke <grumbel@gmail.com>
//
// Right-stick throttle. The original has two settings:
//   requested — byte $5AB68, written by F1–F10 as 12, 24, … 108, 121
//   engine    — player record +43 (−32..120), which spools toward the
//               request. The low two bits of record +101 are the spool
//               mode: 1 up, 2 down.
// '=' and '-' only set that mode and clear the request, so a stick that
// taps them never moves the lever itself. This helper owns the lever and
// tells the engine which way to spool. Holding the stick at the top for a
// moment asks for afterburner (121), the same second step as F10 twice.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace throttle {

constexpr int kMilitary = 120;
constexpr int kAfterburner = 121;
constexpr float kSweepFrames = 30.f;  // full travel at 60 Hz, stick at the stop
constexpr int kAfterburnerHold = 15;  // extra frames at the top before AB
constexpr float kDeadzone = 0.18f;

struct Lever {
  float value = 0.f;       // 0..120, or 121 while afterburner is requested
  bool live = false;       // engine hook is driving the spool mode
  bool stick_held = false; // physical stick is outside the dead zone
  bool script_hold = false;
  int show = 0;            // frames to keep the bar after the stick centres
  int ab_hold = 0;
};

inline bool commanding(const Lever& s) { return s.stick_held || s.script_hold; }

inline int target_of(const Lever& s) {
  if (s.value >= float(kAfterburner) - 0.5f) return kAfterburner;
  return std::clamp(int(std::lround(s.value)), 0, kMilitary);
}

// Spool mode for record+101. `actual` is the signed engine byte.
// Reverse (below 0) stays on the keyboard's '-' path: holding the stick at
// idle does not drive the byte more negative, and mode 1 would run away
// toward military because the engine only stops a downward spool at 0.
inline int mode_bits(int actual, int target) {
  if (target >= kAfterburner && actual >= kMilitary) return 1;
  if (target <= 0 && actual <= 0) return 0;
  const int goal = std::clamp(target, 0, kMilitary);
  if (actual < goal) return 1;
  if (actual > goal) return 2;
  return 0;
}

// Mode the engine should see. Within 8 of the goal the original follower
// coasts once the spool nibble has grown, which resets that nibble so the
// next step is small enough not to hunt across the request. Afterburner
// still needs one upward step after military power; once it is lit, coast.
inline int spool_mode(int actual, int target, int nibble, bool afterburner_lit) {
  if (target >= kAfterburner && actual >= kMilitary)
    return afterburner_lit ? 0 : 1;
  const int mode = mode_bits(actual, target);
  if (mode == 0) return 0;
  const int goal = std::clamp(target, 0, kMilitary);
  if (std::abs(actual - goal) <= 8 && (nibble & 15) >= 2) return 0;
  return mode;
}

inline bool arrived(int actual, int target, bool afterburner_lit) {
  if (target >= kAfterburner) return afterburner_lit && actual >= kMilitary;
  if (target <= 0) return actual <= 0;
  return actual == target;
}

// `stick_y` is an SDL axis: −1 full up (more throttle) .. +1 full down.
// `actual` is the signed engine byte. Out of flight the lever is dropped
// so a menu cannot keep a stale command.
inline void integrate(Lever& s, float stick_y, int actual, bool afterburner_lit,
                      bool in_flight) {
  if (!in_flight) {
    s.live = false;
    s.stick_held = false;
    s.script_hold = false;
    s.ab_hold = 0;
    s.show = 0;
    return;
  }
  const float mag = std::fabs(stick_y);
  if (mag <= kDeadzone) {
    s.stick_held = false;
    s.ab_hold = 0;
    if (s.script_hold) {
      s.show = 75;
    } else if (s.live && !arrived(actual, target_of(s), afterburner_lit)) {
      if (s.show < 24) s.show = 24;
    } else if (s.show > 0) {
      --s.show;
    }
    return;
  }
  const float shaped = std::copysign((mag - kDeadzone) / (1.f - kDeadzone), stick_y);
  if (!s.live) {
    s.value = float(std::clamp(actual, 0, kMilitary));
    s.live = true;
  }
  s.stick_held = true;
  s.show = 75;
  if (s.value > float(kMilitary) && shaped > 0.f) s.value = float(kMilitary);
  s.value += (-shaped) * (float(kMilitary) / kSweepFrames);
  s.value = std::clamp(s.value, 0.f, float(kMilitary));
  if (-shaped > 0.85f && s.value >= float(kMilitary) - 0.5f) {
    if (++s.ab_hold >= kAfterburnerHold) s.value = float(kAfterburner);
  } else if (s.value < float(kMilitary) - 0.5f) {
    s.ab_hold = 0;
  }
}

inline bool bar_visible(const Lever& s, bool in_flight, int game_request, int spool_mode) {
  if (!in_flight) return false;
  if (s.live || s.show > 0) return true;
  if (game_request != 0) return true;  // F1–F10, including the idle marker 0xFF
  return (spool_mode & 3) != 0;        // '=' / '-' still spooling
}

struct Readout {
  int request = 0;  // 0..120
  int actual = 0;   // 0..120
  bool afterburner = false;
};

// Prefer the stick's lever. Otherwise show the game's own request byte
// ($5AB68): 0xFF is "come to idle", 121 is F10 / afterburner.
inline Readout readout(const Lever& s, int game_request, int actual_raw, bool afterburner_lit) {
  Readout r;
  r.actual = std::clamp(actual_raw, 0, kMilitary);
  r.afterburner = afterburner_lit;
  r.request = r.actual;
  if (s.live || s.show > 0) {
    const int t = target_of(s);
    if (t >= kAfterburner) {
      r.request = kMilitary;
      r.afterburner = true;
    } else {
      r.request = t;
    }
  } else if (game_request < 0) {
    r.request = 0;
  } else if (game_request > 0) {
    // F10 stores 121 for a 100% setpoint. Orange is the engine's burner
    // flag, or this lever sitting in the afterburner detent.
    r.request = std::min(game_request, kMilitary);
  }
  return r;
}

struct BarGeom {
  int x, y, w, h;
};

// Slim vertical bar on the right of the original 320×200 picture.
inline BarGeom bar_geom(int scale) {
  scale = std::max(1, scale);
  return {308 * scale, 34 * scale, 6 * scale, 72 * scale};
}

// Ten marks, one per F-key step. `argb` pixels, row-major.
inline void paint_bar(std::vector<uint32_t>& px, int width, int height, int scale,
                      const Readout& r) {
  if (width <= 0 || height <= 0 || px.size() < size_t(width) * size_t(height)) return;
  const BarGeom g = bar_geom(scale);
  auto put = [&](int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    px[size_t(y) * size_t(width) + size_t(x)] = c;
  };
  const uint32_t track = 0xC0101418u;
  const uint32_t frame = 0xFFB0C0C8u;
  const uint32_t fill = r.afterburner ? 0xFFFF8030u : 0xFF3DDC6Au;
  const uint32_t tick = 0xFFFFFFFFu;
  const uint32_t mark = 0xFF607080u;
  for (int y = g.y; y < g.y + g.h; ++y)
    for (int x = g.x; x < g.x + g.w; ++x) put(x, y, track);
  for (int x = g.x - 1; x <= g.x + g.w; ++x) {
    put(x, g.y - 1, frame);
    put(x, g.y + g.h, frame);
  }
  for (int y = g.y - 1; y <= g.y + g.h; ++y) {
    put(g.x - 1, y, frame);
    put(g.x + g.w, y, frame);
  }
  const int inner = std::max(1, g.h - 2);
  auto row_for = [&](int level) {
    const float t = std::clamp(level, 0, kMilitary) / float(kMilitary);
    return g.y + g.h - 1 - int(std::lround(t * float(inner)));
  };
  const int top = row_for(r.request);
  for (int y = top; y < g.y + g.h; ++y)
    for (int x = g.x; x < g.x + g.w; ++x) put(x, y, fill);
  for (int step = 1; step <= 9; ++step) {
    const int y = row_for(step * 12);
    put(g.x, y, mark);
    put(g.x + g.w - 1, y, mark);
  }
  const int ay = row_for(r.actual);
  for (int x = g.x - 1; x <= g.x + g.w; ++x) put(x, ay, tick);
}

}  // namespace throttle
