// Next186 for SpecNext: the PC's timer, counters 0 and 2 of an 8253.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ports 40h (counter 0), 42h (counter 2) and 43h (mode). It has the modes that PC
// programs use: 0 (one interrupt), 2 (rate), 3 (square wave) and 4 (one short
// pulse). Modes 1 and 5 work as 0 and 4. There is no BCD, and no counter 1.
// It takes the place of timer8253.v of the Next186 SoC, which is much larger.

`default_nettype none

module timer (
    input  wire       clk,
    input  wire       vclk,             // 25 MHz, from the same PLL
    input  wire       strobe,           // an access to the ports, for one clock
    input  wire       wr,
    input  wire [1:0] a,
    input  wire [7:0] d,
    output wire [7:0] q,
    input  wire       gate2,
    output wire       out0,
    output wire       out2
);

    // 25 MHz x 21 / 220 / 2 = 1.193182 MHz: beat changes twice in each period
    reg [7:0] phase = 8'd0;
    reg       beat  = 1'b0;
    always @(posedge vclk)
        if (phase < 8'd199)
            phase <= phase + 8'd21;
        else begin
            phase <= phase + 8'd57;     // 21 - 220, in 8 bits
            beat  <= ~beat;
        end
    reg  beat_old = 1'b0;
    reg  tick     = 1'b0;
    always @(posedge clk) begin
        beat_old <= beat;
        tick     <= beat & ~beat_old;
    end

    wire mode = strobe & wr & a == 2'd3;
    wire [7:0] q0, q2;
    timer_counter c0 (.clk(clk), .tick(tick), .mode(mode & d[7:6] == 2'd0),
        .rd(strobe & ~wr & a == 2'd0), .wr(strobe & wr & a == 2'd0),
        .d(d), .q(q0), .gate(1'b1), .out(out0));
    timer_counter c2 (.clk(clk), .tick(tick), .mode(mode & d[7:6] == 2'd2),
        .rd(strobe & ~wr & a == 2'd2), .wr(strobe & wr & a == 2'd2),
        .d(d), .q(q2), .gate(gate2), .out(out2));
    assign q = a[1] ? q2 : q0;

endmodule

module timer_counter (
    input  wire       clk,
    input  wire       tick,
    input  wire       mode,             // d is a mode or a latch command
    input  wire       rd,
    input  wire       wr,
    input  wire [7:0] d,
    output wire [7:0] q,
    input  wire       gate,
    output reg        out
);
    reg [15:0] count, start, held;
    reg [1:0]  bytes;                   // 1: low byte only, 2: high only, 3: both
    reg        periodic, square, late;  // modes 2 and 3; mode 3; mode 4
    reg        high_w, high_r;          // the next byte is the high one
    reg        latched = 1'b0;
    reg        fresh = 1'b0;            // no count since the mode was set
    reg        load  = 1'b0;            // start is complete, take it at the next tick
    initial out = 1'b0;

    wire       low14 = ~|count[15:2];
    wire       one   = low14 & count[1:0] == 2'd1;
    wire       two   = low14 & count[1:0] == 2'd2;
    wire       ended = one | (square & two);
    wire       stop  = periodic & ~gate;    // the gate also starts it again
    wire       again = load | (periodic & ended) | stop;

    // An odd square wave is one tick longer while it is high.
    wire [15:0] from = again ? {start[15:1], start[0] & (~square | ~out | load)} : count;
    wire [1:0]  by   = again | fresh | ~gate ? 2'd0 : square ? 2'd2 : 2'd1;

    assign q = (bytes[1] & (high_r | ~bytes[0])) ? (latched ? held[15:8] : count[15:8])
                                                 : (latched ? held[7:0] : count[7:0]);

    always @(posedge clk) begin
        if (tick) begin
            count <= from - {14'd0, by};
            load  <= 1'b0;
            if (load) fresh <= 1'b0;
            if (load | stop)   out <= periodic | late;
            else if (square)   out <= out ^ (ended & ~fresh);
            else if (periodic) out <= ~two;
            else if (late)     out <= ~two | fresh;
            else if (one & ~fresh) out <= 1'b1;
        end
        if (mode)
            if (d[5:4] == 2'd0) begin
                latched <= 1'b1;
                if (~latched) held <= count;
            end else begin
                bytes    <= d[5:4];
                periodic <= d[2];
                square   <= d[2] & d[1];
                late     <= d[3] & ~d[2];
                high_w   <= 1'b0;
                high_r   <= 1'b0;
                latched  <= 1'b0;
                fresh    <= 1'b1;
                load     <= 1'b0;
                out      <= d[2] | d[3];
            end
        if (rd) begin
            high_r <= &bytes & ~high_r;
            if (high_r | ~&bytes) latched <= 1'b0;
        end
        if (wr) begin
            high_w <= &bytes & ~high_w;
            if (high_w | ~bytes[0]) start <= {d, bytes[0] ? start[7:0] : 8'd0};
            else                    start <= {&bytes ? start[15:8] : 8'd0, d};
            if (high_w | ~&bytes)
                if (fresh | ~periodic) load <= 1'b1;
        end
    end
endmodule

`default_nettype wire
