// Next186 for SpecNext: shares the SRAM port between the CPU's cache, the display
// and one more user.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs on the clock of the SRAM port. sram_ready is 1 at a clock edge where an
// access can start, and sram_done comes when one has ended. By then the next
// access can have started, so a note of the owner follows one clock behind.
//
// Who goes next:
//   1. the display, when its FIFO is under half full
//   2. the extra user, when it says urgent
//   3. a cache read, when all writes from before it are done
//   4. a write
//   5. the display, when its FIFO has room
//   6. the extra user
//
// So the display waits for one access at most when it is short of data, and
// otherwise takes the clocks that the CPU leaves. The extra user is for a large
// flow of data with a FIFO of its own, such as a frame store. It works as the
// display does, and can also write. Without one, tie ext_req and ext_urgent to 0,
// and its logic goes away.
//
// Both users hold their request and address until start, and then have the next
// one ready in the clock after it.
//
// There is no reset. What the cache has asked for is always finished.

module sram_share #(
    parameter PA = 21                   // physical address bits
) (
    input  wire          clk,

    // Cache, see mem_cache.v
    input  wire          rd_req,
    input  wire [PA-1:2] rd_addr,
    output reg           rd_taken,
    output wire          rd_done,
    output wire [31:0]   rd_data,
    output reg  [2:0]    wq_rd,
    input  wire [2:0]    wq_wr,
    input  wire [PA-1:2] wq_addr,
    input  wire [31:0]   wq_data,
    input  wire [3:0]    wq_mask,

    // Display
    input  wire          vid_req,
    input  wire          vid_urgent,
    input  wire [PA-1:1] vid_addr,
    output wire          vid_start,     // the access has started
    output wire          vid_done,      // sram_rdata has the word, for this clock

    // Extra user
    input  wire          ext_req,
    input  wire          ext_urgent,
    input  wire          ext_we,
    input  wire [PA-1:1] ext_addr,
    input  wire [1:0]    ext_be,
    input  wire [15:0]   ext_wdata,
    output wire          ext_start,
    output wire          ext_done,      // a read has ended, sram_rdata has the word

    // SRAM port
    input  wire          sram_ready,
    output wire          sram_req,
    output wire          sram_we,
    output wire [PA-1:1] sram_addr,
    output wire [1:0]    sram_be,
    output wire [15:0]   sram_wdata,
    input  wire          sram_done,
    input  wire [15:0]   sram_rdata
);

    localparam [2:0] NONE = 3'd0, LOW = 3'd1, HIGH = 3'd2, VIDEO = 3'd3, EXTRA = 3'd4;

    reg        rd_half = 1'b0;          // the low word of the dword has started
    reg        wr_half = 1'b0;
    reg [2:0]  owner   = NONE;          // of the read that runs; NONE for a write
    reg [2:0]  ended   = NONE;          // the owner one clock ago
    reg [15:0] low;
    reg        done_old = 1'b0;         // rd_done one clock ago

    initial begin
        rd_taken = 1'b0;
        wq_rd    = 3'd0;
    end

    wire wq_any = wq_rd != wq_wr;
    wire rd_go  = (rd_req ^ rd_taken) & (rd_half | ~wq_any);
    wire v_now  = vid_req & vid_urgent;
    wire e_now  = ext_req & ext_urgent & ~v_now;
    wire urgent = v_now | e_now;
    wire do_rd  = ~urgent & rd_go;
    wire do_wr  = ~urgent & ~rd_go & wq_any;
    wire do_vid = v_now | (vid_req & ~e_now & ~rd_go & ~wq_any);
    wire do_ext = e_now | (ext_req & ~vid_req & ~rd_go & ~wq_any);

    wire wr_high = wr_half | ~|wq_mask[1:0];    // this access writes the high word
    wire wr_last = wr_high | ~|wq_mask[3:2];

    assign sram_req   = rd_go | wq_any | vid_req | ext_req;
    assign sram_we    = do_wr | (do_ext & ext_we);
    assign sram_addr  = do_wr ? {wq_addr, wr_high} : do_rd ? {rd_addr, rd_half} :
                        do_ext ? ext_addr : vid_addr;
    assign sram_be    = do_ext ? ext_be : wr_high ? wq_mask[3:2] : wq_mask[1:0];
    assign sram_wdata = do_ext ? ext_wdata : wr_high ? wq_data[31:16] : wq_data[15:0];

    assign vid_start = sram_ready & do_vid;
    assign vid_done  = sram_done & ended == VIDEO;
    assign ext_start = sram_ready & do_ext;
    assign ext_done  = sram_done & ended == EXTRA;
    assign rd_data   = {sram_rdata, low};
    assign rd_done   = done_old ^ (sram_done & ended == HIGH);

    always @(posedge clk) begin
        ended <= owner;
        if (sram_ready) begin
            owner <= do_rd ? (rd_half ? HIGH : LOW) : do_vid ? VIDEO :
                     do_ext & ~ext_we ? EXTRA : NONE;
            if (do_rd) begin
                rd_half <= ~rd_half;
                if (rd_half)
                    rd_taken <= ~rd_taken;
            end
            if (do_wr) begin
                wr_half <= ~wr_last;
                if (wr_last)
                    wq_rd <= wq_rd + 3'd1;
            end
        end
        if (sram_done & ended == LOW)
            low <= sram_rdata;
        done_old <= rd_done;
    end

endmodule
