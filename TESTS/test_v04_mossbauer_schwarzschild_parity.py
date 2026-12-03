"""
KOSMOS v0.4 — Stationary 109Ag Mossbauer & 256-Bit Schwarzschild Fracture & Parity Suite.
Verifies:
  1. 1-photon shot-noise dip (499 vs 500 at sum >= 5625) rejected to HOLD (0x3C).
  2. High-flux 41 x 40,000 = 1,640,000 photons (> 2^20) free of 20-bit wrap-around.
  3. >128-bit Earth-scale Schwarzschild vector (R_earth in nm, q = 10^11 -> product ~ 2^178)
     computed identically without 128-bit truncation.
  4. Horizon singularity guard (r <= r_s + C or u64 addition wrap) -> KILL (0x00).
  5. Live 128-vector C11 libkosmos.so <-> SystemVerilog vvp -N streaming (XOR == 0).
SPDX-License-Identifier: LicenseRef-Sololys-ARR
"""

import ctypes
import pathlib
import random
import subprocess
from kosmos_ctypes import (
    KOSMOS_AG109_NUM_BINS,
    KOSMOS_OK,
    KOSMOS_VERDICT_HOLD,
    KOSMOS_VERDICT_KILL,
    KOSMOS_VERDICT_OPEN,
    KOSMOS_VERDICT_TRAP,
    KosmosAg109Frame,
    KosmosSchwarzschildCfg,
    KosmosU256,
    KosmosV04RtlVec,
    load_kosmos,
)

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent


def _int_to_u256(val: int) -> KosmosU256:
    u = KosmosU256()
    for i in range(4):
        u.w[i] = (val >> (64 * i)) & ((1 << 64) - 1)
    return u


def _u256_to_int(u: KosmosU256) -> int:
    return (
        int(u.w[0])
        | (int(u.w[1]) << 64)
        | (int(u.w[2]) << 128)
        | (int(u.w[3]) << 192)
    )


def test_ag109_shot_noise_and_32bit_flux_guards(lib: ctypes.CDLL) -> None:
    mf = KosmosAg109Frame()
    verdict = ctypes.c_uint8(0)

    # 1. 1-photon fluctuation (499 vs 500) must NOT pass 3-sigma dip guard!
    for i in range(KOSMOS_AG109_NUM_BINS):
        mf.counts[i] = 500
    mf.counts[20] = 499
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert verdict.value == KOSMOS_VERDICT_HOLD
    assert mf.witness_3sig_ok == 0

    # 2. Genuine 3-sigma dip at +1 bin (+10 um inside natural 20 um linewidth) -> OPEN
    mf.counts[20] = 500
    mf.counts[21] = 430  # dip=70, 70^2=4900 >= 9*500=4500
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert verdict.value == KOSMOS_VERDICT_OPEN
    assert mf.residual_bins == 0

    # 3. High-flux > 2^20 total photons (41 * 40,000 = 1,640,000) without 20-bit wrap-around
    for i in range(KOSMOS_AG109_NUM_BINS):
        mf.counts[i] = 40000
    mf.counts[20] = 39000  # dip=1000, 10^6 >= 360,000
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert mf.total_photons == 40 * 40000 + 39000
    assert verdict.value == KOSMOS_VERDICT_OPEN

    # 4. Excursion |k| = 6 (> 50 um) -> TRAP (0x5A)
    for i in range(KOSMOS_AG109_NUM_BINS):
        mf.counts[i] = 500
    mf.counts[14] = 300  # offset = -6 bins
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert verdict.value == KOSMOS_VERDICT_TRAP

    # 5. Dead detector strip bank (bins 19..30 == 0) must quarantine to TRAP (0x5A), never false OPEN!
    for i in range(KOSMOS_AG109_NUM_BINS):
        mf.counts[i] = 0 if (19 <= i <= 30) else 500
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert verdict.value == KOSMOS_VERDICT_TRAP

    # 6. Tilted/broken wing baseline ((C_0 - C_40)^2 > 36 * C_inf) must hold at 0 mV -> HOLD (0x3C)
    for i in range(KOSMOS_AG109_NUM_BINS):
        mf.counts[i] = 500
    mf.counts[0] = 350
    mf.counts[40] = 650
    mf.counts[20] = 300
    assert lib.kosmos_eval_ag109_mossbauer(ctypes.byref(mf), ctypes.byref(verdict)) == KOSMOS_OK
    assert verdict.value == KOSMOS_VERDICT_HOLD


def test_schwarzschild_256bit_beyond_128bit_horizon(lib: ctypes.CDLL) -> None:
    cfg = KosmosSchwarzschildCfg()
    cfg.r_s = 8_870_000  # 8.87 mm in nanometers
    cfg.horizon_guard_c = 1_000
    cfg.tolerance_deadz = _int_to_u256(0)

    diff_out = KosmosU256()
    verdict = ctypes.c_uint8(0)

    # Earth radius in nm (~6.371e15) and q = 10^11 -> product ~ 4.05e53 (~2^178 >> 2^128)
    r_earth_nm = 6_371_000_000_000_000
    r2_nm = r_earth_nm + 10_000  # +10 um above r1
    p_val = 100_000_000_000
    q_val = 100_000_000_000

    assert (
        lib.kosmos_eval_schwarzschild_256(
            ctypes.byref(cfg), r_earth_nm, r2_nm, p_val, q_val, ctypes.byref(diff_out), ctypes.byref(verdict)
        )
        == KOSMOS_OK
    )
    py_lhs = (q_val * q_val) * r_earth_nm * (r2_nm - cfg.r_s)
    py_rhs = (p_val * p_val) * r2_nm * (r_earth_nm - cfg.r_s)
    py_diff = abs(py_lhs - py_rhs)
    assert py_lhs > (1 << 175), "Test must exercise >128-bit regime"
    assert _u256_to_int(diff_out) == py_diff
    assert verdict.value == KOSMOS_VERDICT_HOLD

    # Setting deadzone tolerance to exact py_diff opens cleanly; py_diff - 1 holds!
    cfg.tolerance_deadz = _int_to_u256(py_diff)
    assert (
        lib.kosmos_eval_schwarzschild_256(
            ctypes.byref(cfg), r_earth_nm, r2_nm, p_val, q_val, ctypes.byref(diff_out), ctypes.byref(verdict)
        )
        == KOSMOS_OK
    )
    assert verdict.value == KOSMOS_VERDICT_OPEN

    cfg.tolerance_deadz = _int_to_u256(py_diff - 1)
    assert (
        lib.kosmos_eval_schwarzschild_256(
            ctypes.byref(cfg), r_earth_nm, r2_nm, p_val, q_val, ctypes.byref(diff_out), ctypes.byref(verdict)
        )
        == KOSMOS_OK
    )
    assert verdict.value == KOSMOS_VERDICT_HOLD

    # Horizon breach & u64 addition overflow -> KILL (0x00)
    assert (
        lib.kosmos_eval_schwarzschild_256(
            ctypes.byref(cfg), 8_871_000, r2_nm, p_val, q_val, ctypes.byref(diff_out), ctypes.byref(verdict)
        )
        == KOSMOS_OK
    )
    assert verdict.value == KOSMOS_VERDICT_KILL

    cfg.r_s = (1 << 64) - 10
    cfg.horizon_guard_c = 20
    assert (
        lib.kosmos_eval_schwarzschild_256(
            ctypes.byref(cfg), r_earth_nm, r2_nm, p_val, q_val, ctypes.byref(diff_out), ctypes.byref(verdict)
        )
        == KOSMOS_OK
    )
    assert verdict.value == KOSMOS_VERDICT_KILL


def test_c11_rtl_128_vector_streaming_xor_zero(lib: ctypes.CDLL) -> None:
    rng = random.Random(20261129)
    vecs: list[KosmosV04RtlVec] = []
    lines: list[str] = []

    for idx in range(128):
        v = KosmosV04RtlVec()
        mode = idx % 6
        v.r_s = 8_870_000
        v.horizon_guard_c = 1_000
        v.r1 = 6_371_000_000_000_000
        v.r2 = 6_371_000_000_000_000 + (idx * 1_000)
        v.freq_p = 10_000_000_000 + idx
        v.freq_q = 10_000_000_000 + idx
        v.has_l01_witness = 1

        base_c = rng.randint(400, 1200)
        for b in range(KOSMOS_AG109_NUM_BINS):
            v.bin_counts[b] = base_c

        if mode == 0:
            # Exact resonance + generous deadzone -> OPEN
            v.r2 = v.r1
            v.tolerance_deadz = _int_to_u256(0)
            v.bin_counts[20 + (idx % 3) - 1] = max(1, base_c - 150)
        elif mode == 1:
            # Horizon breach -> KILL
            v.r1 = v.r_s + rng.randint(0, 1000)
            v.tolerance_deadz = _int_to_u256((1 << 200) - 1)
            v.bin_counts[20] = max(1, base_c - 150)
        elif mode == 2:
            # Large Mossbauer excursion -> TRAP
            v.r2 = v.r1
            v.tolerance_deadz = _int_to_u256(0)
            far_bin = 5 if (idx % 2 == 0) else 35
            v.bin_counts[far_bin] = max(1, base_c - 150)
        elif mode == 3:
            # Shot-noise bluff (1 photon dip) -> HOLD
            v.r2 = v.r1
            v.tolerance_deadz = _int_to_u256(0)
            v.bin_counts[20] = base_c - 1
        elif mode == 4:
            # Missing L01 witness -> HOLD
            v.r2 = v.r1
            v.tolerance_deadz = _int_to_u256(0)
            v.bin_counts[20] = max(1, base_c - 150)
            v.has_l01_witness = 0
        else:
            # Random 256-bit cross-product stress
            v.r1 = rng.randint(10_000_000, 1 << 58)
            v.r2 = rng.randint(10_000_000, 1 << 58)
            v.freq_p = rng.randint(1, 1 << 45)
            v.freq_q = rng.randint(1, 1 << 45)
            v.tolerance_deadz = _int_to_u256(rng.randint(0, 1 << 210))
            dip_bin = rng.randint(0, 40)
            v.bin_counts[dip_bin] = max(0, base_c - rng.randint(0, 250))

        vecs.append(v)
        bin_hex = " ".join(f"{int(v.bin_counts[b]):04x}" for b in range(KOSMOS_AG109_NUM_BINS))
        lines.append(
            f"{v.r_s:016x} {v.horizon_guard_c:016x} {v.r1:016x} {v.r2:016x} "
            f"{v.freq_p:016x} {v.freq_q:016x} "
            f"{v.tolerance_deadz.w[3]:016x} {v.tolerance_deadz.w[2]:016x} "
            f"{v.tolerance_deadz.w[1]:016x} {v.tolerance_deadz.w[0]:016x} "
            f"{int(v.has_l01_witness)} {bin_hex}"
        )

    vvp_bin = REPO_ROOT / "build" / "tb_kosmos_v04_mossbauer_schwarzschild_gate.vvp"
    proc = subprocess.run(
        ["vvp", "-N", str(vvp_bin), "+STREAM=1"],
        input="\n".join(lines) + "\n",
        capture_output=True,
        text=True,
        check=True,
    )
    rtl_verdicts = [
        int(ln.split()[1], 16)
        for ln in proc.stdout.splitlines()
        if ln.strip().startswith("VERDICT ")
    ]
    assert len(rtl_verdicts) == 128

    for idx, v in enumerate(vecs):
        c_verdict = lib.kosmos_eval_v04_rtl_twin(ctypes.byref(v))
        assert (c_verdict ^ rtl_verdicts[idx]) == 0, (
            f"C11 != RTL mismatch at vec {idx}: C11=0x{c_verdict:02x}, RTL=0x{rtl_verdicts[idx]:02x}"
        )


def main() -> None:
    lib = load_kosmos()
    test_ag109_shot_noise_and_32bit_flux_guards(lib)
    test_schwarzschild_256bit_beyond_128bit_horizon(lib)
    test_c11_rtl_128_vector_streaming_xor_zero(lib)
    print("[PASS] KOSMOS v0.4 SPEC/13 (109Ag Mossbauer + 256-bit Schwarzschild, 128/128 XOR==0) verified.")


if __name__ == "__main__":
    main()
