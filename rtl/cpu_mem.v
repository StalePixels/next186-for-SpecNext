// Next186 for SpecNext: the CPU with its page map, cache and SRAM port, and the
// display's way to the SRAM.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// clk      the bus clock. The CPU does an instruction in 2 periods at best.
// clk_mem  the clock of the SRAM port: clk, or twice its rate from the same PLL
//          with the edges in step.
// vclk     the clock on which the display takes its words.
//
// Timing rule for the constraint files. The registers in unit186.cpu load when
// cpu_ce = 1, and cpu_ce is never 1 in two clk periods one after the other. So
// every path that starts at one of them has two clk periods. Nothing outside
// may take a signal of the CPU in the first period after cpu_ce, except to
// ignore it.
//
// reset is synchronous to clk and lasts for 2^(CACHE-4) + 16 periods or more,
// or for 16 or more with BOOT = 1.
//
// With BOOT = 1 the cache holds the start program of boot.py when the FPGA is
// configured, so the CPU can start before anything is in the SRAM. A reset then
// keeps the cache. With rom_lock = 1 the CPU cannot write to the last 32 KB of
// page 21, where the BIOS is.

module cpu_mem #(
    parameter PA        = 21,           // physical address bits: 21 = 2 MB, 22 = 4 MB
    parameter CACHE     = 12,           // log2 of the cache size in bytes
    parameter BOOT      = 0,
    parameter VGA       = 0,            // the display reads VGA memory only, see video_fetch.v
    parameter FIFO      = 5,            // log2 of the display's FIFO, 5 or 6
    parameter EMS       = 0             // EMS windows, see page_map.v
) (
    input  wire          clk,
    input  wire          clk_mem,
    input  wire          vclk,
    input  wire          reset,

    // CPU, as in unit186.v
    input  wire          cpu_wait,      // an I/O device needs more time
    output wire          cpu_ce,
    input  wire          intr,
    input  wire          nmi,
    output wire          inta,
    output wire          halt,
    output wire          iorq,
    output wire          wr,
    output wire          word,
    output wire [15:0]   port_addr,
    input  wire [15:0]   port_in,
    output wire [15:0]   port_out,

    // Page map
    input  wire           map_we,
    input  wire [3:0]     map_sel,
    input  wire [PA-17:0] map_wdata,
    output wire [PA-17:0] map_rdata,
    input  wire           ems_we,
    input  wire [1:0]     ems_sel,
    input  wire [7:0]     ems_page,
    input  wire           rom_lock,

    // VGA registers that change how the CPU sees VGA memory
    input  wire          vga_planar,    // the VGA memory is in planes
    input  wire [3:0]    vga_wplane,
    input  wire [1:0]    vga_rplane,
    input  wire [7:0]    vga_bitmask,
    input  wire [2:0]    vga_rwmode,
    input  wire [3:0]    vga_setres,
    input  wire [3:0]    vga_enable_setres,
    input  wire [1:0]    vga_logop,
    input  wire [3:0]    vga_color_compare,
    input  wire [3:0]    vga_color_dont_care,
    input  wire [2:0]    vga_rotate_count,

    // Display, see video_fetch.v
    input  wire          vid_start,
    input  wire [(VGA ? 17 : PA-1):1] vid_addr,
    input  wire [9:0]    vid_count,
    output wire [15:0]   vid_q,
    output wire          vid_valid,
    input  wire          vid_pop,

    // One more user of the SRAM, on clk_mem, see sram_share.v
    input  wire          ext_req,
    input  wire          ext_urgent,
    input  wire          ext_we,
    input  wire [PA-1:1] ext_addr,
    input  wire [1:0]    ext_be,
    input  wire [15:0]   ext_wdata,
    output wire          ext_start,
    output wire          ext_done,

    // SRAM port, on clk_mem
    input  wire          sram_ready,
    output wire          sram_req,
    output wire          sram_we,
    output wire [PA-1:1] sram_addr,
    output wire [1:0]    sram_be,
    output wire [15:0]   sram_wdata,
    input  wire          sram_done,
    input  wire [15:0]   sram_rdata
);

    wire [31:0]    c_dout, c_din;
    wire [20:0]    c_addr;
    wire [3:0]     c_mask, seg;
    wire           c_mreq, c_ce, in_vga;
    wire [PA-17:0] page;
    wire [1:0]     sub;

    unit186 cpu_unit (
        .INPORT(port_in), .DIN(c_dout), .CPU_DOUT(port_out), .DOUT(c_din),
        .ADDR(c_addr), .WMASK(c_mask), .PORT_ADDR(port_addr), .SEG_ADDR(seg),
        .FAKE286(1'b0), .CLK(clk), .CE(c_ce), .CPU_CE(cpu_ce), .CE_186(),
        .INTR(intr), .NMI(nmi), .RST(reset), .INTA(inta), .LOCK(), .HALT(halt),
        .MREQ(c_mreq), .IORQ(iorq), .WR(wr), .WORD(word), .FASTIO(1'b1),
        .VGA_SEL(vga_planar & in_vga),
        .VGA_WPLANE(vga_wplane), .VGA_RPLANE(vga_rplane), .VGA_BITMASK(vga_bitmask),
        .VGA_RWMODE(vga_rwmode), .VGA_SETRES(vga_setres),
        .VGA_ENABLE_SETRES(vga_enable_setres), .VGA_LOGOP(vga_logop),
        .VGA_COLOR_COMPARE(vga_color_compare),
        .VGA_COLOR_DONT_CARE(vga_color_dont_care),
        .VGA_ROTATE_COUNT(vga_rotate_count));

    page_map #(.PA(PA), .EMS(EMS)) pages (
        .clk(clk), .we(map_we), .wsel(map_sel), .wdata(map_wdata), .rdata(map_rdata),
        .ems_we(ems_we), .ems_sel(ems_sel), .ems_page(ems_page),
        .a(c_addr[20:14]), .page(page), .sub(sub), .vga_seg(seg), .vga(in_vga));

    wire          rd_req, rd_taken, rd_done;
    wire [PA-1:2] rd_addr, wq_addr;
    wire [31:0]   rd_data, wq_data;
    wire [2:0]    wq_rd, wq_wr;
    wire [3:0]    wq_mask;

    mem_cache #(.PA(PA), .SIZE(CACHE), .BOOT(BOOT)) cache (
        .clk(clk), .reset(reset), .cpu_wait(cpu_wait), .rom_lock(rom_lock),
        .mreq(c_mreq), .wmask(c_mask), .addr({page, sub, c_addr[13:2]}), .din(c_din),
        .dout(c_dout), .ce(c_ce),
        .rd_req(rd_req), .rd_addr(rd_addr), .rd_taken(rd_taken), .rd_done(rd_done),
        .rd_data(rd_data), .wq_rd(wq_rd), .wq_wr(wq_wr),
        .wq_addr(wq_addr), .wq_data(wq_data), .wq_mask(wq_mask));

    wire          v_req, v_urgent, v_started, v_done;
    wire [PA-1:1] v_addr;

    sram_share #(.PA(PA)) share (
        .clk(clk_mem),
        .rd_req(rd_req), .rd_addr(rd_addr), .rd_taken(rd_taken), .rd_done(rd_done),
        .rd_data(rd_data), .wq_rd(wq_rd), .wq_wr(wq_wr),
        .wq_addr(wq_addr), .wq_data(wq_data), .wq_mask(wq_mask),
        .vid_req(v_req), .vid_urgent(v_urgent), .vid_addr(v_addr),
        .vid_start(v_started), .vid_done(v_done),
        .ext_req(ext_req), .ext_urgent(ext_urgent), .ext_we(ext_we), .ext_addr(ext_addr),
        .ext_be(ext_be), .ext_wdata(ext_wdata), .ext_start(ext_start), .ext_done(ext_done),
        .sram_ready(sram_ready), .sram_req(sram_req), .sram_we(sram_we),
        .sram_addr(sram_addr), .sram_be(sram_be), .sram_wdata(sram_wdata),
        .sram_done(sram_done), .sram_rdata(sram_rdata));

    video_fetch #(.PA(PA), .VGA(VGA), .LOG(FIFO)) video (
        .vclk(vclk), .start(vid_start), .start_addr(vid_addr), .count(vid_count),
        .q(vid_q), .valid(vid_valid), .pop(vid_pop),
        .clk(clk_mem), .req(v_req), .urgent(v_urgent), .addr(v_addr),
        .started(v_started), .done(v_done), .d(sram_rdata));

endmodule
