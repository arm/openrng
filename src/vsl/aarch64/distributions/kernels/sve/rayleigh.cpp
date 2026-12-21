/*
 * SPDX-FileCopyrightText: <text>Copyright 2024, 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#include <distributions/kernels/sve/rayleigh.hpp>

#include <math/aarch64/log.hpp>
#include <math/aarch64/sve/util.hpp>

namespace openrng::distribution::rayleigh {

template <openrng::FloatingPoint T>
int ICDF<CPUFeatures::sve>::fill(Generator *generator, const int64_t n, T r[],
                                 const T a, const T beta) {
  assert(n > 0);
  assert(generator != nullptr);

  generator->fill(n, r);

#ifdef OPENRNG_USE_AOR
  namespace ns = math::sve;

  const int64_t lanes = svcntb() / sizeof(T);
  const auto ptrue = ns::ptrue<T>();
  int64_t i = 0;
  for (; n - i >= lanes; i += lanes) {
    const auto log = ns::log(svld1(ptrue, r + i), ptrue);
    const auto radius = svsqrt_x(ptrue, svneg_x(ptrue, log));
    svst1(ptrue, r + i, svmla_x(ptrue, ns::dup(a), radius, beta));
  }
  if (i < n) {
    const auto p = ns::whilelt<T>(i, n);
    const auto log = ns::log(svld1(p, r + i), p);
    const auto radius = svsqrt_x(p, svneg_x(p, log));
    svst1(p, r + i, svmla_x(p, ns::dup(a), radius, beta));
  }
#else
  for (int64_t i = 0; i < n; i++) {
    r[i] = beta * std::sqrt(-math::log(r[i])) + a;
  }
#endif

  return VSL_ERROR_OK;
}

template int ICDF<CPUFeatures::sve>::fill(Generator *, const int64_t, float[],
                                          const float, const float);
template int ICDF<CPUFeatures::sve>::fill(Generator *, const int64_t, double[],
                                          const double, const double);

} // namespace openrng::distribution::rayleigh
