/*
 * SPDX-FileCopyrightText: <text>Copyright 2024, 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <utils/concepts.hpp>

#include <arm_sve.h>
#include <cstdint>

namespace openrng::math::sve {

inline svfloat32_t dup(float x) { return svdup_f32(x); }
inline svfloat64_t dup(double x) { return svdup_f64(x); }

template <openrng::FloatingPoint T> inline svbool_t ptrue();

template <> inline svbool_t ptrue<float>() { return svptrue_b32(); }
template <> inline svbool_t ptrue<double>() { return svptrue_b64(); }

template <openrng::FloatingPoint T>
inline svbool_t whilelt(int64_t i, int64_t n);

template <> inline svbool_t whilelt<float>(int64_t i, int64_t n) {
  return svwhilelt_b32(i, n);
}

template <> inline svbool_t whilelt<double>(int64_t i, int64_t n) {
  return svwhilelt_b64(i, n);
}

template <int N> inline svfloat32_t horner(svfloat32_t x, const float poly[]) {
  const auto pg = svptrue_b32();
  auto p = svmla_x(pg, svdup_f32(poly[N - 1]), x, poly[N]);
  for (int i = N - 2; i >= 0; i--) {
    p = svmad_x(pg, x, p, poly[i]);
  }
  return p;
}

template <int N> inline svfloat64_t horner(svfloat64_t x, const double poly[]) {
  const auto pg = svptrue_b64();
  auto p = svmla_x(pg, svdup_f64(poly[N - 1]), x, poly[N]);
  for (int i = N - 2; i >= 0; i--) {
    p = svmad_x(pg, x, p, poly[i]);
  }
  return p;
}

} // namespace openrng::math::sve
