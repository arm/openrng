/*
 * SPDX-FileCopyrightText: <text>Copyright 2024, 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <distributions/kernels/exponential.hpp>
#include <math/aarch64/log.hpp>
#include <math/aarch64/neon/util.hpp>

namespace openrng::distribution::exponential {

template <> struct ICDF<CPUFeatures::neon> {
  template <openrng::FloatingPoint T>
  static int fill(Generator *generator, const int64_t n, T r[], const T a,
                  const T beta) {
    namespace ns = math::neon;

    assert(n > 0);
    assert(generator != nullptr);

    generator->fill(n, r);

    // Neon vectors have a fixed width of 16 bytes.
    constexpr int64_t lanes = 16 / sizeof(T);
    int64_t i = 0;
    for (; i <= n - lanes; i += lanes) {
      const auto log = ns::log(ns::ld1(r + i));
      ns::st1(r + i, ns::fma(log, ns::dup(-beta), ns::dup(a)));
    }
    for (; i < n; i++) {
      r[i] = -beta * math::log(r[i]) + a;
    }

    return VSL_ERROR_OK;
  }
};

#ifndef OPENRNG_USE_AOR
template <>
inline int ICDF<CPUFeatures::neon>::fill<double>(Generator *generator,
                                                 const int64_t n, double r[],
                                                 const double a,
                                                 const double beta) {
  assert(n > 0);
  assert(generator != nullptr);

  generator->fill(n, r);

  // Keep the T=double fill scalar to avoid vector overhead of calling scalar
  // log for small lane counts.
  for (int64_t i = 0; i < n; i++) {
    r[i] = -beta * math::log(r[i]) + a;
  }

  return VSL_ERROR_OK;
}
#endif

} // namespace openrng::distribution::exponential
