// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ingo Ruhnke <grumbel@gmail.com>
// Standalone: c++ -std=c++20 -Isrc tests/throttle_stick.cpp -o /tmp/fa18-throttle
#include "throttle_stick.hpp"

#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <vector>

namespace {
uint32_t at(const std::vector<uint32_t>& px, int w, int x, int y) {
  return px[size_t(y) * size_t(w) + size_t(x)];
}
}

int main() {
  using namespace throttle;

  assert(mode_bits(10, 50) == 1);
  assert(mode_bits(50, 10) == 2);
  assert(mode_bits(50, 50) == 0);
  assert(mode_bits(120, 120) == 0);
  assert(mode_bits(100, kAfterburner) == 1);
  assert(mode_bits(120, kAfterburner) == 1);
  assert(mode_bits(0, 0) == 0);
  assert(mode_bits(-4, 0) == 1);    // back up from reverse to idle
  assert(mode_bits(-16, -16) == 0);
  assert(mode_bits(-8, -16) == 2);  // keep spooling down
  assert(mode_bits(-24, -16) == 1);
  assert(mode_bits(5, 0) == 2);

  assert(spool_mode(80, 96, 6, false) == 1);
  assert(spool_mode(90, 96, 6, false) == 0);  // within 8, nibble grown: coast
  assert(spool_mode(90, 96, 1, false) == 1);  // nibble reset: creep onward
  assert(spool_mode(100, 96, 1, false) == 2);
  assert(spool_mode(120, kAfterburner, 6, false) == 1);
  assert(spool_mode(120, kAfterburner, 6, true) == 0);
  assert(spool_mode(112, kAfterburner, 6, false) == 0);
  assert(spool_mode(-4, -16, 6, false) == 2);  // no coast on the way into reverse
  assert(spool_mode(-4, 0, 6, false) == 1);

  assert(!arrived(120, kAfterburner, false));
  assert(arrived(120, kAfterburner, true));
  assert(!arrived(120, kMilitary, true));  // burner still lit at military
  assert(arrived(120, kMilitary, false));
  assert(clear_afterburner_in_place(120, kMilitary, true));
  assert(!clear_afterburner_in_place(120, kAfterburner, true));
  assert(!clear_afterburner_in_place(120, 96, true));  // already spooling down
  assert(!clear_afterburner_in_place(120, kMilitary, false));
  assert(arrived(0, 0, false));
  assert(!arrived(-4, 0, false));
  assert(arrived(-16, -16, false));
  assert(arrived(-18, -16, false));
  assert(!arrived(-8, -16, false));
  assert(!arrived(5, 0, false));
  assert(arrived(40, 40, false));
  assert(!arrived(119, 120, false));

  Lever s;
  integrate(s, -1.f, 40, false, true);
  assert(s.live && s.stick_held);
  assert(s.value > 40.f && s.value < 50.f);  // seeded from the engine, then up

  s = {};
  integrate(s, 0.1f, 40, false, true);
  assert(!s.live && s.value == 0.f);  // inside the dead zone

  s = {};
  for (int i = 0; i < 30; ++i) integrate(s, -1.f, 0, false, true);
  assert(target_of(s) == kMilitary);
  assert(s.ab_hold == 1);

  for (int i = 0; i < 13; ++i) integrate(s, -1.f, 120, false, true);
  assert(target_of(s) == kMilitary);
  integrate(s, -1.f, 120, false, true);  // 15th frame spent at the top
  assert(target_of(s) == kAfterburner);

  // Springing back, including a bounce past centre, keeps afterburner.
  // A short poke down does too. A press that holds cancels it and stays
  // at military power until the stick comes back; the next press reduces.
  for (float y : {-0.55f, -0.30f, 0.f, 0.35f, 0.15f, 0.f})
    integrate(s, y, 120, true, true);
  assert(target_of(s) == kAfterburner);
  integrate(s, 0.70f, 120, true, true);
  integrate(s, 0.70f, 120, true, true);
  assert(target_of(s) == kAfterburner);
  for (int i = 0; i < kDownConfirm; ++i) integrate(s, 0.70f, 120, true, true);
  assert(target_of(s) == kMilitary);
  for (int i = 0; i < 12; ++i) integrate(s, 0.70f, 120, true, true);
  assert(target_of(s) == kMilitary);
  integrate(s, 0.f, 120, false, true);
  assert(target_of(s) == kMilitary);
  for (int i = 0; i < kDownConfirm; ++i) integrate(s, 0.70f, 120, false, true);
  assert(target_of(s) < kMilitary && target_of(s) > 0);

  // Full up arms afterburner again after another hold at the top.
  while (target_of(s) < kMilitary) integrate(s, -1.f, 120, false, true);
  assert(target_of(s) == kMilitary && s.ab_hold == 1);
  for (int i = 0; i < 13; ++i) integrate(s, -1.f, 120, false, true);
  assert(target_of(s) == kMilitary);
  integrate(s, -1.f, 120, false, true);
  assert(target_of(s) == kAfterburner);

  // Full down reaches idle and stays there while held.
  s = {};
  for (int i = 0; i < 40; ++i) integrate(s, 1.f, 80, false, true);
  assert(target_of(s) == 0);
  assert(!s.in_reverse);
  // Release, then a new down, sweeps into reverse. The stick only has
  // to pass a wide threshold, not sit on the mechanical stop.
  integrate(s, 0.f, 0, false, true);
  for (int i = 0; i < kDownConfirm; ++i) integrate(s, 0.55f, 0, false, true);
  assert(s.in_reverse);
  assert(target_of(s) < 0);
  // Engine already at idle, lever retired: one held down is the extra press.
  s = {};
  for (int i = 0; i < kDownConfirm; ++i) integrate(s, 0.55f, 0, false, true);
  assert(s.in_reverse);
  assert(target_of(s) < 0);
  s = {};
  for (int i = 0; i < 40; ++i) integrate(s, 0.70f, 80, false, true);
  assert(target_of(s) == 0 && !s.in_reverse);
  integrate(s, 0.f, 0, false, true);
  s.live = false;
  for (int i = 0; i < kDownConfirm; ++i) integrate(s, 0.55f, 0, false, true);
  assert(s.in_reverse);
  assert(target_of(s) < 0);
  const int mid = target_of(s);
  integrate(s, 0.f, mid, false, true);
  assert(target_of(s) == mid);  // centred stick holds the reverse level
  for (int i = 0; i < 40; ++i) integrate(s, 1.f, target_of(s), false, true);
  assert(target_of(s) == kReverseMin);

  // Centred stick keeps a scripted command. Leaving flight drops it.
  s.script_hold = true;
  s.stick_held = false;
  integrate(s, 0.f, 120, false, true);
  assert(s.script_hold && target_of(s) == kReverseMin);
  integrate(s, -1.f, 120, true, false);
  assert(!s.live && !s.script_hold && s.show == 0);

  assert(!bar_visible(Lever{}, false, 121, 1));
  Lever live = {};
  live.live = true;
  assert(bar_visible(live, true, 0, 0));
  assert(bar_visible(Lever{}, true, int8_t(0xFF), 0));
  assert(bar_visible(Lever{}, true, 0, 2));
  assert(!bar_visible(Lever{}, true, 0, 0));

  Lever held = {};
  held.live = true;
  held.value = float(kAfterburner);
  const Readout ab = readout(held, 0, 80, false);
  assert(ab.request == kMilitary && ab.actual == 80 && ab.afterburner);

  const Readout keyed = readout(Lever{}, 121, 40, false);
  assert(keyed.request == kMilitary && keyed.actual == 40 && !keyed.afterburner);
  const Readout idle = readout(Lever{}, int8_t(0xFF), 12, false);
  assert(idle.request == 0 && idle.actual == 12);
  const Readout coast = readout(Lever{}, 0, 30, false);
  assert(coast.request == 30 && coast.actual == 30);

  constexpr int W = 960, H = 720;
  std::vector<uint32_t> px(size_t(W) * H, 0);
  paint_bar(px, W, H, 3, Readout{60, 30, false});
  const BarGeom g = bar_geom(3);
  const int mid_x = g.x + g.w / 2;
  assert(at(px, W, mid_x, g.y + g.h - 2) == 0xFF3DDC6Au);
  assert(at(px, W, mid_x, g.y + 2) == 0xC0101418u);
  assert(at(px, W, mid_x, g.y - 1) == 0xFFB0C0C8u);
}
