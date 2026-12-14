// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ingo Ruhnke <grumbel@gmail.com>
#include "pad_context.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

int main() {
  using namespace pad_context;
  Snapshot s;
  s.game_state = kMenuWait;
  s.header = 6;
  assert(classify(s) == Screen::MainMenu);
  s.header = 64;
  assert(classify(s) == Screen::Missions);
  s.game_state = kFlightLog;
  s.header = 87;
  assert(classify(s) == Screen::FlightLog);
  s.aircraft = 1;
  s.in_flight = 1;
  assert(classify(s) == Screen::Aircraft);
  s.aircraft = 0;
  s.game_state = 0x22f06;
  assert(classify(s) == Screen::Flight);
  s.in_flight = 0;
  assert(classify(s) == Screen::Prompt);

  Item items[8];
  const int main_n = menu_items(Screen::MainMenu, nullptr, items, 8);
  assert(main_n == 8);
  assert(items[0].row == 40 && items[0].key == 0x01 && !items[0].shift);
  assert(items[1].key == 0x02 && items[1].row == 52);
  assert(items[7].key == 0x08 && items[7].row == 142);

  uint8_t unlock[12] = {};
  for (int i = 3; i <= 8; ++i) unlock[i] = 1;
  const int mis_n = menu_items(Screen::Missions, unlock, items, 8);
  assert(mis_n == 6);  // F1 plus five named lines; the sixth slot is not on screen
  assert(items[0].key == 0x50 && items[0].row == 56);
  assert(items[1].key == 0x51 && items[1].row == 76);
  assert(items[5].key == 0x55 && items[5].row == 156);

  uint8_t one[12] = {};
  one[5] = 1;
  const int partial = menu_items(Screen::Missions, one, items, 8);
  assert(partial == 2);
  assert(items[1].key == 0x51 && items[1].row == 76);

  const int log_n = menu_items(Screen::FlightLog, nullptr, items, 8);
  assert(log_n == 2);
  assert(items[0].key == 0x01 && !items[0].shift && items[0].row == 176);
  assert(items[1].key == 0x02 && items[1].shift && items[1].row == 187);

  const Confirm armed = confirm(Screen::MainMenu, 1, items[0]);
  assert(armed.now_key == 0x01 && armed.later_key < 0);
  Item demo{40, 0x01, false};
  const Confirm fresh = confirm(Screen::MainMenu, 0, demo);
  assert(fresh.now_key == 0x01 && fresh.later_key == 0x01 && !fresh.later_shift);
  Item f3{96, 0x52, false};
  const Confirm fkey = confirm(Screen::Missions, 0, f3);
  assert(fkey.now_key == 0x01 && fkey.later_key == 0x52);
  const Confirm fkey_armed = confirm(Screen::Missions, 1, f3);
  assert(fkey_armed.now_key == 0x52 && fkey_armed.later_key < 0);
  Item reset{187, 0x02, true};
  const Confirm shifted = confirm(Screen::FlightLog, 0, reset);
  assert(shifted.now_shift && shifted.later_shift && shifted.later_key == 0x02);
  const Confirm jet = confirm(Screen::Aircraft, 0, demo);
  assert(jet.now_key == 0x01 && jet.later_key < 0);

  std::vector<uint32_t> px(960 * 720, 0);
  paint_cursor(px, 960, 720, 40);
  assert(px[size_t(40 * 720 / 200) * 960 + 8] == 0xFFFFFFFFu);
}
