// Next186 for SpecNext: the CPU's cache and its queue of posted writes.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Direct mapped, 32 bits wide. A tag covers a line of 16 bytes and has a valid
// bit for each of its four 32-bit words, called dwords here.
//
// Every write goes to the SRAM, through the write queue, so the SRAM is never
// more than the queue behind. A write that hits also changes the cache. A write
// that misses does not bring anything into it.
//
// A read that misses fetches its own dword first, and the CPU goes on as soon as
// that has come. The other three dwords of the line follow in the background.
//
// CPU side. In a clock with ce = 1 the CPU can make a request with mreq, addr,
// wmask and din. wmask = 0 is a read, and its data is on dout in the next clock
// with ce = 1. ce comes from registers of clk and one comparison.
//
// SRAM side. sram_share does the accesses, on a clock that is 1 or 2 times clk,
// from the same PLL. Signals that say "this happened" change level each time.
//
// A read of a dword starts only when the write queue is empty, so it sees every
// write from before it. A write that comes during the read marks it, and its
// data is then not kept.
//
// reset must last for one clock for each line and 16 more. The tags are cleared
// in that time. Writes that are in the queue still go to the SRAM.
//
// With BOOT = 1 the memories start with the program of boot.py, and a reset does
// not clear the tags. Nobody else may then write to the SRAM where the CPU reads.

(* opt_mode = "area" *) // for ISE
module mem_cache #(
    parameter PA        = 21,           // physical address bits: 21 = 2 MB, 22 = 4 MB
    parameter SIZE      = 12,           // log2 of the bytes of data: 12 = 4 KB
    parameter BOOT      = 0
) (
    input  wire          clk,
    input  wire          reset,

    // CPU
    input  wire          cpu_wait,      // the CPU stops for another reason; ce is 0
    input  wire          rom_lock,      // ignore writes to the last 32 KB of page 21
    input  wire          mreq,
    input  wire [3:0]    wmask,
    input  wire [PA-1:2] addr,
    input  wire [31:0]   din,
    output wire [31:0]   dout,
    output wire          ce,

    // Reads
    output reg           rd_req,        // changes: read the dword at rd_addr
    output wire [PA-1:2] rd_addr,       // held until rd_taken changes
    input  wire          rd_taken,      // changes: the last access of the read has started
    input  wire          rd_done,       // changes: rd_data has the dword, for this clk edge
    input  wire [31:0]   rd_data,

    // Writes. The entry at wq_rd is valid while wq_rd and wq_wr differ.
    input  wire [2:0]    wq_rd,
    output reg  [2:0]    wq_wr,
    output wire [PA-1:2] wq_addr,
    output wire [31:0]   wq_data,
    output wire [3:0]    wq_mask
);

    localparam TAGW = PA - SIZE;

    initial begin
        rd_req = 1'b0;
        wq_wr  = 3'd0;
    end

    // ---- The request of the clock before ----------------------------------

    reg          r_rd   = 1'b0;
    reg          r_wr   = 1'b0;
    reg          look   = 1'b0;         // tag_q and dout belong to this request
    reg          replay = 1'b0;         // look it up once more
    reg [PA-1:2] r_addr;
    reg [31:0]   r_din;
    reg [3:0]    r_mask;

    wire [TAGW+3:0] tag_q;
    wire tag_ok  = tag_q[TAGW+3:4] == r_addr[PA-1:SIZE];
    wire hit     = look & tag_ok & tag_q[r_addr[3:2]];
    reg  wq_full = 1'b0;                // can be 1 for one clock too long

    assign ce = ~cpu_wait & (~r_rd | hit) & ~(r_wr & wq_full);

    always @(posedge clk)
        if (reset) begin
            r_rd <= 1'b0;
            r_wr <= 1'b0;
            look <= 1'b0;
        end else begin
            look <= ce | replay | (r_rd & hit);
            if (ce) begin
                r_rd <= mreq & ~|wmask;
                r_wr <= mreq & |wmask;
            end
        end

    always @(posedge clk)
        if (ce & mreq) begin
            r_addr <= addr;
            r_din  <= din;
            r_mask <= wmask;
        end

    // ---- Line fill --------------------------------------------------------

    reg [PA-1:4] f_line = 0;            // the line. In a reset it counts through the tags.
    reg [1:0]    f_idx;                 // the last dword asked for
    reg [1:0]    p_idx;                 // and the one before it
    reg          f_drop = 1'b1;         // do not keep the data
    reg          p_drop = 1'b1;
    reg [3:0]    f_asked = 4'hf;        // dwords asked for
    reg [3:0]    f_have;                // dwords in the cache
    reg          done_seen = 1'b0;
    reg          want = 1'b0;           // r_addr missed before; its fill has not been asked for
    reg [3:0]    w_have;                // dwords of its line in the cache
    reg          installed = 1'b0;      // a tag changed at the clock edge before

    // The first dword of a new line is asked for with the CPU's own address,
    // which stays while the CPU waits. The fill registers take it once the last
    // dword of the old line has come. That dword cannot change w_have: a line is
    // in the cache from its first dword on, and the CPU has waited for that.
    reg          first = 1'b0;
    assign rd_addr = first ? r_addr : {f_line, f_idx};

    wire posted    = rd_req ^ rd_taken;
    wire arrive    = rd_done ^ done_seen;
    wire on_way    = rd_taken ^ done_seen;
    wire [1:0] nxt = f_idx + 2'd1;
    wire more      = ~f_asked[nxt];
    wire same_line = f_line == r_addr[PA-1:4];

    // Data of a dword comes well before the next one can be taken, so with a
    // read still posted it belongs to the read before.
    wire [1:0] a_idx  = posted ? p_idx : f_idx;
    wire       a_drop = posted ? p_drop : f_drop;
    // One write port: a CPU write comes first, and the dword is not kept. The
    // same goes for a CPU write that is looking up its tag now, because it must
    // not miss this change of the tag. A CPU that waits for data has no write.
    wire cpu_write = r_wr | (mreq & |wmask & ~(r_rd & ~look));
    wire install   = arrive & ~a_drop & ~cpu_write;

    // A miss in the line that is on its way waits for it.
    wire miss      = look & r_rd & ~hit & ~installed;
    wire new_line  = (miss | want) & ~first & ~(same_line & (posted | on_way | more)) & ~install;

    wire [3:0] have = ~look ? w_have : tag_ok ? tag_q[3:0] : 4'h0;

    function [3:0] bit4(input [1:0] n);
        bit4 = 4'b0001 << n;
    endfunction

    always @(posedge clk)
        if (reset) begin
            f_line    <= f_line + 1'b1;
            f_asked   <= 4'hf;
            f_drop    <= 1'b1;
            p_drop    <= 1'b1;
            done_seen <= rd_done;
            replay    <= 1'b0;
            want      <= 1'b0;
            first     <= 1'b0;
            installed <= 1'b0;
        end else begin
            done_seen <= rd_done;
            // A look that ran beside a change of a tag is done again, because
            // it can have the old state of the line.
            replay    <= r_rd & ~hit & (install | (look & installed));
            installed <= install;
            if (install | (new_line & ~posted))
                want <= 1'b0;
            else if (miss)
                want <= 1'b1;
            w_have <= have;
            if (install)
                f_have <= f_have | bit4(a_idx);
            if (r_wr & same_line & r_addr[3:2] == f_idx) f_drop <= 1'b1;
            if (r_wr & same_line & r_addr[3:2] == p_idx) p_drop <= 1'b1;
            if (~posted & (new_line | (more & ~first))) begin
                rd_req <= ~rd_req;
                p_idx  <= f_idx;
                p_drop <= f_drop | (r_wr & same_line & r_addr[3:2] == f_idx);
                first  <= new_line;
                if (~new_line) begin
                    f_drop       <= 1'b0;
                    f_idx        <= nxt;
                    f_asked[nxt] <= 1'b1;
                end
            end
            if (first & (arrive | ~on_way)) begin
                first   <= 1'b0;
                f_drop  <= 1'b0;
                f_line  <= r_addr[PA-1:4];
                f_idx   <= r_addr[3:2];
                f_asked <= w_have | bit4(r_addr[3:2]);
                f_have  <= w_have;
            end
        end

    // The BIOS cannot be changed. A write to it ends here.
    wire rom = rom_lock & r_addr[PA-1:15] == 43;

    // ---- The memories -----------------------------------------------------

    wire          look_en   = replay | (mreq & ~cpu_wait);
    wire [SIZE-1:2] look_a  = replay ? r_addr[SIZE-1:2] : addr[SIZE-1:2];

    cache_ram #(.AW(SIZE - 2), .BOOT(BOOT)) data (
        .clk(clk),
        .we(r_wr ? {4{hit & ~rom}} & r_mask : {4{install}}),
        .wa(r_wr ? r_addr[SIZE-1:2] : {f_line[SIZE-1:4], a_idx}),
        .d(r_wr ? r_din : rd_data),
        .re(look_en), .ra(look_a), .q(dout));

    cache_tags #(.AW(SIZE - 4), .DW(TAGW + 4), .BOOT(BOOT)) tags (
        .clk(clk),
        .we(install | (reset & BOOT == 0)),
        .wa(f_line[SIZE-1:4]),
        .d({f_line[PA-1:SIZE], reset ? 4'h0 : f_have | bit4(a_idx)}),
        .re(look_en), .ra(look_a[SIZE-1:4]), .q(tag_q));

    // ---- Write queue ------------------------------------------------------
    //
    // A write to the same dword as the newest entry joins it, unless that entry
    // is the oldest too, because its access may have started. Two byte writes
    // to one SRAM word are then one access.

    reg  [PA-1:2] last_addr;            // of the newest entry
    reg  [3:0]    mask [0:3];
    wire [1:0]    newest = wq_wr[1:0] - 2'd1;
    wire [2:0]    count  = wq_wr - wq_rd;
    wire          join_w = last_addr == r_addr && count[2:1] != 2'd0;
    wire          push   = r_wr & ce & ~rom;
    wire [1:0]    slot   = join_w ? newest : wq_wr[1:0];

    (* ram_style = "distributed" *) reg [PA-3:0] q_addr [0:3];
    (* ram_style = "distributed" *) reg [7:0] q_d0 [0:3];
    (* ram_style = "distributed" *) reg [7:0] q_d1 [0:3];
    (* ram_style = "distributed" *) reg [7:0] q_d2 [0:3];
    (* ram_style = "distributed" *) reg [7:0] q_d3 [0:3];
    always @(posedge clk) if (push) q_addr[slot] <= r_addr;
    always @(posedge clk) if (push & r_mask[0]) q_d0[slot] <= r_din[7:0];
    always @(posedge clk) if (push & r_mask[1]) q_d1[slot] <= r_din[15:8];
    always @(posedge clk) if (push & r_mask[2]) q_d2[slot] <= r_din[23:16];
    always @(posedge clk) if (push & r_mask[3]) q_d3[slot] <= r_din[31:24];

    wire [2:0] wq_top = wq_wr + {2'b00, push};
    always @(posedge clk)
        wq_full <= wq_top == {~wq_rd[2], wq_rd[1:0]};

    always @(posedge clk)
        if (push) begin
            last_addr  <= r_addr;
            mask[slot] <= join_w ? mask[slot] | r_mask : r_mask;
            if (!join_w)
                wq_wr <= wq_wr + 3'd1;
        end

    assign wq_addr = q_addr[wq_rd[1:0]];
    assign wq_data = {q_d3[wq_rd[1:0]], q_d2[wq_rd[1:0]], q_d1[wq_rd[1:0]], q_d0[wq_rd[1:0]]};
    assign wq_mask = mask[wq_rd[1:0]];

endmodule

// The cache's data: one write port with byte enables, one read port. A read of
// the address that is written at the same clock edge gives the old data. The
// cache needs that: the tag it reads then is the old one too.
module cache_ram #(
    parameter AW = 10,
    parameter BOOT = 0
) (
    input  wire          clk,
    input  wire [3:0]    we,
    input  wire [AW-1:0] wa,
    input  wire [31:0]   d,
    input  wire          re,
    input  wire [AW-1:0] ra,
    output reg  [31:0]   q
);
    (* ram_style = "block" *) reg [31:0] mem [0:(1<<AW)-1];
    generate if (BOOT) begin : boot
        if (AW == 10)      begin initial $readmemh("boot4k.hex", mem); end
        else if (AW == 11) begin initial $readmemh("boot8k.hex", mem); end
        else               begin initial $readmemh("boot16k.hex", mem); end
    end endgenerate
    always @(posedge clk) begin
        if (we[0]) mem[wa][7:0]   <= d[7:0];
        if (we[1]) mem[wa][15:8]  <= d[15:8];
        if (we[2]) mem[wa][23:16] <= d[23:16];
        if (we[3]) mem[wa][31:24] <= d[31:24];
    end
    always @(posedge clk)
        if (re) q <= mem[ra];
endmodule

// The cache's tags. A read of the address that is written at the same clock
// edge gives the old tag. With 512 lines or fewer they are in LUTs, otherwise in
// block RAM.
//
// ISE warns that it uses the initial value of i (HDLCompiler:872), and still gives
// the memory the right contents. With a generate loop in place of the for loop it
// does not warn, and the memory is all zeros, so the PC does not start.
module cache_tags #(
    parameter AW = 8,
    parameter DW = 13,
    parameter BOOT = 0
) (
    input  wire          clk,
    input  wire          we,
    input  wire [AW-1:0] wa,
    input  wire [DW-1:0] d,
    input  wire          re,
    input  wire [AW-1:0] ra,
    output wire [DW-1:0] q
);
    // The start program is at 00600h to 009FFh, and its first jump at the CPU's
    // FFFF0h, 15FFF0h in the SRAM. The tag is address bits from AW + 4 up.
    localparam [31:0] JUMP = 32'h15fff0 >> (AW + 4);
    function [DW-1:0] at_start(input [31:0] line);
        if (BOOT == 0)                          at_start = 0;
        else if (line == (1<<AW) - 1)           at_start = {JUMP[DW-5:0], 4'hf};
        else if (line >= 'h60 && line < 'ha0)   at_start = 15;
        else                                    at_start = 0;
    endfunction

    generate if (AW < 10) begin : luts
        integer i;
        (* ram_style = "distributed" *) reg [DW-1:0] mem [0:(1<<AW)-1];
        reg [DW-1:0] r;
        initial
            for (i = 0; i < (1<<AW); i = i + 1)
                mem[i] = at_start(i);
        always @(posedge clk)
            if (we) mem[wa] <= d;
        always @(posedge clk)
            if (re) r <= mem[ra];
        assign q = r;
    end else begin : block
        integer i;
        (* ram_style = "block" *) reg [DW-1:0] mem [0:(1<<AW)-1];
        reg [DW-1:0] r;
        initial
            for (i = 0; i < (1<<AW); i = i + 1)
                mem[i] = at_start(i);
        always @(posedge clk)
            if (we) mem[wa] <= d;
        always @(posedge clk)
            if (re) r <= mem[ra];
        assign q = r;
    end endgenerate
endmodule
