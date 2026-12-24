#!/usr/bin/env python3
# Next186 for SpecNext: register logs for opl3_tb.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   opl3_logs.py <out-dir> [AdPlug testref file ...]
#
# Without files it writes one log for each part of the chip and some random ones.
# A file of AdPlug's test/testref has the register writes of a song and their times.
# Songs are cut at 8 s.
import os
import random
import re
import sys

RATE = 49702
OP = [0, 1, 2, 8, 9, 10, 16, 17, 18]    # register offset of operator 1 of a channel


class Log:
    def __init__(self):
        self.t, self.e = 0, []

    def w(self, reg, val):
        self.e.append((self.t, reg, val & 255))

    def wait(self, s):
        self.t += int(s * RATE)

    def op(self, ch, n, r20=0x21, r40=0, r60=0xf0, r80=0x0f, re0=0):
        o = (ch // 9 << 8) + OP[ch % 9] + 3 * n
        for base, v in ((0x20, r20), (0x40, r40), (0x60, r60), (0x80, r80), (0xe0, re0)):
            self.w(base + o, v)

    def note(self, ch, f, block, on=1):
        o = (ch // 9 << 8) + ch % 9
        self.w(0xa0 + o, f)
        self.w(0xb0 + o, on << 5 | block << 2 | f >> 8)

    def c0(self, ch, v):
        self.w(0xc0 + (ch // 9 << 8) + ch % 9, v)

    def save(self, name):
        with open(name, "w") as f:
            for e in self.e:
                f.write("%d %x %x\n" % e)
            f.write("%d end\n" % self.t)


def waves(l):
    l.w(0x105, 1)
    for wf in range(8):
        for mult in range(16):
            l.op(0, 0, 0x20 | mult, 8, re0=wf)
            l.op(0, 1, 0x20 | mult, 0, re0=wf)
            l.c0(0, 0x31)
            l.note(0, 0x2ae, 3)
            l.wait(.03)
            l.note(0, 0x2ae, 3, 0)
            l.wait(.005)


def two_op(l):
    l.w(0x105, 1)
    for wf in range(8):
        for fbc in range(16):
            ch = (wf * 16 + fbc) % 18
            l.op(ch, 0, 0x22, 0x10, 0xf3, 0x55, wf)
            l.op(ch, 1, 0x21, 0x00, 0xf2, 0x57, 7 - wf)
            l.c0(ch, 0x30 | fbc)
            l.note(ch, 0x200 + fbc * 20, 4)
            l.wait(.03)
            l.note(ch, 0x200 + fbc * 20, 4, 0)


def four_op(l):
    l.w(0x105, 1)
    l.w(0x104, 0x3f)
    for alg in range(4):
        for i in range(6):
            ch = i % 3 + i // 3 * 9
            for n in range(4):
                l.op(ch + n // 2 * 3, n % 2, 0x21 + n, 12 * (n + alg & 1), 0xf4 - n, 0x35, n + i & 7)
            l.c0(ch, 0x30 | i << 1 | alg >> 1)
            l.c0(ch + 3, 0x30 | i << 2 & 14 | alg & 1)
            l.note(ch, 0x180 + 30 * i, 4)
            l.note(ch + 3, 0x3ff, 7, 0)     # without effect
            l.wait(.15)
            l.note(ch, 0x180 + 30 * i, 4, 0)
            l.wait(.02)


def drums(l):
    for ch, f, b in ((6, 0x120, 2), (7, 0x2a0, 3), (8, 0x1b0, 2)):
        l.op(ch, 0, 1, 4, 0xf7, 0x57)
        l.op(ch, 1, 1, 0, 0xf6, 0x56)
        l.c0(ch, 0x36)
        l.note(ch, f, b, 0)
    for d in [16, 8, 4, 2, 1, 17, 9, 5, 3, 31] * 2:
        l.w(0xbd, 0x20 | d)
        l.wait(.12)
        l.w(0xbd, 0x20)
        l.wait(.03)
    l.c0(6, 0x31)
    l.w(0xbd, 0x3f)
    l.wait(.1)
    l.note(7, 0x2a0, 3)                     # as a melody channel, still in drum mode
    l.wait(.1)
    l.w(0xbd, 0)
    l.wait(.1)


def tremolo_vibrato(l):
    for depth in (0, 0x80, 0x40, 0xc0):
        l.w(0xbd, depth)
        for ch in range(9):
            l.op(ch, 0, 0x21 | (ch & 1) << 7 | (ch & 2) << 5, 16)
            l.op(ch, 1, 0x21 | (ch & 4) << 5 | (ch & 1) << 6, 8)
            l.c0(ch, 0x31)
            l.note(ch, 0x71 * (ch + 1), ch & 7)
        l.wait(.6)


def envelopes(l):
    l.w(0x105, 1)
    for ksr in (0, 1):
        for rate in range(1, 16):
            for ch in range(18):
                l.op(ch, 0, ksr << 4 | (ch & 1) << 5 | 1, 8, rate << 4 | 16 - rate, ch % 16 << 4 | rate)
                l.op(ch, 1, ksr << 4 | (ch & 2) << 4 | 1, 8, 16 - rate << 4 & 0xf0 | rate, ch * 3 % 16 << 4 | rate)
                l.c0(ch, 0x31)
                l.note(ch, 0x100 + 40 * ch, ch % 8)
            l.wait(.12)
            for ch in range(18):
                l.note(ch, 0x100 + 40 * ch, ch % 8, 0)
            l.wait(.05)


def long_envelopes(l):
    for ch in range(9):
        l.op(ch, 0, 0x01, 8, (ch + 1) << 4 | 2, 0x72)
        l.op(ch, 1, 0x01, 8, (ch + 2) << 4 | 3, 0x31)
        l.c0(ch, 1)
        l.note(ch, 0x200, 3 + ch % 3)
    l.wait(12)
    for ch in range(9):
        l.note(ch, 0x200, 3 + ch % 3, 0)
    l.wait(5)


def key_scale(l):
    for split in (0, 0x40):
        l.w(8, split)
        for ksl in range(4):
            for block in range(8):
                l.op(0, 0, 0x31, ksl << 6 | 5)
                l.op(0, 1, 0x31, ksl << 6)
                l.c0(0, 1)
                for f in range(0x1f, 0x400, 0x7d):
                    l.note(0, f, block)
                    l.wait(.004)
                l.note(0, 0, 0, 0)


def stereo(l):
    l.w(0x105, 1)
    for i in range(36):
        ch = i % 18
        l.op(ch, 0, re0=i % 8)
        l.op(ch, 1, r80=0x05)
        l.c0(ch, i % 4 << 4 | 1)
        l.note(ch, 0x150 + 20 * i, 4)
        l.wait(.05)
        if i > 9:
            l.note((i - 9) % 18, 0x150, 4, 0)
    for i in range(18):                     # louder than 16 bits
        l.op(i, 0, re0=6)
        l.op(i, 1, re0=6)
        l.c0(i, 0x31)
        l.note(i, 0x155, 4)
    l.wait(.2)


def opl2(l):
    """No C0h write, and waves above 3 without the OPL3 bit."""
    for ch in range(9):
        l.op(ch, 0, 0x22, 20, re0=ch)
        l.op(ch, 1, 0x21, 5, re0=ch + 3 & 7)
        l.note(ch, 0x200 + ch * 32, 3)
        l.wait(.1)
        l.c0(ch, 0x06)
        l.wait(.1)
        l.note(ch, 0x200 + ch * 32, 3, 0)


def fast(l):
    """For until=1000: every register is written many times before the notes start."""
    r = random.Random(1)
    l.w(0x105, 1)
    for i in range(20):
        w = [(ch, n) for ch in range(18) for n in (0, 1)]
        r.shuffle(w)
        for ch, n in w:
            l.op(ch, n, r.randrange(256), r.randrange(32), r.randrange(256) | 0x80, r.randrange(256), r.randrange(8))
            l.c0(ch, r.randrange(256) | 0x10 << n)
    l.w(0x104, 0x15)
    l.wait(.05)
    for ch in range(18):
        l.note(ch, 0x120 + 30 * ch, 2 + ch % 4)
        l.wait(.03)
    l.wait(1)


def fuzz(l, seed):
    r = random.Random(seed)
    l.w(8, r.choice((0, 0x40)))
    l.w(0x105, seed % 4 != 3)
    l.w(0x104, r.randrange(64))
    regs = [b + o + h for h in (0, 256) for o in range(22) if o % 8 < 6 for b in (0x20, 0x40, 0x60, 0x80, 0xe0)]
    chan = [b + o + h for h in (0, 256) for o in range(9) for b in (0xa0, 0xb0, 0xb0, 0xb0, 0xc0)]
    other = [x for x in range(512) if x not in regs + chan and x not in (2, 3, 4, 8, 0x104, 0x105, 0xbd)]
    for i in range(6000):
        k = r.random()
        reg = 0xbd if k < .04 else r.choice(other) if k < .08 else r.choice(regs if k < .5 else chan)
        v = r.randrange(256)
        if reg & 0xe0 == 0x40:
            v &= 0xdf if r.random() < .5 else 0xc7
        l.w(reg, v)
        if r.random() < .3:
            l.wait(r.choice((.0003, .002, .01)))
    l.wait(.1)


def song(name):
    l = Log()
    chip, t = 0, 0.0
    for s in open(name, encoding="latin-1"):
        m = re.match(r"setchip\((\d)\)", s)
        if m:
            chip = int(m.group(1))
            continue
        m = re.match(r"([0-9a-f]+) <- ([0-9a-f]+)", s)
        if m:
            l.t = int(t * RATE)
            l.w(chip << 8 | int(m.group(1), 16), int(m.group(2), 16))
            continue
        m = re.match(r"r([0-9.]+)", s)
        if m:
            t += 1 / float(m.group(1))
        if t > 8:
            break
    l.t = int(t * RATE)
    return l


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name in sys.argv[2:]:
        song(name).save(os.path.join(out, "song-" + os.path.basename(name)[:-4] + ".log"))
    if not sys.argv[2:]:
        for f in (waves, two_op, four_op, drums, tremolo_vibrato, envelopes, long_envelopes, key_scale, stereo, opl2, fast):
            log = Log()
            f(log)
            log.wait(.02)
            log.save(os.path.join(out, f.__name__ + ".log"))
        for seed in range(12):
            log = Log()
            fuzz(log, seed)
            log.save(os.path.join(out, "random%d.log" % seed))
