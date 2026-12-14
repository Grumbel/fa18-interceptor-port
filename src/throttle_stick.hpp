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
// The first stick-down leaves military power and holds it until that press
// ends; the next stick-down changes the throttle. Parking there does not
// spool down, and the engine only clears the afterburner flag on a downward
// spool (a second F10 does not cancel it either). The stick clears that
// flag itself. Full down stops at idle.
// Reverse (−32, the '-' key held past the idle latch) starts on a new
// full-down after the stick has come back up, including when the engine is
// already at idle and the lever has been retired.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace throttle {

constexpr int kMilitary = 120;
constexpr int kAfterburner = 121;
constexpr int kReverseMin = -32;  // engine byte clamp in the downward spool
constexpr float kSweepFrames = 30.f;  // full travel at 60 Hz, stick at the stop
constexpr int kAfterburnerHold = 15;  // extra frames at the top before AB
constexpr float kDeadzone = 0.18f;

struct Lever {
  float value = 0.f;       // −32..120, or 121 while afterburner is requested
  bool live = false;       // engine hook is driving the spool mode
  bool stick_held = false; // physical stick is outside the dead zone
  bool script_hold = false;
  int show = 0;            // frames to keep the bar after the stick centres
  int ab_hold = 0;
  bool ab_drop = false;     // this press cancelled afterburner; hold military
  bool ab_saw_down = false; // that press has moved downward
  bool idle_hold = false;  // full-down is resting at 0; do not enter reverse
  bool rev_ready = false;  // that hold was released; the next full-down may
  bool in_reverse = false;
  bool prev_full_down = false;
};

inline bool commanding(const Lever& s) { return s.stick_held || s.script_hold; }

inline int target_of(const Lever& s) {
  if (s.value >= float(kAfterburner) - 0.5f) return kAfterburner;
  // −1 is the idle marker on the request byte, so reverse starts at −2.
  if (s.value <= -1.5f) return std::clamp(int(std::lround(s.value)), kReverseMin, -2);
  return std::clamp(int(std::lround(s.value)), 0, kMilitary);
}

// Spool mode for record+101. `actual` is the signed engine byte.
// A negative target keeps mode 2 until the engine byte arrives, including
// the one frame where mode 2 from 0 only latches the idle flag and stays
// at 0. A target of 0 with a negative byte spools back up (mode 1).
inline int mode_bits(int actual, int target) {
  if (target >= kAfterburner && actual >= kMilitary) return 1;
  if (target < 0) {
    if (actual > target) return 2;
    if (actual < target) return 1;
    return 0;
  }
  if (actual < 0) return 1;
  if (target <= 0) return actual == 0 ? 0 : 2;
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
  // The 8-unit coast is the positive follower. Near 0 it would cancel the
  // step that crosses into reverse, and the step back out of it.
  if (target < 0 || actual < 0) return mode_bits(actual, target);
  const int mode = mode_bits(actual, target);
  if (mode == 0) return 0;
  const int goal = std::clamp(target, 0, kMilitary);
  if (std::abs(actual - goal) <= 8 && (nibble & 15) >= 2) return 0;
  return mode;
}

// True when the burner is lit and this lever is not asking for it, but the
// spool mode would not be "down". The engine then leaves the flag set.
// Caller clears the flag without stepping the engine byte.
inline bool clear_afterburner_in_place(int actual, int target, bool afterburner_lit) {
  if (!afterburner_lit || target >= kAfterburner) return false;
  return mode_bits(actual, target) != 2;
}

inline bool arrived(int actual, int target, bool afterburner_lit) {
  if (target >= kAfterburner) return afterburner_lit && actual >= kMilitary;
  // Still waiting for the flag to drop. A centred stick must not retire
  // the lever and leave the burner running.
  if (afterburner_lit) return false;
  if (target < 0) return std::abs(actual - target) <= 2;
  if (target <= 0) return actual == 0;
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
    s.ab_drop = false;
    s.ab_saw_down = false;
    s.show = 0;
    s.idle_hold = false;
    s.rev_ready = false;
    s.in_reverse = false;
    s.prev_full_down = false;
    return;
  }
  const float mag = std::fabs(stick_y);
  if (mag <= kDeadzone) {
    s.stick_held = false;
    s.ab_hold = 0;
    // A downward sweep crosses the dead zone on its way off the detent.
    // That pass is still the disengage. Only a return to centre after the
    // stick has actually gone down ends the press.
    if (s.ab_saw_down) {
      s.ab_drop = false;
      s.ab_saw_down = false;
    }
    if (s.idle_hold) s.rev_ready = true;
    s.idle_hold = false;
    s.prev_full_down = false;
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
  const bool full_down = shaped > 0.85f;
  const bool down_edge = full_down && !s.prev_full_down;
  if (!s.live) {
    if (actual < 0) {
      s.value = float(std::clamp(actual, kReverseMin, -2));
      s.in_reverse = true;
    } else {
      s.value = float(std::clamp(actual, 0, kMilitary));
    }
    s.live = true;
    s.rev_ready = false;
    s.idle_hold = false;
    // Once the engine is at idle the lever is retired, so the "released
    // and ready" flag does not survive. A new full-down from that idle
    // is the extra press. A sweep that started above idle is not: the
    // engine was still above 0 on the frame the stick went down.
    if (!s.in_reverse && actual == 0 && down_edge) s.in_reverse = true;
  }
  s.stick_held = true;
  s.show = 75;
  const float step = (-shaped) * (float(kMilitary) / kSweepFrames);
  if (s.in_reverse) {
    s.value = std::clamp(s.value + step, float(kReverseMin), float(kMilitary));
    if (s.value > 0.5f) {
      s.in_reverse = false;
      s.rev_ready = false;
      s.idle_hold = false;
      s.value = std::min(s.value, float(kMilitary));
    }
  } else {
    const bool full_up = -shaped > 0.85f;
    if (!full_up && s.value > float(kMilitary)) {
      // Leaving the detent only cancels afterburner. The rest of this
      // press, including a sweep that continues downward, stays at 120.
      s.value = float(kMilitary);
      s.ab_hold = 0;
      s.ab_drop = true;
      s.ab_saw_down = shaped > 0.f;
    }
    if (s.ab_drop && shaped > 0.f) {
      s.ab_saw_down = true;
    } else {
      if (s.ab_drop && s.ab_saw_down && shaped <= 0.f) {
        s.ab_drop = false;
        s.ab_saw_down = false;
      }
      s.value = std::clamp(s.value + step, 0.f, float(kMilitary));
      // Already at idle when the stick arrives at the stop: this press is
      // the extra one. A sweep that only just reaches 0 stays there.
      if (down_edge && s.rev_ready && s.value <= 0.5f) {
        s.in_reverse = true;
        s.rev_ready = false;
        s.idle_hold = false;
        s.value = std::clamp(step, float(kReverseMin), 0.f);
      } else if (full_down && s.value <= 0.5f) {
        s.idle_hold = true;
        s.rev_ready = false;
        s.value = 0.f;
      }
    }
  }
  if (!full_down) {
    if (s.idle_hold) s.rev_ready = true;
    s.idle_hold = false;
  }
  s.prev_full_down = full_down;
  if (!s.in_reverse && -shaped > 0.85f && s.value >= float(kMilitary) - 0.5f) {
    if (++s.ab_hold >= kAfterburnerHold) {
      s.value = float(kAfterburner);
      s.ab_drop = false;
      s.ab_saw_down = false;
    }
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
  int request = 0;  // −32..120
  int actual = 0;   // −32..120
  bool afterburner = false;
};

// Prefer the stick's lever. Otherwise show the game's own request byte
// ($5AB68): 0xFF is "come to idle", 121 is F10 / afterburner.
inline Readout readout(const Lever& s, int game_request, int actual_raw, bool afterburner_lit) {
  Readout r;
  r.actual = std::clamp(actual_raw, kReverseMin, kMilitary);
  r.afterburner = afterburner_lit;
  r.request = std::max(r.actual, 0);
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
  const int ay = row_for(std::max(r.actual, 0));
  for (int x = g.x - 1; x <= g.x + g.w; ++x) put(x, ay, tick);
  // Reverse sits under the idle end. The 0..120 track above is unchanged.
  const int rev = std::max(-std::min(r.request, 0), -std::min(r.actual, 0));
  if (rev > 0) {
    const uint32_t down = 0xFF4080FFu;
    const int rh = std::max(2, int(std::lround(float(rev) / 32.f * 12.f * float(scale))));
    for (int y = g.y + g.h + 2; y < g.y + g.h + 2 + rh; ++y)
      for (int x = g.x; x < g.x + g.w; ++x) put(x, y, down);
  }
}

}  // namespace throttle
