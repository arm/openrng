/*
 * SPDX-FileCopyrightText: <text>Copyright 2026 Arm Limited and/or its
 * affiliates <open-source-office@arm.com></text>
 *
 * SPDX-License-Identifier: MIT OR Apache-2.0 WITH LLVM-exception
 */

#include <arm_neon.h>
#include <arm_sve.h>
#include <mathlib.h>

float check_aor_scalarf(float x) { return logf(x); }
double check_aor_scalar(double x) { return log(x); }
float32x4_t check_aor_neonf(float32x4_t x) { return _ZGVnN4v_logf(x); }
float64x2_t check_aor_neon(float64x2_t x) { return _ZGVnN2v_log(x); }

float32x4x2_t check_aor_neon_sincospif(float32x4_t x) {
  return _ZGVnN4v_cexpipif(x);
}
float64x2x2_t check_aor_neon_sincospi(float64x2_t x) {
  return _ZGVnN2v_cexpipi(x);
}

svfloat32_t check_aor_svef(svfloat32_t x, svbool_t pg) {
  return _ZGVsMxv_logf(x, pg);
}
svfloat64_t check_aor_sve(svfloat64_t x, svbool_t pg) {
  return _ZGVsMxv_log(x, pg);
}

svfloat32x2_t check_aor_sincospif(svfloat32_t x, svbool_t p) {
  return _ZGVsMxv_cexpipif(x, p);
}
svfloat64x2_t check_aor_sincospi(svfloat64_t x, svbool_t p) {
  return _ZGVsMxv_cexpipi(x, p);
}

int main(void) {
  float32x4_t neonf = check_aor_neonf(vdupq_n_f32(0.5f));
  float64x2_t neon = check_aor_neon(vdupq_n_f64(0.5));
  float32x4x2_t neon_scf = check_aor_neon_sincospif(neonf);
  float64x2x2_t neon_sc = check_aor_neon_sincospi(neon);
  svfloat32_t svef = check_aor_svef(svdup_f32(0.5f), svptrue_b32());
  svfloat64_t sve = check_aor_sve(svdup_f64(0.5), svptrue_b64());
  svfloat32x2_t scf = check_aor_sincospif(svef, svptrue_b32());
  svfloat64x2_t sc = check_aor_sincospi(sve, svptrue_b64());
  return check_aor_scalarf(-vgetq_lane_f32(neonf, 0)) +
             check_aor_scalar(-vgetq_lane_f64(neon, 0)) +
             vgetq_lane_f32(neonf, 0) + vgetq_lane_f64(neon, 0) +
             vgetq_lane_f32(neon_scf.val[0], 0) +
             vgetq_lane_f64(neon_sc.val[0], 0) +
             svlastb_f32(svptrue_b32(), svef) +
             svlastb_f64(svptrue_b64(), sve) +
             svlastb_f32(svptrue_b32(), svget2_f32(scf, 0)) +
             svlastb_f64(svptrue_b64(), svget2_f64(sc, 0)) ==
         0;
}
