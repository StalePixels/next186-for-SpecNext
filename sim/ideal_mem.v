// Next186 for SpecNext test bench: the CPU and its page map on a memory with no
// waits, which the bench supplies. The reference for cpu_mem.v.
// SPDX-License-Identifier: GPL-3.0-or-later

module ideal_mem #(
    parameter PA = 21
) (
    input  wire           clk,
    input  wire           reset,
    input  wire           ce,
    output wire           cpu_ce,
    output wire           ifetch,
    input  wire           intr,
    output wire           inta, halt, iorq, wr, word,
    output wire [15:0]    port_addr,
    input  wire [15:0]    port_in,
    output wire [15:0]    port_out,
    input  wire           map_we,
    input  wire [3:0]     map_sel,
    input  wire [PA-17:0] map_wdata,
    input  wire           vga_planar,
    input  wire [3:0]     vga_wplane,
    input  wire [1:0]     vga_rplane,
    input  wire [7:0]     vga_bitmask,
    input  wire [2:0]     vga_rwmode,
    input  wire [3:0]     vga_setres, vga_enable_setres,
    input  wire [1:0]     vga_logop,
    input  wire [3:0]     vga_color_compare, vga_color_dont_care,
    input  wire [2:0]     vga_rotate_count,
    output wire           mreq,
    output wire [3:0]     wmask,
    output wire [PA-1:2]  addr,
    output wire [31:0]    wdata,
    input  wire [31:0]    rdata
);
    wire [20:0]    a;
    wire [3:0]     seg;
    wire [PA-17:0] page;
    wire           in_vga;
    wire [1:0]     sub;
    assign addr = {page, sub, a[13:2]};
    assign ifetch = cpu_unit.IFETCH;

    unit186 cpu_unit (
        .INPORT(port_in), .DIN(rdata), .CPU_DOUT(port_out), .DOUT(wdata),
        .ADDR(a), .WMASK(wmask), .PORT_ADDR(port_addr), .SEG_ADDR(seg),
        .FAKE286(1'b0), .CLK(clk), .CE(ce), .CPU_CE(cpu_ce), .CE_186(),
        .INTR(intr), .NMI(1'b0), .RST(reset), .INTA(inta), .LOCK(), .HALT(halt),
        .MREQ(mreq), .IORQ(iorq), .WR(wr), .WORD(word), .FASTIO(1'b1),
        .VGA_SEL(vga_planar & in_vga),
        .VGA_WPLANE(vga_wplane), .VGA_RPLANE(vga_rplane), .VGA_BITMASK(vga_bitmask),
        .VGA_RWMODE(vga_rwmode), .VGA_SETRES(vga_setres),
        .VGA_ENABLE_SETRES(vga_enable_setres), .VGA_LOGOP(vga_logop),
        .VGA_COLOR_COMPARE(vga_color_compare),
        .VGA_COLOR_DONT_CARE(vga_color_dont_care),
        .VGA_ROTATE_COUNT(vga_rotate_count));

    page_map #(.PA(PA)) pages (
        .clk(clk), .we(map_we), .wsel(map_sel), .wdata(map_wdata), .rdata(),
        .ems_we(1'b0), .ems_sel(2'd0), .ems_page(8'd0),
        .a(a[20:14]), .page(page), .sub(sub), .vga_seg(seg), .vga(in_vga));
endmodule
