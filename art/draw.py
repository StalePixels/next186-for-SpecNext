#!/usr/bin/env python3
"""Next186 card: a no-brand multimedia PC of about 1990. Writes card.png beside this file."""
import math, os
from PIL import Image
W, H = 258, 108
L = (0, 36, 72, 109, 145, 182, 218, 255)
B4 = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
im = Image.new('RGB', (W, H)); px = im.load()

def c(s): return tuple(L[int(k)] for k in s)          # '665' = levels 6,6,5
def p(x, y, s):
    if 0 <= x < W and 0 <= y < H: px[x, y] = c(s)
def r(x0, y0, x1, y1, s):                              # inclusive corners
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1): p(x, y, s)
def h(x0, x1, y, s): r(x0, y, x1, y, s)
def v(x, y0, y1, s): r(x, y0, x, y1, s)
def th(x, y): return (B4[y & 3][x & 3] + .5) / 16
def mix(x, y, a, b, t): p(x, y, b if t > th(x, y) else a)
def grad(x, y, stops, t):                              # ordered dither along a list of colours
    t = max(0, min(.9999, t)) * (len(stops) - 1); i = int(t)
    mix(x, y, stops[i], stops[i + 1], t - i)
def art(x, y, rows, key):
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch in key: p(x + i, y + j, key[ch])

# beige: shine, light, face, shade, dark, line, deep
S, A, F, D, K, N, X = '777', '776', '665', '554', '443', '332', '221'

def room():
    r(0, 0, W - 1, 81, '113'); r(0, 82, W - 1, H - 1, '002')

def shadow():
    for y in range(82, 95):
        for x in range(W):
            t = 0
            for cx, rx, cy, ry in ((132, 92, 90, 5.5), (33, 21, 90, 4.5), (229, 21, 90, 4.5)):
                d = math.hypot((x - cx) / rx, (y - cy) / ry)
                t = max(t, (1.25 - d) * 1.6)
            if t > th(x, y): p(x, y, '000')

# ---------------------------------------------------------------- the picture on the screen
SX, SY, SW, SH = 95, 10, 68, 42
def picture():
    def q(x, y, s):
        if 0 <= x < SW and 0 <= y < SH: p(SX + x, SY + y, s)
    hor = 28
    sky = ['026', '037', '147', '257', '467', '676', '764', '753']
    for y in range(hor):
        for x in range(SW): grad(SX + x, SY + y, sky, y / (hor - 1))
    # sun, low on the left
    for y in range(hor):
        for x in range(SW):
            d = math.hypot(x - 13, y - 21)
            if d < 5.4: q(x, y, '777' if d < 3.6 else '774')
            elif d < 8.5 and (8.5 - d) / 4 > th(x, y): q(x, y, '775')
    # clouds
    for cx, cy, w in ((9, 6, 7), (27, 13, 5), (62, 5, 5)):
        for x in range(-w, w + 1):
            t = int(2.6 * math.sqrt(max(0, 1 - (x / w) ** 2)) + (x % 3 == 0) * .6)
            for y in range(-t, 1): q(cx + x, cy + y, '777')
            q(cx + x, cy + 1, '567')
    # mountains with snow; light comes from the left
    def ridge(peaks, lit, dark, snow):
        for x in range(SW):
            top, own = 99, None
            for mx, my, sl in peaks:
                t = my + abs(x - mx) * sl + ((x * 7) % 5 == 0) * .8
                if t < top: top, own = t, (mx, my)
            for y in range(int(round(top)), hor):
                left = x <= own[0] + ((y * 3) % 4 - 1) * .7
                if snow and y < own[1] + 4 + (x * 5 % 3): q(x, y, '777' if left else '457')
                else: q(x, y, lit if left else dark)
    ridge(((27, 17, .75), (62, 12, .7), (45, 19, .8)), '436', '214', True)
    ridge(((1, 24, .4), (36, 24, .35), (67, 22, .4)), '052', '031', False)
    # lake
    for y in range(hor, SH):
        for x in range(SW): grad(SX + x, SY + y, ['467', '257', '036', '025', '013'], (y - hor) / (SH - hor))
    for y in range(hor, SH):
        w = 5 - (y - hor) * .25
        for x in range(SW):
            if abs(x - 13 + ((y * 5) % 3 - 1)) < w and (y + (x > 13)) % 2: q(x, y, '775' if y % 3 else '764')
    for y, a, b in ((31, 28, 35), (33, 46, 55), (35, 30, 33), (30, 57, 63), (36, 38, 47)): 
        for x in range(a, b): q(x, y, '577')
    # hot-air balloon
    cx, cy, R = 44, 12, 11.4
    st = ('700', '750', '770', '060', '047', '405')
    dk = ('400', '620', '640', '030', '024', '304')
    for y in range(-12, 19):
        rr = math.sqrt(max(0, R * R - y * y)) if y < 4 else max(0, 10.9 - (y - 4) * .78)
        if y > 13: break
        if rr < .6: continue
        for x in range(-12, 13):
            if abs(x) > rr: continue
            u = math.asin(max(-1, min(1, x / (rr + .2)))) / math.pi + .5
            i = min(5, int((u * .5 + (x / (rr + .2) + 1) * .25) * 6))
            q(cx + x, cy + y, dk[i] if x > rr * .8 else st[i])
    for x, y in ((-5, -7), (-6, -6), (-6, -5), (-5, -6), (-7, -4)): q(cx + x, cy + y, '777')
    for y in range(14, 17): q(cx - 2, cy + y, '321'); q(cx + 2, cy + y, '321')
    for y in range(17, 20):
        for x in range(-2, 3): q(cx + x, cy + y, '631' if y == 17 else ('420' if (x + y) & 1 else '531'))
    # near bank and pines
    for x in range(SW):
        t = SH - 3 - int(2.2 * abs(math.sin(x * .09 + 1.3)))
        for y in range(t, SH): q(x, y, '270' if y == t else ('050' if (x + y) % 3 else '030'))
    for tx, ty, n in ((62, 24, 15), (55, 30, 9), (3, 29, 10)):
        for y in range(n):
            w = (y % 4) * .8 + y * .22
            for x in range(-5, 6):
                if abs(x) <= w: q(tx + x, ty + y, '041' if x < 0 else '020')
        for y in range(n, n + 2): q(tx, ty + y, '310')

def monitor():
    x0, x1, y0, y1 = 82, 175, 2, 61
    # swivel foot
    for i, y in enumerate(range(61, 66)):
        h(104 - i, 153 + i, y, [N, K, D, F, K][i])
    h(100, 157, 66, X)
    # housing
    r(x0, y0, x1, y1, F)
    h(x0 + 1, x1 - 1, y0, S); r(x0 + 1, y0 + 1, x1 - 1, y0 + 2, A)
    v(x0, y0 + 1, y1 - 1, A); v(x0 + 1, y0 + 1, y1 - 2, A)
    v(x1, y0 + 1, y1 - 1, K); v(x1 - 1, y0 + 2, y1 - 1, D)
    h(x0 + 1, x1 - 1, y1, N); h(x0 + 1, x1 - 1, y1 - 1, D)
    for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)): p(x, y, '113')
    # recess round the tube
    a, b, t, u = SX - 5, SX + SW + 4, SY - 5, SY + SH + 4
    for i in range(5):                                 # four steps of plastic, then the black edge of the tube
        h(a + i, b - i, t + i, (K, N, N, X, '111')[i]); h(a + i, b - i, u - i, (S, A, D, K, '111')[i])
        v(a + i, t + i, u - i, (K, N, N, X, '111')[i]); v(b - i, t + i, u - i, (A, D, K, N, '111')[i])
    picture()
    # round tube corners
    for dx, dy in ((0, 0), (1, 0), (2, 0), (0, 1), (0, 2)):
        for fx in (0, 1):
            for fy in (0, 1):
                p(SX + (SW - 1 - dx if fx else dx), SY + (SH - 1 - dy if fy else dy), '111')
    # controls below the tube
    y = y1 - 3
    for x in range(88, 100, 3): r(x, y, x + 1, y + 1, K); p(x, y, N)
    r(158, y - 1, 167, y + 1, D); h(158, 167, y - 1, A); h(158, 167, y + 1, N); v(167, y, y + 1, N)
    r(153, y, 154, y + 1, '070'); p(153, y, '575')

DIG = {'3': '###..#.##..####', '2': '###..#####..###', '5': '####..###..####', '4': '#.##.####..#..#',
       '0': '####.##.##.####', '6': '####..####.####'}
def seven(x, y, segs):                                 # a 6 x 10 seven-segment digit
    on, off = '710', '200'
    s = {'a': (1, 0, 4, 0), 'g': (1, 5, 4, 5), 'd': (1, 10, 4, 10), 'f': (0, 1, 0, 4), 'b': (5, 1, 5, 4),
         'e': (0, 6, 0, 9), 'c': (5, 6, 5, 9)}
    for k, (a, b, e, f) in s.items(): r(x + a, y + b, x + e, y + f, on if k in segs else off)

def case():
    x0, x1, y0, y1 = 52, 206, 69, 92
    # top
    for y in range(62, y0):
        i = y0 - y
        for x in range(x0 + i, x1 - i + 1):
            p(x, y, F if y < 66 else A)
        p(x0 + i, y, A); p(x1 - i, y, D)
    # front
    r(x0, y0, x1, y1, F); h(x0, x1, y0, S); v(x0, y0, y1, A); v(x1, y0 + 1, y1, K); v(x1 - 1, y0 + 1, y1, D)
    h(x0 + 1, x1 - 1, y1 - 1, D); h(x0, x1, y1, N)
    for x in range(x0 + 6, x1 - 5, 2): p(x, y1 - 1, X)
    r(x0 + 6, y1 + 1, x0 + 15, y1 + 1, '111'); r(x1 - 15, y1 + 1, x1 - 6, y1 + 1, '111')
    # dark control panel
    a, b, t, u = 57, 101, 72, 88
    r(a, t, b, u, '112'); h(a, b, t, K); v(a, t, u, K); h(a, b, u, S); v(b, t, u, A)
    r(a + 3, t + 2, a + 19, t + 14, '000')
    seven(a + 5, t + 3, 'abgcd'); seven(a + 13, t + 3, 'abgcd')
    for i, s in enumerate(('070', '760', '700')):      # power, turbo, disk
        yy = t + 3 + i * 4
        r(a + 22, yy, a + 23, yy + 1, s)
    # turbo button (pressed, with legend) and reset
    r(a + 27, t + 3, a + 40, t + 8, F); h(a + 27, a + 40, t + 3, S); h(a + 27, a + 40, t + 8, K); v(a + 40, t + 4, t + 8, K)
    r(a + 27, t + 11, a + 32, t + 13, D); h(a + 27, a + 32, t + 11, A); h(a + 27, a + 32, t + 13, K)
    r(a + 35, t + 11, a + 40, t + 13, D); h(a + 35, a + 40, t + 11, A); h(a + 35, a + 40, t + 13, K)
    # 5.25 inch drive
    a, b, t, u = 105, 158, 72, 88
    r(a, t, b, u, D); h(a, b, t, N); v(a, t, u, N); h(a, b, u, S); v(b, t, u, A)
    r(a + 1, t + 1, b - 1, u - 1, F); h(a + 1, b - 1, t + 1, A)
    r(a + 3, t + 6, b - 3, t + 8, '000'); h(a + 3, b - 3, t + 9, A); h(a + 3, b - 3, t + 5, K)
    r(a + 20, t + 3, a + 33, t + 11, D); r(a + 20, t + 6, a + 33, t + 8, X)
    r(a + 24, t + 3, a + 29, t + 12, F); v(a + 24, t + 3, t + 12, S); h(a + 24, a + 29, t + 3, S)
    v(a + 30, t + 4, t + 12, N); h(a + 24, a + 30, t + 13, N)
    r(a + 4, t + 12, a + 7, t + 13, '700'); p(a + 4, t + 12, '755')
    # 3.5 inch drive
    a, b, t, u = 163, 200, 74, 87
    r(a, t, b, u, F); h(a, b, t, N); v(a, t, u, N); h(a, b, u, S); v(b, t, u, A); h(a + 1, b - 1, t + 1, A)
    r(a + 3, t + 4, b - 3, t + 5, '000'); h(a + 3, b - 3, t + 6, A)
    r(a + 12, t + 3, b - 12, t + 6, X); h(a + 12, b - 12, t + 7, A)
    r(b - 11, t + 9, b - 4, t + 11, D); h(b - 11, b - 4, t + 9, S); h(b - 11, b - 4, t + 12, N); v(b - 3, t + 9, t + 12, N)
    r(a + 4, t + 10, a + 6, t + 11, '070'); p(a + 4, t + 10, '575')

def speaker(x0, lamp):
    x1, y0, y1 = x0 + 27, 49, 92
    for i, y in enumerate(range(y0 - 3, y0)): h(x0 + 3 - i, x1 - 3 + i, y, A if i else F)
    r(x0, y0, x1, y1, F); h(x0, x1, y0, S); v(x0, y0, y1, A); v(x1, y0 + 1, y1, K); v(x1 - 1, y0 + 1, y1, D)
    h(x0 + 1, x1 - 1, y1 - 1, D); h(x0, x1, y1, N)
    a, b, t, u = x0 + 3, x1 - 3, y0 + 3, y1 - 8
    r(a, t, b, u, '222'); h(a, b, t, X); v(a, t, u, X)
    def cone(cx, cy, R):
        for y in range(t + 1, u):
            for x in range(a + 1, b):
                d = math.hypot(x - cx, y - cy)
                if d > R: continue
                g = ((x - cx) + (y - cy)) / (1.42 * d + .01)      # -1 faces the light, 1 is away from it
                if d > R - 1.1: s = '444' if g > .3 else '333' if g > -.5 else '111'
                elif d > R * .4: s = '333' if g > .75 else '222' if g > .1 else '111'
                else: s = '555' if g < -.2 and d > .5 else '333' if g > .5 else '444'
                p(x, y, s)
    m = (a + b) / 2
    cone(m, u - 10, 8.7); cone(m, t + 6, 4.3)
    if lamp:
        r(x0 + 4, y1 - 5, x0 + 5, y1 - 4, '070')
        for kx in (x0 + 12, x0 + 19):
            r(kx, y1 - 6, kx + 3, y1 - 3, D); h(kx, kx + 3, y1 - 6, S); h(kx, kx + 3, y1 - 3, N); p(kx + 1, y1 - 5, X)
    else:
        r(x0 + 9, y1 - 5, x0 + 18, y1 - 4, K)

room(); shadow(); case(); monitor(); speaker(17, False); speaker(213, True)
im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'card.png'))
