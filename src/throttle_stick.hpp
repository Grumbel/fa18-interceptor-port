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
// tells the engine which way to spool.
//
// The stick works in presses: a press starts when the stick leaves the
// dead zone and ends when it comes back. What a press may do is decided
// when it starts, so it never crosses a detent on its own:
//   up,   below 100%      raise, stopping at 100%
//   up,   at 100%         afterburner (121)
//   up,   in afterburner  back to 100%
//   up,   in reverse      raise, stopping at idle
//   down, in afterburner  leave afterburner and lower, stopping at idle
//   down, above idle      lower, stopping at idle
//   down, at idle         reverse, down to −32
// Toggling afterburner and entering reverse need the press to hold past
// kActionOn for kConfirm frames, so a spring-back bounce through centre
// does not count. A down press leaves afterburner once it has been out of
// the dead zone for kConfirm frames, for the same reason. The engine only clears the burner flag on a downward
// spool (a second F10 does not either), so the hook clears it itself.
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
constexpr float kDeadzone = 0.22f;    // resting noise stays neutral
constexpr float kActionOn = 0.5f;     // a press that changes mode goes this far
constexpr int kConfirm = 5;           // frames past kActionOn before it counts
constexpr float kSnap = 3.f;          // within this of 0 / 100% counts as there

enum class Press : uint8_t {
  None,
  Raise,        // up, clamp at 100%
  ArmBurner,    // up from 100%: afterburner once confirmed
  DisarmBurner, // up from afterburner: 100% once confirmed
  RaiseToIdle,  // up from reverse, clamp at 0
  DropBurner,   // down from afterburner: leave it after kConfirm frames, then lower
  Lower,        // down, clamp at 0
  EnterReverse, // down from idle: reverse once confirmed
  LowerReverse, // down in reverse, clamp at −32
};

struct Lever {
  float value = 0.f;       // −32..120, or 121 while afterburner is requested
  bool live = false;       // engine hook is driving the spool mode
  bool stick_held = false; // physical stick is outside the dead zone
  bool script_hold = false;
  int show = 0;            // frames to keep the bar after the stick centres
  int dir = 0;             // current press: −1 up, +1 down, 0 none
  Press press = Press::None;
  int confirm = 0;         // frames this press spent past kActionOn
  int frames = 0;          // frames of this press outside the dead zone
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

inline Press classify(const Lever& s, int dir) {
  if (dir < 0) {
    if (s.value > float(kMilitary) + 0.5f) return Press::DisarmBurner;
    if (s.value >= float(kMilitary) - kSnap) return Press::ArmBurner;
    if (target_of(s) < 0) return Press::RaiseToIdle;
    return Press::Raise;
  }
  if (s.value > float(kMilitary) + 0.5f) return Press::DropBurner;
  if (target_of(s) < 0) return Press::LowerReverse;
  if (s.value <= kSnap) return Press::EnterReverse;
  return Press::Lower;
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
    s.show = 0;
    s.dir = 0;
    s.press = Press::None;
    s.confirm = 0;
    s.frames = 0;
    return;
  }
  const float mag = std::fabs(stick_y);
  if (mag <= kDeadzone) {
    s.dir = 0;
    s.press = Press::None;
    s.confirm = 0;
    s.frames = 0;
    s.stick_held = false;
    if (s.script_hold) {
      s.show = 75;
    } else if (s.live && !arrived(actual, target_of(s), afterburner_lit)) {
      if (s.show < 24) s.show = 24;
    } else if (s.show > 0) {
      --s.show;
    }
    return;
  }
  if (!s.live) {
    // The lever retired once the engine arrived; pick it up where the
    // engine is, including a burner that is still lit.
    if (afterburner_lit && actual >= kMilitary)
      s.value = float(kAfterburner);
    else if (actual < 0)
      s.value = float(std::clamp(actual, kReverseMin, -2));
    else
      s.value = float(std::clamp(actual, 0, kMilitary));
    s.live = true;
  }
  s.stick_held = true;
  s.show = 75;
  const int dir = stick_y < 0.f ? -1 : 1;
  if (dir != s.dir) {  // a new press, also when the stick skips centre
    s.dir = dir;
    s.press = classify(s, dir);
    s.confirm = 0;
    s.frames = 0;
  }
  ++s.frames;
  bool confirmed = false;
  if (mag >= kActionOn && s.confirm < kConfirm) confirmed = ++s.confirm == kConfirm;
  const float shaped = std::copysign((mag - kDeadzone) / (1.f - kDeadzone), stick_y);
  const float step = (-shaped) * (float(kMilitary) / kSweepFrames);
  switch (s.press) {
    case Press::None:
      break;
    case Press::DisarmBurner:
      if (confirmed) s.value = float(kMilitary);
      break;
    case Press::Raise:
      s.value = std::clamp(s.value + step, 0.f, float(kMilitary));
      break;
    case Press::ArmBurner:
      if (confirmed)
        s.value = float(kAfterburner);
      else if (s.value <= float(kMilitary))
        s.value = std::clamp(s.value + step, 0.f, float(kMilitary));
      break;
    case Press::RaiseToIdle:
      s.value = std::clamp(s.value + step, float(kReverseMin), 0.f);
      break;
    case Press::DropBurner:
      if (s.frames < kConfirm) break;
      s.value = float(kMilitary);
      s.press = Press::Lower;
      [[fallthrough]];
    case Press::Lower:
      s.value = std::clamp(s.value + step, 0.f, float(kMilitary));
      break;
    case Press::EnterReverse:
      if (confirmed) {
        s.value = -2.f;
        s.press = Press::LowerReverse;
      } else {
        s.value = std::clamp(s.value + step, 0.f, float(kMilitary));
      }
      break;
    case Press::LowerReverse:
      s.value = std::clamp(s.value + step, float(kReverseMin), -2.f);
      break;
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
