// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "render/display_list.hpp"
#include "render/rotation.hpp"

namespace render {

// Upright spectator. Angles use the game's 28800 units per turn.
// Positive yaw looks right, positive pitch looks down.
class FreeCamera {
 public:
  explicit FreeCamera(Camera start) : eye(start) {
    yaw = std::atan2(-eye.rot[6], eye.rot[8]) * rotation::kTurn / (2 * std::numbers::pi);
    pitch = std::asin(std::clamp(-eye.rot[7], -1.f, 1.f)) * rotation::kTurn / (2 * std::numbers::pi);
    look(0, 0);
  }

  void look(double right, double down) {
    yaw = std::remainder(yaw + right, rotation::kTurn);
    pitch = std::clamp(pitch + down, -7120., 7120.);
    const auto rot = rotation::three_angles(pitch, yaw, 0);
    for (size_t i = 0; i < 9; ++i) eye.rot[i] = float(rot.m[i]);
  }

  void move(double forward, double right, double up, double metres) {
    const auto& r = eye.rot;
    const double dx = forward * r[6] - right * r[0];
    const double dy = forward * r[7] + up;
    const double dz = forward * r[8] - right * r[2];
    const double step = metres * kUnitsPerMetre / std::max(1., std::hypot(dx, dy, dz));
    eye.x += step * dx;
    eye.y = std::max(double(kUnitsPerMetre), eye.y + step * dy);
    eye.z += step * dz;
  }

  Camera eye;
  double speed = 100;  // metres per second

 private:
  double yaw = 0, pitch = 0;
};

}  // namespace render
