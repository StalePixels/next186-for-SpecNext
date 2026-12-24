#!/usr/bin/env python3
# Next186 for SpecNext: the test of the whole PC.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   pc_test.py <work-folder> [ks1 ks2 ks3 ks1-hdmi ks2-hdmi ks3-hdmi]
#
# Runs small programs in place of the BIOS on the simulator of pc.cpp, for each board.
#
#   Pictures   One program for each video mode sets the registers of an IBM VGA BIOS,
#              draws, and then copies memory without end. render() below works out from
#              the SRAM what the screen must show. Every dot must be the same.
#              The colour numbers must fit the colours. In the hdmi builds the shell's
#              frame store takes four of five accesses to the SRAM.
#   Devices    One program uses every port. What it prints and the sound it makes are
#              checked.
#
# Needs Verilator and clang. local.py runs the simulations. SPLIT=<program> takes
# another program with the same arguments and input, for example one that shares the
# jobs with another computer. Each job also checks its own result:
# pc_test.py <work-folder> --check <board> <test>.
import os, re, shutil, struct, subprocess, sys, wave, zlib

import asm

HERE = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) < 2:
    sys.exit('usage: pc_test.py <work-folder> [ks1 ks2 ks3 ks1-hdmi ks2-hdmi ks3-hdmi]')
WORK = os.path.abspath(sys.argv[1])
SPLIT = os.environ.get('SPLIT', os.path.join(HERE, 'local.py'))
CHECK = sys.argv[3:5] if sys.argv[2:3] == ['--check'] else None
BOARDS = sys.argv[2:] if sys.argv[2:] and not CHECK else ['ks1', 'ks2', 'ks3', 'ks1-hdmi', 'ks2-hdmi', 'ks3-hdmi']


def hexes(s):
    return [int(x, 16) for x in s.split()]


# name: 3C2h, sequencer 1 to 4, CRTC 0 to 18h, attribute controller 0 to 14h, graphics
# controller 0 to 8, what to draw, and the lines, dots, frame rate and polarities.
EGA16 = '00 01 02 03 04 05 06 07 10 11 12 13 14 15 16 17 '
VGA16 = '00 01 02 03 04 05 14 07 38 39 3A 3B 3C 3D 3E 3F '
MODES = {
    'text80': (0x67, '00 03 00 02', '5F 4F 50 82 55 81 BF 1F 00 4F 0D 0E 00 00 00 5A 9C 8E 8F 28 1F 96 B9 A3 FF',
               VGA16 + '0C 00 0F 08 00', '00 00 00 00 00 10 0E 00 FF', 'text', (640, 400, 69.6, '-+')),
    'text40': (0x67, '08 03 00 02', '2D 27 28 90 2B A0 BF 1F 00 4F 0D 0E 00 00 00 00 9C 8E 8F 14 1F 96 B9 A3 FF',
               VGA16 + '04 00 0F 08 00', '00 00 00 00 00 10 0E 00 FF', 'text', (640, 400, 69.6, '-+')),
    'cga4': (0x63, '09 03 00 02', '2D 27 28 90 2B 80 BF 1F 00 C1 00 00 00 00 00 00 9C 8E 8F 14 00 96 B9 A2 FF',
             '00 13 15 17 02 04 06 07 10 11 12 13 14 15 16 17 01 00 03 00 00', '00 00 00 00 00 30 0F 00 FF', 'cga', (640, 400, 69.6, '-+')),
    'cga2': (0x63, '01 01 00 06', '5F 4F 50 82 54 80 BF 1F 00 C1 00 00 00 00 00 00 9C 8E 8F 28 00 96 B9 C2 FF',
             '00 17 17 17 17 17 17 17 17 17 17 17 17 17 17 17 01 00 01 00 00', '00 00 00 00 00 00 0D 00 FF', 'cga', (640, 400, 69.6, '-+')),
    'ega320': (0x63, '09 0F 00 06', '2D 27 28 90 2B 80 BF 1F 00 C0 00 00 00 00 00 00 9C 8E 8F 14 00 96 B9 E3 FF',
               EGA16 + '01 00 0F 00 00', '00 00 00 00 00 00 05 0F FF', 'planar', (640, 400, 69.6, '-+')),
    'ega350': (0xa3, '01 0F 00 06', '5F 4F 50 82 54 80 BF 1F 00 40 00 00 00 00 00 00 83 85 5D 28 0F 63 BA E3 FF',
               VGA16 + '01 00 0F 00 00', '00 00 00 00 00 00 05 0F FF', 'planar', (640, 350, 69.6, '+-')),
    'vga480': (0xe3, '01 0F 00 06', '5F 4F 50 82 54 80 0B 3E 00 40 00 00 00 00 00 00 EA 8C DF 28 00 E7 04 E3 FF',
               VGA16 + '01 00 0F 00 00', '00 00 00 00 00 00 05 0F FF', 'planar', (640, 480, 59.52, '--')),
    'vga256': (0x63, '01 0F 00 0E', '5F 4F 50 82 54 80 BF 1F 00 41 00 00 00 00 00 00 9C 8E 8F 28 40 96 B9 A3 FF',
               '00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 41 00 0F 00 00', '00 00 00 00 00 40 05 0F FF', 'linear', (640, 400, 69.6, '-+')),
    'modex': (0xe3, '01 0F 00 06', '5F 4F 50 82 54 80 0D 3E 00 41 00 00 00 00 00 00 EA AC DF 28 00 E7 06 E3 FF',
              '00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 41 00 0F 00 00', '00 00 00 00 00 40 05 0F FF', 'planes', (640, 480, 59.3, '--')),
}


def change(mode, crtc={}, attr={}):
    m = list(MODES[mode])
    for i, d in ((2, crtc), (3, attr)):
        v = hexes(m[i])
        for k, x in d.items():
            v[k] = x
        m[i] = ' '.join('%x' % x for x in v)
    return tuple(m)


# Start address, panning, a wide line, a split at line 200 that does not pan, and colour
# select. The split needs bit 8 of the line compare at 07h bit 4 and 09h bit 6 to be 0.
MODES['ega320 scroll'] = change('ega320', {0x0c: 0x12, 0x0d: 0x35, 0x13: 0x18, 0x18: 200, 0x07: 0x0f, 0x09: 0x80}, {0x10: 0x21, 0x13: 3})
MODES['vga480 scroll'] = change('vga480', {0x0c: 0xf0, 0x0d: 0x01, 0x13: 0x2a}, {0x10: 0x81, 0x13: 5, 0x14: 6})
MODES['text80 scroll'] = change('text80', {0x08: 5, 0x0c: 0x01, 0x0d: 0x07, 0x18: 99, 0x07: 0x0f, 0x09: 0x0f}, {0x10: 0x04, 0x13: 6})
MODES['modex scroll'] = change('modex', {0x0c: 0x40, 0x0d: 0x03, 0x13: 0x30}, {0x13: 4})
MODES['vga256 scroll'] = change('vga256', {0x0c: 0x00, 0x0d: 0x21}, {0x13: 2})


def data(b):
    return '.byte ' + ','.join(str(x) for x in b) + '\n'


START = '''
start: cli
cld
mov $0x7000,%ax
mov %ax,%ss
mov $0x100,%sp
mov $0xf800,%ax
mov %ax,%ds
'''
SET_MODE = START + '''
mov $(tables-start),%si
mov $0x3c2,%dx
lodsb
out %al,%dx
mov $0x3c4,%dx
mov $1,%bx
1: lodsb
mov %al,%ah
mov %bl,%al
out %ax,%dx
inc %bx
cmp $5,%bl
jne 1b
mov $0x3d4,%dx
mov $0x0011,%ax
out %ax,%dx
xor %bx,%bx
1: lodsb
mov %al,%ah
mov %bl,%al
out %ax,%dx
inc %bx
cmp $25,%bl
jne 1b
mov $0x3da,%dx
in %dx,%al
mov $0x3c0,%dx
xor %bx,%bx
1: mov %bl,%al
out %al,%dx
lodsb
out %al,%dx
inc %bx
cmp $21,%bl
jne 1b
mov $0x20,%al
out %al,%dx
mov $0x3ce,%dx
xor %bx,%bx
1: lodsb
mov %al,%ah
mov %bl,%al
out %ax,%dx
inc %bx
cmp $9,%bl
jne 1b
mov $0x3c8,%dx
xor %al,%al
out %al,%dx
inc %dx
mov $768,%cx
1: lodsb
out %al,%dx
loop 1b
'''
# A different value in each place, 32 KB or 64 KB of it
FILL = '''mov $%s,%%ax
mov %%ax,%%es
xor %%di,%%di
mov $%d,%%cx
mov $0x3c1b,%%ax
1: stosw
imul $25173,%%ax,%%ax
add $13849,%%ax
loop 1b
'''
DRAW = {
    'text': FILL % ('0xb800', 0x4000),
    'cga': FILL % ('0xb800', 0x4000),
    'linear': FILL % ('0xa000', 0x8000),
    # noise in each plane, then bars in write mode 2, and white lines through the bit mask
    'planes': '''mov $0x3c4,%dx
mov $0x0102,%si
2: mov %si,%ax
out %ax,%dx
''' + FILL % ('0xa000', 0x8000) + '''add $0x100,%si
mov %si,%ax
cmp $0x0502,%ax
jne 3f
mov $0x0802,%si
jmp 2b
3: cmp $0x0902,%ax
je 4f
cmp $0x0302,%ax
jne 5f
5: jmp 2b
4: mov $0x0f02,%ax
out %ax,%dx
''',
    'planar': '''
mov $0xa000,%ax
mov %ax,%es
mov $0x3ce,%dx
mov $0x0205,%ax
out %ax,%dx
xor %di,%di
xor %cx,%cx
xor %ax,%ax
1: stosb
inc %ax
loop 1b
mov $0x0005,%ax
out %ax,%dx
mov $0x0f00,%ax
out %ax,%dx
mov $0x0f01,%ax
out %ax,%dx
xor %di,%di
mov $0x80,%bl
mov $1500,%cx
1: mov $8,%al
mov %bl,%ah
out %ax,%dx
mov %es:(%di),%al
mov %al,%es:(%di)
add $41,%di
ror $1,%bl
loop 1b
''',
}
BUSY = '''
mov $0xe9,%dx
mov $'D',%al
out %al,%dx
busy: mov $0x1000,%ax
mov %ax,%es
mov $0x3000,%ax
mov %ax,%ds
xor %si,%si
xor %di,%di
mov $0x8000,%cx
rep movsw
incw %cs:0
jmp busy
'''


def dac():
    o = []
    for i in range(256):
        o += [(i * 7 ^ i >> 3) & 63, (i * 13 + 5) & 63, (i * 29 ^ 21) & 63]
    return o


def image(name, src):
    folder = os.path.join(WORK, 'programs')
    p = asm.assemble(src, name.replace(' ', '_'), folder)
    with open(p, 'rb') as f:
        b = bytearray(f.read())
    assert len(b) < 0x7ff0
    b += bytes(0x8000 - len(b))
    b[0x7ff0:0x7ff5] = bytes([0xea, 0, 0, 0, 0xf8])
    b[0x7fff] = -sum(b) & 255
    with open(p, 'wb') as f:
        f.write(b)
    return p


def render(m, ram, font, phase, width, height):
    """The picture of mode m, as rows of RGB. phase: cursor on, blinking text off."""
    _, sq, cr, at, gr = m[0], *map(hexes, m[1:5])
    col = dac()
    half, graphic = sq[0] >> 3 & 1, at[0x10] & 1
    cga, four, c256 = graphic and not cr[0x17] & 1, gr[5] >> 5 & 1, at[0x10] >> 6 & 1
    start, pitch = cr[12] << 8 | cr[13], cr[0x13] * 2
    split = cr[0x18] | (cr[7] >> 4 & 1) << 8 | (cr[9] >> 6 & 1) << 9
    row, scan, twice, pan = start, cr[8] & 31, 0, at[0x13] & 7
    rows = []

    def colour(i):
        p = at[i]
        n = (at[0x14] & 12) << 4 | ((at[0x14] & 3) << 4 if at[0x10] >> 7 else p & 0x30) | p & 15
        return n
    for y in range(height):
        line = []
        n = width // (16 if half else 8) + 1
        for c in range(n):              # 8 dots of each character
            a = row + c
            if not graphic:
                a &= 0x3fff
                ch, attr = ram[0xb8000 + a * 2], ram[0xb8001 + a * 2]
                g, blink = font[ch * 16 + (scan & 15)], at[0x10] >> 3 & 1
                if attr >> 7 and blink and phase[1]:
                    g = 0
                if a == (cr[14] << 8 | cr[15]) & 0x3fff and phase[0] and not cr[10] >> 5 and cr[10] & 31 <= scan <= cr[11] & 31:
                    g = 255
                back = attr >> 4 & (7 if blink else 15)
                line += [colour(attr & 15 if g >> 7 - i & 1 else back) for i in range(8)]
            elif cga:
                bank = 0xb8000 + (scan & 1) * 0x2000
                if four:
                    w = ram[bank + (a * 2 & 0x1fff)] << 8 | ram[bank + (a * 2 + 1 & 0x1fff)]
                    line += [colour(w >> 14 - 2 * i & 3) for i in range(8)]
                else:
                    line += [colour(ram[bank + (a & 0x1fff)] >> 7 - i & 1) for i in range(8)]
            else:
                p = ram[0xa0000 + (a & 0xffff) * 4:][:4]
                if c256:
                    line += [p[i >> 1] for i in range(8)]
                else:
                    line += [colour(sum((p[k] >> 7 - i & 1) << k for k in range(4))) for i in range(8)]
        line = line[pan:]
        if half:
            line = [x for x in line for _ in (0, 1)]
        rows.append(b''.join(bytes(v << 2 | v >> 4 for v in col[x * 3:x * 3 + 3]) for x in line[:width]))
        if y == split:
            row, scan, twice = 0, 0, 0
            if at[0x10] >> 5 & 1:
                pan = 0
        elif cr[9] >> 7 and not twice:
            twice = 1
        else:
            twice = 0
            if scan == cr[9] & 31:
                scan, row = 0, row + pitch & 0xffff
            else:
                scan += 1
    return rows


def folder(board, name):
    """Where a job puts its results. The name has no spaces."""
    return os.path.join(WORK, 'out', board, name.replace(' ', '_'))


def job(board, name, program, options, script):
    """Makes the folder of a job, with its script, and returns its command."""
    d = folder(board, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    with open(os.path.join(d, 'script'), 'w') as f:
        f.write(script)
    options = ['bios=' + program, f'script={d}/script', 'out=' + d] + ['store=1'] * ('hdmi' in board) + options
    return (f'"$BIN"/{board}/pc {" ".join(options)} > {d}/log 2>&1 && '
            f"python3 \"$SIM\"/pc_test.py {WORK} --check {board} '{name}' > {d}/result")


def picture_job(board, name):
    m = MODES[name]
    _, sq, cr, at, gr = m[0], *map(hexes, m[1:5])
    src = SET_MODE + DRAW[m[5]] + BUSY + 'tables: ' + data([m[0]] + sq + cr + at + gr + dac())
    d = folder(board, name)
    return job(board, name, image(f'{name} {board}', src), ['ms=900', f'mem={d}/mem'], '0 wait D\n20 shot picture\n+37 end\n')


def png(name):
    """Size and RGB bytes of a picture that pc.cpp wrote: 24 bits, one IDAT, no filter."""
    with open(name, 'rb') as f:
        p = f.read()
    w, h = struct.unpack('>II', p[16:24])
    at = p.index(b'IDAT')
    raw = zlib.decompress(p[at + 4:at + 4 + struct.unpack('>I', p[at - 4:at])[0]])
    return (w, h), b''.join(raw[y * (w * 3 + 1) + 1:][:w * 3] for y in range(h))


def picture(board, name):
    m = MODES[name]
    d = folder(board, name)
    with open(d + '/log') as f:
        log = f.read()
    w, h, rate, pol = m[6]
    n = re.findall(r'picture: (\d+) x (\d+), line (\d+) dots.* hsync \d+ (.), .*\(([\d.]+) Hz\).* lines (.)$', log, re.M)
    if not n:
        return f'no picture:\n{log}'
    n = n[-1]
    if (int(n[0]), int(n[1]), int(n[2])) != (w, h, 800) or n[3] + n[5] != pol or abs(float(n[4]) - rate) > 0.02:
        return f'wrong timing: {n}'
    if 'different lengths' in log.split('picture written')[0].split('Hz')[-1]:
        return 'lines of different lengths'
    top, clash = map(int, re.search(r'colour numbers up to (\d+), (\d+) dots', log).groups())
    if clash or (top > 15 and not hexes(m[3])[0x10] >> 6 & 1):
        return f'colour numbers up to {top}, {clash} wrong'
    with open(d + '/mem', 'rb') as f:
        ram = f.read()
    os.remove(d + '/mem')
    with open(os.path.join(HERE, '../rtl/font.hex')) as f:
        font = [int(x, 16) for x in f]
    size, b = png(d + '/picture.png')
    if size != (w, h):
        return f'picture of {size}'
    worst = None
    for phase in [(0, 0), (1, 0), (0, 1), (1, 1)] if m[5] == 'text' else [(0, 0)]:
        want = render(m, ram, font, phase, w, h)
        bad = sum(b[y * w * 3 + x:][:3] != want[y][x:x + 3] for y in range(h) for x in range(0, w * 3, 3))
        if not bad:
            return ''
        worst = min(worst or bad, bad)
    return f'{worst} wrong dots, see {d}/picture.png'


DEVICES = SET_MODE + '''
xor %ax,%ax
mov %ax,%es
mov $(irq0-start),%ax
mov $0x20,%di
stosw
mov $0xf800,%ax
stosw
mov $(irq1-start),%ax
stosw
mov $0xf800,%ax
stosw
mov $0x1c0,%di
mov $(irq8-start),%ax
stosw
mov $0xf800,%ax
stosw
mov $0x1d0,%di
mov $(irq12-start),%ax
stosw
mov $0xf800,%ax
stosw
xor %ax,%ax
mov %ax,%ds
mov $0x500,%di
mov $64,%cx
rep stosw

# timer 0 at 1000 Hz and the interval counter at 100 Hz, for 100 ms
mov $0xfa,%al
out %al,$0x21
mov $0xfe,%al
out %al,$0xa1
mov $0x34,%al
out %al,$0x43
mov $(1193&255),%al
out %al,$0x40
mov $(1193>>8),%al
out %al,$0x40
mov $9999,%ax
out %ax,$0x70
sti
mov 0x504,%ax
1: cmp 0x504,%ax
je 1b
mov 0x500,%bx
add $11,%ax
1: hlt
cmp 0x504,%ax
jne 1b
mov 0x500,%ax
sub %bx,%ax
call hex
in $0x21,%al
mov %al,%ah
in $0xa1,%al
call hex
cli
mov $0xff,%al
out %al,$0x21
out %al,$0xa1

# timer 0 in mode 0: two latched values, 256 to 300 ticks apart
mov $0x30,%al
out %al,$0x43
mov $0xff,%al
out %al,$0x40
out %al,$0x40
1: call latch                   # the counter keeps its old value until its next tick
cmp $0xff00,%ax
jb 1b
mov %ax,%bx
1: call latch
mov %bx,%cx
sub %ax,%cx
cmp $256,%cx
jb 1b
mov $1,%ax
cmp $300,%cx
jb 1f
mov %cx,%ax
1: call hex

# memory: page map, EMS, BIOS lock, wrap at 1 MB
mov $0xc000,%ax
mov %ax,%es
xor %bx,%bx
1: mov %bl,%al                 # window 1 gets page 0 to 15, each with its number
mov $0x261,%dx
out %al,%dx
mov %bx,%es:0x4002
mov %bx,%es:0x7ffe
inc %bx
cmp $16,%bx
jne 1b
mov $0xff,%al
out %al,%dx
movw $0x5a01,%es:0x4002
movw $0x5a03,%es:0xc002
mov $3,%al                      # pages 3, 9, 15 in windows 0, 2, 3
mov $0x260,%dx
out %al,%dx
mov $9,%al
mov $0x262,%dx
out %al,%dx
mov $15,%al
inc %dx
out %al,%dx
mov %es:2,%ax
call hex
mov %es:0x4002,%ax
call hex
mov %es:0xbffe,%ax
call hex
mov %es:0xc002,%ax
call hex
mov $0xff,%al
out %al,%dx
mov %es:0xc002,%ax
call hex
EMS_PAGE
out %ax,$0x8e
in $0x8e,%ax
call hex
mov $0xe000,%ax
mov %ax,%es
mov %es:0x4002,%ax              # EMS page 9 again, through the page map
call hex
mov $20,%ax
out %ax,$0x8e
mov $1,%ax
out %ax,$0x8f
in $0x8f,%ax
call hex
mov $0xf800,%ax
mov %ax,%es
mov %es:0,%ax
movw $0x1234,%es:0
sub %es:0,%ax
call hex
mov $0xffff,%ax
mov %ax,%es
movw $0x4321,0
mov %es:0x10,%ax
call hex

# VGA registers read back
mov $0x3d4,%dx
mov $0x5a0f,%ax
out %ax,%dx
in %dx,%ax
call hex
mov $0x3c8,%dx
mov $77,%al
out %al,%dx
inc %dx
mov $11,%al
out %al,%dx
mov $22,%al
out %al,%dx
mov $33,%al
out %al,%dx
mov $0x3c7,%dx
mov $77,%al
out %al,%dx
mov $0x3c9,%dx
in %dx,%al
mov %al,%bl
in %dx,%al
mov %al,%ah
mov %bl,%al
call hex
in %dx,%al
mov $0,%ah
call hex
mov $0x3cb,%dx
mov $0x41,%ax
out %ax,%dx
in %dx,%al
in %dx,%al
in %dx,%al
in %dx,%al
mov $0,%ah
call hex
mov $0x3da,%dx
in %dx,%al
mov $0x3c0,%dx
mov $0x13,%al
out %al,%dx
mov $7,%al
out %al,%dx
inc %dx
in %dx,%al
mov $0,%ah
call hex
mov $0x201,%dx
in %dx,%ax
call hex

# mouse: reset, answers FA AA 00; turn on, FA
mov $0x60,%al
out %al,$0x64
mov $0x00,%al
out %al,$0x60
mov $0xff,%al
call mouse
call byte
call byte
call byte
mov $0xf4,%al
call mouse
call byte
# keys and mouse by interrupt: the first 20 bytes of each
mov $0x60,%al
out %al,$0x64
mov $0x03,%al
out %al,$0x60
mov $0x500,%di
mov $0xf9,%al
out %al,$0x21
mov $0xef,%al
out %al,$0xa1
movw $0x600,0x510
movw $0x680,0x512
sti
mov $'>',%al
call char
1: hlt
cmpw $0x60a,0x510
jb 1b
cmpw $0x686,0x512
jb 1b
cli
mov $0x600,%si
mov $5,%cx
1: lodsw
call hex
loop 1b
mov $0x680,%si
mov $3,%cx
1: lodsw
call hex
loop 1b

# SD card: start it, write a block, read it and the one after it
mov $0x302,%dx
xor %al,%al
out %al,%dx
mov $0x300,%dx
mov $12,%cx
mov $0xff,%al
1: out %al,%dx
loop 1b
mov $1,%al
mov $0x302,%dx
out %al,%dx
mov $(cmd0-start),%si
call command
mov $(cmd8-start),%si
call command
call answer
call answer
call answer
call answer
2: mov $(cmd55-start),%si
call command
mov $(acmd41-start),%si
call command
or %al,%al
jnz 2b
mov $(cmd58-start),%si
call command
call answer
mov $0,%ah
call hex
mov $3,%al                      # full speed
mov $0x302,%dx
out %al,%dx
mov $(cmd24-start),%si
call command
mov $0x300,%dx
mov $0xfeff,%ax
out %ax,%dx
mov $0x1000,%ax
mov %ax,%es
xor %di,%di
mov $256,%cx
mov $0x1357,%ax
1: stosw
out %ax,%dx
imul $25173,%ax,%ax
add $13849,%ax
loop 1b
mov $0xffff,%ax
out %ax,%dx
call answer
and $0x1f,%ax
call hex
1: call answer
cmp $0xff,%al
jne 1b
mov $(cmd17-start),%si
call command
1: call answer
cmp $0xfe,%al
jne 1b
mov $7,%al
mov $0x302,%dx
out %al,%dx
mov $0x300,%dx
mov $0xffff,%ax
out %ax,%dx
mov $0x1200,%ax
mov %ax,%es
xor %di,%di
mov $256,%cx
rep insw
xor %si,%si
xor %di,%di
mov $0x1000,%ax
mov %ax,%ds
mov $256,%cx
repe cmpsw
mov %cx,%ax
jne 1f
mov $0x600d,%ax
1: call hex
xor %ax,%ax
mov $0x302,%dx
out %al,%dx
in %dx,%al
mov $0,%ah
call hex

# sound: 1000 Hz from the speaker for 20 ms, then two Covox levels
mov $0xb6,%al
out %al,$0x43
mov $(1193&255),%al
out %al,$0x42
mov $(1193>>8),%al
out %al,$0x42
mov $3,%al
out %al,$0x61
in $0x61,%al
mov $0,%ah
call hex
mov $'S',%al
call char
mov $20,%cx
1: call ms
loop 1b
xor %al,%al
out %al,$0x61
mov $0x378,%dx
mov $0xc040,%ax
out %ax,%dx
mov $5,%cx
1: call ms
loop 1b
mov $0x90,%al
out %al,%dx
mov $'E',%al
call char
mov $5,%cx
1: call ms
loop 1b

# OPL3: find it as programs find an AdLib, with timer 1 and a wait of 100 reads
mov $0x80,%al
mov $0x378,%dx
out %al,%dx
mov $0x388,%dx
mov $(find-start),%si
mov $3,%cx
call opl
in %dx,%al
mov $0,%ah
call hex
mov $1,%cx
call opl
mov $100,%cx
1: in %dx,%al
loop 1b
mov $0,%ah
call hex
# then a note of 440 Hz for 40 ms, with the registers written without a wait
mov $((note_end-note)/2),%cx
call opl
mov $40,%cx
1: call ms
loop 1b
mov $'!',%al
call char
# the PC resets itself, and this program starts again
mov $0xfe,%al
out %al,$0x64
9: hlt
jmp 9b

opl: cs lodsb                   # CX pairs of register and value
out %al,%dx
inc %dx
cs lodsb
out %al,%dx
dec %dx
loop opl
ret
ms: push %ax                    # one millisecond, with timer 0
push %bx
mov $0x30,%al
out %al,$0x43
mov $0xff,%al
out %al,$0x40
out %al,$0x40
1: call latch                   # the counter keeps its old value until its next tick
cmp $0xff00,%ax
jb 1b
1: call latch
cmp $(0xffff-1193),%ax
ja 1b
pop %bx
pop %ax
ret
latch: xor %al,%al
out %al,$0x43
in $0x40,%al
mov %al,%ah
in $0x40,%al
xchg %al,%ah
ret
mouse: push %ax
mov $0xd4,%al
out %al,$0x64
pop %ax
out %al,$0x60
ret
byte: in $0x64,%al
test $1,%al
jz byte
in $0x60,%al
mov $0,%ah
jmp hex
answer: mov $0x300,%dx
mov $0xff,%al
out %al,%dx
in %dx,%al
ret
command: mov $0x300,%dx
mov $0xff,%al
out %al,%dx
mov $6,%cx
1: cs lodsb
out %al,%dx
loop 1b
1: call answer
test $0x80,%al
jnz 1b
ret
hex: push %cx
mov $4,%cx
1: rol $4,%ax
push %ax
and $15,%al
cmp $10,%al
jb 2f
add $7,%al
2: add $48,%al
call char
pop %ax
loop 1b
mov $32,%al
call char
pop %cx
ret
char: push %dx
mov $0xe9,%dx
out %al,%dx
pop %dx
ret
irq0: push %ax
incw 0x500
mov $0x20,%al
out %al,$0x20
pop %ax
iret
irq8: push %ax
incw 0x504
mov $0x20,%al
out %al,$0xa0
out %al,$0x20
pop %ax
iret
irq1: push %ax
push %bx
in $0x60,%al
mov 0x510,%bx
mov %al,(%bx)
incw 0x510
mov $0x20,%al
out %al,$0x20
pop %bx
pop %ax
iret
irq12: push %ax
push %bx
in $0x60,%al
mov 0x512,%bx
mov %al,(%bx)
incw 0x512
mov $0x20,%al
out %al,$0xa0
out %al,$0x20
pop %bx
pop %ax
iret
find: .byte 4,0x60, 4,0x80, 2,0xff
.byte 4,0x21
note: .byte 4,0x60, 4,0x80, 0x20,0x21, 0x23,0x21, 0x40,0x3f, 0x43,0, 0x60,0xf0, 0x63,0xf0
.byte 0x80,0x0f, 0x83,0x0f, 0xc0,1, 0xa0,0x44, 0xb0,0x32
note_end:
cmd0: .byte 0x40,0,0,0,0,0x95
cmd8: .byte 0x48,0,0,1,0xaa,0x87
cmd55: .byte 0x77,0,0,0,0,1
acmd41: .byte 0x69,0x40,0,0,0,1
cmd58: .byte 0x7a,0,0,0,0,1
cmd24: .byte 0x58,0,0,0,5,1
cmd17: .byte 0x51,0,0,0,5,1
'''


def devices_job(board):
    m = MODES['text80']
    tables = 'tables: ' + data([m[0]] + sum(map(hexes, m[1:5]), []) + dac())
    p = image('devices ' + board, DEVICES.replace('EMS_PAGE', f'mov ${ems_page(board)},%ax') + tables)
    # A goes down and up, then the E0 key Up, and Shift with 1. The mouse moves 5, -3 with a button.
    script = '200 key 1c\n+5 key e075\n+5 down 12\n+5 key 16\n+5 up 12\n+20 mouse 5 -3 1\n+20 mouse -2 0 0\n'
    d = folder(board, 'devices')
    c = job(board, 'devices', p, [f'sd={d}/card.img', f'wav={d}/sound.wav', 'ms=%d' % (900 if 'hdmi' in board else 520)], script)
    with open(d + '/card.img', 'wb') as f:
        f.write(bytes(1 << 20))
    return c


def ems_page(board):
    """The SRAM page with EMS pages 8 to 11."""
    return 34 if board[:3] == 'ks3' else 16


def devices(board):
    page = ems_page(board)
    d = folder(board, 'devices')
    with open(d + '/log') as f:
        log = f.read()
    out = re.sub(r'(?m)^\[.*\n|^bios.*\n|^end at.*\n|^next.*\n', '', log).split('!')
    got = out[0].replace('>', ' ').split()
    want = ['0064', 'FAFE', '0001',                             # 100 ticks in 100 ms, the masks, mode 0
            # EMS windows 0 to 3, window 3 off, the page map, EMS through it, 8Fh, the lock, the wrap
            '0003', '5A01', '0009', '000F', '5A03', '%04X' % page, '0009', '0015', '0000', '4321',
            '5A0F', '160B', '0021', '0038', '0007', 'FFFF',     # VGA, and a port with nothing
            '00FA', '00AA', '0000', '00FA',                     # the mouse answers
            '9E1E', '48E0', 'C8E0', '022A', 'AA82',             # keys
            '0509', '1803', '00FE',                             # mouse
            '00C0', '0005', '600D', '0000',          # SD card
            '0003', 'SE0000', '00C0']            # sound, and the OPL3's status before and after its timer
    if got != want:
        return f'got {got}, expected {want}'
    if not out[1:] or out[1][:5] not in ('0063 ', '0064 ', '0065 '):
        return f'no start after the reset: {out[1:]}'
    with open(d + '/card.img', 'rb') as f:
        b = f.read()
    x, block = 0x1357, b''
    for _ in range(256):
        block += struct.pack('<H', x)
        x = x * 25173 + 13849 & 0xffff
    if b != bytes(5 * 512) + block + bytes(len(b) - 6 * 512):
        return 'wrong data on the SD card'
    with wave.open(d + '/sound.wav') as f:
        sound = list(struct.iter_unpack('<hh', f.readframes(f.getnframes())))
    beeps = sum(a[0] == 0 and b == (4096, 4096) for a, b in zip(sound, sound[1:]))
    if not 19 <= beeps <= 22:
        return f'{beeps} periods of sound in 20 ms, expected 20'
    if sound.count((-4096, 4096)) < 230 or sound.count((1024, 1024)) < 230:
        return 'wrong Covox levels'
    # The note is what comes after the last Covox level.
    last = max(i for i, v in enumerate(sound) if v == (1024, 1024))
    note = [v[0] for v in sound[last + 480:last + 1920]]    # 30 ms
    turns = sum(a < 0 <= b for a, b in zip(note, note[1:]))
    if not 12 <= turns <= 14 or max(note) < 1000 or min(note) > -1000:
        return f'OPL3: {turns} periods in 30 ms, expected 13; levels {min(note)} to {max(note)}'
    return ''


def main():
    tests = [(b, n) for b in BOARDS for n in ['devices'] + list(MODES)]
    jobs = [devices_job(b) if n == 'devices' else picture_job(b, n) for b, n in tests]
    build = ' && '.join(f'"$SIM"/pc_build.sh "$BIN"/{b} {b[:3]}' + ' STORE=1' * ('hdmi' in b) for b in BOARDS)
    failed = subprocess.run([SPLIT, WORK, build], input='\n'.join(jobs) + '\n', text=True).returncode
    if failed:
        print('some jobs did not run to their end')
    for b, n in tests:
        try:
            with open(folder(b, n) + '/result') as f:
                r = f.read().strip() or 'no result'
        except FileNotFoundError:
            r = 'no result'
        print(f'{b} {n}: {r}')
        failed += r != 'right'
    print('failed' if failed else 'all right')
    sys.exit(failed > 0)



if CHECK:
    print((devices(CHECK[0]) if CHECK[1] == 'devices' else picture(*CHECK)) or 'right')
else:
    main()
