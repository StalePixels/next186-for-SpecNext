// Next186 for SpecNext: ports 60h and 64h, the keyboard and the PS/2 mouse.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The registers follow KB_8042.v of the Next186 SoC, (C) 2013 Nicolae Dumitrache,
// LGPL 2.1 or later. The code table is the one of KFPS2KB_direct.v in PCXT for
// Spartan-6 (KFPC-XT, MIT licence, Copyright (c) 2021 kitune-san).
//
// The keyboard is the shell's: key_event has the format of MiSTer's ps2_key. Bit 10
// changes at each event, bit 9 is 1 for a key that goes down, bit 8 is 1 for an
// E0 key, and bits 7:0 are the set 2 code. The PC gets set 1 codes, and the key
// repeat is made here: the last key that went down repeats after 0.5 s, 12 times a
// second, until it goes up or another key goes down. Shift, Ctrl and Alt do not
// stop the repeat of another key.
//
// A byte that the PC sends to the keyboard gets the answer FAh, and does nothing.
//
// The queue has room for 31 events. When 24 wait, it takes no more keys that go
// down, so there is room for the ones that go up, and no key sticks. The next
// byte comes 1 to 2 ms after the PC has read the one before it.

`default_nettype none

module kbd_mouse #(
    parameter MOUSE = 1
) (
    input  wire        clk,
    input  wire        us,              // 1 for one clock in each microsecond
    input  wire        reset,

    input  wire        strobe,          // an access to the ports, for one clock
    input  wire        wr,
    input  wire        cmd,             // port 64h
    input  wire [7:0]  d,
    output wire [7:0]  q,
    output wire        irq_key,
    output wire        irq_mouse,
    output reg         cpu_reset,       // command FEh

    input  wire [10:0] key_event,
    input  wire        mouse_clk_i,
    input  wire        mouse_dat_i,
    output wire        mouse_clk_low,
    output wire        mouse_dat_low
);

    function [6:0] set_1;
        input [6:0] code;
        case (code)
            7'h00: set_1 = 7'h7f; 7'h01: set_1 = 7'h43; 7'h02: set_1 = 7'h41; 7'h03: set_1 = 7'h3f;
            7'h04: set_1 = 7'h3d; 7'h05: set_1 = 7'h3b; 7'h06: set_1 = 7'h3c; 7'h07: set_1 = 7'h58;
            7'h08: set_1 = 7'h64; 7'h09: set_1 = 7'h44; 7'h0a: set_1 = 7'h42; 7'h0b: set_1 = 7'h40;
            7'h0c: set_1 = 7'h3e; 7'h0d: set_1 = 7'h0f; 7'h0e: set_1 = 7'h29; 7'h0f: set_1 = 7'h59;
            7'h10: set_1 = 7'h65; 7'h11: set_1 = 7'h38; 7'h12: set_1 = 7'h2a; 7'h13: set_1 = 7'h70;
            7'h14: set_1 = 7'h1d; 7'h15: set_1 = 7'h10; 7'h16: set_1 = 7'h02; 7'h17: set_1 = 7'h5a;
            7'h18: set_1 = 7'h66; 7'h19: set_1 = 7'h71; 7'h1a: set_1 = 7'h2c; 7'h1b: set_1 = 7'h1f;
            7'h1c: set_1 = 7'h1e; 7'h1d: set_1 = 7'h11; 7'h1e: set_1 = 7'h03; 7'h1f: set_1 = 7'h5b;
            7'h20: set_1 = 7'h67; 7'h21: set_1 = 7'h2e; 7'h22: set_1 = 7'h2d; 7'h23: set_1 = 7'h20;
            7'h24: set_1 = 7'h12; 7'h25: set_1 = 7'h05; 7'h26: set_1 = 7'h04; 7'h27: set_1 = 7'h5c;
            7'h28: set_1 = 7'h68; 7'h29: set_1 = 7'h39; 7'h2a: set_1 = 7'h2f; 7'h2b: set_1 = 7'h21;
            7'h2c: set_1 = 7'h14; 7'h2d: set_1 = 7'h13; 7'h2e: set_1 = 7'h06; 7'h2f: set_1 = 7'h5d;
            7'h30: set_1 = 7'h69; 7'h31: set_1 = 7'h31; 7'h32: set_1 = 7'h30; 7'h33: set_1 = 7'h23;
            7'h34: set_1 = 7'h22; 7'h35: set_1 = 7'h15; 7'h36: set_1 = 7'h07; 7'h37: set_1 = 7'h5e;
            7'h38: set_1 = 7'h6a; 7'h39: set_1 = 7'h72; 7'h3a: set_1 = 7'h32; 7'h3b: set_1 = 7'h24;
            7'h3c: set_1 = 7'h16; 7'h3d: set_1 = 7'h08; 7'h3e: set_1 = 7'h09; 7'h3f: set_1 = 7'h5f;
            7'h40: set_1 = 7'h6b; 7'h41: set_1 = 7'h33; 7'h42: set_1 = 7'h25; 7'h43: set_1 = 7'h17;
            7'h44: set_1 = 7'h18; 7'h45: set_1 = 7'h0b; 7'h46: set_1 = 7'h0a; 7'h47: set_1 = 7'h60;
            7'h48: set_1 = 7'h6c; 7'h49: set_1 = 7'h34; 7'h4a: set_1 = 7'h35; 7'h4b: set_1 = 7'h26;
            7'h4c: set_1 = 7'h27; 7'h4d: set_1 = 7'h19; 7'h4e: set_1 = 7'h0c; 7'h4f: set_1 = 7'h61;
            7'h50: set_1 = 7'h6d; 7'h51: set_1 = 7'h7d; 7'h52: set_1 = 7'h28; 7'h53: set_1 = 7'h74;
            7'h54: set_1 = 7'h1a; 7'h55: set_1 = 7'h0d; 7'h56: set_1 = 7'h62; 7'h57: set_1 = 7'h6e;
            7'h58: set_1 = 7'h3a; 7'h59: set_1 = 7'h36; 7'h5a: set_1 = 7'h1c; 7'h5b: set_1 = 7'h1b;
            7'h5c: set_1 = 7'h75; 7'h5d: set_1 = 7'h2b; 7'h5e: set_1 = 7'h63; 7'h5f: set_1 = 7'h76;
            7'h60: set_1 = 7'h55; 7'h61: set_1 = 7'h56; 7'h62: set_1 = 7'h77; 7'h63: set_1 = 7'h78;
            7'h64: set_1 = 7'h79; 7'h65: set_1 = 7'h7a; 7'h66: set_1 = 7'h0e; 7'h67: set_1 = 7'h7b;
            7'h68: set_1 = 7'h7c; 7'h69: set_1 = 7'h4f; 7'h6a: set_1 = 7'h7d; 7'h6b: set_1 = 7'h4b;
            7'h6c: set_1 = 7'h47; 7'h6d: set_1 = 7'h7e; 7'h6e: set_1 = 7'h7f; 7'h6f: set_1 = 7'h6f;
            7'h70: set_1 = 7'h52; 7'h71: set_1 = 7'h53; 7'h72: set_1 = 7'h50; 7'h73: set_1 = 7'h4c;
            7'h74: set_1 = 7'h4d; 7'h75: set_1 = 7'h48; 7'h76: set_1 = 7'h01; 7'h77: set_1 = 7'h45;
            7'h78: set_1 = 7'h57; 7'h79: set_1 = 7'h4e; 7'h7a: set_1 = 7'h51; 7'h7b: set_1 = 7'h4a;
            7'h7c: set_1 = 7'h37; 7'h7d: set_1 = 7'h49; 7'h7e: set_1 = 7'h46; 7'h7f: set_1 = 7'h54;
        endcase
    endfunction

    // ---- Milliseconds

    reg [9:0] part = 10'd0;
    reg       ms = 1'b0;
    always @(posedge clk) begin
        if (us) part <= part + 10'd1;
        ms <= us & &part;
    end

    // ---- Queue of key events

    (* ram_style = "distributed" *) reg [9:0] queue [0:31];
    reg  [4:0] qw = 5'd0, qr = 5'd0;
    reg        toggle = 1'b0;
    wire [9:0] head  = queue[qr];
    wire       empty = qr == qw;
    wire [4:0] used  = qw - qr;
    wire       room  = key_event[9] ? used[4:3] != 2'b11 : used != 5'd31;
    wire       store = (key_event[10] != toggle) & room;
    always @(posedge clk)
        if (store) queue[qw] <= key_event[9:0];

    // ---- The registers of the 8042

    reg       key_off = 1'b1, mouse_off = 1'b1;     // the devices' clocks are held
    reg       key_int = 1'b0, mouse_int = 1'b0;
    reg       next_mouse;               // the next byte goes to the mouse
    reg       next_config;              // the next byte is the configuration
    reg       show_config;              // the next byte read is the configuration
    reg       key_full, mouse_full;     // out holds a byte from there
    reg [7:0] out;

    wire       m_busy, m_ready;
    wire [7:0] m_q;
    assign q = cmd ? {2'b00, mouse_full, 1'b1, next_config, 1'b1, m_busy,
                      key_full | mouse_full | show_config}
             : show_config ? {2'b00, mouse_off, key_off, 2'b00, mouse_int, key_int} : out;
    assign irq_key   = key_int & key_full;
    assign irq_mouse = mouse_int & mouse_full;

    wire write_c = strobe & wr & cmd;
    wire write_d = strobe & wr & ~cmd;
    wire read_d  = strobe & ~wr & ~cmd;
    wire to_mouse = write_d & ~next_config & next_mouse;
    wire to_key   = write_d & ~next_config & ~next_mouse;

    // ---- What goes to the PC next

    reg       answer;                   // FAh from the keyboard waits
    reg       held;                     // held_key is down
    reg [8:0] held_key;
    reg [8:0] wait_ms;                  // before the next repeat
    reg       e0_sent;
    reg       e0_queue;                 // the E0 came from the queue
    reg [1:0] gap;
    wire       repeat_due = held & wait_ms == 9'd0;
    wire       from_queue = e0_sent ? e0_queue : ~empty;
    wire [9:0] key  = from_queue ? head : {1'b1, held_key};
    wire       last = ~key[8] | e0_sent;        // the last byte of the key
    wire       modifier = key[7:0] == 8'h14 | key[7:0] == 8'h11 | key[7:0] == 8'h12 |
                          key[8:0] == 9'h059;
    wire       out_free = ~key_full & ~mouse_full;
    wire       put_key  = out_free & ~key_off & (answer | (gap == 2'd0 & (~empty | repeat_due)));
    wire       put_code = put_key & ~answer;
    wire       put_mouse = out_free & ~put_key & m_ready;

    always @(posedge clk) begin
        toggle    <= key_event[10];
        cpu_reset <= write_c & d == 8'hfe;
        if (ms & gap != 2'd0)     gap <= gap - 2'd1;
        if (ms & wait_ms != 9'd0) wait_ms <= wait_ms - 9'd1;
        if (store) qw <= qw + 5'd1;

        if (write_c) begin
            if (d == 8'h20) show_config <= 1'b1;
            if (d == 8'h60) next_config <= 1'b1;
            if (d == 8'ha7) mouse_off <= 1'b1;
            if (d == 8'ha8) mouse_off <= 1'b0;
            if (d == 8'had) key_off   <= 1'b1;
            if (d == 8'hae) key_off   <= 1'b0;
            if (d == 8'hd4) next_mouse <= 1'b1;
        end
        if (write_d) begin
            next_config <= 1'b0;
            if (next_config) {mouse_off, key_off, mouse_int, key_int} <= {d[5:4], d[1:0]};
            else             next_mouse <= 1'b0;
        end
        if (to_key) answer <= 1'b1;
        else if (put_key) answer <= 1'b0;

        if (read_d) begin
            show_config <= 1'b0;
            if (~show_config) begin
                key_full   <= 1'b0;
                mouse_full <= 1'b0;
                if (key_full) gap <= 2'd2;
            end
        end
        if (put_mouse) begin
            mouse_full <= 1'b1;
            out        <= m_q;
        end
        if (put_key) begin
            key_full <= 1'b1;
            out      <= answer ? 8'hfa : last ? {~key[9], key[7] ? 7'h41 : set_1(key[6:0])} : 8'he0;
        end
        if (put_code) begin
            e0_sent  <= ~last;
            e0_queue <= from_queue;
            if (last) begin
                if (from_queue) qr <= qr + 5'd1;
                if (key[9] & ~modifier) begin
                    held     <= 1'b1;
                    held_key <= key[8:0];
                    wait_ms  <= from_queue ? 9'd500 : 9'd84;
                end else if (~key[9] & key[8:0] == held_key)
                    held <= 1'b0;
            end
        end

        if (reset) begin
            {mouse_off, key_off, mouse_int, key_int} <= 4'b1100;
            {next_mouse, next_config, show_config, key_full, mouse_full} <= 5'd0;
            {answer, held, e0_sent} <= 3'd0;
            gap <= 2'd0;
            qr  <= qw;
        end
    end

    generate if (MOUSE) begin : mouse
        ps2_port port (
            .clk(clk), .us(us), .reset(reset), .enable(~mouse_off),
            .clk_i(mouse_clk_i), .dat_i(mouse_dat_i),
            .clk_low(mouse_clk_low), .dat_low(mouse_dat_low),
            .send(to_mouse), .d(d), .busy(m_busy), .ready(m_ready), .q(m_q),
            .take(put_mouse));
    end else begin : no_mouse
        assign {mouse_clk_low, mouse_dat_low, m_busy, m_ready} = 4'd0;
        assign m_q = 8'd0;
    end endgenerate

endmodule

`default_nettype wire
