/*
 * SPDX-FileCopyrightText: <text>Copyright 2024, 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <math/util.hpp>

#include <arm_neon.h>

namespace openrng::math::neon {

inline int v_any_u64(uint64x2_t x) { return vpaddd_u64(x) != 0; }
inline int v_any_u32(uint32x4_t x) { return v_any_u64(as<uint64x2_t>(x)); }

constexpr inline float32x4_t dup(float x) { return float32x4_t{x, x, x, x}; }
constexpr inline float64x2_t dup(double x) { return float64x2_t{x, x}; }
constexpr inline uint32x4_t dup(uint32_t x) { return uint32x4_t{x, x, x, x}; }
constexpr inline uint64x2_t dup(uint64_t x) { return uint64x2_t{x, x}; }

inline float32x4_t ld1(const float *p) { return vld1q_f32(p); }
inline float64x2_t ld1(const double *p) { return vld1q_f64(p); }

inline void st1(float *p, float32x4_t x) { vst1q_f32(p, x); }
inline void st1(double *p, float64x2_t x) { vst1q_f64(p, x); }

inline float32x4x2_t ld2(const float *p) { return vld2q_f32(p); }
inline float64x2x2_t ld2(const double *p) { return vld2q_f64(p); }

inline float32x4x2_t create2(float32x4_t x, float32x4_t y) {
  return {
      {x, y}
  };
}
inline float64x2x2_t create2(float64x2_t x, float64x2_t y) {
  return {
      {x, y}
  };
}

inline void st2(float *p, float32x4x2_t x) { vst2q_f32(p, x); }
inline void st2(double *p, float64x2x2_t x) { vst2q_f64(p, x); }

inline float32x4_t neg(float32x4_t x) { return vnegq_f32(x); }
inline float64x2_t neg(float64x2_t x) { return vnegq_f64(x); }

inline float32x4_t sqrt(float32x4_t x) { return vsqrtq_f32(x); }
inline float64x2_t sqrt(float64x2_t x) { return vsqrtq_f64(x); }

inline float32x4_t fma(float32x4_t x, float32x4_t y, float32x4_t z) {
  return vfmaq_f32(z, x, y);
}
inline float64x2_t fma(float64x2_t x, float64x2_t y, float64x2_t z) {
  return vfmaq_f64(z, x, y);
}

} // namespace openrng::math::neon
