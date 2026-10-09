/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#ifdef OPENRNG_USE_AOR
#include <arm_neon.h>
extern "C" {
#include <mathlib.h>
}

// AOR returns sine then cosine, despite the cexpipi symbol names.
namespace openrng::math::neon {

inline float32x4x2_t sincospi(float32x4_t x) { return _ZGVnN4v_cexpipif(x); }
inline float64x2x2_t sincospi(float64x2_t x) { return _ZGVnN2v_cexpipi(x); }

} // namespace openrng::math::neon

#ifdef HAVE_SVE
namespace openrng::math::sve {

inline svfloat32x2_t sincospi(svbool_t p, svfloat32_t x) {
  return _ZGVsMxv_cexpipif(x, p);
}
inline svfloat64x2_t sincospi(svbool_t p, svfloat64_t x) {
  return _ZGVsMxv_cexpipi(x, p);
}

} // namespace openrng::math::sve
#endif
#endif
