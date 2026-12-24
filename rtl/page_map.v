// Next186 for SpecNext: where each 64 KB of the CPU's address space is in the SRAM.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The job of seg_map in the Next186 SoC (cache_controller.v, Nicolae Dumitrache),
// for a physical address of PA bits, with EMS windows added. Entries 0 to 15 are
// the 1 MB of the CPU. VGA_PAGE in one of them makes that segment VGA memory.
// Entry 16 is the 64 KB above 1 MB, which is page 0 again, as on an 8086.
//
// The CPU sees planar VGA memory at four times its size, in entries 26 to 29.
//
// With EMS = 1 the segment Ch has four windows of 16 KB, in entries 20 to 23, and
// entry 12 has no use. ems_we sets window ems_sel to page ems_page of the EMS
// memory, or back to its own part of page 18 when ems_page is FFh. EMS memory is
//   PA = 21   SRAM pages 14 to 17, 16 pages of 16 KB
//   PA = 22   SRAM pages 32 to 63, 128 pages of 16 KB
//
// page and sub depend on the CPU's address, so they are in the path to the cache.

module page_map #(
    parameter PA = 21,
    parameter VGA_PAGE = 10,
    parameter EMS = 0
) (
    input  wire           clk,
    input  wire           we,
    input  wire [3:0]     wsel,         // entry to write, and to read at rdata
    input  wire [PA-17:0] wdata,
    output wire [PA-17:0] rdata,
    input  wire           ems_we,       // not together with we
    input  wire [1:0]     ems_sel,
    input  wire [7:0]     ems_page,
    input  wire [6:0]     a,            // CPU address bits 20 to 14
    output wire [PA-17:0] page,
    output wire [1:0]     sub,          // which 16 KB of the page
    input  wire [3:0]     vga_seg,      // CPU segment before the VGA remaps the address
    output wire           vga           // vga_seg is VGA memory
);
    (* ram_style = "distributed" *) reg [PA-17:0] map [0:31];
    reg [15:0] is_vga = 16'd1 << VGA_PAGE;
    integer i, p;
    initial
        for (i = 0; i < 32; i = i + 1) begin
            p = i < 12 ? i :            // memory, then the first two VGA pages
                i < 16 ? i + 6 :        // the segments Ch to Fh
                i == 16 ? 0 :
                i >= 20 && i < 24 ? 18 :
                i >= 26 ? i - 16 : 0;   // 26 to 29: VGA pages 10 to 13
            map[i] = p[PA-17:0];
        end

    wire [4:0]     idx, widx;
    wire [PA-17:0] wd;
    always @(posedge clk)
        if (we | ems_we) map[widx] <= wd;
    always @(posedge clk)
        if (we) is_vga[wsel] <= wdata == VGA_PAGE;
    assign rdata = map[widx];
    assign page = map[idx];
    assign vga  = is_vga[vga_seg];

    generate if (EMS) begin : windows
        localparam [PA-17:0] RAM = 18;
        wire off = &ems_page;
        wire [PA-17:0] ems_64k;
        if (PA > 21) assign ems_64k = {1'b1, ems_page[6:2]};
        else assign ems_64k = {ems_page[3], {3{~ems_page[3]}}, ems_page[2]};   // 14 to 17
        assign widx = ems_we ? {3'b101, ems_sel} : {1'b0, wsel};
        assign wd   = ~ems_we ? wdata : off ? RAM : ems_64k;

        wire in_c = a[6:2] == 5'h0c;
        assign idx = {a[6] | in_c, a[5] & ~in_c, a[4], in_c ? a[1:0] : a[3:2]};

        (* ram_style = "distributed" *) reg [1:0] part [0:3];
        initial begin
            part[0] = 2'd0; part[1] = 2'd1; part[2] = 2'd2; part[3] = 2'd3;
        end
        always @(posedge clk)
            if (ems_we) part[ems_sel] <= off ? ems_sel : ems_page[1:0];
        assign sub = in_c ? part[a[1:0]] : a[1:0];
    end else begin : no_windows
        assign widx = {1'b0, wsel};
        assign wd   = wdata;
        assign idx  = a[6:2];
        assign sub  = a[1:0];
    end endgenerate
endmodule
