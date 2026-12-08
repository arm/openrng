/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <distributions/kernels/hypergeometric.hpp>
#include <generator/generator.hpp>
#include <openrng.h>
#include <utils/choose_distribution_kernel.hpp>

namespace openrng::distribution::hypergeometric {

int fill(const int64_t method, Generator *generator, const int64_t n,
         int32_t r[], const int64_t l, const int64_t s, const int64_t m) {
  if (n < 0 || generator == nullptr) {
    return VSL_ERROR_BADARGS;
  }

  if (r == nullptr) {
    return VSL_ERROR_BADARGS;
  }

  if (l < 0 || s < 0 || m < 0 || s > l || m > l) {
    return VSL_ERROR_BADARGS;
  }

  if (n == 0) {
    return VSL_ERROR_OK;
  }

  switch (method) {
  case VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE:
    return choose<H2PE>(generator, n, r, l, s, m);
  default:
    return VSL_ERROR_BADARGS;
  }
}

} // namespace openrng::distribution::hypergeometric
