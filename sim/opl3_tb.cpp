// Next186 for SpecNext: plays a register log on rtl/opl3 and on Nuked OPL3 at the same time.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   opl3_tb <log> [wav=<prefix>] [gap=<clocks>] [quirk=1] [until=<sample>] [reset=<sample>]
//   opl3_tb timers
//
// A line of the log is "<sample> <register> <value>", the last two in hex, or
// "<sample> end". Without gap, both chips get at most one write in a sample, in the
// time in which opl3.v reads no registers, so that every sample must be the same.
// With gap, the writes to opl3.v start that many clocks apart at any time, and the
// reference gets them in the sample in which they fall. until ends this at a sample.
// reset starts both again at that sample, while they play.
// quirk=1 keeps the reference's different delay of channels in the left output.
// It prints: samples, samples that differ, largest difference, and the level of the
// reference and of the difference in dB of full scale.
#include "Vopl3.h"
#include "verilated.h"
extern "C" {
#include "opl3.h"
}
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using std::string;

static const int FRAME = 1006;
struct Ev { long t; int reg, val; };

static void wav(const string &name, const std::vector<int16_t> &d) {
    FILE *f = fopen(name.c_str(), "wb");
    if (!f) { perror(name.c_str()); exit(2); }
    uint32_t n = d.size() * 2, rate = 49702;
    uint32_t h[11] = {0x46464952, n + 36, 0x45564157, 0x20746d66, 16, 0x20001, rate, rate * 4,
                      0x100004, 0x61746164, n};
    fwrite(h, 4, 11, f); fwrite(d.data(), 2, d.size(), f); fclose(f);
}
static int16_t clip(int x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : x; }
static double db(double sum, double n) { return sum ? 10 * log10(sum / n / 32768 / 32768) : -999; }

// What software does to find an AdLib, and the periods of the two timers in samples.
static int timers() {
    Vopl3 d; int bad = 0; long n = 0;
    auto clock = [&] { d.clk = 0; d.eval(); d.clk = 1; d.eval(); n++; };
    auto put = [&](int r, int v) {
        d.wr = 1; d.addr = 0; d.din = r; clock(); d.wr = 0; clock(); clock();
        d.wr = 1; d.addr = 1; d.din = v; clock(); d.wr = 0; clock(); clock();
    };
    auto check = [&](const char *what, int v) {
        d.eval(); if (d.dout != v) { printf("%s: status %02x, expected %02x\n", what, d.dout, v); bad = 1; }
    };
    d.clk = d.wr = 0; d.reset = 1; for (int i = 0; i < 5; i++) clock();
    d.reset = 0; for (int i = 0; i < FRAME; i++) clock();
    put(4, 0x60); put(4, 0x80); check("after a clear", 0);
    put(2, 0xff); put(4, 0x21); for (int i = 0; i < 80 * 50 + 24; i++) clock();
    check("timer 1 after 80 us", 0xc0);
    put(4, 0x60); check("stopped", 0xc0); put(4, 0x80); check("cleared", 0);
    for (int t = 0; t < 2; t++) {
        put(2 + t, 0x100 - 10); put(4, 1 + t);
        long last = 0;
        for (int i = 0; i < 4; i++) {
            while (!(d.dout & 0x80)) clock();
            check("flag", t ? 0xa0 : 0xc0);
            long want = 10L * (t ? 16 : 4) * FRAME;
            if (i && labs(n - last - want) > 1) { printf("timer %d: %ld clocks, expected %ld\n", t + 1, n - last, want); bad = 1; }
            last = n; put(4, 0x80); check("cleared, still runs", 0);
        }
        put(4, 0x60); for (int i = 0; i < 700 * FRAME; i++) clock();
        check("masked", 0);
        put(4, 0x60 | 1 << t); for (int i = 0; i < 700 * FRAME; i++) clock();
        check("masked and running", 0); put(4, 0);
    }
    printf(bad ? "timers: FAIL\n" : "timers: right\n");
    return bad;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "timers")) return timers();
    std::map<string, string> opt;
    for (int i = 2; i < argc; i++) {
        string s = argv[i]; size_t e = s.find('=');
        if (e == string::npos) { fprintf(stderr, "bad option %s\n", argv[i]); return 2; }
        opt[s.substr(0, e)] = s.substr(e + 1);
    }
    int gap = atoi(opt["gap"].c_str());
    long until = opt.count("until") ? atol(opt["until"].c_str()) : -1;
    bool quirk = opt["quirk"] == "1";
    long reset_at = opt.count("reset") ? atol(opt["reset"].c_str()) : -1;
    std::vector<Ev> ev; long end = 0;
    FILE *f = argc > 1 ? fopen(argv[1], "r") : 0;
    if (!f) { fprintf(stderr, "no log\n"); return 2; }
    char line[100]; Ev e;
    while (fgets(line, 100, f))
        if (sscanf(line, "%ld %x %x", &e.t, &e.reg, &e.val) == 3) ev.push_back(e);
        else sscanf(line, "%ld end", &end);
    fclose(f);

    static opl3_chip ref; OPL3_Reset(&ref, 49716);
    Vopl3 dut; dut.clk = 0; dut.wr = 0; dut.reset = 1;
    auto clock = [&] { dut.clk = 0; dut.eval(); dut.clk = 1; dut.eval(); };
    auto put = [&](int a, int d) { dut.addr = a; dut.din = d; dut.wr = 1; clock(); dut.wr = 0; };
    for (int i = 0; i < 5; i++) clock();
    dut.reset = 0;
    for (int i = 0; i < FRAME; i++) clock();            // registers are cleared

    std::vector<int16_t> a, b; size_t p = 0;
    long diff = 0; int worst = 0; double es = 0, rs = 0; int16_t old = 0;
    int wait = 0, half = 0;
    for (long t = 0; t < end; t++) {
        std::vector<Ev> now;
        if (t == until) gap = 0;
        if (t == reset_at) {                            // both start again
            for (int i = 0; i < 300; i++) clock();
            dut.reset = 1; clock(); dut.reset = 0;
            for (int i = 0; i < FRAME; i++) clock();
            OPL3_Reset(&ref, 49716);
        }
        for (int c = 0; c < FRAME; c++) {
            if (!gap && c == 28 * 36 - 6 && p < ev.size() && ev[p].t <= t) {
                e = ev[p++]; now.push_back(e);
                put(e.reg >> 8 << 1, e.reg & 255); put(e.reg >> 8 << 1 | 1, e.val); c++;
            } else if (gap && wait == 0 && (half || (p < ev.size() && ev[p].t <= t))) {
                e = ev[p];
                if (half) { put(e.reg >> 8 << 1 | 1, e.val); now.push_back(e); p++; }
                else put(e.reg >> 8 << 1, e.reg & 255);
                half = !half; wait = gap - 1;
            } else { clock(); if (wait) wait--; }
        }
        int16_t s[4]; int16_t l, r;
        OPL3_Generate4Ch(&ref, s);
        for (auto &w : now) {
            int reg = w.reg;
            if (!ref.newm && reg != 0x105) reg &= 255;
            OPL3_WriteReg(&ref, reg, w.val);
            // The reference uses a new tremolo depth one sample later than opl3.v.
            int pos = ref.tremolopos;
            if (reg == 0xbd) ref.tremolo = (pos < 105 ? pos : 210 - pos) >> ref.tremoloshift;
        }
        l = quirk ? old : clip(ref.mixbuff[0]); r = s[1]; old = clip(ref.mixbuff[0]);
        int16_t dl = dut.left, dr = dut.right;
        a.push_back(dl); a.push_back(dr); b.push_back(l); b.push_back(r);
        int x = abs(dl - l), y = abs(dr - r), m = x > y ? x : y;
        if (m) { if (!diff) printf("first at %ld: %d %d, reference %d %d. ", t, dl, dr, l, r); diff++; }
        if (m > worst) worst = m;
        es += double(x) * x + double(y) * y; rs += double(l) * l + double(r) * r;
    }
    if (opt.count("wav")) { wav(opt["wav"] + "-opl3.wav", a); wav(opt["wav"] + "-nuked.wav", b); }
    printf("samples %ld differ %ld max %d reference %.1f dB difference %.1f dB\n",
           end, diff, worst, db(rs, 2.0 * end), db(es, 2.0 * end));
    return !gap && diff ? 1 : 0;
}
