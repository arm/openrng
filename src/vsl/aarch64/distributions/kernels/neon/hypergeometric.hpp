/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#pragma once

#include <array>

#include <distributions/kernels/hypergeometric.hpp>
#include <math/log.hpp>
#include <utils/dynamic_array.hpp>

namespace openrng::distribution::hypergeometric {

template <> struct icdf<CPUFeatures::neon> {
  CanonicalParameters parameters;

  void run(Generator *generator, const int64_t N, int32_t *buffer,
           const CanonicalParameters &parameters_) {
    parameters = parameters_;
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

    const int64_t supportSize = parameters.supportUpperBound + 1;

    // Use recurrence when its estimated work N * (mode + 1)
    // is small relative to CDF setup work.
    if (N < supportSize / (parameters.mode + 1)) {
      generateByRecurrence(N, uniforms.data(), buffer);
      return;
    }

    // Store the CDF boundaries, where H[x + 1] = P(X <= x).
    DynamicArray<double> H(supportSize + 1);
    calculateH(H.data());

    const int acceleratorSize = 10 * supportSize;
    DynamicArray<int> A(acceleratorSize);
    // Map a uniform grid to candidates that do not exceed the ICDF result.
    // i.e. A[i] stores smallest x with H[x + 1] >= i / (A.size() - 1).
    calculateA(acceleratorSize, H.data(), A.data());
    const int maxAcceleratorIndex = acceleratorSize - 1;
    generateHypergeometricVariates(A.data(), H.data(), maxAcceleratorIndex,
                                   uniforms.data(), N, buffer);
  }

  inline double calculateInitialProbability() const {
    const int64_t n = parameters.n1 + parameters.n2;
    return std::exp(math::log_factorial_stirling(parameters.n2) +
                    math::log_factorial_stirling(n - parameters.k) -
                    math::log_factorial_stirling(n) -
                    math::log_factorial_stirling(parameters.n2 - parameters.k));
  }

  inline void generateByRecurrence(const int64_t N, const double *uniforms,
                                   int32_t *buffer) const {
    const double initialProbability = calculateInitialProbability();
    const double n1 = parameters.n1;
    const double n2 = parameters.n2;
    const double k = parameters.k;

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

  inline void calculateH(double *H) const {
    double p = calculateInitialProbability();
    const double n1 = parameters.n1;
    const double n2 = parameters.n2;
    const double k = parameters.k;

    H[0] = 0.0;
    H[1] = p;
    for (int64_t x = 0; x + 1 < parameters.supportUpperBound; x++) {
      const double x1 = x + 1.0;
      p *= ((n1 - x) * (k - x)) / (x1 * (n2 - k + x1));
      H[x + 2] = H[x + 1] + p;
    }

    // Keep the final CDF entry above one so lookup stays within the support.
    H[parameters.supportUpperBound + 1] = 1.001;
  }

  inline void calculateA(const int acceleratorSize, const double *H,
                         int *A) const {
    const int maxAcceleratorIndex = acceleratorSize - 1;
    int i = 0;
    for (int x = 0; i <= maxAcceleratorIndex; x++) {
      const double cdf = H[x + 1];

      // Find the last grid point at or below CDF(x).
      const int lastFillIndex = std::min(
          maxAcceleratorIndex, static_cast<int>(cdf * maxAcceleratorIndex));

      // Fill the consecutive grid points that map to this candidate.
      while (i <= lastFillIndex) {
        A[i++] = x;
      }
    }
  }

  inline void generateHypergeometricVariates(const int *A, const double *H,
                                             const int maxAcceleratorIndex,
                                             const double *uniforms,
                                             const int64_t sampleCount,
                                             int32_t *buffer) const {
    int64_t i = 0;
    for (; i + 1 < sampleCount; i += 2) {
      const double u0 = uniforms[i];
      const double u1 = uniforms[i + 1];
      int64_t x0 = A[static_cast<int>(maxAcceleratorIndex * u0)];
      int64_t x1 = A[static_cast<int>(maxAcceleratorIndex * u1)];
      while (u0 > H[x0 + 1]) {
        x0++;
      }
      while (u1 > H[x1 + 1]) {
        x1++;
      }
      buffer[i] = restore_result(parameters, x0);
      buffer[i + 1] = restore_result(parameters, x1);
    }

    if (i < sampleCount) {
      const double u = uniforms[i];
      int64_t x = A[static_cast<int>(maxAcceleratorIndex * u)];
      while (u > H[x + 1]) {
        x++;
      }
      buffer[i] = restore_result(parameters, x);
    }
  }
};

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
template <> struct h2pe<CPUFeatures::neon> {
  static constexpr int64_t maxBatchSize = 128;

  enum class SqueezeResult { accept, reject, inconclusive };

  Generator *generator;
  DynamicArray<double> centralPmf;
  int64_t cacheLowerBound;
  int64_t cacheUpperBound;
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
    build_central_pmf_cache(N);

    for (int64_t i = 0; i < N;) {
      const int64_t proposalCount = std::min(maxBatchSize, N - i);
      i += generate_batch(buffer + i, proposalCount);
    }
  }

  // Step 0: Compute constants and determine rectangle-and-exponential envelope.
  inline void step0_setup() {
    const double n = parameters.n1 + parameters.n2;
    const double n1 = parameters.n1;
    const double n2 = parameters.n2;
    const double k = parameters.k;

    A = math::log_factorial_stirling(parameters.mode) +
        math::log_factorial_stirling(parameters.n1 - parameters.mode) +
        math::log_factorial_stirling(parameters.k - parameters.mode) +
        math::log_factorial_stirling(parameters.n2 - parameters.k +
                                     parameters.mode);

    const int64_t modeToEdgeCount = static_cast<int64_t>(std::floor(
        1.5 * std::sqrt((n - k) * k * n1 * n2 / ((n - 1.0) * n * n))));

    const double D = modeToEdgeCount + 0.5;
    const int64_t leftBoundaryPoint = parameters.mode - modeToEdgeCount;
    const int64_t rightBoundaryPoint = parameters.mode + modeToEdgeCount + 1;
    xL = static_cast<double>(leftBoundaryPoint);
    xR = static_cast<double>(rightBoundaryPoint);

    const double kL = std::exp(
        A - math::log_factorial_stirling(leftBoundaryPoint) -
        math::log_factorial_stirling(parameters.n1 - leftBoundaryPoint) -
        math::log_factorial_stirling(parameters.k - leftBoundaryPoint) -
        math::log_factorial_stirling(parameters.n2 - parameters.k +
                                     leftBoundaryPoint));
    const double kR = std::exp(
        A - math::log_factorial_stirling(rightBoundaryPoint - 1) -
        math::log_factorial_stirling(parameters.n1 - rightBoundaryPoint + 1) -
        math::log_factorial_stirling(parameters.k - rightBoundaryPoint + 1) -
        math::log_factorial_stirling(parameters.n2 - parameters.k +
                                     rightBoundaryPoint - 1));

    lambdaL =
        -math::log((xL * (n2 - k + xL)) / ((n1 - xL + 1.0) * (k - xL + 1.0)));
    lambdaR =
        -math::log(((n1 - xR + 1.0) * (k - xR + 1.0)) / (xR * (n2 - k + xR)));

    p1 = 2.0 * D;
    p2 = p1 + kL / lambdaL;
    p3 = p2 + kR / lambdaR;
  }

  inline void build_central_pmf_cache(const int64_t N) {
    cacheLowerBound = xL;
    cacheUpperBound = xR - 1;
    int64_t cacheSize = cacheUpperBound - cacheLowerBound + 1;

    // For small buffers, cap the cache at N entries centred on the mode.
    if (N < cacheSize / 20) {
      const int64_t halfWidth = (N - 1) / 2;
      cacheLowerBound = parameters.mode - halfWidth;
      cacheUpperBound = parameters.mode + halfWidth;
      cacheSize = 2 * halfWidth + 1;
    }

    centralPmf.resize(cacheSize);
    // H2PE uses P(X = x) / P(X = mode), which is 1 at the mode.
    centralPmf[parameters.mode - cacheLowerBound] = 1.0;

    const double n1PlusOne = parameters.n1 + 1.0;
    const double kPlusOne = parameters.k + 1.0;
    const double n2MinusK = parameters.n2 - parameters.k;

    // Build both sides from the known mode value using adjacent PMF ratios.
    for (int64_t x = parameters.mode + 1; x <= cacheUpperBound; x++) {
      centralPmf[x - cacheLowerBound] =
          centralPmf[x - 1 - cacheLowerBound] *
          (((n1PlusOne - x) * (kPlusOne - x)) / (x * (n2MinusK + x)));
    }

    for (int64_t x = parameters.mode; x > cacheLowerBound; x--) {
      centralPmf[x - 1 - cacheLowerBound] =
          centralPmf[x - cacheLowerBound] *
          ((x * (n2MinusK + x)) / ((n1PlusOne - x) * (kPlusOne - x)));
    }
  }

  inline int64_t generate_batch(int32_t *buffer, const int64_t proposalCount) {
    std::array<double, 2 * maxBatchSize> uniforms;
    generator->fill(2 * proposalCount, uniforms.data());

    int64_t acceptedCount = 0;
    for (int64_t i = 0; i < proposalCount; i++) {
      const double u = uniforms[2 * i] * p3;
      double v = uniforms[2 * i + 1];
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

      if (!candidateValid || !step4_accept_candidate(y, v)) {
        continue;
      }
      buffer[acceptedCount++] = restore_result(parameters, y);
    }
    return acceptedCount;
  }

  // Step 1: Generate a candidate from the central region.
  inline bool step1_rectangle_candidate(const double u, int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xL + u));
    return true;
  }

  // Step 2: Generate a candidate from the left tail.
  inline bool step2_left_tail_candidate(const double u, double &v,
                                        int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xL + math::log(v) / lambdaL));
    if (y < parameters.supportLowerBound) {
      return false;
    }
    v *= (u - p1) * lambdaL;
    return true;
  }

  // Step 3: Generate a candidate from the right tail.
  inline bool step3_right_tail_candidate(const double u, double &v,
                                         int64_t &y) const {
    y = static_cast<int64_t>(std::floor(xR - math::log(v) / lambdaR));
    if (y > parameters.supportUpperBound) {
      return false;
    }
    v *= (u - p2) * lambdaR;
    return true;
  }

  // Step 4: Perform the acceptance/rejection test.
  inline bool step4_accept_candidate(const int64_t y, const double v) const {
    if (cacheLowerBound <= y && y <= cacheUpperBound) {
      return v <= centralPmf[y - cacheLowerBound];
    }

    if (parameters.mode < 100 || y <= 50) {
      return step4_1_recurrence(y, v);
    }

    const double logV = math::log(v);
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
    const int64_t start =
        y < cacheLowerBound ? cacheLowerBound : cacheUpperBound;
    double f = centralPmf[start - cacheLowerBound];

    const double n1PlusOne = parameters.n1 + 1.0;
    const double kPlusOne = parameters.k + 1.0;
    const double n2MinusK = parameters.n2 - parameters.k;

    if (start < y) {
      for (int64_t i = start + 1; i <= y; i++) {
        f *= ((n1PlusOne - i) * (kPlusOne - i)) / (i * (n2MinusK + i));
      }
    } else if (start > y) {
      for (int64_t i = y + 1; i <= start; i++) {
        f *= (i * (n2MinusK + i)) / ((n1PlusOne - i) * (kPlusOne - i));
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
    const double logScaledPmf =
        A - math::log_factorial_stirling(y) -
        math::log_factorial_stirling(parameters.n1 - y) -
        math::log_factorial_stirling(parameters.k - y) -
        math::log_factorial_stirling(parameters.n2 - parameters.k + y);
    return logV <= logScaledPmf;
  }
};

template <> struct H2PE<CPUFeatures::neon> {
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
      h2pe<CPUFeatures::neon>().run(generator, N, buffer, parameters);
    } else {
      icdf<CPUFeatures::neon>().run(generator, N, buffer, parameters);
    }
    return VSL_ERROR_OK;
  }
};

} // namespace openrng::distribution::hypergeometric
