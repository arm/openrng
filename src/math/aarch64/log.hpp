/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <math/log.hpp>

#ifdef OPENRNG_USE_AOR
#include <arm_neon.h>
#include <cmath>
extern "C" {
#include <mathlib.h>
}

namespace openrng::math::neon {

using math::log;
inline float32x4_t log(float32x4_t x) { return _ZGVnN4v_logf(x); }
inline float64x2_t log(float64x2_t x) { return _ZGVnN2v_log(x); }

} // namespace openrng::math::neon

#ifdef HAVE_SVE
namespace openrng::math::sve {

using math::log;
inline svfloat32_t log(svfloat32_t x, svbool_t pg) {
  return _ZGVsMxv_logf(x, pg);
}
inline svfloat64_t log(svfloat64_t x, svbool_t pg) {
  return _ZGVsMxv_log(x, pg);
}

} // namespace openrng::math::sve
#endif
#else
#include <math/aarch64/neon/log.hpp>
namespace openrng::math::neon {
using native::log;
} // namespace openrng::math::neon
#ifdef HAVE_SVE
#include <math/aarch64/sve/log.hpp>
namespace openrng::math::sve {
using native::log;
} // namespace openrng::math::sve
#endif
#endif
