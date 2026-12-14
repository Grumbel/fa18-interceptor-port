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

  auto hold = [](Lever& l, float y, int frames, int actual, bool ab) {
    for (int i = 0; i < frames; ++i) integrate(l, y, actual, ab, true);
  };

  Lever s;
  integrate(s, -1.f, 40, false, true);
  assert(s.live && s.stick_held);
  assert(s.value > 40.f && s.value < 50.f);  // seeded from the engine, then up

  s = {};
  integrate(s, 0.1f, 40, false, true);
  assert(!s.live && s.value == 0.f);  // inside the dead zone

  // One long up press stops at 100%; holding it there does not light AB.
  s = {};
  hold(s, -1.f, 120, 0, false);
  assert(target_of(s) == kMilitary);
  // Release, then up again: afterburner once the press is confirmed.
  hold(s, 0.f, 1, 120, false);
  hold(s, -1.f, kConfirm - 1, 120, false);
  assert(target_of(s) == kMilitary);
  hold(s, -1.f, 1, 120, false);
  assert(target_of(s) == kAfterburner);
  // Letting go, with a spring-back bounce through centre, keeps it.
  for (float y : {-0.55f, -0.30f, 0.f, 0.6f, 0.6f, 0.35f, 0.f})
    integrate(s, y, 120, true, true);
  assert(target_of(s) == kAfterburner);
  // Release, then up again toggles it off, back to 100%.
  hold(s, 0.f, 1, 120, true);
  hold(s, -1.f, kConfirm - 1, 120, true);
  assert(target_of(s) == kAfterburner);
  hold(s, -1.f, 1, 120, true);
  assert(target_of(s) == kMilitary);
  hold(s, -1.f, 60, 120, false);
  assert(target_of(s) == kMilitary);  // holding up does not re-light it
  // And on again.
  hold(s, 0.f, 1, 120, false);
  hold(s, -1.f, kConfirm, 120, false);
  assert(target_of(s) == kAfterburner);
  // A down press leaves afterburner and lowers in the same press.
  hold(s, 0.f, 1, 120, true);
  hold(s, 0.4f, kConfirm - 1, 120, true);
  assert(target_of(s) == kAfterburner);
  hold(s, 0.4f, 1, 120, true);
  assert(target_of(s) < kMilitary && target_of(s) > 100);
  hold(s, 1.f, 120, 120, false);
  assert(target_of(s) == 0);  // ... and still stops at idle

  // A long down press stops at idle and never enters reverse.
  s = {};
  hold(s, 1.f, 120, 80, false);
  assert(target_of(s) == 0);
  // Release, then a held down press from idle enters reverse and keeps going.
  hold(s, 0.f, 1, 0, false);
  hold(s, 0.55f, kConfirm - 1, 0, false);
  assert(target_of(s) == 0);
  hold(s, 0.55f, 1, 0, false);
  assert(target_of(s) < 0);
  hold(s, 1.f, 60, -20, false);
  assert(target_of(s) == kReverseMin);
  const int mid = target_of(s);
  hold(s, 0.f, 1, mid, false);
  assert(target_of(s) == mid);  // centred stick holds the reverse level
  // Up from reverse stops at idle, even when held.
  hold(s, -1.f, 120, mid, false);
  assert(target_of(s) == 0);
  // Release, then up again: forward thrust.
  hold(s, 0.f, 1, 0, false);
  hold(s, -1.f, 3, 0, false);
  assert(target_of(s) > 0);

  // A stick that jumps across centre without a neutral frame starts a
  // new press: down from afterburner, then straight up, re-arms it.
  s = {};
  s.live = true;
  s.value = float(kAfterburner);
  hold(s, 1.f, kConfirm, 120, true);
  assert(target_of(s) < kMilitary);
  hold(s, -1.f, 30, 100, false);
  assert(target_of(s) == kMilitary);  // that up press stops at 100%
  hold(s, -1.f, 30, 120, false);
  assert(target_of(s) == kMilitary);

  // A lever that retired with the burner lit picks it up again: an up
  // press turns it off.
  s = {};
  hold(s, -1.f, kConfirm, 120, true);
  assert(target_of(s) == kMilitary);
  // Engine already at idle, lever retired: one held down enters reverse.
  s = {};
  hold(s, 0.55f, kConfirm, 0, false);
  assert(target_of(s) < 0);

  // Leaving flight drops the press.
  s.script_hold = true;
  s.stick_held = false;
  integrate(s, 0.f, 120, false, true);
  assert(s.script_hold && target_of(s) < 0);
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
