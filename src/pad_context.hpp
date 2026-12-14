// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ingo Ruhnke <grumbel@gmail.com>
//
// Which screen the original program is showing, so the gamepad can change
// with it. The main menu, the selectable-mission list and the flight log
// are not cursors in the game: each line is a raw key, and the first digit
// only arms $5aa7f. By the time those screens are up the arm byte is
// usually already set, so one press selects. F-keys do not arm, so a
// mission line whose arm byte is still 0 sends a digit first.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace pad_context {

enum class Screen { Flight, MainMenu, Missions, FlightLog, Aircraft, Prompt };

constexpr uint32_t kMenuWait = 0x21e0c;
constexpr uint32_t kFlightLog = 0x21f8e;

struct Snapshot {
  uint32_t game_state = 0;  // $2a6d4
  int header = 0;           // $5aa6a, the message id left on screen
  int in_flight = 0;        // $5aa8d
  int aircraft = 0;         // $5aa89, Hornet/Falcon prompt
  int arm = 0;              // $5aa7f, nonzero once a digit has armed a choice
  uint8_t unlock[12] = {};  // config record + 0x12, one byte per scenario
};

inline Screen classify(const Snapshot& s) {
  if (s.aircraft != 0) return Screen::Aircraft;
  if (s.game_state == kFlightLog) return Screen::FlightLog;
  if (s.game_state == kMenuWait && s.header == 6) return Screen::MainMenu;
  if (s.game_state == kMenuWait && s.header == 64) return Screen::Missions;
  if (s.in_flight != 0) return Screen::Flight;
  return Screen::Prompt;
}

struct Item {
  int row = 0;     // original picture row of the line
  int key = 0;     // Amiga raw key
  bool shift = false;
};

// Main menu lines, measured from messages 101–108 and a screenshot.
inline constexpr int kMainRows[8] = {40, 52, 70, 82, 94, 112, 124, 142};
// F2–F6 name records, in the order st_222d6 queues them. F1 is drawn
// inside the header message, at row 56. A sixth unlocked mission reads
// past this table and does not appear on screen.
inline constexpr int kMissionRows[5] = {76, 96, 116, 136, 156};
inline constexpr int kMissionKeys[5] = {0x51, 0x52, 0x53, 0x54, 0x55};

inline int menu_items(Screen screen, const uint8_t unlock[12], Item* out, int cap) {
  if (!out || cap <= 0) return 0;
  int n = 0;
  auto add = [&](int row, int key, bool shift) {
    if (n < cap) out[n++] = Item{row, key, shift};
  };
  if (screen == Screen::MainMenu) {
    for (int i = 0; i < 8; ++i) add(kMainRows[i], 0x01 + i, false);
  } else if (screen == Screen::Missions) {
    add(56, 0x50, false);  // F1, always drawn with the header
    int src = 0;
    for (int i = 3; i <= 8 && src < 5; ++i) {
      if (!unlock || unlock[i] == 0) continue;
      add(kMissionRows[src], kMissionKeys[src], false);
      ++src;
    }
  } else if (screen == Screen::FlightLog) {
    add(176, 0x01, false);  // 1 ... update
    add(187, 0x02, true);   // Shift-2 ... reset
  }
  return n;
}

// How to deliver `item` so the dispatcher selects it. Two events must be
// two host frames apart: one poll drains every key already queued.
struct Confirm {
  int now_key = -1;
  bool now_shift = false;
  int later_key = -1;
  bool later_shift = false;
};

inline Confirm confirm(Screen screen, int arm, const Item& item) {
  Confirm c;
  c.now_key = item.key;
  c.now_shift = item.shift;
  if (screen == Screen::Aircraft || arm != 0) return c;
  if (screen == Screen::Missions && item.key >= 0x50) {
    c.now_key = 0x01;  // arms only; F-keys never arm
    c.now_shift = false;
    c.later_key = item.key;
    c.later_shift = false;
    return c;
  }
  c.later_key = item.key;
  c.later_shift = item.shift;
  return c;
}

// Chevron in the stats buffer. `height` covers the 200 picture rows.
inline void paint_cursor(std::vector<uint32_t>& px, int width, int height, int row) {
  if (width <= 0 || height <= 0 || px.size() < size_t(width) * size_t(height)) return;
  const int scale = std::max(1, width / 320);
  const int y = std::clamp(row * height / 200, 0, height - 1);
  const int x0 = 2 * scale;
  const uint32_t col = 0xFFFFFFFFu;
  for (int i = 0; i < 6 * scale; ++i) {
    const int y0 = y + i;
    const int span = (i < 3 * scale) ? (i + scale) : (6 * scale - i);
    for (int dx = 0; dx < span; ++dx) {
      const int x = x0 + dx;
      if (x >= 0 && y0 >= 0 && x < width && y0 < height)
        px[size_t(y0) * size_t(width) + size_t(x)] = col;
    }
  }
}

}  // namespace pad_context
