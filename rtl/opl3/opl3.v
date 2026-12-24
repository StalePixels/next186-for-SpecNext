// Next186 for SpecNext: OPL3 (YMF262) sound chip, which is also an AdLib (OPL2).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The arithmetic is that of Nuked OPL3 1.8, Copyright (C) 2013-2020 Nuke.YKT,
// LGPL 2.1 or later: https://github.com/nukeykt/Nuked-OPL3
//
// One state machine calculates the 36 operators one after the other, 28 clocks
// each. The last one has 2 clocks fewer, so a sample takes 1006 clocks: 49,702 Hz
// from 50 MHz. The pitch and the timers are in proportion to clk.
//
// CPU side, on clk. wr = 1 for one clock writes din: addr 0 and 2 (388h, 38Ah) set
// the register number, addr 1 and 3 (389h, 38Bh) write the register. A write takes
// at most 3 clocks. Writes must start at least 3 clocks apart, and one that comes
// sooner can change the wrong register. There is no other wait: a register counts
// from the next time that the state machine reads it, within one sample. So a key
// that goes off and on again within one sample, 20 us, can stay on without a new
// attack. Nuked OPL3 has the same limit.
// dout is the status, at any address.
//
// reset clears all registers. This takes until one sample after reset ends, and
// writes in that time are lost.
//
// left and right change in the clock after sample = 1.
//
// One RAM of 1024 x 18 bits has the tables, the registers and the operators' state:
//   000-0FF  log-sine table       100-1FF  exponent table
//   200-3FF  {1, bank, group[2:0], place[4:0]}
// An operator's place is {row[1:0], op2, column[1:0]}. Columns are 0 to 2 and rows
// are 0 to 2, so there are places that no operator has. Channel data is there.
//   group  operator                channel
//   0      phase, low 18 bits
//   1      register 20h            register A0h
//   2      register 40h            register B0h
//   3      register 60h            register C0h
//   4      register 80h            second output word of operator 1
//   5      phase top bit, envelope
//   6      output
//   7      register E0h
// Registers are in bits 12:5. Operator 1 writes its output to the two words in turn,
// because feedback uses the last two. Modulation uses the newer one.

(* opt_mode = "area" *) // for ISE
module opl3 (
    input  wire        clk,
    input  wire        reset,
    input  wire [1:0]  addr,
    input  wire [7:0]  din,
    input  wire        wr,
    output wire [7:0]  dout,
    output reg  [15:0] left,
    output reg  [15:0] right,
    output wire        sample
);

    localparam ATTACK = 2'd0, DECAY = 2'd1, SUSTAIN = 2'd2, RELEASE = 2'd3;

    // ------------------------------------------------------------ registers
    reg [8:0] index = 0;                // register number
    reg [7:0] data = 0;
    reg       pend = 0;                 // data is to be written
    reg       opl3_mode = 0;            // 105h
    reg [5:0] four_op = 0;              // 104h
    reg       key_split = 0;            // 08h
    reg       deep_am = 0, deep_vib = 0, rhythm = 0;    // BDh
    reg [4:0] drum_key = 0;
    reg [7:0] t1_load = 0, t2_load = 0; // 02h, 03h
    reg       t1_mask = 0, t2_mask = 0, t1_run = 0, t2_run = 0; // 04h
    reg       t1_flag = 0, t2_flag = 0;
    reg [7:0] t1 = 0, t2 = 0;

    wire [9:0] ram_addr;
    wire [2:0] grp = index[7:5];
    wire is_op = grp != 0 && grp != 5 && grp != 6 && index[2:1] != 3 && index[4:3] != 3;
    wire is_ch = (grp == 5 || grp == 6 && !index[4]) && (!index[3] || index[2:0] == 0);
    wire [9:0] reg_addr = {1'b1, index[8], is_op ?
        {grp, index[4:3], index[2:0] > 2, index[2:0] == 2 || index[2:0] == 5,
                                          index[2:0] == 1 || index[2:0] == 4} :
        {1'b0, grp[1] | index[4], grp[1] | ~index[4], 1'b1, ~index[3], index[2:0] | {3{index[3]}}}};
    // The OPL2 mode acts on writes to C0h and E0h, not on what they wrote before.
    // The two output enable bits of C0h are inverted, so that a cleared one is on.
    wire [7:0] reg_data = is_ch && grp[1] ? {data[7:6], ~data[5:4] & {2{opl3_mode}}, data[3:0]} :
                          is_op && &grp ? {data[7:3], data[2] & opl3_mode, data[1:0]} : data;
    // A write to the word that the state machine reads waits one clock.
    wire write = pend && reg_addr != ram_addr;
    wire global = write && !index[8] && grp == 0;

    assign dout = {t1_flag | t2_flag, t1_flag, t2_flag, 5'b0};

    wire tick;                          // last clock of a sample
    reg [13:0] count = 0;               // samples

    always @(posedge clk) begin
        if (wr && !addr[0]) index <= {addr[1] && (opl3_mode || din == 5), din};
        if (wr && addr[0]) data <= din;
        pend <= wr && addr[0] || pend && !write;

        if (tick && count[1:0] == 3) t1 <= &t1 ? t1_load : t1 + 1'b1;
        if (tick && count[3:0] == 15) t2 <= &t2 ? t2_load : t2 + 1'b1;
        if (!t1_run) t1 <= t1_load;
        if (!t2_run) t2 <= t2_load;
        if (tick && count[1:0] == 3 && &t1 && t1_run && !t1_mask) t1_flag <= 1;
        if (tick && count[3:0] == 15 && &t2 && t2_run && !t2_mask) t2_flag <= 1;

        if (global && index[4:0] == 2) t1_load <= data;
        if (global && index[4:0] == 3) t2_load <= data;
        if (global && index[4:0] == 4) begin
            if (data[7]) {t1_flag, t2_flag} <= 0;
            else {t1_mask, t2_mask, t2_run, t1_run} <= {data[6:5], data[1:0]};
        end
        if (global && index[4:0] == 8) key_split <= data[6];
        if (write && index == 9'h104) four_op <= data[5:0];
        if (write && index == 9'h105) opl3_mode <= data[0];
        if (write && index == 9'h0bd) {deep_am, deep_vib, rhythm, drum_key} <= data;
        if (reset) begin
            {pend, opl3_mode, four_op, key_split, deep_am, deep_vib, rhythm, drum_key} <= 0;
            {t1_mask, t2_mask, t2_run, t1_run, t1_flag, t2_flag} <= 0;
        end
    end

    // ------------------------------------------------------------ sequence
    reg [4:0] step = 0;
    reg       bank = 0;
    reg [1:0] row = 0, col = 0;
    reg       op2 = 0;
    reg       clear = 1;                // this sample clears the RAM
    wire last_op = bank && row == 2 && op2 && col == 2;
    assign tick = last_op && step == 25;
    assign sample = tick;
    wire next_op = tick || step == 27;

    always @(posedge clk) begin
        step <= next_op ? 5'd0 : step + 1'b1;
        if (next_op) begin
            col <= col == 2 ? 2'd0 : col + 1'b1;
            if (col == 2) op2 <= !op2;
            if (col == 2 && op2) row <= row == 2 ? 2'd0 : row + 1'b1;
            if (col == 2 && op2 && row == 2) bank <= !bank;
        end
        if (tick) clear <= 0;
        if (reset) {step, bank, row, col, op2, clear} <= 1;
    end

    // Slow counters: tremolo and vibrato position, envelope clock.
    reg [6:0] am_pos = 0;               // 0 up to 105 and down again
    reg       am_down = 0;
    reg [2:0] vib_pos = 0;
    reg [3:0] eg_add = 0;               // zeros at the end of the envelope counter, plus 1
    reg [1:0] eg_low = 0;
    wire      eg_on = count[0];
    wire [4:0] am = deep_am ? am_pos[6:2] : {2'b0, am_pos[6:4]};
    integer i;
    reg [3:0] zeros;
    always @* begin
        zeros = 0;
        for (i = 12; i >= 0; i = i - 1) if (count[i + 1]) zeros = i[3:0] + 4'd1;
    end
    always @(posedge clk) begin
        if (tick) begin
            count <= count + 1'b1;
            if (&count[5:0]) begin
                am_pos <= am_down ? am_pos - 1'b1 : am_pos + 1'b1;
                if (am_pos == 104 && !am_down) am_down <= 1;
                if (am_pos == 1) am_down <= 0;
            end
            if (&count[9:0]) vib_pos <= vib_pos + 1'b1;
            if (eg_on) {eg_add, eg_low} <= {zeros, count[2:1]};
        end
        if (clear) {count, am_pos, am_down, vib_pos, eg_add, eg_low} <= 0;
    end

    // ------------------------------------------------------------ connections
    wire four = !row[1] && (bank ? four_op[{1'b0, col} + 3'd3] : four_op[{1'b0, col}]);
    wire second = four && row[0];       // second channel of a pair
    wire drums = rhythm && !bank && row[1];
    wire self = !op2 && !second;        // the operator with feedback
    reg       con, con_pair;            // connection bits of this channel and the other
    reg [2:0] fb;
    reg       mute_l, mute_r;
    reg       quiet, heard;             // no modulation, goes to the output
    always @* begin
        if (drums && col != 0) quiet = 1;
        else if (self) quiet = fb == 0;
        else if (!second) quiet = con;
        else quiet = con && con_pair == op2;
        if (drums) heard = op2 || col != 0;
        else if (!four) heard = op2 || con;
        else if (second) heard = op2 || con && con_pair;
        else heard = op2 ? !con && con_pair : con;
    end

    // ------------------------------------------------------------ RAM
    (* ram_style = "block" *) reg [17:0] ram [0:1023];
    initial $readmemh("opl3.mem", ram);
    reg  [17:0] rd;
    reg  [17:0] wd;
    reg  we;

    // Channel number of a row, in the places without operators
    wire [1:0] ch_row = step == 7 ? {row[1], ~row[0]} : {row[1], row[0] & ~(four && step < 2)};
    reg  [4:0] ch_place;
    always @*
        case ({ch_row, col})
            4'b0000: ch_place = 5'b11000;
            4'b0001: ch_place = 5'b11001;
            4'b0010: ch_place = 5'b11010;
            4'b0100: ch_place = 5'b11011;
            4'b0101: ch_place = 5'b11100;
            4'b0110: ch_place = 5'b11101;
            4'b1000: ch_place = 5'b11110;
            4'b1001: ch_place = 5'b11111;
            4'b1010: ch_place = 5'b10111;
            default: ch_place = 5'b10111;
        endcase
    wire [4:0] op_place = {row, op2, col};
    wire       newer = count[0];        // the output word that operator 1 writes in this sample
    wire [7:0] sine_addr;
    reg  [13:0] level;                  // attenuation

    reg [2:0] group;
    reg [4:0] place;
    always @* begin
        group = 3'bxxx;
        place = op_place;
        case (step)
            0:  begin group = 2; place = ch_place; end          // B0h
            1:  begin group = 1; place = ch_place; end          // A0h
            2:  group = 1;                                      // 20h
            3:  group = 5;                                      // envelope
            4:  group = 2;                                      // 40h
            5:  group = 3;                                      // 60h
            6:  group = 4;                                      // 80h
            7:  begin group = 3; place = ch_place; end          // C0h of the other channel
            8:  begin group = 3; place = ch_place; end          // C0h
            9:  if (op2 && newer) begin group = 4; place = ch_place; end    // modulator or feedback
                else begin
                    group = 6;
                    place = op2 ? {row, 1'b0, col} : second ? {2'b00, 1'b1, col} : op_place;
                end
            10: begin group = 4; place = ch_place; end          // feedback
            11: group = 0;                                      // phase
            12: group = 7;                                      // E0h
            16: group = 0;
            17: group = 5;
            20: if (!op2 && newer) begin group = 4; place = ch_place; end
                else group = 6;
            default: ;
        endcase
    end
    wire in_regs = step < 13 || step == 16 || step == 17 || step == 20;
    assign ram_addr = in_regs ? {1'b1, bank, group, place} :
                      step == 13 ? {2'b00, sine_addr} : {2'b01, level[7:0]};

    always @(posedge clk)
        if (we) begin
            ram[ram_addr] <= wd;
            rd <= wd;
        end else rd <= ram[ram_addr];
    always @(posedge clk)
        if (write && (is_op || is_ch)) ram[reg_addr] <= {5'b0, reg_data, 5'b0};

    // ------------------------------------------------------------ operator
    reg [9:0] fnum;
    reg [2:0] block;
    reg       key;
    reg       am_on, vib_on, sustained, rate_scale;
    reg [3:0] mult;
    reg [8:0] env;
    reg [1:0] state;
    reg [1:0] ksl;
    reg [3:0] rate;
    reg       at_sustain;
    reg [18:0] phase;
    reg [2:0] wave;
    wire start = key && state == RELEASE;
    wire [7:0] r = rd[12:5];

    wire drum_on = drums && (col == 0 ? drum_key[4] : op2 ? (col == 1 ? drum_key[3] : drum_key[1])
                                                         : (col == 1 ? drum_key[0] : drum_key[2]));
    always @(posedge clk) begin
        case (step)
            1:  {key, block, fnum[9:8]} <= {r[5] | drum_on, r[4:0]};
            2:  fnum[7:0] <= r;
            3:  {am_on, vib_on, sustained, rate_scale, mult} <= r;
            4:  {phase[18], env, state} <= {rd[17], rd[11:3], rd[1:0]};
            5:  ksl <= r[7:6];
            6:  rate <= start || state == ATTACK ? r[7:4] : r[3:0];
            7:  begin
                    if (!start && state == RELEASE) rate <= r[3:0];
                    if (state == SUSTAIN) rate <= sustained ? 4'd0 : r[3:0];
                    at_sustain <= env[8:4] == {&r[7:4], r[7:4]};
                end
            8:  {mute_r, mute_l, con_pair} <= {r[5:4], r[0]};
            9:  begin
                    {fb, con} <= r[3:0];
                    // The second channel's C0h pans all four operators.
                    if (!four || second) {mute_r, mute_l} <= r[5:4];
                end
            12: phase[17:0] <= rd;
            13: wave <= r[2:0];
            14: if (start) phase <= 0;
            16: phase <= 0;
            default: ;
        endcase
    end

    // Envelope
    wire [3:0] scale = {block, key_split ? fnum[8] : fnum[9]};
    wire [6:0] full_rate = {1'b0, rate, 2'b00} + (rate_scale ? {3'b0, scale} : {5'b0, scale[3:2]});
    wire [3:0] rate_hi = full_rate[5:2] | {4{full_rate[6]}};
    wire [1:0] rate_lo = full_rate[1:0];
    wire [4:0] eg_sum = rate_hi + eg_add;
    wire extra = eg_low == 0 && rate_lo != 0 || eg_low == 1 && rate_lo == 3 || eg_low == 2 && rate_lo[1];
    reg  [1:0] speed;                   // the envelope moves by 2^(speed-1), or not at 0
    always @(posedge clk)
        if (rate == 0) speed <= 0;
        else if (rate_hi < 12)
            speed <= {1'b0, eg_on && (eg_sum == 12 || eg_sum == 13 && rate_lo[1] || eg_sum == 14 && rate_lo[0])};
        else if (rate_hi[1:0] == 0 && !extra) speed <= {1'b0, eg_on};
        else speed <= &rate_hi[1:0] ? 2'd3 : rate_hi[1:0] + extra;

    wire off = &env[8:3];
    reg  [8:0] env_inc;
    reg  [1:0] next_state;
    always @* begin
        env_inc = 0;
        next_state = state;
        if (state == ATTACK) begin
            if (env == 0) next_state = DECAY;
            else if (key && rate_hi != 15)
                case (speed)
                    1: env_inc = {3'b111, ~env[8:3]};
                    2: env_inc = {2'b11, ~env[8:2]};
                    3: env_inc = {1'b1, ~env[8:1]};
                    default: ;
                endcase
        end else if (state == DECAY && at_sustain) next_state = SUSTAIN;
        else if (!off && !start) env_inc = {6'b0, speed == 3, speed == 2, speed == 1};
        if (start) next_state = ATTACK;
        if (!key) next_state = RELEASE;
    end
    wire env_max = clear || state != ATTACK && !start && off;
    wire [8:0] next_env = start && rate_hi == 15 ? 9'd0 : (env + env_inc) | {9{env_max}};

    // Key scale level: 6 bits, 0.75 dB each at ksl = 3
    (* rom_extract = "no" *) reg [6:0] ksl_rom;
    always @*
        case (fnum[9:6])
            0:  ksl_rom = 0;
            1:  ksl_rom = 32;
            2:  ksl_rom = 40;
            3:  ksl_rom = 45;
            4:  ksl_rom = 48;
            5:  ksl_rom = 51;
            6:  ksl_rom = 53;
            7:  ksl_rom = 55;
            8:  ksl_rom = 56;
            9:  ksl_rom = 58;
            10: ksl_rom = 59;
            11: ksl_rom = 60;
            12: ksl_rom = 61;
            13: ksl_rom = 62;
            14: ksl_rom = 63;
            default: ksl_rom = 64;
        endcase
    wire [3:0] ksl_oct = ksl_rom[6:3] + block;
    wire [5:0] ksl_val = {ksl_oct[2:0], ksl_rom[2:0]} & {6{ksl_oct[3]}};

    // ------------------------------------------------------------ multiplier
    // p is the next phase or the output, mod the feedback or modulation. Each has its own
    // DSP block, because one block for both needs LUTs to choose what it adds to.
    /* verilator lint_off UNUSEDSIGNAL */
    reg signed [25:0] p;                // its lowest bits are only for the carry
    /* verilator lint_on UNUSEDSIGNAL */
    reg signed [26:0] mod;
    wire is_phase = step == 15;
    wire [2:0] vib_range = vib_pos[1:0] == 0 || !vib_on ? 3'd0 :
                           fnum[9:7] >> (vib_pos[0] + {1'b0, !deep_vib});
    wire [13:0] vib = is_phase ? {14{vib_pos[2]}} ^ {11'b0, vib_range} : 14'd0;
    // The gate changes nothing, because mod does not use the product at step 15. Without it
    // Vivado moves rd into the DSP block, and then cannot put ram in a block RAM.
    wire signed [12:0] ram_out = {rd[12] && !is_phase, rd[11:0]};
    wire [13:0] mul_a0 = (is_phase ? {4'b0, fnum} : {3'b0, rd[10:0]}) + vib + (is_phase && vib_pos[2]);
    wire signed [13:0] mul_a = {mul_a0[13:1], mul_a0[0] && !(is_phase && block == 0)};
    // The multiples 11, 13 and 14 are 10, 12 and 15.
    wire [4:0] multiple = {mult[3:1], mult[0] && !(mult[3] && mult[2] != mult[1]) || &mult[3:1], mult == 0};
    wire silent;
    reg  [4:0] mul_base;
    reg  [3:0] mul_shift;
    always @*
        if (is_phase) begin mul_base = multiple; mul_shift = {1'b0, block}; end
        else if (step[4]) begin mul_base = {4'b0, !silent}; mul_shift = ~level[11:8]; end
        else begin mul_base = {4'b0, !quiet && (self || !step[0])}; mul_shift = self ? {1'b0, fb} : 4'd9; end
    wire signed [16:0] mul_b = {12'b0, mul_base} << mul_shift;
    always @(posedge clk) begin
        if (step == 15 || step == 19) p <= mul_a * mul_b + $signed({5'b0, phase, 2'b00});
        if (step == 0) mod <= 0;
        else if (step == 10 || step == 11) mod <= mod + ram_out * mul_b;
    end

    // ------------------------------------------------------------ phase and waveform
    reg [22:0] noise = 1;
    always @(posedge clk) if (next_op && !clear) noise <= {noise[14] ^ noise[0], noise[22:1]};

    reg  hh2, hh3, hh7, hh8, tc3, tc5;
    wire hat = drums && col == 1 && !op2, snare = drums && col == 1 && op2, cymbal = drums && col == 2 && op2;
    always @(posedge clk) if (step == 12) begin
        if (!bank && row[1] && !op2 && col == 1) {hh8, hh7, hh3, hh2} <= {rd[17:16], rd[12:11]};
        if (cymbal) {tc5, tc3} <= {rd[14], rd[12]};
        if (clear) {hh2, hh3, hh7, hh8, tc3, tc5} <= 0;
    end
    wire ring = (hh2 ^ hh7) | (hh3 ^ tc5) | (tc3 ^ tc5);
    reg [9:0] angle0;
    always @*
        if (hat) angle0 = {ring, 1'b0, ring ^ noise[0] ? 8'hd0 : 8'h34};
        else if (snare) angle0 = {hh8, hh8 ^ noise[0], 8'h00};
        else if (cymbal) angle0 = {ring, 9'h080};
        else angle0 = phase[18:9];
    wire [9:0] angle = angle0 + mod[18:9];

    wire [2:0] w = r[2:0];              // wave, one clock earlier
    wire fold = w[2] ? angle[7] : angle[8];
    assign sine_addr = (w[2] ? {angle[6:0], 1'b0} : angle[7:0]) ^ {{7{fold}}, fold & ~w[2]};
    reg zero, negative;
    always @(posedge clk) if (step == 13) begin
        zero <= (w == 1 || w == 4 || w == 5) && angle[9] || w == 3 && angle[8];
        negative <= (w == 0 || w == 6 || w == 7) && angle[9] || w == 4 && angle[9:8] == 1;
    end

    // ------------------------------------------------------------ level
    wire [13:0] from_ram = {2'b00, rd[11] && step != 5, rd[10:5], rd[4:3] & {2{step != 5}}, rd[2:0] & {3{step == 14}}} &
                           {14{step == 4 || step == 5 || step == 14 && !(wave[2] && wave[1])}};
    reg [8:0] other;
    always @*
        case (step)
            6:  other = ksl == 1 ? {2'b0, ksl_val, 1'b0} : ksl == 2 ? {3'b0, ksl_val} :
                        ksl == 3 ? {1'b0, ksl_val, 2'b0} : 9'd0;
            7:  other = {4'b0, am & {5{am_on}}};
            14: other = (angle[8:0] ^ {9{angle[9]}}) & {9{&wave}};
            default: other = 0;
        endcase
    always @(posedge clk)
        if (step == 0) level <= 0;
        else level <= level + from_ram + {2'b0, other, 3'b0};
    assign silent = level[13:12] != 0 || zero;

    // ------------------------------------------------------------ output
    wire [12:0] out = {13{negative}} ^ {1'b0, p[25:14]};
    always @* begin
        we = step == 16 || step == 17 || step == 20 || clear && step < 13;
        if (step == 17) wd = {p[20], 5'b0, next_env, 1'b0, next_state};
        else if (clear) wd = 0;
        else if (step[2]) wd = {5'b0, out};
        else wd = p[19:2];
    end

    // Drums count twice. As products, the sums go in DSP blocks in ISE.
    reg signed [18:0] sum_l = 0, sum_r = 0;
    wire add = heard && !clear;
    wire signed [2:0] weight_l = {1'b0, add && !mute_l && drums, add && !mute_l && !drums};
    wire signed [2:0] weight_r = {1'b0, add && !mute_r && drums, add && !mute_r && !drums};
    wire signed [12:0] value = out;
    always @(posedge clk) begin
        if (step == 20) begin
            sum_l <= sum_l + value * weight_l;
            sum_r <= sum_r + value * weight_r;
        end
        if (tick) begin
            left  <= sum_l[18:15] == {4{sum_l[18]}} ? sum_l[15:0] : {sum_l[18], {15{~sum_l[18]}}};
            right <= sum_r[18:15] == {4{sum_r[18]}} ? sum_r[15:0] : {sum_r[18], {15{~sum_r[18]}}};
            sum_l <= 0;
            sum_r <= 0;
        end
    end

endmodule
