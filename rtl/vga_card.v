// Next186 for SpecNext: the VGA card. It also does the CGA and EGA modes.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The registers mean what they mean on an IBM VGA, so the mode tables of a VGA
// BIOS work. The idea of the card and its font port 3CBh come from vga.v and
// ddr_186.v of the Next186 SoC, (C) 2012 Nicolae Dumitrache, LGPL 2.1 or later.
//
// What the picture is made of:
//   text            words at B8000h, character and attribute, 8 dots wide
//   CGA             CRTC 17h bit 0 = 0. Bytes at B8000h, odd rows 8 KB higher.
//                   Four colours with graphics register 5 bit 5, two without it
//   16 colours      A0000h, one byte for each plane in each 32-bit word
//   256 colours     A0000h, four pixels of two dots in each 32-bit word
//
// One dot is one vclk period. The card reads the words of a line through
// video_fetch.v, which begins soon after the end of the line before.
//
// clk is the bus clock. The registers stand still while the display uses them,
// so they go to vclk without synchronisers. Both clocks come from one PLL.

`default_nettype none

module vga_card (
    // I/O ports 3B4h, 3B5h, 3BAh and 3C0h to 3DFh, by the low five address bits.
    // strobe is 1 for one clock for each access. q follows a in the same clock.
    input  wire          clk,
    input  wire          strobe,
    input  wire          wr,
    input  wire          word,
    input  wire [4:0]    a,
    input  wire [15:0]   d,
    output reg  [15:0]   q,

    // How the CPU sees the memory at A0000h, see unit186.v
    output wire          planar,
    output reg  [3:0]    wplane,
    output reg  [1:0]    rplane,
    output reg  [7:0]    bitmask,
    output reg  [2:0]    rwmode,
    output reg  [3:0]    setres,
    output reg  [3:0]    enable_setres,
    output reg  [1:0]    logop,
    output reg  [3:0]    color_compare,
    output reg  [3:0]    color_dont_care,
    output reg  [2:0]    rotate_count,

    // Words of the display, see video_fetch.v
    input  wire          vclk,
    output reg           f_start,
    output wire [17:1]   f_addr,        // in the 256 KB from A0000h on
    output wire [9:0]    f_count,
    input  wire [15:0]   f_q,
    input  wire          f_valid,
    output wire          f_pop,

    // Picture
    output wire [17:0]   rgb,           // 6 bits each, red in the high ones
    output reg  [7:0]    number,        // of the colour, under 16 with 16 colours
    output reg           hsync,         // with the polarity of the mode
    output reg           vsync,
    output reg           hblank,
    output reg           vblank
);

    // ======== Registers, on clk ============================================

    wire p_attr = a[4:1] == 4'b0000;            // 3C0h, 3C1h
    wire p_misc = a[4:0] == 5'b00010;           // 3C2h, write
    wire p_seq  = a[4:1] == 4'b0010;            // 3C4h, 3C5h
    wire p_mask = a[4:0] == 5'b00110;           // 3C6h
    wire p_rdix = a[4:0] == 5'b00111;           // 3C7h
    wire p_wrix = a[4:0] == 5'b01000;           // 3C8h
    wire p_dac  = a[4:0] == 5'b01001;           // 3C9h
    wire p_font = a[4:0] == 5'b01011;           // 3CBh
    wire p_mrd  = a[4:0] == 5'b01100;           // 3CCh, read
    wire p_gfx  = a[4:1] == 4'b0111;            // 3CEh, 3CFh
    wire p_crtc = a[4:1] == 4'b1010;            // 3D4h, 3D5h, 3B4h, 3B5h
    wire p_stat = a[4:0] == 5'b11010;           // 3DAh, 3BAh

    // The indexed registers. Each group has its index in index_ram, and a copy
    // of all values is in copy_ram for reading back. What the card uses is in
    // registers of its own.
    localparam [1:0] ATTR = 2'd0, SEQ = 2'd1, GFX = 2'd2, CRTC = 2'd3;
    wire [1:0] group   = p_crtc ? CRTC : p_gfx ? GFX : p_seq ? SEQ : ATTR;
    wire       indexed = p_attr | p_seq | p_gfx | p_crtc;

    (* ram_style = "distributed" *) reg [4:0] index_ram [0:3];
    (* ram_style = "distributed" *) reg [7:0] copy_ram [0:127];
    reg        attr_data = 1'b0;        // the next write to 3C0h is data

    wire       data_only = p_attr ? attr_data : a[0];
    wire [4:0] index_q   = index_ram[group];
    wire       old_index = data_only | ~wr;
    wire [4:0] index     = old_index ? index_q : d[4:0];
    wire [7:0] value     = data_only ? d[7:0] : d[15:8];
    wire       put       = strobe & wr & indexed;
    wire       put_index = put & ~data_only;
    wire       put_data  = put & (data_only | (word & ~p_attr));
    wire [7:0] copy_q    = copy_ram[{group, index}];

    always @(posedge clk) if (put_index) index_ram[group] <= d[4:0];
    always @(posedge clk) if (put_data) copy_ram[{group, index}] <= value;

    always @(posedge clk)
        if (strobe & p_stat & ~wr)
            attr_data <= 1'b0;
        else if (strobe & wr & p_attr)
            attr_data <= ~attr_data;

    // ---- Attribute controller

    (* ram_style = "distributed" *) reg [5:0] palette [0:15];
    reg       graphic, blink_on, pan_split, colour256, p54;
    reg [2:0] pan;
    reg [3:0] colour_select;
    wire      put_attr = put_data & p_attr;

    always @(posedge clk)
        if (put_attr & ~index[4])
            palette[index[3:0]] <= value[5:0];
    always @(posedge clk)
        if (put_attr & index[4])
            case (index[2:0])
                3'd0: {p54, colour256, pan_split, blink_on, graphic} <= {value[7:5], value[3], value[0]};
                3'd3: pan <= value[2:0];
                3'd4: colour_select <= value[3:0];
                default: ;
            endcase

    // ---- Sequencer and graphics controller

    reg half, chain4, shift_cga;
    assign planar = ~chain4;

    always @(posedge clk)
        if (put_data & p_seq)
            case (index[2:0])
                3'd1: half   <= value[3];
                3'd2: wplane <= value[3:0];
                3'd4: chain4 <= value[3];
                default: ;
            endcase

    always @(posedge clk)
        if (put_data & p_gfx)
            case (index[3:0])
                4'd0: setres          <= value[3:0];
                4'd1: enable_setres   <= value[3:0];
                4'd2: color_compare   <= value[3:0];
                4'd3: {logop, rotate_count} <= value[4:0];
                4'd4: rplane          <= value[1:0];
                4'd5: {shift_cga, rwmode} <= {value[5], value[3], value[1:0]};
                4'd7: color_dont_care <= value[3:0];
                4'd8: bitmask         <= value;
                default: ;
            endcase

    // ---- CRTC

    reg [7:0]  h_total, h_end, h_sync, offset;
    reg [4:0]  h_sync_end, max_scan, cursor_start, cursor_end, preset;
    reg [9:0]  v_total, v_end, v_sync, v_split;
    reg [3:0]  v_sync_end;
    reg [15:0] start;
    reg [13:0] cursor;
    reg        double_scan, cursor_off, protect, map13, byte_mode;
    initial protect = 1'b0;

    wire put_crtc = put_data & p_crtc;
    always @(posedge clk) if (put_crtc) begin
        if (~protect)
            case (index)
                5'h00: h_total <= value;
                5'h01: h_end <= value;
                5'h04: h_sync <= value;
                5'h05: h_sync_end <= value[4:0];
                5'h06: v_total[7:0] <= value;
                5'h07: {v_sync[9], v_end[9], v_total[9], v_sync[8], v_end[8], v_total[8]}
                           <= {value[7:5], value[2:0]};
                default: ;
            endcase
        case (index)
            5'h07: v_split[8] <= value[4];
            5'h08: preset <= value[4:0];
            5'h09: {double_scan, v_split[9], max_scan} <= {value[7:6], value[4:0]};
            5'h0a: {cursor_off, cursor_start} <= value[5:0];
            5'h0b: cursor_end <= value[4:0];
            5'h0c: start[15:8] <= value;
            5'h0d: start[7:0] <= value;
            5'h0e: cursor[13:8] <= value[5:0];
            5'h0f: cursor[7:0] <= value;
            5'h10: v_sync[7:0] <= value;
            5'h11: {protect, v_sync_end} <= {value[7], value[3:0]};
            5'h12: v_end[7:0] <= value;
            5'h13: offset <= value;
            5'h17: {byte_mode, map13} <= {value[6], ~value[0]};
            5'h18: v_split[7:0] <= value;
            default: ;
        endcase
    end

    // ---- Miscellaneous output: the polarity of the syncs

    reg [1:0] negative = 2'b01;         // vertical, horizontal
    always @(posedge clk)
        if (strobe & wr & p_misc)
            negative <= d[7:6];

    // The CPU's port of the two memories below does not read while it writes. In the
    // mode that reads the old value, a Spartan-6 block RAM can lose its contents when
    // the other port reads a near address at the same time (UG383, address collision).

    // ---- Colours: 256 entries of 18 bits. Three bytes make one entry.
    //
    // ISE makes it from two 9 Kbit block RAMs, and warns (PhysDesignRules:2410) that
    // their contents at power-up can be wrong. Nothing here depends on them: the
    // start program and the BIOS write the colours that they use.

    (* ram_style = "block" *) reg [17:0] dac [0:255];
    reg [17:0] dac_q;
    reg [7:0]  dac_index;
    reg [1:0]  dac_part;                // red, green, blue
    reg [11:0] dac_low;                 // red and green, until blue comes
    reg [7:0]  dac_mask = 8'hff;
    reg        dac_reading;
    wire       dac_write = strobe & wr & p_dac & dac_part[1];

    always @(posedge clk) begin
        if (dac_write)
            dac[dac_index] <= {dac_low, d[5:0]};
        else
            dac_q <= dac[dac_index];
    end
    always @(posedge clk) if (strobe) begin
        if (p_mask & wr)
            dac_mask <= d[7:0];
        if (wr & (p_rdix | p_wrix)) begin
            dac_index   <= d[7:0];
            dac_part    <= 2'd0;
            dac_reading <= p_rdix;
        end else if (p_dac) begin
            dac_part <= dac_part[1] ? 2'd0 : dac_part + 2'd1;
            if (dac_part[1])
                dac_index <= dac_index + 8'd1;
            if (~dac_part[0]) dac_low[11:6] <= d[5:0];
            else              dac_low[5:0]  <= d[5:0];
        end
    end

    // ---- Font: 256 characters of 16 bytes. A word to 3CBh chooses the
    // character. Each byte then written or read is the next one.

    (* ram_style = "block" *) reg [7:0] font [0:4095];
    initial $readmemh("font.hex", font);
    reg [11:0] font_index;
    reg [7:0]  font_q;
    always @(posedge clk) begin
        if (strobe & p_font & wr & ~word)
            font[font_index] <= d[7:0];
        else
            font_q <= font[font_index];
    end
    always @(posedge clk)
        if (strobe & p_font)
            font_index <= (wr & word) ? {d[7:0], 4'd0} : font_index + 12'd1;

    // ---- Reading

    reg  [1:0] status;                  // vertical retrace, no display
    wire       showing, retrace;
    always @(posedge clk) status <= {retrace, ~showing};

    always @(*) begin
        q[15:8] = indexed ? copy_q : 8'hff;
        case (1'b1)
            indexed: q[7:0] = a[0] ? copy_q : {3'b000, index_q};
            p_mask:  q[7:0] = dac_mask;
            p_rdix:  q[7:0] = {6'd0, {2{dac_reading}}};
            p_wrix:  q[7:0] = dac_index;
            p_dac:   q[7:0] = {2'b00, dac_part[1] ? dac_q[5:0] : dac_part[0] ? dac_q[11:6] : dac_q[17:12]};
            p_font:  q[7:0] = font_q;
            p_mrd:   q[7:0] = {negative, 6'b100011};
            p_stat:  q[7:0] = {4'd0, status[1], 2'b00, status[0]};
            default: q[7:0] = 8'hff;
        endcase
    end

    // ======== Timing, on vclk ==============================================

    // A character is 8 dots, or 16 with half. char_ce is its last dot.
    reg [3:0] dot = 4'd0;
    wire      char_ce = &dot[2:0] & (dot[3] | ~half);
    always @(posedge vclk) dot <= dot + 4'd1;

    // The total is h_total + 5 characters. tail follows the last ones.
    reg [7:0] h = 8'd0;
    reg [3:0] tail = 4'd0;
    reg       h_show = 1'b0, h_pulse = 1'b0;
    wire      line_end = char_ce & tail[3];     // the last dot of the line
    // On to the next line, 3 characters after the shown part has ended. When that is
    // later than the end of the line, it is at the end.
    reg [2:0] after = 3'd0;
    reg       stepped = 1'b0;
    wire      step     = char_ce & (after[2] | (tail[3] & ~stepped));
    reg       begin_fetch = 1'b0;               // one character after step
    always @(posedge vclk)
        if (char_ce) begin
            h    <= tail[3] ? 8'd0 : h + 8'd1;
            tail <= {tail[2:0], h == h_total & ~|tail};
            after <= {after[1:0], h == h_end};
            stepped <= ~tail[3] & (stepped | after[2]);
            begin_fetch <= step;
            if (tail[3])          h_show <= 1'b1;
            else if (h == h_end)  h_show <= 1'b0;
        end
    always @(posedge vclk)
        if (h == h_sync)               h_pulse <= 1'b1;
        else if (h[4:0] == h_sync_end) h_pulse <= 1'b0;

    // The total is v_total + 2 lines.
    reg [9:0] v = 10'd0;
    reg       v_last = 1'b0, v_show = 1'b0, v_pulse = 1'b0;
    always @(posedge vclk) begin
        if (step) begin
            v      <= v_last ? 10'd0 : v + 10'd1;
            v_last <= v == v_total;
            if (v_last)          v_show <= 1'b1;
            else if (v == v_end) v_show <= 1'b0;
        end
        if (tail[2])
            if (v == v_sync)               v_pulse <= 1'b1;
            else if (v[3:0] == v_sync_end) v_pulse <= 1'b0;
    end
    assign showing = h_show & v_show;
    assign retrace = v_pulse;

    reg [4:0] frames = 5'd0;            // for the cursor and blinking text
    always @(posedge vclk)
        if (step & v_last)
            frames <= frames + 5'd1;

    // ---- Where the next line is. row counts characters: 32-bit words in the
    // modes at A0000h, bytes with byte_mode in a CGA mode, otherwise words.

    reg [15:0] row;
    reg [4:0]  scan;                    // line of the character row
    reg        again;                   // double_scan: the line has been shown once
    reg        split;                   // below the split
    wire       cut      = v == v_split;
    wire       same     = double_scan & ~again;
    wire       next_row = ~same & scan == max_scan;
    wire [15:0] row_from = v_last ? start : cut ? 16'd0 : row;
    wire [8:0]  row_by   = {offset & {8{next_row & ~v_last & ~cut}}, 1'b0};
    always @(posedge vclk)
        if (step) begin
            row   <= row_from + {7'd0, row_by};
            again <= same & ~v_last & ~cut;
            if (v_last)              scan <= preset;
            else if (cut | next_row) scan <= 5'd0;
            else if (~same)          scan <= scan + 5'd1;
            if (v_last)   split <= 1'b0;
            else if (cut) split <= 1'b1;
        end

    wire wide = graphic & ~map13;       // 32 bits for each character
    wire cga2 = graphic & map13 & ~shift_cga;   // CGA with two colours: 8 bits

    wire [11:0] cga_word  = byte_mode ? row[12:1] : row[11:0];
    wire [13:0] low_word  = ~graphic ? row[13:0] : {1'b0, scan[0], cga_word};
    assign f_addr = wide ? {row, 1'b0} : {3'b011, low_word};

    // One character more than the line shows, for panning.
    wire [8:0] more = {1'b0, h_end} + 9'd1;
    assign f_count = wide ? {more, 1'b1} : cga2 ? {2'b00, more[8:1]} : {1'b0, more};

    always @(posedge vclk) f_start <= char_ce & begin_fetch & v_show;

    // ======== Dots =========================================================

    // The picture runs two characters behind the counters, as on an IBM VGA, so
    // that the standard tables put it in the middle.
    reg show1 = 1'b0, show2 = 1'b0;
    always @(posedge vclk)
        if (char_ce) {show2, show1} <= {show1, showing};
    wire begin_line = char_ce & show1 & ~show2;

    reg  [3:0]  phase;                  // dot of the character
    wire        load = begin_line | (show2 & &phase[2:0] & (phase[3] | ~half));
    wire [2:0]  pan_now = split & pan_split ? 3'd0 : pan;
    reg  [15:0] first;                  // low half of a 32-bit word
    reg         have_first;
    reg  [31:0] bits;
    reg         odd;                    // cga2: the high byte is next
    reg         odd_now;
    wire        take_first = wide & ~have_first & f_valid & ~load;
    assign f_pop = take_first | (load & (~cga2 | odd));

    always @(posedge vclk) begin
        phase <= begin_line ? (half ? {pan_now, 1'b0} : {1'b0, pan_now}) : phase + 4'd1;
        if (f_start | load)  have_first <= 1'b0;
        else if (take_first) have_first <= 1'b1;
        if (take_first) first <= f_q;
        if (load) begin
            bits    <= wide ? {f_q, first} : {16'd0, f_q};
            odd_now <= odd;
        end
        if (f_start)   odd <= row[0] & byte_mode;
        else if (load) odd <= ~odd;
    end

    // ---- Text

    reg [7:0] glyph;
    always @(posedge vclk)
        if (load) glyph <= font[{f_q[7:0], scan[3:0]}];

    reg [13:0] place;                   // address of the next character
    reg        on_cursor;
    wire       cursor_line = ~cursor_off & frames[3] & scan >= cursor_start & scan <= cursor_end;
    always @(posedge vclk) begin
        if (f_start)   place <= row[13:0];
        else if (load) place <= place + 14'd1;
        if (load) on_cursor <= cursor_line & place == cursor;
    end

    // ---- From bits to a colour

    wire [2:0] px   = ~(half ? phase[3:1] : phase[2:0]);    // bit number, 7 first
    wire [7:0] attr = bits[15:8];
    wire       ink  = (glyph[px] & ~(attr[7] & blink_on & frames[4])) | on_cursor;
    wire [3:0] text_c = ink ? attr[3:0] : {attr[7] & ~blink_on, attr[6:4]};
    wire [3:0] four_c = {2'b00, bits[{1'b0, ~px[2], px[1:0], 1'b1}], bits[{1'b0, ~px[2], px[1:0], 1'b0}]};
    wire [3:0] two_c  = {3'b000, bits[{1'b0, odd_now, px}]};
    wire [3:0] plane_c = {bits[{2'd3, px}], bits[{2'd2, px}], bits[{2'd1, px}], bits[{2'd0, px}]};

    reg [3:0] colour;
    reg [7:0] byte_c;
    always @(posedge vclk) begin
        colour <= ~graphic ? text_c : wide ? plane_c : shift_cga ? four_c : two_c;
        byte_c <= bits[{~px[2:1], 3'd0} +: 8];
    end

    wire [5:0] pal_q = palette[colour];
    wire [7:0] dac_a = colour256 ? byte_c :
                       {colour_select[3:2], p54 ? colour_select[1:0] : pal_q[5:4], pal_q[3:0]};
    reg [17:0] rgb_q;
    always @(posedge vclk) rgb_q <= dac[dac_a & dac_mask];
    always @(posedge vclk) number <= colour256 ? byte_c : {4'd0, colour};
    assign rgb = rgb_q;

    // The syncs and the blanking go through as many registers as a dot.
    reg h1, v1, b1;
    always @(posedge vclk) begin
        {h1, v1, b1} <= {h_pulse ^ negative[0], v_pulse ^ negative[1], ~show2};
        {hsync, vsync, hblank} <= {h1, v1, b1};
        if (line_end) vblank <= ~v_show;
    end

endmodule

`default_nettype wire
