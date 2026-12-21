/*
 * SPDX-FileCopyrightText: <text>Copyright 2024, 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <distributions/kernels/rayleigh.hpp>
#include <math/aarch64/log.hpp>
#include <math/aarch64/neon/util.hpp>

namespace openrng::distribution::rayleigh {

template <> struct ICDF<CPUFeatures::neon> {
  template <openrng::FloatingPoint T>
  static int fill(Generator *generator, const int64_t n, T r[], const T a,
                  const T beta) {
    assert(n > 0);
    assert(generator != nullptr);

    generator->fill(n, r);

    int64_t i = 0;
#ifdef OPENRNG_USE_AOR
    namespace ns = math::neon;

    constexpr int64_t lanes = 16 / sizeof(T);
    for (; n - i >= lanes; i += lanes) {
      const auto radius = ns::sqrt(ns::neg(ns::log(ns::ld1(r + i))));
      ns::st1(r + i, ns::fma(radius, ns::dup(beta), ns::dup(a)));
    }
#endif
    for (; i < n; i++) {
      r[i] = beta * std::sqrt(-math::log(r[i])) + a;
    }

    return VSL_ERROR_OK;
  }
};

} // namespace openrng::distribution::rayleigh
