// Next186 for SpecNext: the PC. core_top.vhd puts it on the shell.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// docs/hardware.md has the memory map and the ports. cpu_mem.v has the CPU, the
// cache and the SRAM. The CPU starts from the program of boot.py, which is in the
// cache when the FPGA is configured.
//
// I/O takes two clocks more than the CPU's shortest instruction. The CPU's address
// and data go into registers first, so its paths end there:
//
//   1  the CPU's signals settle
//   2  the CPU waits. At the end, io_* take its signals
//   3  strobe = 1. At the end, the device acts and io_q takes its answer. This
//      clock repeats while a device is not ready
//   4  the CPU goes on
//
// An interrupt acknowledge goes the same way, and reads the vector.
//
// Parts that can be left out: EMS, MOUSE, INTERVAL, COVOX, OPL3.

`default_nettype none

module pc #(
    parameter PA        = 21,           // physical address bits: 21 = 2 MB, 22 = 4 MB
    parameter CACHE     = 14,           // log2 of the cache size in bytes, 12 to 14
    parameter MHZ25     = 2,            // clk rate / 25 MHz, 2 to 4
    parameter STORE    = 0,            // the shell uses the SRAM too: a longer display FIFO
    parameter EMS       = 1,
    parameter MOUSE     = 1,
    parameter INTERVAL  = 1,            // port 70h and its interrupt
    parameter COVOX     = 1,
    parameter OPL3      = 1             // sound card, which is an AdLib too
) (
    input  wire          clk,           // bus, a multiple of 25 MHz
    input  wire          clk_mem,       // SRAM port, clk or twice clk
    input  wire          clk_vga,       // 25 MHz
    input  wire          clk_opl,       // 50 MHz on average, for the OPL3. All from one PLL
    input  wire          reset,         // on clk_vga, like key_event and sd_grant

    // SRAM port of the shell, on clk_mem
    input  wire          sram_ready,
    output wire          sram_req,
    output wire          sram_we,
    output wire [PA-1:1] sram_addr,
    output wire [1:0]    sram_be,
    output wire [15:0]   sram_wdata,
    input  wire          sram_done,
    input  wire [15:0]   sram_rdata,

    // Keyboard, mouse port and SD card of the shell
    input  wire [10:0]   key_event,
    input  wire          mouse_clk_i,
    input  wire          mouse_dat_i,
    output wire          mouse_clk_low,
    output wire          mouse_dat_low,
    input  wire          sd_grant,
    output wire          sd_cs_n,
    output wire          sd_sclk,
    output wire          sd_mosi,
    input  wire          sd_miso,

    // Picture on clk_vga, a dot in each clock
    output wire [17:0]   rgb,
    output wire [7:0]    number,        // of the colour, before the palette
    output wire          hsync,
    output wire          vsync,
    output wire          hblank,
    output wire          vblank,

    // Sound on clk_vga, signed
    output reg  [15:0]   audio_l,
    output reg  [15:0]   audio_r
);

    // ---- Reset. The PC waits for the SD card, which comes after the shell has
    // read the machine settings.

    wire      key_reset;
    reg       reset_in = 1'b1;
    reg [4:0] reset_count = 5'd0;
    reg       rst = 1'b1;
    always @(posedge clk) begin
        reset_in <= reset | ~sd_grant;
        if (reset_in | key_reset)  reset_count <= 5'd0;
        else if (~reset_count[4])  reset_count <= reset_count + 5'd1;
        rst <= ~reset_count[4];
    end

    // ---- Microseconds, for the mouse, the key repeat and the interval counter

    reg [4:0] us_part = 5'd0;
    reg       us_beat = 1'b0, us_old = 1'b0, us = 1'b0;
    always @(posedge clk_vga)
        if (us_part == 5'd24) begin
            us_part <= 5'd0;
            us_beat <= ~us_beat;
        end else
            us_part <= us_part + 5'd1;
    always @(posedge clk) begin
        us_old <= us_beat;
        us     <= us_beat ^ us_old;
    end

    // ---- The CPU's I/O

    wire        cpu_ce, inta, iorq, cpu_wr, cpu_word, intr;
    wire [15:0] cpu_port, cpu_out;
    reg         settled = 1'b0;         // the CPU's signals can be used
    reg         busy = 1'b0, done = 1'b0;
    reg  [9:0]  io_a;
    reg  [15:0] io_d, io_q;
    reg         io_wr, io_word, io_ack;
    wire        ready;
    wire        op     = iorq | inta;
    wire        strobe = busy & ready;
    wire        cpu_wait = settled & op & ~done;

    always @(posedge clk) begin
        settled <= ~cpu_ce & ~rst;
        if (rst | cpu_ce)  done <= 1'b0;
        else if (strobe)   done <= 1'b1;
        busy <= ~rst & (busy ? ~ready : cpu_wait);
        if (~busy) begin
            io_a    <= cpu_port[9:0];
            io_d    <= cpu_out;
            io_wr   <= cpu_wr;
            io_word <= cpu_word;
            io_ack  <= inta;
        end
    end

    wire io_go = strobe & ~io_ack;

    // The PC looks at ten address bits, as an IBM PC does.
    wire low     = io_a[9:8] == 2'b00;
    wire s_pic   = low & io_a[6:1] == 6'b010000;                // 20h, 21h, A0h, A1h
    wire s_timer = low & io_a[7:2] == 6'b010000;                // 40h to 43h
    wire s_kbd   = low & io_a[7:3] == 5'b01100 & io_a[1:0] == 2'd0;  // 60h, 64h
    wire s_spkr  = low & io_a[7:0] == 8'h61;
    wire s_int   = INTERVAL != 0 & low & io_a[7:0] == 8'h70;
    wire s_map   = low & io_a[7:4] == 4'h8;                     // 80h to 8Fh
    wire s_ems   = EMS != 0 & io_a[9:2] == 8'b10_011000;        // 260h to 263h
    wire s_sd    = io_a[9:3] == 7'b11_00000;                    // 300h, 302h, 306h
    wire s_covox = COVOX != 0 & io_a == 10'h378;
    wire s_opl   = OPL3 != 0 & io_a[9:2] == 8'b11_100010;       // 388h to 38Bh
    wire s_vga   = io_a[9:6] == 4'b1111 & ~io_a[5] |            // 3C0h to 3DFh
                   io_a[9:4] == 6'h3b & (io_a[3:1] == 3'b010 | io_a[3:0] == 4'ha);

    wire sd_busy;
    wire opl_wait;
    assign ready = ~(s_sd & sd_busy & (io_wr | ~io_a[1])) & ~(s_opl & opl_wait) | io_ack;

    // ---- CPU and memory

    wire           planar;
    wire [3:0]     wplane, setres, enable_setres, color_compare, color_dont_care;
    wire [1:0]     rplane, logop;
    wire [7:0]     bitmask;
    wire [2:0]     rwmode, rotate_count;
    wire           f_start, f_valid, f_pop;
    wire [17:1]    f_addr;
    wire [9:0]     f_count;
    wire [15:0]    f_q;
    wire [PA-17:0] map_q;

    // The segments Ch and Fh stay where they are: Ch has the EMS windows, and Fh
    // the BIOS, where a reset starts the CPU.
    wire map_fixed = io_a[3:0] == 4'hf | (EMS != 0 & io_a[3:0] == 4'hc);

    // The start program sets this when the BIOS is in its place. A reset keeps it.
    reg rom_lock = 1'b0;
    always @(posedge clk)
        if (io_go & io_wr & s_sd & io_a[2:1] == 2'd3) rom_lock <= 1'b1;

    cpu_mem #(.PA(PA), .CACHE(CACHE), .BOOT(1), .VGA(1), .FIFO(STORE ? 6 : 5),
             .EMS(EMS)) cpu_mem (
        .clk(clk), .clk_mem(clk_mem), .vclk(clk_vga), .reset(rst),
        .cpu_wait(cpu_wait), .cpu_ce(cpu_ce), .intr(intr), .nmi(1'b0), .inta(inta),
        .halt(), .iorq(iorq), .wr(cpu_wr), .word(cpu_word),
        .port_addr(cpu_port), .port_in(io_q), .port_out(cpu_out),
        .map_we(io_go & io_wr & io_word & s_map & ~map_fixed), .map_sel(io_a[3:0]),
        .map_wdata(io_d[PA-17:0]), .map_rdata(map_q),
        .ems_we(io_go & io_wr & s_ems), .ems_sel(io_a[1:0]), .ems_page(io_d[7:0]),
        .rom_lock(rom_lock),
        .vga_planar(planar), .vga_wplane(wplane), .vga_rplane(rplane),
        .vga_bitmask(bitmask), .vga_rwmode(rwmode), .vga_setres(setres),
        .vga_enable_setres(enable_setres), .vga_logop(logop),
        .vga_color_compare(color_compare), .vga_color_dont_care(color_dont_care),
        .vga_rotate_count(rotate_count),
        .vid_start(f_start), .vid_addr(f_addr), .vid_count(f_count),
        .vid_q(f_q), .vid_valid(f_valid), .vid_pop(f_pop),
        .ext_req(1'b0), .ext_urgent(1'b0), .ext_we(1'b0), .ext_addr({(PA-1){1'b0}}),
        .ext_be(2'b00), .ext_wdata(16'd0), .ext_start(), .ext_done(),
        .sram_ready(sram_ready), .sram_req(sram_req), .sram_we(sram_we),
        .sram_addr(sram_addr), .sram_be(sram_be), .sram_wdata(sram_wdata),
        .sram_done(sram_done), .sram_rdata(sram_rdata));

    // ---- Devices

    wire [15:0] vga_q, sd_q;
    wire [7:0]  pic_q, vector, timer_q, kbd_q;
    wire        irq_timer, irq_key, irq_mouse, irq_interval, tone;

    vga_card vga (
        .clk(clk), .strobe(io_go & s_vga), .wr(io_wr), .word(io_word), .a(io_a[4:0]),
        .d(io_d), .q(vga_q),
        .planar(planar), .wplane(wplane), .rplane(rplane), .bitmask(bitmask),
        .rwmode(rwmode), .setres(setres), .enable_setres(enable_setres), .logop(logop),
        .color_compare(color_compare), .color_dont_care(color_dont_care),
        .rotate_count(rotate_count),
        .vclk(clk_vga), .f_start(f_start), .f_addr(f_addr), .f_count(f_count),
        .f_q(f_q), .f_valid(f_valid), .f_pop(f_pop),
        .rgb(rgb), .number(number), .hsync(hsync), .vsync(vsync), .hblank(hblank), .vblank(vblank));

    PIC_8259 pic (
        .RST(rst), .CS(io_go & s_pic), .A(io_a[0]), .WR(io_wr), .din(io_d[7:0]),
        .slave(io_a[7]), .dout(pic_q), .ivect(vector), .clk(clk), .INT(intr),
        .IACK(strobe & io_ack), .I({3'b000, irq_mouse, irq_interval, irq_key, irq_timer}),
        .dbg_slave(), .dbg_a(), .dbg_wr(), .dbg_din());

    reg [1:0] speaker;
    timer timer (
        .clk(clk), .vclk(clk_vga), .strobe(io_go & s_timer), .wr(io_wr), .a(io_a[1:0]),
        .d(io_d[7:0]), .q(timer_q), .gate2(speaker[0]), .out0(irq_timer), .out2(tone));
    always @(posedge clk)
        if (rst)                         speaker <= 2'd0;
        else if (io_go & io_wr & s_spkr) speaker <= io_d[1:0];

    kbd_mouse #(.MOUSE(MOUSE)) kbd (
        .clk(clk), .us(us), .reset(rst), .strobe(io_go & s_kbd), .wr(io_wr),
        .cmd(io_a[2]), .d(io_d[7:0]), .q(kbd_q), .irq_key(irq_key),
        .irq_mouse(irq_mouse), .cpu_reset(key_reset), .key_event(key_event),
        .mouse_clk_i(mouse_clk_i), .mouse_dat_i(mouse_dat_i),
        .mouse_clk_low(mouse_clk_low), .mouse_dat_low(mouse_dat_low));

    sd_port #(.HALF(MHZ25)) sd (
        .clk(clk), .reset(rst), .strobe_data(io_go & s_sd & io_a[2:1] == 2'd0),
        .strobe_ctrl(io_go & io_wr & s_sd & io_a[2:1] == 2'd1), .wr(io_wr), .word(io_word),
        .d(io_d), .q(sd_q), .busy(sd_busy),
        .cs_n(sd_cs_n), .sclk(sd_sclk), .mosi(sd_mosi), .miso(sd_miso));

    // The interval counter: port 70h sets the number of microseconds, and INT 70h
    // comes each time that they are over.
    generate if (INTERVAL) begin : interval
        reg [15:0] left = 16'd0, period = 16'd0;
        wire       zero = ~|left;
        always @(posedge clk)
            if (io_go & io_wr & s_int) begin
                period <= io_d;
                left   <= io_d;
            end else if (us)
                left <= zero ? period : left - 16'd1;
        assign irq_interval = zero;
    end else begin : no_interval
        assign irq_interval = 1'b0;
    end endgenerate

    // ---- What the CPU reads. The bus gives FFh where nothing answers.

    wire [7:0] opl_q;
    always @(posedge clk)
        if (busy) begin
            io_q <= 16'hffff;
            case (1'b1)
                io_ack:  io_q[7:0] <= vector;
                s_vga:   io_q <= vga_q;
                s_sd:    io_q <= io_a[1] ? {15'h7f80, sd_busy} : sd_q;
                s_map:   io_q <= {{(32-PA){1'b0}}, map_q};
                s_pic:   io_q[7:0] <= pic_q;
                s_timer: io_q[7:0] <= timer_q;
                s_kbd:   io_q[7:0] <= kbd_q;
                s_spkr:  io_q[7:0] <= {6'd0, speaker};
                s_opl:   io_q[7:0] <= opl_q;
                default: ;
            endcase
        end

    // ---- Sound. The parts cannot add up to more than 16 bits: OPL3 has half of
    // the range, Covox a quarter, and the speaker an eighth, from 0 up.

    reg [15:0] covox = 16'h8080;        // right, left
    always @(posedge clk)
        if (COVOX == 0 | rst)              covox <= 16'h8080;
        else if (io_go & io_wr & s_covox)  covox <= {io_word ? io_d[15:8] : io_d[7:0], io_d[7:0]};

    // OPL3 and AdLib: bytes to ports 388h to 38Bh, and a status byte.
    //
    // The chip runs on clk_opl. A write crosses as a change of level, with its data
    // held. The next write waits until 160 ns after it, 8 periods of clk_opl, and the
    // chip needs 3. A read ends with the microsecond, as slow as on an ISA bus: programs
    // count reads of this port to wait for the chip's timers.
    wire [15:0] opl_l, opl_r;
    generate if (OPL3) begin : adlib
        reg  [3:0] hold = 4'd0;
        reg        turn = 1'b0;
        reg  [1:0] addr;
        reg  [7:0] data;
        assign opl_wait = io_wr ? hold != 4'd0 : ~us;
        always @(posedge clk)
            if (io_go & io_wr & s_opl) begin
                hold <= 4 * MHZ25 - 1;
                turn <= ~turn;
                addr <= io_a[1:0];
                data <= io_d[7:0];
            end else if (hold != 4'd0)
                hold <= hold - 4'd1;

        reg turn_new = 1'b0, turn_old = 1'b0, reset_opl = 1'b1;
        always @(posedge clk_opl) begin
            turn_new  <= turn;
            turn_old  <= turn_new;
            reset_opl <= rst;
        end
        opl3 opl3 (
            .clk(clk_opl), .reset(reset_opl), .wr(turn_new ^ turn_old), .addr(addr),
            .din(data), .dout(opl_q), .left(opl_l), .right(opl_r), .sample());
    end else begin : no_adlib
        assign opl_wait = 1'b0;
        assign opl_q = 8'hff;
        assign opl_l = 16'd0;
        assign opl_r = 16'd0;
    end endgenerate

    function [15:0] mix(input [15:0] opl, input [7:0] dac, input beep);
        mix = {opl[15], opl[15:1]} + {{2{~dac[7]}}, ~dac[7], dac[6:0], 6'd0} + {3'd0, beep, 12'd0};
    endfunction
    wire beep = tone & speaker[1];
    always @(posedge clk_vga) begin
        audio_l <= mix(opl_l, covox[7:0], beep);
        audio_r <= mix(opl_r, covox[15:8], beep);
    end

endmodule

`default_nettype wire
