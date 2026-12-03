/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <generator/generator.hpp>
#include <openrng.h>
#include <utils/cpu_features.hpp>
#include <utils/dynamic_array.hpp>

namespace openrng::distribution::hypergeometric {

enum class OutputTransform {
  unchanged,
  complementarySample,
  complementaryMarked,
  bothComplements,
};

struct CanonicalParameters {
  int64_t n1;
  int64_t n2;
  int64_t k;
  int64_t supportLowerBound;
  int64_t supportUpperBound;
  int64_t mode;
  OutputTransform transform;
};

// Use the marked-population and sample-size complement symmetries to select
// one of four equivalent parameterisations, such that n1 <= n2 and k <= l / 2.
// Generated values are subsequently mapped back to the requested distribution.
inline CanonicalParameters canonicalise(const int64_t l, const int64_t s,
                                        const int64_t m) {
  const bool markedUnchanged = m <= l - m;
  const bool sampleUnchanged = s < l - s;

  OutputTransform transform;
  if (markedUnchanged && sampleUnchanged) {
    transform = OutputTransform::unchanged;
  } else if (markedUnchanged) {
    transform = OutputTransform::complementarySample;
  } else if (sampleUnchanged) {
    transform = OutputTransform::complementaryMarked;
  } else {
    transform = OutputTransform::bothComplements;
  }

  const int64_t n1 = std::min(m, l - m);
  const int64_t n2 = std::max(m, l - m);
  const int64_t k = std::min(s, l - s);

  // Calculate the support range of the canonical distribution.
  const int64_t supportLowerBound = std::max(int64_t{0}, k - n2);
  const int64_t supportUpperBound = std::min(n1, k);
  const int64_t mode = ((k + 1) * (n1 + 1)) / (l + 2);

  return {n1, n2, k, supportLowerBound, supportUpperBound, mode, transform};
}

// Undo the two hypergeometric symmetries and map the canonical result
// back to the requested distribution.
inline int64_t restore_result(const CanonicalParameters &parameters,
                              const int64_t y) {
  switch (parameters.transform) {
  case OutputTransform::unchanged:
    return y;
  case OutputTransform::complementarySample:
    return parameters.n1 - y;
  case OutputTransform::complementaryMarked:
    return parameters.k - y;
  case OutputTransform::bothComplements:
    return parameters.n2 - parameters.k + y;
  }
  return y;
}

inline double log_factorial(const int64_t value) {
  assert(value >= 0);
  return std::lgamma(value + 1.0);
}

// Approximate log(1 + x) using its Taylor series:
// x - x^2 / 2 + x^3 / 3.
inline double log1p_approx(const double value) {
  return value * (1.0 + value * (-0.5 + value / 3.0));
}

// Compute a term in the error bound for the cubic log1p approximation.
inline double log1p_remainder_term(const double coefficient,
                                   const double value) {
  const double squared = value * value;
  double result = coefficient * squared * squared;
  if (value < 0.0) {
    result /= 1.0 + value;
  }
  return result;
}

template <CPUFeatures> struct icdf {};

template <> struct icdf<CPUFeatures::generic> {
  void run(Generator *generator, const int64_t N, int32_t *buffer,
           const CanonicalParameters &parameters) {
    assert(parameters.supportLowerBound == 0);

    // Handle deterministic case without consuming uniform variates.
    if (parameters.supportLowerBound == parameters.supportUpperBound) {
      const int32_t value = restore_result(parameters, 0);
      for (int64_t i = 0; i < N; i++) {
        buffer[i] = value;
      }
      return;
    }

    DynamicArray<double> uniforms(N);
    generator->fill(N, uniforms.data());

    const double n1 = parameters.n1;
    const double n2 = parameters.n2;
    const double k = parameters.k;

    // Compute P(X = 0), the base case for the recurrence relation.
    const int64_t n = parameters.n1 + parameters.n2;
    const double initialProbability = std::exp(
        log_factorial(parameters.n2) + log_factorial(n - parameters.k) -
        log_factorial(n) - log_factorial(parameters.n2 - parameters.k));

    for (int64_t i = 0; i < N; i++) {
      double u = uniforms[i];
      double p = initialProbability;
      int64_t x = 0;

      // Find the smallest x such that CDF(x) >= u using the PMF recurrence.
      while (u > p && x < parameters.supportUpperBound) {
        const double x1 = x + 1.0;
        u -= p;
        p *= ((n1 - x) * (k - x)) / (x1 * (n2 - k + x1));
        x++;
      }
      buffer[i] = restore_result(parameters, x);
    }
  }
};

template <CPUFeatures> struct h2pe {};

/**
 * H2PE (Hypergeometric, Two Points, Exponentials)
 * generates hypergeometric elements using an accept/reject approach.
 *
 * Based on:
 * Kachitvichyanukul, Voratas and Schmeiser, Bruce W.,
 * "Computer generation of hypergeometric random variates",
 * Journal of Statistical Computation and Simulation Vol. 22, 1985,
 * pp. 127-145.
 */
template <> struct h2pe<CPUFeatures::generic> {
  enum class SqueezeResult { accept, reject, inconclusive };

  Generator *generator;
  CanonicalParameters parameters;
  double A;
  double xL;
  double xR;
  double lambdaL;
  double lambdaR;
  double p1;
  double p2;
  double p3;

  void run(Generator *generator_, const int64_t N, int32_t buffer[],
           const CanonicalParameters &parameters_) {
    generator = generator_;
    parameters = parameters_;
    step0_setup();

    for (int64_t i = 0; i < N; i++) {
      buffer[i] = generate();
    }
  }

  // Step 0: Compute constants and determine rectangle-and-exponential envelope.
  inline void step0_setup() {
    const double n = parameters.n1 + parameters.n2;
    const double n1 = parameters.n1;
    const double n2 = parameters.n2;
    const double k = parameters.k;

    A = log_factorial(parameters.mode) +
        log_factorial(parameters.n1 - parameters.mode) +
        log_factorial(parameters.k - parameters.mode) +
        log_factorial(parameters.n2 - parameters.k + parameters.mode);

    const int64_t modeToEdgeCount = static_cast<int64_t>(std::floor(
        1.5 * std::sqrt((n - k) * k * n1 * n2 / ((n - 1.0) * n * n))));

    const double D = modeToEdgeCount + 0.5;
    const int64_t leftBoundaryPoint = parameters.mode - modeToEdgeCount;
    const int64_t rightBoundaryPoint = parameters.mode + modeToEdgeCount + 1;
    xL = static_cast<double>(leftBoundaryPoint);
    xR = static_cast<double>(rightBoundaryPoint);

    const double kL = std::exp(
        A - log_factorial(leftBoundaryPoint) -
        log_factorial(parameters.n1 - leftBoundaryPoint) -
        log_factorial(parameters.k - leftBoundaryPoint) -
        log_factorial(parameters.n2 - parameters.k + leftBoundaryPoint));
    const double kR = std::exp(
        A - log_factorial(rightBoundaryPoint - 1) -
        log_factorial(parameters.n1 - rightBoundaryPoint + 1) -
        log_factorial(parameters.k - rightBoundaryPoint + 1) -
        log_factorial(parameters.n2 - parameters.k + rightBoundaryPoint - 1));

    lambdaL =
        -std::log((xL * (n2 - k + xL)) / ((n1 - xL + 1.0) * (k - xL + 1.0)));
    lambdaR =
        -std::log(((n1 - xR + 1.0) * (k - xR + 1.0)) / (xR * (n2 - k + xR)));

    p1 = 2.0 * D;
    p2 = p1 + kL / lambdaL;
    p3 = p2 + kR / lambdaR;
  }

  inline int64_t generate() {
    while (true) {
      double uniforms[2];
      generator->fill(2, uniforms);
      const double u = uniforms[0] * p3;
      double v = uniforms[1];
      int64_t y;
      bool candidateValid;

      // H2PE assumes that both uniform variates are in (0, 1).
      if (u <= 0.0 || v <= 0.0) {
        continue;
      }

      if (u < p1) {
        candidateValid = step1_rectangle_candidate(u, y);
      } else if (u <= p2) {
        candidateValid = step2_left_tail_candidate(u, v, y);
      } else {
        candidateValid = step3_right_tail_candidate(u, v, y);
      }

      if (candidateValid && step4_accept_candidate(y, v)) {
        return restore_result(parameters, y);
      }
    }
  }

  // Step 1: Generate a candidate from the central region.
  inline bool step1_rectangle_candidate(const double u, int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xL + u));
    return true;
  }

  // Step 2: Generate a candidate from the left tail.
  inline bool step2_left_tail_candidate(const double u, double &v,
                                        int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xL + std::log(v) / lambdaL));
    if (y < parameters.supportLowerBound) {
      return false;
    }
    v *= (u - p1) * lambdaL;
    return true;
  }

  // Step 3: Generate a candidate from the right tail.
  inline bool step3_right_tail_candidate(const double u, double &v,
                                         int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xR - std::log(v) / lambdaR));
    if (y > parameters.supportUpperBound) {
      return false;
    }
    v *= (u - p2) * lambdaR;
    return true;
  }

  // Step 4: Perform the acceptance/rejection test.
  inline bool step4_accept_candidate(const int64_t y, const double v) const {
    if (parameters.mode < 100 || y <= 50) {
      return step4_1_recurrence(y, v);
    }

    const double logV = std::log(v);
    const SqueezeResult result = step4_2_squeeze(y, logV);
    if (result == SqueezeResult::accept) {
      return true;
    }
    if (result == SqueezeResult::reject) {
      return false;
    }
    return step4_3_final_test(y, logV);
  }

  // Step 4.1: Test the candidate via a recurrence relation.
  inline bool step4_1_recurrence(const int64_t y, const double v) const {
    double f = 1.0;
    if (parameters.mode < y) {
      for (int64_t i = parameters.mode + 1; i <= y; i++) {
        f *= ((parameters.n1 - i + 1.0) * (parameters.k - i + 1.0)) /
             (i * (parameters.n2 - parameters.k + i));
      }
    } else if (parameters.mode > y) {
      for (int64_t i = y + 1; i <= parameters.mode; i++) {
        f *= (i * (parameters.n2 - parameters.k + i)) /
             ((parameters.n1 - i + 1.0) * (parameters.k - i + 1.0));
      }
    }
    return v <= f;
  }

  // Step 4.2: Apply the upper and lower squeeze bounds.
  inline SqueezeResult step4_2_squeeze(const int64_t y,
                                       const double logV) const {
    const double y1 = y + 1;
    const double yM = y - parameters.mode;
    const double yn = parameters.n1 - y + 1;
    const double yk = parameters.k - y + 1;
    const double nk = parameters.n2 - parameters.k + y1;

    const double r = -yM / y1;
    const double s = yM / yn;
    const double t = yM / yk;
    const double e = -yM / nk;
    const double g = yn * yk / (y1 * nk) - 1.0;
    const double dg = g < 0.0 ? 1.0 + g : 1.0;
    const double gUpper = log1p_approx(g);
    const double gLower = gUpper - (g * g) * (g * g) / (4.0 * dg);

    const double xM = parameters.mode + 0.5;
    const double xn = parameters.n1 - parameters.mode + 0.5;
    const double xk = parameters.k - parameters.mode + 0.5;
    const double nM = parameters.n2 - parameters.k + xM;

    const double upperBound = xM * log1p_approx(r) + xn * log1p_approx(s) +
                              xk * log1p_approx(t) + nM * log1p_approx(e) +
                              y * gUpper - parameters.mode * gLower + 0.0034;
    if (logV > upperBound) {
      return SqueezeResult::reject;
    }

    const double lowerBound =
        upperBound -
        0.25 * (log1p_remainder_term(xM, r) + log1p_remainder_term(xn, s) +
                log1p_remainder_term(xk, t) + log1p_remainder_term(nM, e)) +
        (y + parameters.mode) * (gLower - gUpper) - 0.0078;
    if (logV < lowerBound) {
      return SqueezeResult::accept;
    }
    return SqueezeResult::inconclusive;
  }

  // Step 4.3: Perform the final acceptance/rejection test.
  inline bool step4_3_final_test(const int64_t y, const double logV) const {
    const double logScaledPmf = A - log_factorial(y) -
                                log_factorial(parameters.n1 - y) -
                                log_factorial(parameters.k - y) -
                                log_factorial(parameters.n2 - parameters.k + y);
    return logV <= logScaledPmf;
  }
};

template <CPUFeatures> struct H2PE {};

template <> struct H2PE<CPUFeatures::generic> {
  static int fill(Generator *generator, const int64_t N, int32_t buffer[],
                  const int64_t l, const int64_t s, const int64_t m) {
    assert(N > 0);
    assert(generator != nullptr);

    const CanonicalParameters parameters = canonicalise(l, s, m);

    /*
      H2PE is used when mode - supportLowerBound >= 40 and
      supportLowerBound < supportUpperBound.
      For cases where this is not satisfied, we use inverse transform.
    */
    if (parameters.mode - parameters.supportLowerBound >= 40 &&
        parameters.supportLowerBound < parameters.supportUpperBound) {
      h2pe<CPUFeatures::generic>().run(generator, N, buffer, parameters);
    } else {
      icdf<CPUFeatures::generic>().run(generator, N, buffer, parameters);
    }
    return VSL_ERROR_OK;
  }
};

} // namespace openrng::distribution::hypergeometric
