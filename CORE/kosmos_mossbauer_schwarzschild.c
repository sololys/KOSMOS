/*
 * KOSMOS v0.4 — Stationary 109Ag Mossbauer Lattice & 256-Bit Schwarzschild Gate
 * CORE/kosmos_mossbauer_schwarzschild.c (0 float, 0 heap, 0 compiler extensions)
 *
 * SPDX-License-Identifier: LicenseRef-Sololys-ARR
 */

#include "kosmos_v04.h"

static kosmos_u128_t mul64x64_exact(uint64_t a, uint64_t b) {
    kosmos_u128_t out;
    uint64_t a_lo = a & 0xFFFFFFFFULL;
    uint64_t a_hi = a >> 32u;
    uint64_t b_lo = b & 0xFFFFFFFFULL;
    uint64_t b_hi = b >> 32u;

    uint64_t p0 = a_lo * b_lo;
    uint64_t p1 = a_lo * b_hi;
    uint64_t p2 = a_hi * b_lo;
    uint64_t p3 = a_hi * b_hi;

    uint64_t mid1 = (p0 >> 32u) + (p1 & 0xFFFFFFFFULL) + (p2 & 0xFFFFFFFFULL);
    uint64_t mid2 = (mid1 >> 32u) + (p1 >> 32u) + (p2 >> 32u) + p3;

    out.lo = (p0 & 0xFFFFFFFFULL) | (mid1 << 32u);
    out.hi = mid2;
    return out;
}

static void unpack_u128_to_u32(kosmos_u128_t v, uint32_t limbs[4]) {
    limbs[0] = (uint32_t)(v.lo & 0xFFFFFFFFULL);
    limbs[1] = (uint32_t)(v.lo >> 32u);
    limbs[2] = (uint32_t)(v.hi & 0xFFFFFFFFULL);
    limbs[3] = (uint32_t)(v.hi >> 32u);
}

void kosmos_u256_mul_u128(kosmos_u128_t a, kosmos_u128_t b, kosmos_u256_t *out) {
    uint32_t a32[4];
    if (out == NULL) {
        return;
    }
    uint32_t b32[4];
    uint64_t p32[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    uint32_t i;
    uint32_t j;

    unpack_u128_to_u32(a, a32);
    unpack_u128_to_u32(b, b32);

    for (i = 0u; i < 4u; ++i) {
        uint64_t carry = 0ULL;
        for (j = 0u; j < 4u; ++j) {
            uint64_t cur = p32[i + j] + (uint64_t)a32[i] * (uint64_t)b32[j] + carry;
            p32[i + j] = cur & 0xFFFFFFFFULL;
            carry = cur >> 32u;
        }
        p32[i + 4u] = carry;
    }

    for (i = 0u; i < 4u; ++i) {
        out->w[i] = p32[2u * i] | (p32[2u * i + 1u] << 32u);
    }
}

static int u256_cmp(const kosmos_u256_t *a, const kosmos_u256_t *b) {
    int i;
    for (i = 3; i >= 0; --i) {
        if (a->w[i] != b->w[i]) {
            return (a->w[i] > b->w[i]) ? 1 : -1;
        }
    }
    return 0;
}

int kosmos_u256_le(const kosmos_u256_t *a, const kosmos_u256_t *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    return (u256_cmp(a, b) <= 0) ? 1 : 0;
}

static void u256_sub_ge(const kosmos_u256_t *hi_val, const kosmos_u256_t *lo_val, kosmos_u256_t *out) {
    uint64_t borrow = 0ULL;
    uint32_t i;
    for (i = 0u; i < 4u; ++i) {
        uint64_t a_i = hi_val->w[i];
        uint64_t b_i = lo_val->w[i];
        uint64_t sub1 = a_i - b_i;
        uint64_t b1 = (a_i < b_i) ? 1ULL : 0ULL;
        uint64_t sub2 = sub1 - borrow;
        uint64_t b2 = (sub1 < borrow) ? 1ULL : 0ULL;
        out->w[i] = sub2;
        borrow = b1 | b2;
    }
}

void kosmos_u256_abs_diff(const kosmos_u256_t *a, const kosmos_u256_t *b, kosmos_u256_t *out) {
    if (a == NULL || b == NULL || out == NULL) {
        return;
    }
    if (u256_cmp(a, b) >= 0) {
        u256_sub_ge(a, b, out);
    } else {
        u256_sub_ge(b, a, out);
    }
}

static int32_t moreau_deadzone_bins(int32_t k, int32_t c_bins) {
    if (k > c_bins) {
        return k - c_bins;
    }
    if (k < -c_bins) {
        return k + c_bins;
    }
    return 0;
}

kosmos_status_t kosmos_eval_ag109_mossbauer(
    kosmos_ag109_frame_t *mf,
    uint8_t *verdict_out
) {
    uint64_t sum_photons = 0ULL;
    uint32_t min_val = UINT32_MAX;
    uint32_t first_min_idx = KOSMOS_AG109_CENTER_IDX;
    uint32_t last_min_idx = KOSMOS_AG109_CENTER_IDX;
    uint32_t center_min_idx;
    uint32_t trough_span;
    uint32_t c0;
    uint32_t c40;
    uint32_t c_inf;
    uint32_t wing_diff;
    uint64_t wing_diff_sq;
    uint64_t wing_rhs;
    uint32_t dip;
    uint64_t dip_sq;
    uint64_t sig_rhs;
    uint32_t i;

    if (mf == NULL || verdict_out == NULL) {
        return KOSMOS_ERR_NULL;
    }

    for (i = 0u; i < KOSMOS_AG109_NUM_BINS; ++i) {
        uint32_t c = mf->counts[i];
        sum_photons += (uint64_t)c;
        if (c < min_val) {
            min_val = c;
            first_min_idx = i;
            last_min_idx = i;
        } else if (c == min_val) {
            last_min_idx = i;
        }
    }

    trough_span = last_min_idx - first_min_idx;
    center_min_idx = (first_min_idx + last_min_idx) >> 1u;

    c0 = mf->counts[0];
    c40 = mf->counts[KOSMOS_AG109_NUM_BINS - 1u];
    c_inf = (uint32_t)(((uint64_t)c0 + (uint64_t)c40) >> 1u);
    wing_diff = (c0 >= c40) ? (c0 - c40) : (c40 - c0);
    wing_diff_sq = (uint64_t)wing_diff * (uint64_t)wing_diff;
    wing_rhs = 36ULL * (uint64_t)c_inf;

    dip = (c_inf > min_val) ? (c_inf - min_val) : 0u;
    dip_sq = (uint64_t)dip * (uint64_t)dip;
    sig_rhs = 9ULL * (uint64_t)c_inf;

    mf->total_photons = sum_photons;
    mf->c_inf = c_inf;
    mf->min_counts = min_val;
    mf->peak_bin_offset = (int32_t)center_min_idx - (int32_t)KOSMOS_AG109_CENTER_IDX;
    mf->residual_bins = moreau_deadzone_bins(mf->peak_bin_offset, KOSMOS_AG109_DEADZONE_BINS);
    mf->dip_depth = dip;
    mf->witness_3sig_ok = (sum_photons >= (uint64_t)KOSMOS_AG109_MIN_PHOTONS_3SIG
                           && c_inf > 0u
                           && dip > 0u
                           && dip_sq >= sig_rhs) ? 1u : 0u;

    /* Without verified 3-sigma photon statistics, rest safely in HOLD (0 mV) */
    if (mf->witness_3sig_ok == 0u) {
        *verdict_out = KOSMOS_VERDICT_HOLD;
        return KOSMOS_OK;
    }

    /* Dead-strip bank / wide flat trough or split multi-dip (> 2 bins) -> TRAP (0x5A) */
    if (trough_span > KOSMOS_AG109_MAX_TROUGH_SPAN) {
        *verdict_out = KOSMOS_VERDICT_TRAP;
        return KOSMOS_OK;
    }

    /* Large vertical resonance excursion (> 50 um = 5 bins) isolates to TRAP (0x5A) */
    if (mf->peak_bin_offset > KOSMOS_AG109_TRAP_DRIFT_BINS
        || mf->peak_bin_offset < -KOSMOS_AG109_TRAP_DRIFT_BINS) {
        *verdict_out = KOSMOS_VERDICT_TRAP;
        return KOSMOS_OK;
    }

    /* Moderate drift (2..5 bins) or tilted/broken continuum wings (> 6 sigma) -> HOLD (0 mV) */
    if (mf->residual_bins != 0 || wing_diff_sq > wing_rhs) {
        *verdict_out = KOSMOS_VERDICT_HOLD;
        return KOSMOS_OK;
    }

    *verdict_out = KOSMOS_VERDICT_OPEN;
    return KOSMOS_OK;
}

kosmos_status_t kosmos_eval_schwarzschild_256(
    const kosmos_schwarzschild_cfg_t *cfg,
    uint64_t r1,
    uint64_t r2,
    uint64_t freq_p,
    uint64_t freq_q,
    kosmos_u256_t *abs_diff_out,
    uint8_t *verdict_out
) {
    uint64_t r_limit;
    uint64_t dr1;
    uint64_t dr2;
    kosmos_u128_t q_sq;
    kosmos_u128_t p_sq;
    kosmos_u128_t r1_dr2;
    kosmos_u128_t r2_dr1;
    kosmos_u256_t lhs_256;
    kosmos_u256_t rhs_256;
    kosmos_u256_t diff_256;

    if (cfg == NULL || verdict_out == NULL) {
        return KOSMOS_ERR_NULL;
    }

    if (abs_diff_out != NULL) {
        abs_diff_out->w[0] = 0ULL;
        abs_diff_out->w[1] = 0ULL;
        abs_diff_out->w[2] = 0ULL;
        abs_diff_out->w[3] = 0ULL;
    }

    /* Overflow-safe horizon boundary r_s + C_hor & non-zero rational frequency guard */
    if (cfg->r_s > UINT64_MAX - cfg->horizon_guard_c) {
        *verdict_out = KOSMOS_VERDICT_KILL;
        return KOSMOS_OK;
    }
    r_limit = cfg->r_s + cfg->horizon_guard_c;
    if (r1 <= r_limit || r2 <= r_limit || freq_p == 0ULL || freq_q == 0ULL) {
        *verdict_out = KOSMOS_VERDICT_KILL;
        return KOSMOS_OK;
    }

    dr1 = r1 - cfg->r_s;
    dr2 = r2 - cfg->r_s;

    q_sq = mul64x64_exact(freq_q, freq_q);
    p_sq = mul64x64_exact(freq_p, freq_p);
    r1_dr2 = mul64x64_exact(r1, dr2);
    r2_dr1 = mul64x64_exact(r2, dr1);

    kosmos_u256_mul_u128(q_sq, r1_dr2, &lhs_256);
    kosmos_u256_mul_u128(p_sq, r2_dr1, &rhs_256);
    kosmos_u256_abs_diff(&lhs_256, &rhs_256, &diff_256);

    if (abs_diff_out != NULL) {
        *abs_diff_out = diff_256;
    }

    if (kosmos_u256_le(&diff_256, &cfg->tolerance_deadz) != 0) {
        *verdict_out = KOSMOS_VERDICT_OPEN;
    } else {
        *verdict_out = KOSMOS_VERDICT_HOLD;
    }
    return KOSMOS_OK;
}

uint8_t kosmos_eval_v04_rtl_twin(const kosmos_v04_rtl_vec_t *vec) {
    kosmos_schwarzschild_cfg_t scfg;
    kosmos_ag109_frame_t mf;
    uint8_t v_grav = KOSMOS_VERDICT_KILL;
    uint8_t v_moss = KOSMOS_VERDICT_HOLD;
    uint32_t i;

    if (vec == NULL) {
        return KOSMOS_VERDICT_KILL;
    }

    scfg.r_s = vec->r_s;
    scfg.horizon_guard_c = vec->horizon_guard_c;
    scfg.tolerance_deadz = vec->tolerance_deadz;

    for (i = 0u; i < KOSMOS_AG109_NUM_BINS; ++i) {
        mf.counts[i] = (uint32_t)vec->bin_counts[i];
    }

    (void)kosmos_eval_schwarzschild_256(
        &scfg, vec->r1, vec->r2, vec->freq_p, vec->freq_q, NULL, &v_grav
    );
    (void)kosmos_eval_ag109_mossbauer(&mf, &v_moss);

    /* Strict priority: KILL (0x00) > TRAP (0x5A) > HOLD (0x3C) > OPEN (0xA5) */
    if (v_grav == KOSMOS_VERDICT_KILL) {
        return KOSMOS_VERDICT_KILL;
    }
    if (v_moss == KOSMOS_VERDICT_TRAP) {
        return KOSMOS_VERDICT_TRAP;
    }
    if (v_grav != KOSMOS_VERDICT_OPEN
        || v_moss != KOSMOS_VERDICT_OPEN
        || vec->has_l01_witness == 0u) {
        return KOSMOS_VERDICT_HOLD;
    }
    return KOSMOS_VERDICT_OPEN;
}
