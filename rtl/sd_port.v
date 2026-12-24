// Next186 for SpecNext: ports 300h and 302h, the SPI port of the SD card.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SPI mode 0. A transfer is 8 or 16 bits, the low byte of a word first and each
// byte from bit 7 down. A bit takes 2 x HALF clocks at full speed, 12.5 MHz, and
// 32 times as long at the start-up speed, 391 kHz.
//
// The card's data is taken as sclk falls, a whole bit after the fall that made the
// card send it. The card changes its data only after the fall, so the bit is still
// there. That leaves 80 ns at full speed for the card, the sockets and the pins.

`default_nettype none

module sd_port #(
    parameter HALF = 2                  // clk rate / 25 MHz, 2 to 4
) (
    input  wire        clk,
    input  wire        reset,
    input  wire        strobe_data,     // an access to 300h, for one clock, not while busy
    input  wire        strobe_ctrl,     // a write to 302h, the same
    input  wire        wr,
    input  wire        word,
    input  wire [15:0] d,
    output wire [15:0] q,
    output reg         busy,

    output reg         cs_n,
    output reg         sclk,
    output wire        mosi,
    input  wire        miso
);
    reg        fast, auto_read, wide;
    reg [15:0] bits;                    // to send from bit 15; received, but for the last bit
    reg [3:0]  left;                    // bits left after this one
    localparam CW = HALF > 2 ? 7 : 6;
    reg [CW-1:0] clocks;                // left in this half of the bit
    reg        in;                      // the last bit received
    initial begin
        busy = 1'b0;
        cs_n = 1'b1;
        sclk = 1'b0;
    end

    wire       start = strobe_data & (wr | auto_read);
    localparam [CW-1:0] FAST = HALF - 1, SLOW = 32 * HALF - 1;
    wire [CW-1:0] half = fast ? FAST : SLOW;
    assign mosi = bits[15];
    assign q    = wide ? {bits[6:0], in, bits[14:7]} : {8'hff, bits[6:0], in};

    always @(posedge clk)
        if (reset) begin
            busy <= 1'b0;
            cs_n <= 1'b1;
            sclk <= 1'b0;
        end else begin
            if (strobe_ctrl) begin
                cs_n      <= ~d[0];
                fast      <= d[1];
                auto_read <= d[2];
            end
            if (start) begin
                busy   <= 1'b1;
                wide   <= word;
                bits   <= wr ? {d[7:0], d[15:8]} : 16'hffff;
                left   <= {word, 3'd7};
                clocks <= half;
            end else if (busy) begin
                clocks <= clocks - 1'b1;
                if (~|clocks) begin
                    clocks <= half;
                    sclk   <= ~sclk;
                    if (sclk) begin
                        bits <= {bits[14:0], in};
                        left <= left - 4'd1;
                        if (left == 4'd0) busy <= 1'b0;
                    end
                end
            end
        end

    // miso goes straight to one register, at the edge that lowers sclk. The same edge
    // moves the bit before it into bits.
    always @(posedge clk)
        if (busy & sclk & ~|clocks) in <= miso;
endmodule

`default_nettype wire
