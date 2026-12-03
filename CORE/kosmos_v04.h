/*
 * KOSMOS v0.4 — Stationary 109Ag Mossbauer Lattice & 256-Bit Schwarzschild Gate
 * CORE/kosmos_v04.h (0 float, 0 heap, 0 compiler extensions)
 *
 * Covers:
 *   - SPEC/13 : Stationary 109Ag Gravitational Mossbauer Lattice (41 x 10 um bins,
 *               5625 total-photon 3-sigma floor, cross-multiplied 3-sigma dip guard
 *               (C_inf - C_min)^2 >= 9 * C_inf, C = 1 bin deadzone, |k| > 5 TRAP)
 *               and Portable 256-Bit Division-Free Schwarzschild Redshift Gate
 *               q^2 * r1 * (r2 - r_s) == p^2 * r2 * (r1 - r_s) within deadzone.
 *
 * Epistemic Boundary: L1 deterministic integer/rational software & RTL model
 * (INSPIRED_BY != IMPLEMENTS != PROVES).
 *
 * SPDX-License-Identifier: LicenseRef-Sololys-ARR
 */

#ifndef KOSMOS_V04_H
#define KOSMOS_V04_H

#include "kosmos_v03.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KOSMOS_AG109_NUM_BINS         41u
#define KOSMOS_AG109_CENTER_IDX       20u
#define KOSMOS_AG109_DEADZONE_BINS    1
#define KOSMOS_AG109_MAX_TROUGH_SPAN  2u
#define KOSMOS_AG109_TRAP_DRIFT_BINS  5
#define KOSMOS_AG109_MIN_PHOTONS_3SIG 5625u

/* Portable 256-bit unsigned integer (little-endian 64-bit limbs w[0..3]) */
typedef struct {
    uint64_t w[4];
} kosmos_u256_t;

typedef struct {
    uint32_t counts[KOSMOS_AG109_NUM_BINS];
    uint64_t total_photons;
    uint32_t c_inf;
    uint32_t min_counts;
    int32_t  peak_bin_offset;
    int32_t  residual_bins;
    uint32_t dip_depth;
    uint8_t  witness_3sig_ok;
} kosmos_ag109_frame_t;

typedef struct {
    uint64_t      r_s;
    uint64_t      horizon_guard_c;
    kosmos_u256_t tolerance_deadz;
} kosmos_schwarzschild_cfg_t;

/* Bit-exact software twin vector for RTL/kosmos_v04_mossbauer_schwarzschild_gate.sv */
typedef struct {
    uint64_t r_s;
    uint64_t horizon_guard_c;
    uint64_t r1;
    uint64_t r2;
    uint64_t freq_p;
    uint64_t freq_q;
    kosmos_u256_t tolerance_deadz;
    uint16_t bin_counts[KOSMOS_AG109_NUM_BINS];
    uint8_t  has_l01_witness;
} kosmos_v04_rtl_vec_t;

void kosmos_u256_mul_u128(kosmos_u128_t a, kosmos_u128_t b, kosmos_u256_t *out);
void kosmos_u256_abs_diff(const kosmos_u256_t *a, const kosmos_u256_t *b, kosmos_u256_t *out);
int  kosmos_u256_le(const kosmos_u256_t *a, const kosmos_u256_t *b);

kosmos_status_t kosmos_eval_ag109_mossbauer(
    kosmos_ag109_frame_t *mf,
    uint8_t *verdict_out
);

kosmos_status_t kosmos_eval_schwarzschild_256(
    const kosmos_schwarzschild_cfg_t *cfg,
    uint64_t r1,
    uint64_t r2,
    uint64_t freq_p,
    uint64_t freq_q,
    kosmos_u256_t *abs_diff_out,
    uint8_t *verdict_out
);

uint8_t kosmos_eval_v04_rtl_twin(const kosmos_v04_rtl_vec_t *vec);

#ifdef __cplusplus
}
#endif

#endif /* KOSMOS_V04_H */
