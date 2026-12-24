// Next186 for SpecNext: reads display data from the SRAM into a FIFO.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Display side, on vclk. A one clock pulse on start empties the FIFO and begins
// a read of count + 1 words from start_addr. start_addr and count hold their
// values until the next start. The words come out in order: q is the next one
// while valid = 1, and pop = 1 takes it. A new start may come at any time, also
// before the words of the last one are all read, but not within 16 periods of
// the slower clock after the last one.
//
// With VGA = 1 start_addr counts from SRAM page 10, in the 256 KB of VGA memory.
// The word after the last one is then the first one, as on a VGA card.
//
// Memory side, on clk. vclk and clk need no fixed relation.

module video_fetch #(
    parameter PA = 21,                  // physical address bits
    parameter VGA = 0,
    parameter LOG = 5                   // log2 of the FIFO's words, 5 or 6
) (
    input  wire          vclk,
    input  wire          start,
    input  wire [(VGA ? 17 : PA-1):1] start_addr,
    input  wire [9:0]    count,
    output wire [15:0]   q,
    output wire          valid,
    input  wire          pop,

    input  wire          clk,
    output reg           req,
    output reg           urgent,        // under half full
    output wire [PA-1:1] addr,
    input  wire          started,       // the access at addr has started
    input  wire          done,          // d has its word
    input  wire [15:0]   d
);

    function [LOG:0] gray(input [LOG:0] b);
        gray = b ^ (b >> 1);
    endfunction
    function [LOG:0] ungray(input [LOG:0] g);
        integer i;
        begin
            ungray[LOG] = g[LOG];
            for (i = LOG - 1; i >= 0; i = i - 1)
                ungray[i] = ungray[i+1] ^ g[i];
        end
    endfunction

    (* ram_style = "distributed" *) reg [15:0] fifo [0:(1<<LOG)-1];

    // ---- Display side -----------------------------------------------------

    reg        go     = 1'b0;           // changes with each start
    reg        empty_v = 1'b1;          // from a start until the memory side has seen it
    reg [LOG:0]  rp     = {(LOG+1){1'b0}};
    reg [LOG:0]  rp_g   = {(LOG+1){1'b0}};
    (* ASYNC_REG = "TRUE" *) reg ack_s0 = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg ack_s1 = 1'b0;
    reg        ack_v = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg [LOG:0] wp_s0 = {(LOG+1){1'b0}};
    (* ASYNC_REG = "TRUE" *) reg [LOG:0] wp_s1 = {(LOG+1){1'b0}};
    reg        ack = 1'b0;
    reg [LOG:0]  wp_g = {(LOG+1){1'b0}};

    assign valid = ~empty_v & wp_s1 != rp_g;
    assign q     = fifo[rp[LOG-1:0]];

    wire [LOG:0] rp_n = rp + 1'b1;

    always @(posedge vclk) begin
        ack_s0 <= ack;
        ack_s1 <= ack_s0;
        ack_v  <= ack_s1;
        wp_s0 <= wp_g;
        wp_s1 <= wp_s0;
        if (start) begin
            go      <= ~go;
            empty_v <= 1'b1;
            rp      <= {(LOG+1){1'b0}};
            rp_g    <= {(LOG+1){1'b0}};
        end else begin
            if (ack_v == go)
                empty_v <= 1'b0;
            if (pop & valid) begin
                rp   <= rp_n;
                rp_g <= gray(rp_n);
            end
        end
    end

    // ---- Memory side ------------------------------------------------------

    // Pages 10 to 13: bit 2 of the page number counts, and bit 1 is its inverse.
    localparam CW = VGA ? 17 : PA - 1;
    reg  [CW-1:0] at;
    generate if (VGA) begin : in_vga
        assign addr = {2'b01, at[16], ~at[16], at[15:0]};
    end else begin : anywhere
        assign addr = at;
    end endgenerate

    (* ASYNC_REG = "TRUE" *) reg go_s0 = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg go_s1 = 1'b0;
    reg       go_m = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg [LOG:0] rp_s0 = {(LOG+1){1'b0}};
    (* ASYNC_REG = "TRUE" *) reg [LOG:0] rp_s1 = {(LOG+1){1'b0}};
    reg [LOG:0] rp_m = {(LOG+1){1'b0}};
    reg [LOG:0] wp = {(LOG+1){1'b0}};                // words in
    reg [LOG:0] ip = {(LOG+1){1'b0}};                // words asked for
    reg [9:0] left;
    reg       active = 1'b0;
    initial begin
        req    = 1'b0;
        urgent = 1'b0;
    end

    wire [LOG:0] wp_n  = wp + 1'b1;
    wire [LOG:0] level = ip - rp_m;
    wire       begin_m = go_m != ack & ip == wp & ~req;  // none of its accesses runs

    always @(posedge clk)
        if (done) fifo[wp[LOG-1:0]] <= d;

    always @(posedge clk) begin
        go_s0 <= go;
        go_s1 <= go_s0;
        go_m  <= go_s1;
        rp_s0 <= rp_g;
        rp_s1 <= rp_s0;
        rp_m  <= ungray(rp_s1);

        urgent <= level[LOG:LOG-1] == 2'b00;
        req    <= active & go_m == ack & ~started & ~level[LOG];

        if (begin_m) begin
            ack    <= go_m;
            active <= 1'b1;
            at     <= start_addr;
            left   <= count;
            wp     <= {(LOG+1){1'b0}};
            wp_g   <= {(LOG+1){1'b0}};
            ip     <= {(LOG+1){1'b0}};
        end else begin
            if (started) begin
                at   <= at + 1'b1;
                ip   <= ip + 1'b1;
                left <= left - 10'd1;
                if (left == 10'd0)
                    active <= 1'b0;
            end
            if (done) begin
                wp   <= wp_n;
                wp_g <= gray(wp_n);
            end
        end
    end

endmodule
