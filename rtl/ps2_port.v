// Next186 for SpecNext: a PS/2 port for one device, both ways.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ready is 1 while a byte has come and waits. The device's clock is held low
// then, and also while enable = 0, so nothing is lost. take ends the wait.
// send with a byte in d starts a transfer to the device. busy is 1 until it ends.
// Parity is sent but not checked.

`default_nettype none

module ps2_port (
    input  wire       clk,
    input  wire       us,               // 1 for one clock in each microsecond
    input  wire       reset,
    input  wire       enable,
    input  wire       clk_i,            // the pins, not synchronised
    input  wire       dat_i,
    output reg        clk_low,          // 1 pulls the pin low
    output reg        dat_low,
    input  wire       send,
    input  wire [7:0] d,
    output wire       busy,
    output reg        ready,
    output wire [7:0] q,
    input  wire       take
);
    // One sample in each microsecond keeps short glitches out.
    (* ASYNC_REG = "TRUE" *) reg c_s0 = 1'b1;
    (* ASYNC_REG = "TRUE" *) reg c_s1 = 1'b1;
    (* ASYNC_REG = "TRUE" *) reg d_s0 = 1'b1;
    (* ASYNC_REG = "TRUE" *) reg d_s1 = 1'b1;
    reg  c_q = 1'b1;
    wire fall = us & c_q & ~c_s1;
    always @(posedge clk) begin
        c_s0 <= clk_i;
        c_s1 <= c_s0;
        d_s0 <= dat_i;
        d_s1 <= d_s0;
        if (us) c_q <= c_s1;
    end

    reg [10:0] bits;                    // the next bit to send is bit 0
    reg [3:0]  left;                    // clocks before the byte is complete
    reg        sending = 1'b0;
    reg [6:0]  hold;                    // microseconds of clock low before a byte goes out
    initial ready = 1'b0;
    assign busy = sending;
    assign q = bits[8:1];

    always @(posedge clk) begin
        clk_low <= ready | (sending ? hold != 7'd0 : ~enable);
        dat_low <= sending & ~bits[0];
        if (us & hold != 7'd0) hold <= hold - 7'd1;
        if (reset) begin
            sending <= 1'b0;
            ready   <= 1'b0;
            left    <= 4'd11;
            hold    <= 7'd0;
        end else if (send) begin
            // stop bit, odd parity, data, start bit, and then the device's answer
            bits    <= {1'b1, ~^d, d, 1'b0};
            sending <= 1'b1;
            ready   <= 1'b0;
            left    <= 4'd11;
            hold    <= 7'd127;
        end else if (take & ready)
            ready <= 1'b0;
        else if (clk_low)
            left <= 4'd11;              // the device stops, and sends the byte again
        else if (fall) begin
            bits <= {d_s1 | sending, bits[10:1]};
            left <= left - 4'd1;
            if (left == 4'd1) begin
                left    <= 4'd11;
                sending <= 1'b0;
                ready   <= ~sending;
            end
        end
    end
endmodule

`default_nettype wire
