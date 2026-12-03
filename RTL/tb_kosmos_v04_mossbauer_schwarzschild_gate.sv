/*
 * KOSMOS v0.4 — Standalone & Stdin-Streaming RTL Testbench for SPEC/13
 * RTL/tb_kosmos_v04_mossbauer_schwarzschild_gate.sv
 *
 * SPDX-License-Identifier: LicenseRef-Sololys-ARR
 */

`timescale 1ns/1ps

module tb_kosmos_v04_mossbauer_schwarzschild_gate;

    logic [63:0]  r_s;
    logic [63:0]  horizon_guard_c;
    logic [63:0]  r1;
    logic [63:0]  r2;
    logic [63:0]  freq_p;
    logic [63:0]  freq_q;
    logic [255:0] tolerance_deadz;
    logic [655:0] bin_counts_packed;
    logic         has_l01_witness;

    logic [7:0]   verdict;
    logic         horizon_kill;
    logic         redshift_ok;
    logic         witness_3sig_ok;
    logic         mossbauer_locked_k;
    logic         mossbauer_drift_trap;

    kosmos_v04_mossbauer_schwarzschild_gate dut (.*);

    task automatic set_flat_bins(input logic [15:0] level);
        int i;
        begin
            for (i = 0; i < 41; i = i + 1) begin
                bin_counts_packed[i * 16 +: 16] = level;
            end
        end
    endtask

    int stream_mode;
    int scan_rc;
    int idx;
    logic [63:0] td_w3, td_w2, td_w1, td_w0;
    logic [15:0] tmp_bin;
    int l01_int;

    initial begin
        stream_mode = 0;
        if ($value$plusargs("STREAM=%d", stream_mode) && (stream_mode != 0)) begin
            while (!$feof(32'h8000_0000)) begin
                scan_rc = $fscanf(
                    32'h8000_0000,
                    "%x %x %x %x %x %x %x %x %x %x %d",
                    r_s, horizon_guard_c, r1, r2, freq_p, freq_q,
                    td_w3, td_w2, td_w1, td_w0, l01_int
                );
                if (scan_rc == 11) begin
                    tolerance_deadz = {td_w3, td_w2, td_w1, td_w0};
                    has_l01_witness = (l01_int != 0);
                    for (idx = 0; idx < 41; idx = idx + 1) begin
                        scan_rc = $fscanf(32'h8000_0000, "%x", tmp_bin);
                        bin_counts_packed[idx * 16 +: 16] = tmp_bin;
                    end
                    #1;
                    $display("VERDICT 0x%02x", verdict);
                end
            end
            $finish(0);
        end

        // Directed self-test 1: Earth-scale >128-bit exact resonance + 3-sigma dip at center bin 20 -> OPEN (0xA5)
        r_s             = 64'd8_870_000;
        horizon_guard_c = 64'd1_000;
        r1              = 64'd6_371_000_000_000_000;
        r2              = 64'd6_371_000_000_000_000;
        freq_p          = 64'd100_000_000_000;
        freq_q          = 64'd100_000_000_000;
        tolerance_deadz = 256'd0;
        has_l01_witness = 1'b1;
        set_flat_bins(16'd500);
        bin_counts_packed[20 * 16 +: 16] = 16'd300; // dip=200 -> 40,000 >= 4,500
        #1;
        if (verdict !== 8'hA5) $fatal(1, "Expected OPEN (0xA5), got 0x%02x", verdict);

        // Directed self-test 2: 1-photon Poisson fluctuation (499 vs 500) -> HOLD (0x3C), NOT false resonance!
        set_flat_bins(16'd500);
        bin_counts_packed[20 * 16 +: 16] = 16'd499;
        #1;
        if (verdict !== 8'h3C) $fatal(1, "Expected HOLD (0x3C) on 1-photon noise, got 0x%02x", verdict);

        // Directed self-test 3: Large resonance excursion (+7 bins = +70 um) -> TRAP (0x5A)
        set_flat_bins(16'd500);
        bin_counts_packed[27 * 16 +: 16] = 16'd300;
        #1;
        if (verdict !== 8'h5A) $fatal(1, "Expected TRAP (0x5A) on +7 bin drift, got 0x%02x", verdict);

        // Directed self-test 3b: Dead detector bank (bins 19..30 == 0) -> TRAP (0x5A), NEVER false OPEN!
        set_flat_bins(16'd500);
        for (idx = 19; idx <= 30; idx = idx + 1) begin
            bin_counts_packed[idx * 16 +: 16] = 16'd0;
        end
        #1;
        if (verdict !== 8'h5A) $fatal(1, "Expected TRAP (0x5A) on dead-strip bank, got 0x%02x", verdict);

        // Directed self-test 3c: Tilted continuum wings (bin0=350, bin40=650, bin20=300) -> HOLD (0x3C)
        set_flat_bins(16'd500);
        bin_counts_packed[0 * 16 +: 16]  = 16'd350;
        bin_counts_packed[40 * 16 +: 16] = 16'd650;
        bin_counts_packed[20 * 16 +: 16] = 16'd300;
        #1;
        if (verdict !== 8'h3C) $fatal(1, "Expected HOLD (0x3C) on broken wing baseline, got 0x%02x", verdict);

        // Directed self-test 4: Horizon breach (r1 <= r_s + C) -> KILL (0x00)
        r1 = 64'd8_870_500;
        #1;
        if (verdict !== 8'h00) $fatal(1, "Expected KILL (0x00) inside horizon guard, got 0x%02x", verdict);

        $display("[PASS] RTL kosmos_v04_mossbauer_schwarzschild_gate directed vectors verified.");
        $finish(0);
    end

endmodule
