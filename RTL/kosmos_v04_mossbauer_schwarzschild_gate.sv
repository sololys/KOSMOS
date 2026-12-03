/*
 * KOSMOS v0.4 — Stationary 109Ag Mossbauer & 256-Bit Schwarzschild RTL Gate
 * RTL/kosmos_v04_mossbauer_schwarzschild_gate.sv
 *
 * Synthesizable IEEE 1800-2012 gate in XOR == 0 lockstep with
 * kosmos_eval_v04_rtl_twin() in CORE/kosmos_mossbauer_schwarzschild.c.
 *
 * SPDX-License-Identifier: LicenseRef-Sololys-ARR
 */

`timescale 1ns/1ps

module kosmos_v04_mossbauer_schwarzschild_gate (
    input  logic [63:0]  r_s,
    input  logic [63:0]  horizon_guard_c,
    input  logic [63:0]  r1,
    input  logic [63:0]  r2,
    input  logic [63:0]  freq_p,
    input  logic [63:0]  freq_q,
    input  logic [255:0] tolerance_deadz,
    input  logic [655:0] bin_counts_packed, // 41 x 16-bit bins (little-endian: bin i at [16*i +: 16])
    input  logic         has_l01_witness,

    output logic [7:0]   verdict,
    output logic         horizon_kill,
    output logic         redshift_ok,
    output logic         witness_3sig_ok,
    output logic         mossbauer_locked_k,
    output logic         mossbauer_drift_trap
);
    localparam logic [7:0] VERDICT_KILL = 8'h00;
    localparam logic [7:0] VERDICT_HOLD = 8'h3C;
    localparam logic [7:0] VERDICT_TRAP = 8'h5A;
    localparam logic [7:0] VERDICT_OPEN = 8'hA5;

    // 1. 256-bit division-free Schwarzschild horizon & redshift path
    logic [64:0]  r_limit65;
    logic         inside_horizon;
    logic [63:0]  dr1, dr2;
    logic [127:0] q_sq_128, p_sq_128;
    logic [127:0] r1_dr2_128, r2_dr1_128;
    logic [255:0] lhs_256, rhs_256, abs_diff_256;

    assign r_limit65      = {1'b0, r_s} + {1'b0, horizon_guard_c};
    assign inside_horizon = r_limit65[64]
                         || ({1'b0, r1} <= r_limit65)
                         || ({1'b0, r2} <= r_limit65)
                         || (freq_p == 64'd0)
                         || (freq_q == 64'd0);

    assign dr1 = inside_horizon ? 64'd0 : (r1 - r_s);
    assign dr2 = inside_horizon ? 64'd0 : (r2 - r_s);

    assign q_sq_128   = {64'd0, freq_q} * {64'd0, freq_q};
    assign p_sq_128   = {64'd0, freq_p} * {64'd0, freq_p};
    assign r1_dr2_128 = {64'd0, r1}     * {64'd0, dr2};
    assign r2_dr1_128 = {64'd0, r2}     * {64'd0, dr1};

    assign lhs_256      = {128'd0, q_sq_128} * {128'd0, r1_dr2_128};
    assign rhs_256      = {128'd0, p_sq_128} * {128'd0, r2_dr1_128};
    assign abs_diff_256 = (lhs_256 >= rhs_256) ? (lhs_256 - rhs_256) : (rhs_256 - lhs_256);

    assign horizon_kill = inside_horizon;
    assign redshift_ok  = (!inside_horizon) && (abs_diff_256 <= tolerance_deadz);

    // 2. Stationary 109Ag 41-bin gravitational detector gate (32-bit sum + 3-sigma dip + trough/wing guards)
    wire [15:0]        bin_arr [0:40];
    genvar g;
    generate
        for (g = 0; g < 41; g = g + 1) begin : gen_unpack_bins
            assign bin_arr[g] = bin_counts_packed[g * 16 +: 16];
        end
    endgenerate

    logic [31:0]       photon_sum;
    logic [15:0]       min_val;
    logic [5:0]        first_min_idx;
    logic [5:0]        last_min_idx;
    logic [6:0]        idx_sum;
    logic [5:0]        center_min_idx;
    logic [5:0]        trough_span;
    logic [15:0]       bin0, bin40;
    logic [16:0]       edge_sum;
    logic [15:0]       c_inf;
    logic [15:0]       wing_diff;
    logic [31:0]       wing_diff_sq;
    logic [31:0]       wing_rhs;
    logic              wing_balance_ok;
    logic [15:0]       dip;
    logic [31:0]       dip_sq;
    logic [31:0]       sig_rhs;
    logic signed [6:0] offset_bins;

    assign bin0     = bin_arr[0];
    assign bin40    = bin_arr[40];
    assign edge_sum = {1'b0, bin0} + {1'b0, bin40};
    assign c_inf    = edge_sum[16:1];

    always_comb begin
        int k;
        logic [15:0] bval;
        photon_sum    = 32'd0;
        min_val       = 16'hFFFF;
        first_min_idx = 6'd20;
        last_min_idx  = 6'd20;
        bval          = 16'd0;

        for (k = 0; k < 41; k = k + 1) begin
            bval       = bin_arr[k];
            photon_sum = photon_sum + {16'd0, bval};
            if (bval < min_val) begin
                min_val       = bval;
                first_min_idx = k & 6'h3F;
                last_min_idx  = k & 6'h3F;
            end else if (bval == min_val) begin
                last_min_idx  = k & 6'h3F;
            end
        end

        trough_span     = last_min_idx - first_min_idx;
        idx_sum         = {1'b0, first_min_idx} + {1'b0, last_min_idx};
        center_min_idx  = idx_sum >> 1;

        wing_diff       = (bin0 >= bin40) ? (bin0 - bin40) : (bin40 - bin0);
        wing_diff_sq    = {16'd0, wing_diff} * {16'd0, wing_diff};
        wing_rhs        = 32'd36 * {16'd0, c_inf};
        wing_balance_ok = (wing_diff_sq <= wing_rhs);

        dip         = (c_inf > min_val) ? (c_inf - min_val) : 16'd0;
        dip_sq      = {16'd0, dip} * {16'd0, dip};
        sig_rhs     = 32'd9 * {16'd0, c_inf};
        offset_bins = $signed({1'b0, center_min_idx}) - 7'sd20;

        witness_3sig_ok      = (photon_sum >= 32'd5625) && (c_inf > 16'd0) && (dip > 16'd0) && (dip_sq >= sig_rhs);
        mossbauer_drift_trap = witness_3sig_ok
                            && ((trough_span > 6'd2) || (offset_bins > 7'sd5) || (offset_bins < -7'sd5));
        mossbauer_locked_k   = witness_3sig_ok
                            && (trough_span <= 6'd2)
                            && wing_balance_ok
                            && (offset_bins >= -7'sd1)
                            && (offset_bins <= 7'sd1);

        // Priority resolution: KILL (0x00) > TRAP (0x5A) > HOLD (0x3C) > OPEN (0xA5)
        if (horizon_kill) begin
            verdict = VERDICT_KILL;
        end else if (mossbauer_drift_trap) begin
            verdict = VERDICT_TRAP;
        end else if (!redshift_ok || !mossbauer_locked_k || !has_l01_witness) begin
            verdict = VERDICT_HOLD;
        end else begin
            verdict = VERDICT_OPEN;
        end
    end

endmodule
