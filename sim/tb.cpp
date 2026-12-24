// Next186 for SpecNext: runs one 80186 program on cpu_mem and on ideal_mem.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   tb <program.bin> [key=value ...]
//
// The program is loaded at 0100:0000 and started from FFFF:0000. It ends with HLT.
// The SRAM is the shell's port: a read ends rd clocks after its start, a write wr
// clocks, and the next access can start in the last clock of the one before.
//
// Each time cpu_mem lets the CPU go on, the reference makes one step, and every
// request, every data word read and every I/O write of the two must be the same.
// At the end the whole memory must be the same. The display reads lines of random
// data in the pages the program does not use, and every word must be right and in time.
// The extra user of sram_share writes and reads its own memory when ext is not 0.
#include "Vcpu_mem.h"
#include "Vcpu_mem___024root.h"
#include "Videal_mem.h"
#include "verilated.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using std::string;
typedef uint32_t u32;

static std::map<string, double> opt = {
    {"clk", 10000}, {"ratio", 1}, {"rd", 3}, {"wr", 4},     // ps, clocks of clk_mem
    {"disp", 1}, {"mbs", 20}, {"lead", 1500}, {"words", 256}, // MB/s in a line, ns, words in a line
    {"vclk", 34900}, {"irq", 0}, {"wait", 0}, {"max", 3000000}, {"smc", 0}, {"seed", 1},
    {"ext", 0}, {"cut", 0}, {"again", 0}, {"line", 31778}};
static const u32 SIZE = 1u << 21, VID = 0x180000, EXT = 0x1c0000;

static int fail(const char *what, long c, u32 a = 0, u32 b = 0) {
    printf("FAIL %s at clock %ld: %08x, expected %08x\n", what, c, a, b);
    return 1;
}
static u32 get(const std::vector<uint8_t> &m, u32 a) { u32 x; memcpy(&x, &m[a * 4], 4); return x; }

template <class T> static void io_write(T *t, u32 p, u32 d) {
    switch (p) {                        // page map at 100 to 10F, VGA registers at 110 and up
    case 0x110: t->vga_planar = d & 1; break;
    case 0x111: t->vga_wplane = d & 15; break;
    case 0x112: t->vga_rplane = d & 3; break;
    case 0x113: t->vga_bitmask = d & 255; break;
    case 0x114: t->vga_rwmode = d & 7; break;
    case 0x115: t->vga_setres = d & 15; break;
    case 0x116: t->vga_enable_setres = d & 15; break;
    case 0x117: t->vga_logop = d & 3; break;
    case 0x118: t->vga_color_compare = d & 15; break;
    case 0x119: t->vga_color_dont_care = d & 15; break;
    case 0x11a: t->vga_rotate_count = d & 7; break;
    }
}
template <class T> static void clear(T *t) {
    for (u32 p = 0x110; p < 0x11b; p++) io_write(t, p, p == 0x113 ? 255 : p == 0x111 ? 15 : 0);
    t->clk = 0; t->reset = 1; t->intr = 0; t->port_in = 8; t->map_we = 0;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    for (int i = 2; i < argc; i++) {
        char *e = strchr(argv[i], '=');
        if (!e || !opt.count(string(argv[i], e))) { printf("bad option %s\n", argv[i]); return 2; }
        opt[string(argv[i], e)] = atof(e + 1);
    }
    std::vector<uint8_t> ram(SIZE);
    for (u32 i = 0; i < SIZE; i++) ram[i] = (i * 2654435761u + (i >> 7) * 40503u) >> 24;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    size_t len = fread(&ram[0x1000], 1, 0xf000, f); fclose(f);
    if (!len) return 2;
    static const uint8_t jump[5] = {0xea, 0, 0, 0, 1};
    memcpy(&ram[0x15fff0], jump, 5);    // FFFF0 is in page 21
    for (int i = 0; i < 4; i++) { ram[8 * 4 + i] = 0; }
    ram[8 * 4 + 1] = 0x0f;              // vector 8 is 0000:0F00, a handler: inc word [0EF0], iret
    static const uint8_t handler[6] = {0x2e, 0xff, 0x06, 0xf0, 0x0e, 0xcf};
    memcpy(&ram[0xf00], handler, 6);
    std::vector<uint8_t> ideal = ram;

    auto *d = new Vcpu_mem("dut"); auto *r = new Videal_mem("ideal");
    clear(d); clear(r);
    d->clk_mem = d->vclk = 0; d->nmi = 0; d->cpu_wait = 0; d->vid_start = 0; d->vid_pop = 0;
    r->ce = 1; r->rdata = 0;
    d->sram_ready = 1; d->sram_done = 0; d->sram_rdata = 0; d->ext_req = d->ext_urgent = d->ext_we = 0; d->ext_addr = d->ext_be = d->ext_wdata = 0;
    srand(opt["seed"]);

    const int ratio = opt["ratio"], R = opt["rd"], W = opt["wr"];
    const double tm = opt["clk"] / ratio, tv = opt["vclk"];
    double nm = tm, nv = tv * 0.37;
    long clk = 0, mclk = 0, vclk = 0, first = -1, ins = 0, steps = 0, vwords = 0, vlines = 0, ends = -1;
    // SRAM port
    bool busy = false, we = false, done = false; int step = 0; u32 a = 0, wd = 0, be = 0; long used[4] = {0, 0, 0, 0};
    // extra user
    double xneed = 0; u32 xw = 0, xn = 0, xr = 0; bool xrd = false;
    // display
    double vt = 0, lineT = 0, lat = 0, worst = 0; bool waiting = false; u32 va = VID / 2; int left = 0, cut = 0; double acc = 0;
    // lockstep
    bool rread = false; u32 rval = 0, wlast = ~0u, wnow = ~0u; int since = 0; long irqs = 0, rclk = 0, from = 0, stop = 0; int halted = 0; bool prev_ce = false;

    for (;;) {
        double t = fmin(nm, nv);
        bool em = nm <= t + 0.5, ev = nv <= t + 0.5, ec = false;
        if (em) { mclk++; nm += tm; ec = mclk % ratio == 0; }
        if (ev) nv += tv;
        // ---- inputs that follow from what the CPU does in this clock
        bool ce = false, cpu = false;
        if (ec) {
            clk++;
            // A second reset. A loader may change the memory in it, and here one does.
            long again = opt["again"];
            d->reset = clk < 1100 || (again && clk >= again && clk < again + 1100);
            if (again && clk == again + 1000) {
                for (u32 i = 0x20000; i < 0x40000; i++) ram[i] ^= i * 7;
                ideal = ram;
            }
            d->cpu_wait = opt["wait"] && !d->reset && rand() % 100 < opt["wait"];
            d->eval();
            ce = d->rootp->cpu_mem__DOT__c_ce; cpu = d->cpu_ce;
            if (cpu && prev_ce) return fail("cpu_ce in two clocks", clk);
            prev_ce = cpu;
            d->map_we = cpu && d->iorq && d->wr && (d->port_addr & ~15) == 0x100;
            d->map_sel = d->port_addr & 15; d->map_wdata = d->port_out & 31;
        }
        d->eval();
        bool iow = cpu && d->iorq && d->wr; u32 iop = d->port_addr, iod = d->port_out;
        bool sreq = d->sram_req, swe = d->sram_we; u32 sa = d->sram_addr, sd = d->sram_wdata, sb = d->sram_be;
        bool vv = d->vid_valid; u32 vq = d->vid_q; bool popped = d->vid_pop;
        bool xs = d->ext_start, xd = d->ext_done; u32 xq = d->sram_rdata;

        // ---- the reference makes the same step
        if (ec && ce) {
            r->reset = d->reset; r->intr = d->intr; r->port_in = d->port_in;
            // Reads have no data in a reset, and the CPU makes some steps before it stops. The
            // reference gets what cpu_mem has there, or the two would not stay in step.
            bool feed = d->reset || since == 0;
            r->rdata = feed ? d->rootp->cpu_mem__DOT__c_dout : rval; r->map_we = 0; r->clk = 0; r->eval();
            r->map_we = r->cpu_ce && r->iorq && r->wr && (r->port_addr & ~15) == 0x100;
            r->map_sel = r->port_addr & 15; r->map_wdata = r->port_out & 31; r->eval();
            auto &dr = *d->rootp;
            since = d->reset ? 0 : since + 1;
            if (d->reset) rread = false;
            if (since > 1) {
                if (rread && dr.cpu_mem__DOT__c_dout != rval) return fail("data read", clk, dr.cpu_mem__DOT__c_dout, rval);
                if (r->cpu_ce != d->cpu_ce) return fail("cpu_ce", clk, d->cpu_ce, r->cpu_ce);
                if (r->mreq != dr.cpu_mem__DOT__c_mreq) return fail("mreq", clk, dr.cpu_mem__DOT__c_mreq, r->mreq);
                if (r->mreq) {
                    u32 x = dr.cpu_mem__DOT__page << 14 | (dr.cpu_mem__DOT__c_addr & 0xffff) >> 2;
                    if (r->addr != (x & (SIZE / 4 - 1))) return fail("address", clk, x, r->addr);
                    if (r->wmask != dr.cpu_mem__DOT__c_mask) return fail("wmask", clk, dr.cpu_mem__DOT__c_mask, r->wmask);
                    if (r->wmask && r->wdata != dr.cpu_mem__DOT__c_din) return fail("data written", clk, dr.cpu_mem__DOT__c_din, r->wdata);
                }
                if (r->cpu_ce && r->iorq && r->wr && (r->port_addr != iop || r->port_out != iod)) return fail("I/O write", clk, iod, r->port_out);
            }
            rread = false; wlast = wnow; wnow = ~0u;
            if (r->mreq && !r->reset) {
                u32 x = r->addr;
                if (r->wmask) { wnow = x; for (int i = 0; i < 4; i++) if (r->wmask >> i & 1) ideal[x * 4 + i] = r->wdata >> 8 * i; }
                // Right after a write to the same dword the cache gives the old data. Only an
                // instruction read can come that early, and next186_biu.v throws it away.
                else { rval = get(ideal, x); rread = x != wlast; }
            }
            if (r->cpu_ce) {
                steps++;
                if (r->ifetch) { ins++; if ((first < 0 || since < 64) && since > 1) { first = clk; from = rclk; ins = 0; } }
            }
            bool rio = r->cpu_ce && r->iorq && r->wr; u32 rp = r->port_addr, rd = r->port_out;
            r->clk = 1; r->eval(); rclk++;
            if (rio) io_write(r, rp, rd);
        }

        // ---- edges
        if (ec) d->clk = 1;
        if (em) d->clk_mem = 1;
        if (ev) d->vclk = 1;
        d->eval();
        if (ec) {
            if (iow) io_write(d, iop, iod);
            if (cpu) {                  // interrupts come at the same instruction in both
                if (d->inta) d->intr = 0;
                else if (opt["irq"] && since > 200 && !d->halt && ends < 0 && steps % (long)opt["irq"] == 0) { d->intr = 1; irqs++; }
            }
            halted = d->halt && since > 200 ? halted + 1 : 0;
            if (halted == 50 && ends < 0) { ends = clk - 49; stop = rclk - 49; }
            if (ends < 0 && clk > opt["max"]) return fail("no HLT", clk);
        }
        if (em) {
            bool last = busy && step == (we ? W : R) - 1, ready = last || !busy;
            done = last;
            if (last) {
                if (we) { for (int i = 0; i < 2; i++) if (be >> i & 1) ram[a * 2 + i] = wd >> 8 * i; }
                else d->sram_rdata = ram[a * 2] | ram[a * 2 + 1] << 8;
            }
            if (ready) { busy = sreq; step = 0; if (sreq) { we = swe; a = sa; wd = sd; be = sb;
                if (we && !be) return fail("write of no byte", clk);
                used[a * 2 >= EXT ? 3 : a * 2 >= VID ? 2 : we ? 1 : 0]++; } }
            else step++;
            last = busy && step == (we ? W : R) - 1;
            d->sram_ready = last || !busy; d->sram_done = done;
            // the extra user writes 64 words, reads them back, and goes on. It has a FIFO of
            // 32 words, and is urgent when it is 16 behind.
            if (opt["ext"]) {
                if (xd) { if (xq != ((xr * 40503u) >> 7 & 0xffff)) return fail("extra user's word", clk, xq, (xr * 40503u) >> 7 & 0xffff); xr++; }
                if (xs) { xneed -= 1; if (++xn % 64 == 0) { if (xrd) xw += 64; else xr = xw; xrd = !xrd; } }
                if (clk > 1200) xneed += opt["ext"] / 2 * tm / 1e6;
                if (xneed > 32) return fail("extra user too late", clk);
                u32 w = xw + xn % 64;
                d->ext_req = xneed >= 1; d->ext_urgent = xneed >= 16; d->ext_we = !xrd; d->ext_be = 3;
                d->ext_addr = EXT / 2 + w % ((SIZE - EXT) / 2); d->ext_wdata = (w * 40503u) >> 7;
            }
        }
        if (ev && opt["disp"]) {
            vclk++; vt = t;
            if (popped) {
                if (!vv) return fail("display has no word", clk, left);
                u32 e = ram[va * 2] | ram[va * 2 + 1] << 8;
                if (vq != e) return fail("display word", clk, vq, e);
                va++; left--; vwords++;
            }
            if (waiting && vv) { lat = t - lineT; if (lat > worst) worst = lat; waiting = false; }
            d->vid_start = 0; d->vid_pop = 0;
            if (clk > 1200 && t - lineT >= opt["line"] * 1000) {       // a line each 31.778 us
                if (left > cut) return fail("display line not done", clk, left);
                lineT = t; vlines++; waiting = true; left = opt["words"]; acc = 0;
                cut = opt["cut"] && rand() % 2 ? rand() % left : 0;     // leave the last words of a line unread
                va = VID / 2 + rand() % ((EXT - VID) / 2 - left);
                d->vid_start = 1; d->vid_addr = va; d->vid_count = left - 1;
            } else if (left > cut && t - lineT >= opt["lead"] * 1000) {
                acc += opt["mbs"] / 2 * tv / 1e6;
                if (acc >= 1) { acc -= 1; d->vid_pop = 1; }
            }
        }
        d->eval();
        if (ec) d->clk = 0;
        if (em) d->clk_mem = 0;
        if (ev) d->vclk = 0;
        d->eval();
        if (ends >= 0 && clk > ends + 400) break;
    }
    for (u32 i = 0; i < EXT; i++) if (ram[i] != ideal[i]) return fail("memory at the end", i, ram[i], ideal[i]);
    if (opt["smc"] && (ram[0x20000] | ram[0x20001] << 8)) return fail("old code was run", ram[0x20002] | ram[0x20003] << 8, ram[0x20000] | ram[0x20001] << 8);
    d->final();
    printf("ok clocks %ld ideal %ld ins %ld cpi %.3f reads %ld writes %ld video %ld extra %ld lines %ld first word %.0f ns irqs %ld\n",
           ends - first, stop - from, ins, double(ends - first) / ins, used[0], used[1], used[2], used[3], vlines, worst / 1000, irqs);
    return 0;
}
