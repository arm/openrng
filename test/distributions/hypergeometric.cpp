/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <openrng.h>
#include <refng_vsl.h>
#include <utils/golden/hypergeometric.hpp>
#include <utils/names_map.hpp>

#include <algorithm>
#include <tuple>
#include <vector>

using Catch::Matchers::WithinRel;
using std::vector;

namespace {

double calculateMean(const vector<int> &buffer) {
  double mean = 0.0;
  for (const int value : buffer) {
    mean += value;
  }
  return mean / buffer.size();
}

double calculateVariance(const vector<int> &buffer) {
  const double mean = calculateMean(buffer);
  double variance = 0.0;
  for (const int value : buffer) {
    const double difference = value - mean;
    variance += difference * difference;
  }
  return variance / (buffer.size() - 1);
}

} // namespace

TEST_CASE("Hypergeometric bad arguments", "[hypergeometric]") {
  const int n = 100;
  const int l = 20;
  const int s = 5;
  const int m = 7;
  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  int buffer[n];

  VSLStreamStatePtr stream;
  int errcode = VSL_ERROR_OK;

  errcode = vslNewStream(&stream, VSL_BRNG_MCG59, 0);
  REQUIRE(errcode == VSL_ERROR_OK);

  SECTION("Testing the first parameter (method)") {
    errcode = viRngHypergeometric(0xffff, stream, n, buffer, l, s, m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  SECTION("Testing the second parameter (stream)") {
    errcode = viRngHypergeometric(method, nullptr, n, buffer, l, s, m);
    REQUIRE(errcode == VSL_ERROR_NULL_PTR);
  }

  SECTION("Testing the third parameter (size)") {
    errcode = viRngHypergeometric(method, stream, -1, buffer, l, s, m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  SECTION("Testing the fourth parameter (buffer)") {
    errcode = viRngHypergeometric(method, stream, n, nullptr, l, s, m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  SECTION("Testing the fifth parameter (lot size)") {
    errcode = viRngHypergeometric(method, stream, n, buffer, -1, s, m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  SECTION("Testing the sixth parameter (sample size)") {
    const int bad_s = GENERATE_COPY(-1, l + 1);
    errcode = viRngHypergeometric(method, stream, n, buffer, l, bad_s, m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  SECTION("Testing the seventh parameter (marked elements)") {
    const int bad_m = GENERATE_COPY(-1, l + 1);
    errcode = viRngHypergeometric(method, stream, n, buffer, l, s, bad_m);
    REQUIRE(errcode == VSL_ERROR_BADARGS);
  }

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric H2PE output is within support", "[hypergeometric]") {
  constexpr int n = 10000;
  constexpr int l = 1000;
  const int s = GENERATE_COPY(400, 500, 600);
  const int m = GENERATE_COPY(100, 110, 300, 500, 700, 890);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const int supportLower = std::max(0, s + m - l);
  const int supportUpper = std::min(s, m);
  CAPTURE(n, l, s, m, seed, supportLower, supportUpper);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (const int value : buffer) {
    REQUIRE(supportLower <= value);
    REQUIRE(value <= supportUpper);
  }

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric H2PE output has approximately expected mean",
          "[hypergeometric]") {
  constexpr int n = 100'000;
  constexpr int l = 1000;
  const int s = GENERATE_COPY(400, 500, 600);
  const int m = GENERATE_COPY(100, 110, 300, 500, 700, 890);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const double expectedMean = static_cast<double>(s) * m / l;
  constexpr double allowedRelativeError = 0.01; // 1% error
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  const double mean = calculateMean(buffer);
  CAPTURE(mean, expectedMean);
  REQUIRE_THAT(mean, WithinRel(expectedMean, allowedRelativeError));

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric H2PE output has approximately expected variance",
          "[hypergeometric]") {
  constexpr int n = 100'000;
  constexpr int l = 1000;
  const int s = GENERATE_COPY(400, 500, 600);
  const int m = GENERATE_COPY(100, 110, 300, 500, 700, 890);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const double markedFraction = static_cast<double>(m) / l;
  const double expectedVariance =
      s * markedFraction * (1.0 - markedFraction) * (l - s) / (l - 1.0);
  constexpr double allowedRelativeError = 0.05; // 5% error
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  const double variance = calculateVariance(buffer);
  CAPTURE(variance, expectedVariance);
  REQUIRE_THAT(variance, WithinRel(expectedVariance, allowedRelativeError));

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric H2PE output matches refng", "[hypergeometric]") {
  constexpr int n = 10'000;
  constexpr int l = 1000;
  const int s = GENERATE_COPY(400, 500, 600);
  const int m = GENERATE_COPY(100, 110, 300, 500, 700, 890);
  const int seed = GENERATE_COPY(0, 0x123);
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr vslStream, refStream;
  int errcode = vslNewStream(&vslStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refNewStream(&refStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> vslBuffer(n);
  errcode =
      viRngHypergeometric(method, vslStream, n, vslBuffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> refBuffer(n);
  errcode =
      riRngHypergeometric(method, refStream, n, refBuffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (int i = 0; i < n; i++) {
    CAPTURE(i);
    REQUIRE(vslBuffer[i] == refBuffer[i]);
  }

  errcode = vslDeleteStream(&vslStream);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refDeleteStream(&refStream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric H2PE matches refng across buffer sizes",
          "[hypergeometric]") {
  constexpr int valuesToGenerate = 600;
  constexpr int l = 1000;
  const int s = GENERATE_COPY(400, 600);
  const int m = GENERATE_COPY(100, 300, 500, 700);
  const int bufferSize = GENERATE_COPY(1, 2, 3, 100, valuesToGenerate);
  const int seed = GENERATE_COPY(0, 1, 0x123);
  CAPTURE(valuesToGenerate, l, s, m, bufferSize, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr vslStream, refStream;
  int errcode = vslNewStream(&vslStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refNewStream(&refStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  // We test generation of valuesToGenerate numbers, either by filling a buffer
  // of size valuesToGenerate or smaller. To keep the testing simple, we
  // require valuesToGenerate to be divisible by bufferSize.
  REQUIRE((valuesToGenerate / bufferSize) * bufferSize == valuesToGenerate);

  vector<int> vslBuffer(bufferSize);
  vector<int> refBuffer(bufferSize);
  for (int i = 0; i < valuesToGenerate; i += bufferSize) {
    errcode = viRngHypergeometric(method, vslStream, bufferSize,
                                  vslBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    errcode = riRngHypergeometric(method, refStream, bufferSize,
                                  refBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    for (int j = 0; j < bufferSize; j++) {
      CAPTURE(i, j);
      REQUIRE(vslBuffer[j] == refBuffer[j]);
    }
  }

  errcode = vslDeleteStream(&vslStream);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refDeleteStream(&refStream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF deterministic output does not advance streams",
          "[hypergeometric]") {
  using Parameters = std::tuple<int, int, int, int>;
  const auto [l, s, m, expected] = GENERATE(table<int, int, int, int>({
      Parameters{0,  0,  0,  0}, // Empty population, l = 0
      Parameters{20, 0,  7,  0}, // Empty sample, s = 0
      Parameters{20, 5,  0,  0}, // No marked elements, m = 0
      Parameters{20, 20, 7,  7}, // Sample is the whole population, s = l
      Parameters{20, 5,  20, 5}, // All elements are marked, m = l
  }));
  constexpr int n = 100;
  constexpr int stateCheckSize = 10;
  constexpr int seed = 0;
  CAPTURE(n, l, s, m, expected, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream, controlStream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);
  errcode = vslNewStream(&controlStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (int i = 0; i < n; i++) {
    CAPTURE(i);
    REQUIRE(buffer[i] == expected);
  }

  vector<float> postCallUniforms(stateCheckSize),
      controlUniforms(stateCheckSize);
  errcode = vsRngUniform(VSL_RNG_METHOD_UNIFORM_STD, stream, stateCheckSize,
                         postCallUniforms.data(), 0.0F, 1.0F);
  REQUIRE(errcode == VSL_ERROR_OK);
  errcode = vsRngUniform(VSL_RNG_METHOD_UNIFORM_STD, controlStream,
                         stateCheckSize, controlUniforms.data(), 0.0F, 1.0F);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (int i = 0; i < stateCheckSize; i++) {
    CAPTURE(i);
    REQUIRE(postCallUniforms[i] == controlUniforms[i]);
  }

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
  errcode = vslDeleteStream(&controlStream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF output is within support", "[hypergeometric]") {
  constexpr int n = 10000;
  constexpr int l = 160;
  const int s = GENERATE_COPY(64, 78, 96);
  const int m = GENERATE_COPY(16, 48, 80, 112, 144);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const int supportLower = std::max(0, s + m - l);
  const int supportUpper = std::min(s, m);
  CAPTURE(n, l, s, m, seed, supportLower, supportUpper);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (const int value : buffer) {
    REQUIRE(supportLower <= value);
    REQUIRE(value <= supportUpper);
  }

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF output has approximately expected mean",
          "[hypergeometric]") {
  constexpr int n = 100'000;
  constexpr int l = 160;
  const int s = GENERATE_COPY(64, 78, 96);
  const int m = GENERATE_COPY(16, 48, 80, 112, 144);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const double expectedMean = static_cast<double>(s) * m / l;
  constexpr double allowedRelativeError = 0.01; // 1% error
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  const double mean = calculateMean(buffer);
  CAPTURE(mean, expectedMean);
  REQUIRE_THAT(mean, WithinRel(expectedMean, allowedRelativeError));

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF output has approximately expected variance",
          "[hypergeometric]") {
  constexpr int n = 100'000;
  constexpr int l = 160;
  const int s = GENERATE_COPY(64, 78, 96);
  const int m = GENERATE_COPY(16, 48, 80, 112, 144);
  const double seed = GENERATE_COPY(0, 1, 0x123);
  const double markedFraction = static_cast<double>(m) / l;
  const double expectedVariance =
      s * markedFraction * (1.0 - markedFraction) * (l - s) / (l - 1.0);
  constexpr double allowedRelativeError = 0.05; // 5% error
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr stream;
  int errcode = vslNewStream(&stream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> buffer(n);
  errcode = viRngHypergeometric(method, stream, n, buffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  const double variance = calculateVariance(buffer);
  CAPTURE(variance, expectedVariance);
  REQUIRE_THAT(variance, WithinRel(expectedVariance, allowedRelativeError));

  errcode = vslDeleteStream(&stream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF output matches refng", "[hypergeometric]") {
  constexpr int n = 10'000;
  constexpr int l = 20;
  const int s = GENERATE_COPY(5, 10, 15);
  const int m = GENERATE_COPY(3, 7, 10, 13, 17);
  const int seed = GENERATE_COPY(0, 0x123);
  CAPTURE(n, l, s, m, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr vslStream, refStream;
  int errcode = vslNewStream(&vslStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refNewStream(&refStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> vslBuffer(n);
  errcode =
      viRngHypergeometric(method, vslStream, n, vslBuffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  vector<int> refBuffer(n);
  errcode =
      riRngHypergeometric(method, refStream, n, refBuffer.data(), l, s, m);
  REQUIRE(errcode == VSL_ERROR_OK);

  for (int i = 0; i < n; i++) {
    CAPTURE(i);
    REQUIRE(vslBuffer[i] == refBuffer[i]);
  }

  errcode = vslDeleteStream(&vslStream);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refDeleteStream(&refStream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric ICDF matches refng across buffer sizes",
          "[hypergeometric]") {
  constexpr int valuesToGenerate = 600;
  constexpr int l = 20;
  const int s = GENERATE_COPY(5, 15);
  const int m = GENERATE_COPY(7, 10, 13);
  const int bufferSize = GENERATE_COPY(1, 2, 3, 100, valuesToGenerate);
  const int seed = GENERATE_COPY(0, 1, 0x123);
  CAPTURE(valuesToGenerate, l, s, m, bufferSize, seed);

  const auto brngId = VSL_BRNG_MCG59;
  CAPTURE(brngToString(brngId));

  const auto method = VSL_RNG_METHOD_HYPERGEOMETRIC_H2PE;
  CAPTURE(method);

  VSLStreamStatePtr vslStream, refStream;
  int errcode = vslNewStream(&vslStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refNewStream(&refStream, brngId, seed);
  REQUIRE(errcode == VSL_ERROR_OK);

  // We test generation of valuesToGenerate numbers, either by filling a buffer
  // of size valuesToGenerate or smaller. To keep the testing simple, we
  // require valuesToGenerate to be divisible by bufferSize.
  REQUIRE((valuesToGenerate / bufferSize) * bufferSize == valuesToGenerate);

  vector<int> vslBuffer(bufferSize);
  vector<int> refBuffer(bufferSize);
  for (int i = 0; i < valuesToGenerate; i += bufferSize) {
    errcode = viRngHypergeometric(method, vslStream, bufferSize,
                                  vslBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    errcode = riRngHypergeometric(method, refStream, bufferSize,
                                  refBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    for (int j = 0; j < bufferSize; j++) {
      CAPTURE(i, j);
      REQUIRE(vslBuffer[j] == refBuffer[j]);
    }
  }

  errcode = vslDeleteStream(&vslStream);
  REQUIRE(errcode == VSL_ERROR_OK);

  errcode = refDeleteStream(&refStream);
  REQUIRE(errcode == VSL_ERROR_OK);
}

TEST_CASE("Hypergeometric expected data", "[hypergeometric]") {
  for (auto [key, reference] : HypergeometricGolden::reference) {
    const auto [brngId, method, seed, l, s, m] = key;
    const auto n = reference.size();
    CAPTURE(n, brngId, method, seed, l, s, m);

    VSLStreamStatePtr refStream;
    int errcode = refNewStream(&refStream, brngId, seed);
    REQUIRE(errcode == VSL_ERROR_OK);

    VSLStreamStatePtr vslStream;
    errcode = vslNewStream(&vslStream, brngId, seed);
    REQUIRE(errcode == VSL_ERROR_OK);

    vector<int> refBuffer(n);
    errcode =
        riRngHypergeometric(method, refStream, n, refBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    vector<int> vslBuffer(n);
    errcode =
        viRngHypergeometric(method, vslStream, n, vslBuffer.data(), l, s, m);
    REQUIRE(errcode == VSL_ERROR_OK);

    REQUIRE(refBuffer == reference);
    REQUIRE(vslBuffer == reference);

    errcode = refDeleteStream(&refStream);
    REQUIRE(errcode == VSL_ERROR_OK);

    errcode = vslDeleteStream(&vslStream);
    REQUIRE(errcode == VSL_ERROR_OK);
  }
}
