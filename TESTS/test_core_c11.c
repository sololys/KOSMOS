/*
 * KOSMOS — Symplectic Witness-Gated Realization Space
 * TESTS/test_core_c11.c : Native C11 ASan/UBSan test suite
 *
 * SPDX-License-Identifier: LicenseRef-Sololys-ARR
 */

#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "kosmos_space.h"
#include "kosmos_v02.h"
#include "kosmos_v04.h"
#include "kosmos_sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define ASSERT_TRUE(cond, msg)                                                   \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "[C11 FAIL] %s:%d: %s\n", __FILE__, __LINE__, msg);  \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void test_sha256_fips_vectors(void) {
    static const uint8_t expected_empty[32] = {
        0xe3u, 0xb0u, 0xc4u, 0x42u, 0x98u, 0xfcu, 0x1cu, 0x14u,
        0x9au, 0xfbu, 0xf4u, 0xc8u, 0x99u, 0x6fu, 0xb9u, 0x24u,
        0x27u, 0xaeu, 0x41u, 0xe4u, 0x64u, 0x9bu, 0x93u, 0x4cu,
        0xa4u, 0x95u, 0x99u, 0x1bu, 0x78u, 0x52u, 0xb8u, 0x55u
    };
    static const uint8_t expected_abc[32] = {
        0xbau, 0x78u, 0x16u, 0xbfu, 0x8fu, 0x01u, 0xcfu, 0xeau,
        0x41u, 0x41u, 0x40u, 0xdeu, 0x5du, 0xaeu, 0x22u, 0x23u,
        0xb0u, 0x03u, 0x61u, 0xa3u, 0x96u, 0x17u, 0x7au, 0x9cu,
        0xb4u, 0x10u, 0xffu, 0x61u, 0xf2u, 0x00u, 0x15u, 0xadu
    };
    uint8_t digest[32];
    const uint8_t abc[3] = { 'a', 'b', 'c' };

    kosmos_sha256_oneshot(NULL, 0u, digest);
    ASSERT_TRUE(memcmp(digest, expected_empty, 32u) == 0, "SHA-256 empty vector mismatch");

    kosmos_sha256_oneshot(abc, 3u, digest);
    ASSERT_TRUE(memcmp(digest, expected_abc, 32u) == 0, "SHA-256 'abc' vector mismatch");
}

static void test_affine_and_antisymplectic_mirror(void) {
    kosmos_point3_t q1 = { { 1000LL, -2500LL, 9223372036854775000LL } };
    kosmos_point3_t q2 = { { 1450LL, -2000LL, 9223372036854775807LL } };
    kosmos_vec3_t dq;
    kosmos_point3_t q_rebuilt;

    kosmos_phase_t z = {
        { { -42LL, 0LL, KOSMOS_PHASE_MAX } },
        { { KOSMOS_PHASE_MAX, -KOSMOS_PHASE_MAX, 137LL } }
    };
    kosmos_phase_t z_flip;
    kosmos_phase_t z_back;
    kosmos_phase_t z_poison;

    kosmos_vec3_t dq1 = { { KOSMOS_PHASE_MAX, -1234567890123LL, 77LL } };
    kosmos_mom3_t dp1 = { { -9876543210987LL, KOSMOS_PHASE_MAX, -55LL } };
    kosmos_vec3_t dq2 = { { 3333333333333LL, 4444444444444LL, -KOSMOS_PHASE_MAX } };
    kosmos_mom3_t dp2 = { { -1111111111111LL, 2222222222222LL, KOSMOS_PHASE_MAX } };
    kosmos_mom3_t neg_dp1 = { { -dp1.p[0], -dp1.p[1], -dp1.p[2] } };
    kosmos_mom3_t neg_dp2 = { { -dp2.p[0], -dp2.p[1], -dp2.p[2] } };
    kosmos_i192_t w_orig;
    kosmos_i192_t w_pullback;
    kosmos_i192_t neg_w_orig;

    ASSERT_TRUE(kosmos_affine_diff(&q2, &q1, &dq) == KOSMOS_OK, "affine_diff failed");
    ASSERT_TRUE(dq.dq[0] == 450LL && dq.dq[1] == 500LL && dq.dq[2] == 807LL, "dq mismatch");
    ASSERT_TRUE(kosmos_affine_translate(&q1, &dq, &q_rebuilt) == KOSMOS_OK, "translate failed");
    ASSERT_TRUE(memcmp(&q_rebuilt, &q2, sizeof(q2)) == 0, "q1 + (q2 - q1) != q2");

    /* Shift both points by an arbitrary offset: displacement dq is invariant */
    {
        kosmos_vec3_t shift = { { -500000LL, 900000LL, -1000LL } };
        kosmos_point3_t s1, s2;
        kosmos_vec3_t dq_shifted;
        ASSERT_TRUE(kosmos_affine_translate(&q1, &shift, &s1) == KOSMOS_OK, "shift s1");
        ASSERT_TRUE(kosmos_affine_translate(&q2, &shift, &s2) == KOSMOS_OK, "shift s2");
        ASSERT_TRUE(kosmos_affine_diff(&s2, &s1, &dq_shifted) == KOSMOS_OK, "diff shifted");
        ASSERT_TRUE(memcmp(&dq, &dq_shifted, sizeof(dq)) == 0, "Affine origin invariance broken");
    }

    /* Involution J(J(z)) == z */
    ASSERT_TRUE(kosmos_mirror_apply(&z, &z_flip) == KOSMOS_OK, "mirror 1 failed");
    ASSERT_TRUE(z_flip.p.p[0] == -KOSMOS_PHASE_MAX && z_flip.p.p[1] == KOSMOS_PHASE_MAX, "negation failed");
    ASSERT_TRUE(kosmos_mirror_apply(&z_flip, &z_back) == KOSMOS_OK, "mirror 2 failed");
    ASSERT_TRUE(memcmp(&z, &z_back, sizeof(z)) == 0, "J(J(z)) != z");

    /* Two's-complement INT64_MIN poison must be rejected fail-closed */
    z_poison = z;
    z_poison.p.p[1] = KOSMOS_POISON_MIN;
    ASSERT_TRUE(kosmos_mirror_apply(&z_poison, &z_flip) == KOSMOS_ERR_DOMAIN,
                "INT64_MIN poison was not rejected");

    /* Exact 192-bit antisymplectic pullback J* omega == -omega at INT64_MAX scale */
    ASSERT_TRUE(kosmos_symplectic_form(&dq1, &dp1, &dq2, &dp2, &w_orig) == KOSMOS_OK, "omega orig");
    ASSERT_TRUE(kosmos_symplectic_form(&dq1, &neg_dp1, &dq2, &neg_dp2, &w_pullback) == KOSMOS_OK,
                "omega pullback");
    kosmos_i192_neg(&w_orig, &neg_w_orig);
    ASSERT_TRUE(!kosmos_i192_is_zero(&w_orig), "omega unexpectedly zero");
    ASSERT_TRUE(kosmos_i192_eq(&w_pullback, &neg_w_orig), "J* omega != -omega");
}

static void test_end_to_end_gate_invariants(void) {
    kosmos_linf_box_t hard_box;
    kosmos_linf_box_t cand_box;
    kosmos_gate_t gate;
    int64_t hard_ok_meas[KOSMOS_GUARD_DIM] = { 0, 0, 0, 0, 0, 0 };
    kosmos_phase_t cand_z = { { { 10, -20, 30 } }, { { 100, -200, 300 } } };
    kosmos_ctrl_t cand_u = { { 15, -10, 5 } };
    kosmos_ctrl_t u_out;
    uint8_t verdict = 0u;
    kosmos_witness_pre_t w_pre;
    kosmos_witness_post_t w_post;
    uint32_t i;

    memset(&hard_box, 0, sizeof(hard_box));
    memset(&cand_box, 0, sizeof(cand_box));
    hard_box.count = 6u;
    cand_box.count = 6u;
    for (i = 0u; i < 6u; ++i) {
        hard_box.ref[i] = 0;
        hard_box.tol[i] = 1000;
        cand_box.ref[i] = 0;
        cand_box.tol[i] = 100;
    }
    /* Deliberately set tol[3] = 10 while cand_u.u[0] = 15 to catch truncating 15/10 == 1 bug */
    cand_box.tol[3] = 10;

    ASSERT_TRUE(kosmos_gate_init(&gate, &hard_box, &cand_box, 2u, 100u) == KOSMOS_OK, "gate init");
    ASSERT_TRUE(gate.history.len == 1u, "genesis history len != 1");

    /* Mirror flips inside HOLD never change history prefix h */
    ASSERT_TRUE(kosmos_gate_mirror_chamber(&gate, &cand_z) == KOSMOS_OK, "mirror chamber 1");
    ASSERT_TRUE(kosmos_gate_mirror_chamber(&gate, &cand_z) == KOSMOS_OK, "mirror chamber 2");
    ASSERT_TRUE(gate.history.len == 1u, "mirror chamber mutated history");

    /* Candidate u[0]=15 exceeds tol[3]=10 (ratio 1.5): rejected to HOLD (not KILL!) */
    memset(&w_pre, 0, sizeof(w_pre));
    w_pre.witness_id = 0x101u;
    w_pre.auth_nonce = 1u;
    w_pre.cycle = 101u;
    w_pre.seam_defect = 0;
    w_pre.witness_count = 2u;
    w_pre.chu_rows[0] = (uint8_t)KOSMOS_CHU_VERIFIED;
    w_pre.chu_rows[1] = (uint8_t)KOSMOS_CHU_VERIFIED;

    ASSERT_TRUE(kosmos_gate_authorize(&gate, hard_ok_meas, &cand_z, &cand_u, &w_pre, &u_out, &verdict) == KOSMOS_OK,
                "cand exceed call");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_HOLD && u_out.u[0] == 0,
                "15 vs 10 candidate breach did not stay in HOLD with u=0");
    ASSERT_TRUE(gate.state == (uint32_t)KOSMOS_STATE_HOLD, "candidate breach wrongly tripped KILL");

    /* Bring candidate inside cand_box (u[0] = 9 <= 10) and authorize Stroke 1 */
    cand_u.u[0] = 9;
    w_pre.auth_nonce = 2u;
    w_pre.cycle = 102u;
    ASSERT_TRUE(kosmos_gate_authorize(&gate, hard_ok_meas, &cand_z, &cand_u, &w_pre, &u_out, &verdict) == KOSMOS_OK,
                "valid authorize");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_OPEN && u_out.u[0] == 9, "OPEN failed");
    ASSERT_TRUE(gate.realized_count == 0u && gate.state == (uint32_t)KOSMOS_STATE_IN_FLIGHT,
                "OPEN prematurely marked REALIZED");

    /* Complete Stroke 2 with tethered W_POST */
    memset(&w_post, 0, sizeof(w_post));
    w_post.witness_id = 0x202u;
    w_post.cycle = 103u;
    memcpy(w_post.tether_pre_hash, w_pre.pre_hash, 32u);
    w_post.outcome_ok = 1u;
    ASSERT_TRUE(kosmos_gate_confirm_post(&gate, &w_post, &verdict) == KOSMOS_OK, "confirm post");
    ASSERT_TRUE(gate.realized_count == 1u && gate.state == (uint32_t)KOSMOS_STATE_HOLD,
                "W_POST failed to finalize realization");
    ASSERT_TRUE(kosmos_history_verify_chain(&gate.history) == KOSMOS_OK, "SHA-256 chain invalid");
}

static void test_v02_cold_boot_and_hmac(void) {
    /* RFC 4231 Test Case 2: key = "Jefe", data = "what do ya want for nothing?" */
    static const uint8_t rfc_key[4] = { 'J', 'e', 'f', 'e' };
    static const uint8_t rfc_msg[28] = {
        'w','h','a','t',' ','d','o',' ','y','a',' ','w','a','n','t',' ',
        'f','o','r',' ','n','o','t','h','i','n','g','?'
    };
    static const uint8_t rfc_expected[32] = {
        0x5bu, 0xdcu, 0xc1u, 0x46u, 0xbfu, 0x60u, 0x75u, 0x4eu,
        0x6au, 0x04u, 0x24u, 0x26u, 0x08u, 0x95u, 0x75u, 0xc7u,
        0x5au, 0x00u, 0x3fu, 0x08u, 0x9du, 0x27u, 0x39u, 0x83u,
        0x9du, 0xecu, 0x58u, 0xb9u, 0x64u, 0xecu, 0x38u, 0x43u
    };
    uint8_t mac[32];
    char wal_path[] = "/tmp/kosmos_c11_wal_XXXXXX";
    int fd;
    kosmos_linf_box_t box;
    kosmos_gate_t g_before;
    kosmos_gate_t g_reboot;
    int64_t hard_ok[KOSMOS_GUARD_DIM] = { 0, 0, 0, 0, 0, 0 };
    kosmos_phase_t z = { { { 1, 2, 3 } }, { { 4, 5, 6 } } };
    kosmos_ctrl_t u = { { 20, 0, 0 } };
    kosmos_ctrl_t u_out;
    uint8_t verdict = 0u;
    uint8_t had_unres = 0u;
    kosmos_ledger_entry_t rec_pre;
    kosmos_witness_pre_t w_pre;
    uint8_t l01_key[32];
    uint8_t sig[32];
    uint32_t i;

    kosmos_hmac_sha256(rfc_key, 4u, rfc_msg, 28u, mac);
    ASSERT_TRUE(memcmp(mac, rfc_expected, 32u) == 0, "RFC 4231 HMAC-SHA256 vector mismatch");

    fd = mkstemp(wal_path);
    ASSERT_TRUE(fd >= 0, "mkstemp failed");
    (void)close(fd);
    (void)unlink(wal_path);

    memset(&box, 0, sizeof(box));
    box.count = 6u;
    for (i = 0u; i < 6u; ++i) {
        box.tol[i] = 1000;
    }

    ASSERT_TRUE(kosmos_gate_cold_boot(&g_before, wal_path, &box, &box, 1u, 10u, &had_unres, NULL) == KOSMOS_OK,
                "initial cold boot failed");
    ASSERT_TRUE(had_unres == 0u && g_before.state == (uint32_t)KOSMOS_STATE_HOLD, "initial state not HOLD");

    memset(&w_pre, 0, sizeof(w_pre));
    w_pre.witness_id = 0x99887766ULL;
    w_pre.auth_nonce = 7u;
    w_pre.cycle = 11u;
    w_pre.witness_count = 1u;
    w_pre.chu_rows[0] = (uint8_t)KOSMOS_CHU_VERIFIED;

    ASSERT_TRUE(kosmos_wal_authorize(&g_before, wal_path, hard_ok, &z, &u, &w_pre, &u_out, &verdict) == KOSMOS_OK,
                "wal_authorize failed");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_OPEN, "expected OPEN");

    /* Simulate total RAM loss before W_POST: wipe g_before and cold-boot fresh g_reboot */
    memset(&g_before, 0, sizeof(g_before));
    ASSERT_TRUE(kosmos_gate_cold_boot(&g_reboot, wal_path, &box, &box, 1u, 50u, &had_unres, &rec_pre) == KOSMOS_OK,
                "post-cut cold boot failed");
    ASSERT_TRUE(had_unres == 1u, "cold boot missed unresolved PRE");
    ASSERT_TRUE(rec_pre.witness_id == 0x99887766ULL, "recovered PRE witness mismatch");
    ASSERT_TRUE(g_reboot.state == (uint32_t)KOSMOS_STATE_UNRESOLVED, "cold boot not in UNRESOLVED");
    ASSERT_TRUE(g_reboot.last_nonce == 7u, "last_nonce lost across cold boot");

    /* Sign challenge-bound L01 recovery and verify history grows */
    memset(l01_key, 0x5Au, sizeof(l01_key));
    kosmos_l01_sign_challenge(l01_key, g_reboot.history.head_hash, 51u, g_reboot.state, sig);
    ASSERT_TRUE(kosmos_wal_l01_recover_signed(&g_reboot, wal_path, l01_key, sig, 51u, &verdict) == KOSMOS_OK,
                "signed L01 recovery failed");
    ASSERT_TRUE(g_reboot.state == (uint32_t)KOSMOS_STATE_HOLD && g_reboot.history.len == 4u,
                "signed recovery did not restore HOLD and extend history");

    (void)unlink(wal_path);
}


static void test_concurrent_two_process_wal_flock(void) {
    char wal_path[] = "/tmp/kosmos_mp_wal_XXXXXX";
    int tmp_fd = mkstemp(wal_path);
    kosmos_linf_box_t hbox;
    kosmos_linf_box_t cbox;
    uint32_t i;
    pid_t pid;

    ASSERT_TRUE(tmp_fd >= 0, "mkstemp mp_wal failed");
    (void)close(tmp_fd);
    (void)unlink(wal_path);

    memset(&hbox, 0, sizeof(hbox));
    memset(&cbox, 0, sizeof(cbox));
    hbox.count = 6u;
    cbox.count = 6u;
    for (i = 0u; i < 6u; ++i) {
        hbox.tol[i] = 1000;
        cbox.tol[i] = 500;
    }

    /* 1. Two concurrent processes race on kosmos_gate_cold_boot() against empty wal_path */
    pid = fork();
    ASSERT_TRUE(pid >= 0, "fork failed");
    if (pid == 0) {
        kosmos_gate_t g_child;
        uint8_t had_unres = 0u;
        kosmos_status_t st = kosmos_gate_cold_boot(&g_child, wal_path, &hbox, &cbox, 1u, 10u, &had_unres, NULL);
        if (st != KOSMOS_OK) {
            _exit(2);
        }
        _exit(0);
    }
    {
        kosmos_gate_t g_parent;
        uint8_t had_unres = 0u;
        int wstatus = 0;
        kosmos_status_t st = kosmos_gate_cold_boot(&g_parent, wal_path, &hbox, &cbox, 1u, 10u, &had_unres, NULL);
        ASSERT_TRUE(st == KOSMOS_OK, "parent concurrent cold_boot failed");
        ASSERT_TRUE(waitpid(pid, &wstatus, 0) == pid, "waitpid failed");
        ASSERT_TRUE(WIFEXITED(wstatus) && WEXITSTATUS(wstatus) == 0, "child concurrent cold_boot failed");
    }

    /* 2. Two independent gate instances (both booted when len==1) append sequentially without
     *    manual reboot: second instance syncs true on-disk logical index under flock(LOCK_EX)! */
    {
        kosmos_gate_t g1;
        kosmos_gate_t g2;
        kosmos_gate_t g_verify;
        uint8_t had_unres = 0u;
        uint8_t v = 0u;
        int64_t meas[KOSMOS_GUARD_DIM] = { 0, 0, 0, 0, 0, 0 };
        kosmos_phase_t ph = { { { 10, 20, 30 } }, { { 1, 2, 3 } } };
        kosmos_ctrl_t ctrl = { { 5, 5, 5 } };
        kosmos_ctrl_t u_out;
        kosmos_witness_pre_t pre1;
        kosmos_witness_post_t post1;
        kosmos_witness_pre_t pre2;
        kosmos_witness_post_t post2;

        ASSERT_TRUE(kosmos_gate_cold_boot(&g1, wal_path, &hbox, &cbox, 1u, 11u, &had_unres, NULL) == KOSMOS_OK, "g1 boot");
        ASSERT_TRUE(kosmos_gate_cold_boot(&g2, wal_path, &hbox, &cbox, 1u, 11u, &had_unres, NULL) == KOSMOS_OK, "g2 boot");
        ASSERT_TRUE(g1.history.len == 1u && g2.history.len == 1u, "expected single genesis frame after race");

        memset(&pre1, 0, sizeof(pre1));
        pre1.witness_id = 101u;
        pre1.auth_nonce = 1u;
        pre1.cycle = 20u;
        pre1.witness_count = 1u;
        pre1.chu_rows[0] = (uint8_t)KOSMOS_CHU_VERIFIED;
        ASSERT_TRUE(kosmos_wal_authorize(&g1, wal_path, meas, &ph, &ctrl, &pre1, &u_out, &v) == KOSMOS_OK, "g1 auth");
        memset(&post1, 0, sizeof(post1));
        post1.witness_id = 101u;
        post1.cycle = 21u;
        post1.outcome_ok = 1u;
        memcpy(post1.tether_pre_hash, pre1.pre_hash, 32u);
        ASSERT_TRUE(kosmos_wal_confirm_post(&g1, wal_path, &post1, &v) == KOSMOS_OK, "g1 post");

        /* g2 still had stale len==1 in RAM; flock + locked tail sync anchors at idx 3 & 4 */
        memset(&pre2, 0, sizeof(pre2));
        pre2.witness_id = 202u;
        pre2.auth_nonce = 2u;
        pre2.cycle = 30u;
        pre2.witness_count = 1u;
        pre2.chu_rows[0] = (uint8_t)KOSMOS_CHU_VERIFIED;
        ASSERT_TRUE(kosmos_wal_authorize(&g2, wal_path, meas, &ph, &ctrl, &pre2, &u_out, &v) == KOSMOS_OK, "g2 auth");
        memset(&post2, 0, sizeof(post2));
        post2.witness_id = 202u;
        post2.cycle = 31u;
        post2.outcome_ok = 1u;
        memcpy(post2.tether_pre_hash, pre2.pre_hash, 32u);
        ASSERT_TRUE(kosmos_wal_confirm_post(&g2, wal_path, &post2, &v) == KOSMOS_OK, "g2 post");

        ASSERT_TRUE(kosmos_gate_cold_boot(&g_verify, wal_path, &hbox, &cbox, 1u, 40u, &had_unres, NULL) == KOSMOS_OK,
                    "g_verify cold boot failed");
        ASSERT_TRUE(g_verify.history.len == 5u, "expected 5 chained entries (0..4)");
        ASSERT_TRUE(g_verify.realized_count == 2u, "expected 2 realized strokes");
        ASSERT_TRUE(g_verify.state == (uint32_t)KOSMOS_STATE_HOLD, "expected HOLD after both strokes");
    }
    (void)unlink(wal_path);
}

static void test_v04_mossbauer_and_schwarzschild_asan_ubsan(void) {
    kosmos_ag109_frame_t mf;
    kosmos_schwarzschild_cfg_t scfg;
    kosmos_u256_t diff256;
    uint8_t verdict = 0u;
    uint32_t i;

    /* NULL safety */
    ASSERT_TRUE(kosmos_eval_ag109_mossbauer(NULL, &verdict) == KOSMOS_ERR_NULL, "NULL mf");
    ASSERT_TRUE(kosmos_eval_schwarzschild_256(NULL, 100u, 100u, 1u, 1u, &diff256, &verdict) == KOSMOS_ERR_NULL, "NULL scfg");
    ASSERT_TRUE(kosmos_eval_v04_rtl_twin(NULL) == KOSMOS_VERDICT_KILL, "NULL rtl vec");

    /* 1. Dead detector strip bank (bins 19..30 == 0) must NOT emit false OPEN -> TRAP (0x5A) */
    memset(&mf, 0, sizeof(mf));
    for (i = 0u; i < KOSMOS_AG109_NUM_BINS; ++i) {
        mf.counts[i] = (i >= 19u && i <= 30u) ? 0u : 500u;
    }
    ASSERT_TRUE(kosmos_eval_ag109_mossbauer(&mf, &verdict) == KOSMOS_OK, "dead-strip eval");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_TRAP, "dead-strip bank failed to quarantine in TRAP");

    /* 2. Tilted/broken wing baseline (counts[0]=350, counts[40]=650) with center dip=300 -> HOLD (0x3C) */
    for (i = 0u; i < KOSMOS_AG109_NUM_BINS; ++i) {
        mf.counts[i] = 500u;
    }
    mf.counts[0] = 350u;
    mf.counts[40] = 650u;
    mf.counts[20] = 300u;
    ASSERT_TRUE(kosmos_eval_ag109_mossbauer(&mf, &verdict) == KOSMOS_OK, "tilted-wing eval");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_HOLD, "broken continuum wing must hold at 0 mV");

    /* 3. Clean narrow 2-bin resonance trough (bins 19,20 == 300) -> OPEN (0xA5) */
    for (i = 0u; i < KOSMOS_AG109_NUM_BINS; ++i) {
        mf.counts[i] = 500u;
    }
    mf.counts[19] = 300u;
    mf.counts[20] = 300u;
    ASSERT_TRUE(kosmos_eval_ag109_mossbauer(&mf, &verdict) == KOSMOS_OK, "2-bin center eval");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_OPEN, "narrow 20 um resonance trough should OPEN");

    /* 4. 256-bit Schwarzschild at Earth nm scale + u64 overflow horizon KILL */
    memset(&scfg, 0, sizeof(scfg));
    scfg.r_s = 8870000ULL;
    scfg.horizon_guard_c = 1000ULL;
    ASSERT_TRUE(kosmos_eval_schwarzschild_256(
        &scfg, 6371000000000000ULL, 6371000000000000ULL,
        100000000000ULL, 100000000000ULL, &diff256, &verdict
    ) == KOSMOS_OK, "256b exact eq");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_OPEN && diff256.w[0] == 0ULL && diff256.w[3] == 0ULL, "256b OPEN");

    scfg.r_s = UINT64_MAX - 5ULL;
    scfg.horizon_guard_c = 10ULL;
    ASSERT_TRUE(kosmos_eval_schwarzschild_256(
        &scfg, 6371000000000000ULL, 6371000000000000ULL,
        100000000000ULL, 100000000000ULL, &diff256, &verdict
    ) == KOSMOS_OK, "256b horizon wrap");
    ASSERT_TRUE(verdict == KOSMOS_VERDICT_KILL, "u64 horizon wrap must KILL");
}

int main(void) {
    test_concurrent_two_process_wal_flock();
    test_sha256_fips_vectors();
    test_affine_and_antisymplectic_mirror();
    test_end_to_end_gate_invariants();
    test_v02_cold_boot_and_hmac();
    test_v04_mossbauer_and_schwarzschild_asan_ubsan();
    printf("[PASS] C11 v0.2-v0.4 core + WAL cold-boot + ASan/UBSan suite verified.\n");
    return 0;
}
