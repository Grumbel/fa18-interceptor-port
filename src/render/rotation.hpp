// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace render::rotation {

// ---- small matrix / quaternion helpers (double, row-major 3x3) ----------------

struct M3 {
  double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};

inline M3 mul(const M3& a, const M3& b) {
  M3 r;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      r.m[i * 3 + j] = a.m[i * 3] * b.m[j] + a.m[i * 3 + 1] * b.m[3 + j] + a.m[i * 3 + 2] * b.m[6 + j];
  return r;
}

inline bool inverse(const M3& a, M3& out) {
  const double* m = a.m;
  const double c0 = m[4] * m[8] - m[5] * m[7], c1 = m[5] * m[6] - m[3] * m[8],
               c2 = m[3] * m[7] - m[4] * m[6];
  const double det = m[0] * c0 + m[1] * c1 + m[2] * c2;
  if (std::fabs(det) < 1e-12) return false;
  const double k = 1.0 / det;
  out.m[0] = c0 * k;
  out.m[1] = (m[2] * m[7] - m[1] * m[8]) * k;
  out.m[2] = (m[1] * m[5] - m[2] * m[4]) * k;
  out.m[3] = c1 * k;
  out.m[4] = (m[0] * m[8] - m[2] * m[6]) * k;
  out.m[5] = (m[2] * m[3] - m[0] * m[5]) * k;
  out.m[6] = c2 * k;
  out.m[7] = (m[1] * m[6] - m[0] * m[7]) * k;
  out.m[8] = (m[0] * m[4] - m[1] * m[3]) * k;
  return true;
}

struct Quat {
  double w = 1, x = 0, y = 0, z = 0;
};

inline Quat to_quat(const M3& r) {
  const double* m = r.m;
  Quat q;
  const double tr = m[0] + m[4] + m[8];
  if (tr > 0) {
    const double s = std::sqrt(tr + 1.0) * 2;
    q = {0.25 * s, (m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s};
  } else if (m[0] > m[4] && m[0] > m[8]) {
    const double s = std::sqrt(1.0 + m[0] - m[4] - m[8]) * 2;
    q = {(m[7] - m[5]) / s, 0.25 * s, (m[1] + m[3]) / s, (m[2] + m[6]) / s};
  } else if (m[4] > m[8]) {
    const double s = std::sqrt(1.0 + m[4] - m[0] - m[8]) * 2;
    q = {(m[2] - m[6]) / s, (m[1] + m[3]) / s, 0.25 * s, (m[5] + m[7]) / s};
  } else {
    const double s = std::sqrt(1.0 + m[8] - m[0] - m[4]) * 2;
    q = {(m[3] - m[1]) / s, (m[2] + m[6]) / s, (m[5] + m[7]) / s, 0.25 * s};
  }
  return q;
}

inline M3 to_matrix(const Quat& q) {
  M3 r;
  const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
  const double xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
  const double wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
  r.m[0] = 1 - 2 * (yy + zz);
  r.m[1] = 2 * (xy - wz);
  r.m[2] = 2 * (xz + wy);
  r.m[3] = 2 * (xy + wz);
  r.m[4] = 1 - 2 * (xx + zz);
  r.m[5] = 2 * (yz - wx);
  r.m[6] = 2 * (xz - wy);
  r.m[7] = 2 * (yz + wx);
  r.m[8] = 1 - 2 * (xx + yy);
  return r;
}

// Rotation between two orientations along the shorter arc.
inline M3 slerp(const M3& a, const M3& b, double t) {
  Quat p = to_quat(a), q = to_quat(b);
  double d = p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z;
  if (d < 0) {
    q = {-q.w, -q.x, -q.y, -q.z};
    d = -d;
  }
  double ka = 1 - t, kb = t;
  if (d < 0.9999995) {
    const double th = std::acos(std::min(1.0, d)), s = std::sin(th);
    ka = std::sin((1 - t) * th) / s;
    kb = std::sin(t * th) / s;
  }
  Quat r{ka * p.w + kb * q.w, ka * p.x + kb * q.x, ka * p.y + kb * q.y, ka * p.z + kb * q.z};
  const double n = std::sqrt(r.w * r.w + r.x * r.x + r.y * r.y + r.z * r.z);
  r = {r.w / n, r.x / n, r.y / n, r.z / n};
  return to_matrix(r);
}

// ---- the original's view rotations, in floating point --------------------------
// Angles are words of 1/80 degree (28800 = 360 degrees).  The original
// drops the low three bits and reads a Q14 sine table; these are the same
// products without the table and the rounding (view.cpp, $42bbe / $42b6e).

constexpr double kTurn = 28800.0;

inline void sincos(double units, double& s, double& c) {
  const double a = units * (2.0 * std::numbers::pi / kTurn);
  s = std::sin(a);
  c = std::cos(a);
}

inline M3 three_angles(double a0, double a2, double a4) {  // $42bbe
  double s0, c0, s2, c2, s4, c4;
  sincos(a0, s0, c0);
  sincos(a2, s2, c2);
  sincos(a4, s4, c4);
  M3 r;
  r.m[0] = s2 * s0 * s4 + c2 * c4;
  r.m[1] = -(c0 * s4);
  r.m[2] = s2 * c4 - c2 * s0 * s4;
  r.m[3] = c2 * s4 - s2 * s0 * c4;
  r.m[4] = c0 * c4;
  r.m[5] = c2 * s0 * c4 + s2 * s4;
  r.m[6] = -(s2 * c0);
  r.m[7] = -s0;
  r.m[8] = c2 * c0;
  return r;
}

inline M3 two_angles(double a0, double a2) {  // $42b6e
  double s0, c0, s2, c2;
  sincos(a0, s0, c0);
  sincos(a2, s2, c2);
  M3 r;
  r.m[0] = c2;
  r.m[1] = 0;
  r.m[2] = s2;
  r.m[3] = -(s2 * s0);
  r.m[4] = c0;
  r.m[5] = c2 * s0;
  r.m[6] = -(s2 * c0);
  r.m[7] = -s0;
  r.m[8] = c2 * c0;
  return r;
}

}  // namespace render::rotation
