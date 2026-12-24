// Next186 for SpecNext: the whole PC in simulation, with the real RTL.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   pc_build.sh <dir> [ks1|ks2|ks3]            builds it as <dir>/pc
//   <dir>/pc bios=bios.bin [name=value ...]     runs it
//
//   bios=FILE     put in the SRAM where the Next firmware puts bios.bin. The start
//                 program checks it: 32 KB that add up to 0, with EAh at 7FF0h
//   sd=FILE       image of the SD card. Blocks that the PC writes go into the file
//   save=0        do not write to the image
//   out=DIR       folder for the pictures (default .)
//   script=FILE   what happens when, see below
//   ms=N          stop after N milliseconds of PC time (default 1000)
//   every=N       write a picture of each Nth frame
//   mb=1          only 1 MB of SRAM
//   store=1       the shell's frame store wants the SRAM all the time, and gets four
//                 accesses for each one of the PC. For a build with STORE=1
//   mem=FILE      write the whole SRAM to FILE at the end. PC address F8000h is at
//                 158000h, B8000h at B8000h; docs/hardware.md has the pages
//   wav=FILE      the sound, 48 kHz stereo
//   log=1         also print each I/O access; log=2 only those that no device answers
//
// A byte that the PC writes to port E9h is printed. Real hardware has no such port.
//
// Lines of a script: a time in ms (or +ms after the line before), a command, and
// its arguments.
//   500 type dir c:\r           types the rest of the line; \r Enter, \e Esc, \b Backspace, \t Tab
//   700 key 1c                  a key goes down and up: its set 2 code, e075 for an E0 key
//   700 down 14  / up 14        only one of the two
//   800 mouse 5 -3 1            moves the mouse, in counts right and down; buttons 1 left, 2 right
//   900 shot name               writes the next whole frame to name.png
//   900 wait D                  waits until the PC writes this character to port E9h. The
//                               times of the lines after it then count from that moment
//   950 reset                   the RESET button
//   990 end
//
// Each change of the picture's timing is printed with its numbers.
#include "Vpc.h"
#include "Vpc___024root.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <unistd.h>
#include <vector>
#include <zlib.h>
using std::string;
typedef uint32_t u32;
typedef uint8_t u8;

static std::map<string, string> opt = {{"bios", ""}, {"sd", ""}, {"save", "1"}, {"out", "."}, {"script", ""},
    {"ms", "1000"}, {"every", "0"}, {"mb", "0"}, {"mem", ""}, {"wav", ""}, {"log", "0"}, {"store", "0"}, {"seed", "1"}};
static double now = 0;                  // ms

// ---- SD card: SDHC, SPI mode 0 --------------------------------------------
struct Card {
    FILE *f = nullptr; bool save = true;
    bool sclk = false, sel = false, app = false, ready = false, multi_r = false, multi_w = false;
    int nbit = 0; u8 in = 0, out = 0xff; bool miso = true;
    std::vector<u8> cmd, wdata; std::deque<u8> reply; u32 block = 0; bool writing = false; int tries = 0;
    long reads = 0, writes = 0;
    void data(const u8 *p, int n) {     // token, data, a CRC of zeros
        for (int i = 0; i < 4; i++) reply.push_back(0xff);
        reply.push_back(0xfe); reply.insert(reply.end(), p, p + n); reply.push_back(0); reply.push_back(0);
    }
    void sector() {
        u8 b[512]; memset(b, 0, 512);
        if (f) { fseeko(f, off_t(block) * 512, SEEK_SET); if (fread(b, 1, 512, f)) {} }
        data(b, 512); block++; reads++;
    }
    void command() {
        int c = cmd[0] & 63; u32 a = cmd[1] << 24 | cmd[2] << 16 | cmd[3] << 8 | cmd[4];
        bool ac = app; app = false; multi_r = false; reply.clear();
        reply.push_back(0xff);
        u8 r1 = ready ? 0 : 1;
        if (c == 0) { ready = false; tries = 0; reply.push_back(1); }
        else if (c == 8) { reply.push_back(r1); reply.push_back(0); reply.push_back(0); reply.push_back(a >> 8 & 15); reply.push_back(a); }
        else if (c == 55) { app = true; reply.push_back(r1); }
        else if ((ac && c == 41) || c == 1) { if (++tries > 3) ready = true; reply.push_back(ready ? 0 : 1); }
        else if (c == 58) { reply.push_back(r1); reply.push_back(ready ? 0xc0 : 0x40); reply.push_back(0xff); reply.push_back(0x80); reply.push_back(0); }
        else if (c == 9 || c == 10) {
            off_t n = 0; if (f) { fseeko(f, 0, SEEK_END); n = ftello(f) / 524288; } if (n) n--;
            u8 d[16] = {0x40, 0x0e, 0, 0x32, 0x5b, 0x59, 0, u8(n >> 16 & 63), u8(n >> 8), u8(n), 0x7f, 0x80, 0x0a, 0x40, 0, 1};
            reply.push_back(0); data(d, 16);
        }
        else if (c == 13) { reply.push_back(0); reply.push_back(0); }
        else if (c == 17 || c == 18) { block = a; reply.push_back(ready ? 0 : 5); if (ready) { sector(); multi_r = c == 18; } }
        else if (c == 24 || c == 25) { block = a; reply.push_back(0); writing = true; multi_w = c == 25; wdata.clear(); }
        else if (c == 12) { reply.push_back(0xff); reply.push_back(0); reply.push_back(0); }
        else if (c == 16 || c == 59 || (ac && (c == 23 || c == 42))) reply.push_back(0);
        else { printf("[%.3f ms] SD: unknown command %d\n", now, c); reply.push_back(r1 | 4); }
    }
    void byte(u8 b) {
        if (writing && reply.empty()) {
            if (wdata.empty() && b == 0xff) return;
            if (wdata.empty() && b == 0xfd) { writing = false; reply = {0xff, 0, 0, 0}; return; }
            if (wdata.empty() && b != (multi_w ? 0xfc : 0xfe)) { printf("[%.3f ms] SD: bad data token %02x\n", now, b); return; }
            wdata.push_back(b);
            if (wdata.size() == 515) {
                if (f && save) { fseeko(f, off_t(block) * 512, SEEK_SET); fwrite(&wdata[1], 1, 512, f); fflush(f); }
                writes++; block++; wdata.clear(); writing = multi_w;
                reply.push_back(0xe5); for (int i = 0; i < 20; i++) reply.push_back(0);
            }
            return;
        }
        if (cmd.empty() && (b & 0xc0) != 0x40) return;
        cmd.push_back(b);
        if (cmd.size() == 6) { command(); cmd.clear(); }
    }
    void pins(bool cs_n, bool ck, bool mosi) {
        if (cs_n) { sel = false; nbit = 0; cmd.clear(); reply.clear(); writing = multi_r = false; wdata.clear(); miso = true; sclk = ck; return; }
        if (!sel) { sel = true; out = 0xff; miso = true; }
        if (ck && !sclk) { in = in << 1 | mosi; if (++nbit == 8) { nbit = 0; byte(in);
            if (reply.empty() && multi_r) sector();
            out = 0xff; if (!reply.empty()) { out = reply.front(); reply.pop_front(); } } }
        if (!ck && sclk) miso = out >> (7 - nbit) & 1;
        sclk = ck;
    }
};

// ---- PS/2 mouse. step() runs each 20 us; a clock period is 80 us -----------
struct Mouse {
    std::deque<u8> q; bool clk = true, dat = true; int st = 0, bit = 0; u32 sh = 0; u8 arg = 0;
    bool stream = false; int dx = 0, dy = 0, btn = 0, sent = 0; int idle = 0;
    void packet() {
        int x = std::max(-255, std::min(255, dx)), y = std::max(-255, std::min(255, dy));
        dx -= x; dy -= y; sent = btn;
        q.push_back(8 | btn | (x < 0 ? 16 : 0) | (y < 0 ? 32 : 0)); q.push_back(x); q.push_back(y);
    }
    void command(u8 b) {
        q.clear();
        if (arg) { arg = 0; q.push_back(0xfa); return; }
        q.push_back(0xfa);
        switch (b) {
        case 0xff: q.push_back(0xaa); q.push_back(0); stream = false; dx = dy = 0; break;
        case 0xf4: stream = true; break;
        case 0xf5: case 0xf6: stream = false; break;
        case 0xf3: case 0xe8: arg = b; break;
        case 0xf2: q.push_back(0); break;
        case 0xe9: q.push_back(stream ? 0x20 : 0); q.push_back(2); q.push_back(100); break;
        case 0xeb: packet(); break;
        }
    }
    void step(bool clk_low, bool dat_low) {
        bool c = clk && !clk_low, d = dat && !dat_low;
        if (st < 100) {                 // sends to the PC
            if (clk && !c) { if (bit) { st = 0; bit = 0; dat = true; } idle = 0; return; }   // held: start the byte again
            if (bit == 0) {
                if (!d) { if (++idle > 2) { st = 100; bit = 0; sh = 0; idle = 0; } return; }  // the PC wants to send
                if (++idle < 5) return;
                if (q.empty() && stream && (dx || dy || btn != sent)) packet();
                if (q.empty()) return;
                sh = q.front() << 1 | (!(__builtin_popcount(q.front()) & 1)) << 9 | 1 << 10; st = 0; bit = 1; dat = false; return;
            }
            st = (st + 1) & 3;
            if (st == 1) clk = false;
            if (st == 3) clk = true;
            if (st == 0) { if (bit == 11) { bit = 0; idle = 0; q.pop_front(); dat = true; } else dat = sh >> bit++ & 1; }
        } else {                        // takes a byte
            if (st == 100) { st = 101; return; }
            int k = st - 101; st++;
            if (k % 4 == 0) { clk = false; }
            if (k % 4 == 2) { clk = true; }
            if (k % 4 == 3) {           // clock high: bits 0 to 7, parity, stop
                if (bit < 10) sh |= (dat && !dat_low) << bit;
                if (++bit == 10) dat = false;
                if (bit == 11) {
                    dat = true; bit = 0; st = 0; idle = 0; u8 b = sh;
                    if ((__builtin_popcount(sh & 0x1ff) & 1) == 0 || !(sh >> 9 & 1)) printf("[%.3f ms] mouse: bad byte %03x from the PC\n", now, sh);
                    command(b);
                }
            }
        }
    }
};

// ---- Picture --------------------------------------------------------------
struct Screen {
    std::vector<u8> px, whole; int w = 0, h = 0, x = 0, y = 0, fw = 0, fh = 0; long frames = 0;
    bool hb = true, vb = true, hs = false, vs = false; std::deque<string> shots; string dir; int every = 0; string last;
    u32 colour[256]; bool known[256] = {}; int top = 0, clash = 0;    // colour numbers of the frame
    long dot = 0, h_rise = 0, h_fall = 0, v_rise = 0, v_fall = 0, line = 0, hhigh = 0, hstart = 0, vhigh = 0, frame = 0, hvis = 0, front = 0, vfront = 0, vend = 0;
    static void png(const string &name, const u8 *p, int w, int h) {
        FILE *f = fopen(name.c_str(), "wb"); if (!f) { perror(name.c_str()); return; }
        auto be = [](u8 *q, u32 v) { q[0] = v >> 24; q[1] = v >> 16; q[2] = v >> 8; q[3] = v; };
        auto chunk = [&](const char *t, const u8 *d, u32 n) {
            u8 b[4]; be(b, n); fwrite(b, 1, 4, f); fwrite(t, 1, 4, f); if (n) fwrite(d, 1, n, f);
            u32 c = crc32(crc32(0, (const u8 *)t, 4), n ? d : Z_NULL, n); if (!n) c = crc32(0, (const u8 *)t, 4); be(b, c); fwrite(b, 1, 4, f); };
        fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
        u8 hd[13]; be(hd, w); be(hd + 4, h); hd[8] = 8; hd[9] = 2; hd[10] = hd[11] = hd[12] = 0; chunk("IHDR", hd, 13);
        std::vector<u8> raw; for (int y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), p + y * w * 3, p + (y + 1) * w * 3); }
        uLongf n = compressBound(raw.size()); std::vector<u8> z(n); compress(&z[0], &n, raw.data(), raw.size());
        chunk("IDAT", &z[0], n); chunk("IEND", nullptr, 0); fclose(f);
    }
    void end_frame() {
        frames++;
        char s[300];
        long hlow = line - hhigh, vlow = frame - vhigh; bool hneg = hhigh > hlow, vneg = vhigh > vlow;
        long hp = hneg ? hlow : hhigh, vp = vneg ? vlow : vhigh;
        if (line && frame && w && h) {
            snprintf(s, sizeof s, "%d x %d, line %ld dots (%.2f kHz), front porch %ld, hsync %ld %c, frame %.0f lines (%.2f Hz), front porch %.0f, vsync %.0f lines %c",
                     w, h, line, 25000.0 / line, front, hp, hneg ? '-' : '+', double(frame) / line, 25e6 / frame, double(vfront) / line, double(vp) / line, vneg ? '-' : '+');
            if (last != s) { last = s; printf("[%.3f ms] picture: %s\n", now, s); }
        }
        if (px.size() == size_t(w) * h * 3 && w) { whole = px; fw = w; fh = h; }
        else if (w) printf("[%.3f ms] picture: lines of different lengths\n", now);
        char n[32]; snprintf(n, sizeof n, "frame%05ld", frames);
        if (fw && every && frames % every == 0) png(dir + "/" + n + ".png", whole.data(), fw, fh);
        if (!shots.empty()) printf("[%.3f ms] colour numbers up to %d, %d dots with another colour for the same number\n", now, top, clash);
        top = clash = 0;
        while (fw && !shots.empty()) { png(dir + "/" + shots.front() + ".png", whole.data(), fw, fh); printf("[%.3f ms] picture written: %s.png, %d x %d\n", now, shots.front().c_str(), fw, fh); shots.pop_front(); }
        px.clear(); w = h = x = 0;
    }
    void pixel(u32 rgb, int number, bool nhs, bool nvs, bool nhb, bool nvb) {
        dot++;
        if (nhs != hs) { if (nhs) { line = dot - h_rise; h_rise = dot; } else { hhigh = dot - h_rise; h_fall = dot; }
            if (hvis && dot - hvis < 400) { front = dot - hvis; hvis = 0; } }
        if (nvs != vs) { if (nvs) { frame = dot - v_rise; v_rise = dot; } else { vhigh = dot - v_rise; v_fall = dot; }
            if (vend) { vfront = dot - vend; vend = 0; } }
        if (!nhb && !nvb) { if (hb) { x = 0; memset(known, 0, sizeof known); } x++;
            top = std::max(top, number); if (known[number] && colour[number] != rgb) clash++; known[number] = true; colour[number] = rgb;
            for (int i = 2; i >= 0; i--) { u8 c = rgb >> (6 * i) & 63; px.push_back(c << 2 | c >> 4); } }
        if (nhb && !hb) { hvis = dot; if (!vb && x) { if (!w) w = x; h++; } }
        if (nvb && !vb) { vend = dot; end_frame(); }
        hs = nhs; vs = nvs; hb = nhb; vb = nvb;
    }
};

// ---- Keyboard: ASCII to set 2 codes of a US keyboard ------------------------
static int code_of(char c, bool &shift) {
    static const char *plain = "abcdefghijklmnopqrstuvwxyz0123456789 `-=[]\\;',./\r\x1b\b\t";
    static const char *upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ)!@#$%^&*( ~_+{}|:\"<>?";
    static const u8 code[] = {0x1c,0x32,0x21,0x23,0x24,0x2b,0x34,0x33,0x43,0x3b,0x42,0x4b,0x3a,0x31,0x44,0x4d,0x15,0x2d,0x1b,0x2c,0x3c,0x2a,0x1d,0x22,0x35,0x1a,
        0x45,0x16,0x1e,0x26,0x25,0x2e,0x36,0x3d,0x3e,0x46,0x29,0x0e,0x4e,0x55,0x54,0x5b,0x5d,0x4c,0x52,0x41,0x49,0x4a,0x5a,0x76,0x66,0x0d};
    const char *p = strchr(plain, c); shift = false;
    if (!p || !c) { p = strchr(upper, c); if (!p || !c) return -1; shift = true; return code[p - upper]; }
    return code[p - plain];
}

struct Event { double t; int kind; int a, b, c; string s; };
enum { KEY, MOVE, SHOT, RESET, END, WAIT };

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        char *e = strchr(argv[i], '=');
        if (!e || !opt.count(string(argv[i], e))) { fprintf(stderr, "bad option %s; pc.cpp has the list\n", argv[i]); return 2; }
        opt[string(argv[i], e)] = e + 1;
    }
    std::vector<Event> ev;
    if (!opt["script"].empty()) {
        FILE *f = fopen(opt["script"].c_str(), "r"); if (!f) { perror(opt["script"].c_str()); return 2; }
        char line[1024]; double t = 0;
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\n")] = 0; char tm[64], cmd[64]; int n = 0;
            if (line[0] == '#' || sscanf(line, " %63s %63s%n", tm, cmd, &n) < 2) continue;
            t = tm[0] == '+' ? t + atof(tm + 1) : atof(tm);
            string c = cmd, r = line[n] ? line + n + 1 : "";
            auto key = [&](int k, int down) { ev.push_back({t, KEY, k, down, 0, ""}); };
            if (c == "type") {
                for (size_t i = 0; i < r.size(); i++) {
                    char ch = r[i]; bool sh;
                    if (ch == '\\' && i + 1 < r.size()) { char x = r[i + 1]; char y = x == 'r' ? '\r' : x == 'e' ? 27 : x == 'b' ? '\b' : x == 't' ? '\t' : x == '\\' ? '\\' : 0; if (y) { ch = y; i++; } }
                    int k = code_of(ch, sh); if (k < 0) { fprintf(stderr, "no key for %c\n", ch); return 2; }
                    if (sh) { key(0x12, 1); t += 2; } key(k, 1); t += 15; key(k, 0); t += 2; if (sh) key(0x12, 0); t += 13;
                }
            } else if (c == "key" || c == "down" || c == "up") {
                int k = strtol(r.c_str(), nullptr, 16); k = k > 0xe000 ? (k & 255) | 256 : k;
                if (c != "up") key(k, 1); if (c == "key") t += 20; if (c != "down") key(k, 0);
            } else if (c == "mouse") { int x = 0, y = 0, b = 0; sscanf(r.c_str(), "%d %d %d", &x, &y, &b); ev.push_back({t, MOVE, x, y, b, ""}); }
            else if (c == "shot") ev.push_back({t, SHOT, 0, 0, 0, r});
            else if (c == "wait") { ev.push_back({t, WAIT, r.empty() ? 0 : r[0], 0, 0, ""}); t = 0; }
            else if (c == "reset") ev.push_back({t, RESET, 0, 0, 0, ""});
            else if (c == "end") ev.push_back({t, END, 0, 0, 0, ""});
            else { fprintf(stderr, "bad line in the script: %s\n", line); return 2; }
        }
        fclose(f);
    }
    std::vector<u8> ram(4 << 20); std::mt19937 noise(atoi(opt["seed"].c_str()));
    for (auto &b : ram) b = noise() >> 8;
    if (!opt["bios"].empty()) {
        FILE *f = fopen(opt["bios"].c_str(), "rb"); if (!f) { perror(opt["bios"].c_str()); return 2; }
        size_t n = fread(&ram[0x20000], 1, 0x8000, f); fclose(f); printf("bios: %zu bytes\n", n);
    }
    Card card; card.save = opt["save"] != "0";
    if (!opt["sd"].empty()) { card.f = fopen(opt["sd"].c_str(), card.save ? "r+b" : "rb"); if (!card.f) { perror(opt["sd"].c_str()); return 2; } }
    Mouse mouse; Screen scr; scr.dir = opt["out"]; scr.every = atoi(opt["every"].c_str());
    FILE *wav = nullptr; u32 samples = 0;
    if (!opt["wav"].empty()) { wav = fopen(opt["wav"].c_str(), "wb"); if (!wav) return 2; u8 h[44] = {0}; fwrite(h, 1, 44, wav); }
    string cwd; { char b[4096]; if (getcwd(b, sizeof b)) cwd = b; }

    Verilated::randReset(2); Verilated::randSeed(atoi(opt["seed"].c_str()));
    { string p = argv[0]; size_t s = p.rfind('/'); if (s != string::npos && chdir(p.substr(0, s).c_str())) return 2; }  // for the .hex files
    auto *d = new Vpc("pc"); auto &r = *d->rootp;
    d->clk = d->clk_mem = d->clk_vga = d->clk_opl = 0; d->reset = 1; d->sd_grant = 0; d->key_event = 0;
    d->sram_ready = 1; d->sram_done = 0; d->sram_rdata = 0; d->mouse_clk_i = d->mouse_dat_i = 1; d->sd_miso = 1;
    d->eval();
    if (chdir(cwd.c_str())) return 2;

    const double end = atof(opt["ms"].c_str()); const int log = atoi(opt["log"].c_str()); const bool small = opt["mb"] == "1", store = opt["store"] == "1";
    long tick = 0, vt = 0, inst = 0, insts = 0; size_t en = 0; bool stop = false; double acc = 0; int reset_left = 0;
    bool busy = false, we = false, mine = true; int step = 0, in_row = 0; u32 a = 0, wd = 0, be = 0, bus = 0; std::deque<int> keys; bool written[256] = {}; double from = 0; int kgap = 0; u32 kev = 0;
    while (!stop) {
        // ---- the PC's outputs before the edge
        bool sreq = d->sram_req, swe = d->sram_we; u32 sa = d->sram_addr, sd = d->sram_wdata, sb = d->sram_be;
        bool ec = tick % RATIO == 0, ev25 = tick % MEM == 0;
        if (ec) {
            if (r.pc__DOT__cpu_ce) {
                insts += r.pc__DOT__cpu_mem__DOT__cpu_unit__DOT__IFETCH;
            }
            if (r.pc__DOT__strobe && !r.pc__DOT__io_ack) {
                u32 p = r.pc__DOT__io_a; bool w = r.pc__DOT__io_wr; u32 v = r.pc__DOT__io_d;
                if (w && p == 0xe9) { putchar(v & 255); written[v & 255] = true; }
                bool known = r.pc__DOT__s_pic | r.pc__DOT__s_timer | r.pc__DOT__s_kbd | r.pc__DOT__s_spkr | r.pc__DOT__s_int | r.pc__DOT__s_map | r.pc__DOT__s_ems | r.pc__DOT__s_sd | r.pc__DOT__s_covox | r.pc__DOT__s_opl | r.pc__DOT__s_vga | p == 0xe9;
                if (log == 1 || (log == 2 && !known)) {
                    if (w) printf("[%.4f ms] out %03x, %0*x\n", now, p, r.pc__DOT__io_word ? 4 : 2, r.pc__DOT__io_word ? v : v & 255);
                    else printf("[%.4f ms] in  %03x\n", now, p);
                }
            }
        }
        if (ev25) scr.pixel(d->rgb, d->number, d->hsync, d->vsync, d->hblank, d->vblank);
        // clk_opl as core_top.vhd makes it: 50 MHz, or two of three pulses of 75 MHz
        bool eo = ec && (MEM / RATIO == 3 ? tick / RATIO % 3 != 2 : tick % (MEM / 2) == 0);
        if (eo) d->clk_opl = 1;
        d->clk_mem = 1; if (ec) d->clk = 1; if (ev25) d->clk_vga = 1;
        d->eval();
        // ---- the shell's SRAM port
        {
            bool last = busy && step == (we ? WR : RD) - 1, ready = last || !busy;
            d->sram_done = last && mine;
            if (last && mine) {
                bool there = !small || a * 2 < 0x100000; u8 *p = &ram[a * 2 & (4 << 20) - 1];
                if (we) { if (there) for (int i = 0; i < 2; i++) if (be >> i & 1) p[i] = wd >> 8 * i; bus = wd; }
                else { if (there) bus = p[0] | p[1] << 8; d->sram_rdata = bus; }
            }
            if (ready) {                // as shell_sram_share.vhd, with a store that writes
                bool other = store && (in_row != 4 || !sreq);
                busy = sreq || other; step = 0; mine = !other;
                if (other) { we = true; if (in_row != 4) in_row++; }
                else { in_row = 0; if (sreq) { we = swe; a = sa; wd = sd; be = sb; } }
            } else step++;
            last = busy && step == (we ? WR : RD) - 1;
            d->sram_ready = (last || !busy) && !(store && in_row != 4);
        }
        if (ev25) {
            vt++; now = vt * 4e-5;
            if (vt == 100) d->reset = 0;
            if (vt == 2000) d->sd_grant = 1;
            if (vt % 500 == 0) { mouse.step(d->mouse_clk_low, d->mouse_dat_low);
                d->mouse_clk_i = mouse.clk && !d->mouse_clk_low; d->mouse_dat_i = mouse.dat && !d->mouse_dat_low; }
            if (kgap) kgap--;
            if (!keys.empty() && !kgap) { kev = (~kev & 0x400) | keys.front(); keys.pop_front(); d->key_event = kev; kgap = 2; }
            if (reset_left && !--reset_left) d->reset = 0;
            while (en < ev.size() && ev[en].t + from <= now) {
                Event &e = ev[en];
                if (e.kind == WAIT) { if (!written[e.a & 255]) break; from = now; }
                en++;
                if (e.kind == KEY) keys.push_back(e.a | e.b << 9);
                if (e.kind == MOVE) { mouse.dx += e.a; mouse.dy -= e.b; mouse.btn = e.c; }
                if (e.kind == SHOT) scr.shots.push_back(e.s);
                if (e.kind == RESET) { d->reset = 1; reset_left = 5000; }
                if (e.kind == END) stop = true;
            }
            if (wav) { acc += 48000 / 25e6; if (acc >= 1) { acc -= 1; int16_t s[2] = {int16_t(d->audio_l), int16_t(d->audio_r)}; fwrite(s, 2, 2, wav); samples++; } }
            if (now >= end) stop = true;
        }
        d->clk_opl = 0; d->clk_mem = 0; if ((tick + 1) % RATIO == 0 || RATIO == 1) d->clk = 0; if (tick % MEM == MEM / 2) d->clk_vga = 0;
        d->eval();
        card.pins(d->sd_cs_n, d->sd_sclk, d->sd_mosi); d->sd_miso = card.miso;
        tick++;
    }
    auto &regs = r;
    printf("\nend at %.3f ms: %ld instructions, %ld frames, SD card %ld blocks read, %ld written\n", now, insts, scr.frames, card.reads, card.writes);
    printf("next instruction at SRAM %05x\n", regs.pc__DOT__cpu_mem__DOT__cpu_unit__DOT__CPU_IADDR);
    if (!opt["mem"].empty()) { FILE *f = fopen(opt["mem"].c_str(), "wb"); if (f) { fwrite(&ram[0], 1, 4 << 20, f); fclose(f); } }
    if (wav) {
        u32 n = samples * 4; u32 v; fseek(wav, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, wav); v = 36 + n; fwrite(&v, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav); v = 16; fwrite(&v, 4, 1, wav);
        uint16_t s = 1; fwrite(&s, 2, 1, wav); s = 2; fwrite(&s, 2, 1, wav); v = 48000; fwrite(&v, 4, 1, wav); v = 192000; fwrite(&v, 4, 1, wav);
        s = 4; fwrite(&s, 2, 1, wav); s = 16; fwrite(&s, 2, 1, wav); fwrite("data", 1, 4, wav); fwrite(&n, 4, 1, wav); fclose(wav);
    }
    d->final(); return 0;
}
