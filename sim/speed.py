#!/usr/bin/env python3
# Next186 for SpecNext: speed of the CPU on cpu_mem.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   speed.py <work-folder> build     assembles the programs, builds the bench for each cache size
#   speed.py <work-folder> size      each board with each cache size, display off and on
#   speed.py <work-folder> load      a growing display load, in % of the SRAM port's time
#
# "size" and "load" use the last build, and take the start of a board's name to do that board only.
#
# The figures are clocks for each instruction, or for each word or byte in the copies and
# fills. "none" is a memory with no waits. Needs Verilator on the path, and clang.
import math, os, random, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

import asm, progs

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.abspath(sys.argv[1])
# clk in ps, SRAM clocks for each bus clock, SRAM clocks for a read and for a write
BOARDS = {
    'KS1 50/100': (20000, 2, 3, 4),
    'KS1 60/120': (16667, 2, 4, 5),
    'KS2 80/80': (12500, 1, 3, 4),
    'KS2 75/150': (13333, 2, 5, 5),
    'KS2 80/160': (12500, 2, 5, 6),
    'KS3 100/100': (10000, 1, 3, 4),
}

P = {}
P['copyw'] = '''mov $4,%dx
1: xor %si,%si
xor %di,%di
mov $8192,%cx
rep movsw
dec %dx
jnz 1b
'''
P['copyb'] = '''mov $2,%dx
1: xor %si,%si
xor %di,%di
mov $16384,%cx
rep movsb
dec %dx
jnz 1b
'''
P['fillw'] = '''mov $4,%dx
1: xor %di,%di
mov $0x1234,%ax
mov $8192,%cx
rep stosw
dec %dx
jnz 1b
'''
P['fillb'] = '''mov $2,%dx
1: xor %di,%di
mov $0x5a,%al
mov $16384,%cx
rep stosb
dec %dx
jnz 1b
'''
P['movloop'] = '''mov $3,%dx
1: xor %si,%si
xor %di,%di
mov $4096,%cx
2: mov (%si),%ax
add $2,%si
mov %ax,%es:(%di)
add $2,%di
loop 2b
dec %dx
jnz 1b
'''
P['arith'] = '''mov $5000,%cx
mov $7,%bx
mov $1,%ax
1: add %bx,%ax
adc $3,%dx
xor %ax,%si
shl $3,%si
mov %ax,%di
and $0xff,%di
sub %di,%bx
imul $13,%bx,%bx
or $1,%bx
inc %bp
loop 1b
mov %ax,0
mov %dx,2
mov %si,4
mov %bx,6
'''
P['calls'] = '''mov $3000,%cx
1: push %cx
push %ax
call 5f
add $2,%sp
pop %cx
loop 1b
mov %ax,0
jmp 9f
5: push %bp
mov %sp,%bp
push %si
mov 4(%bp),%si
add $3,%si
push %si
call 6f
pop %si
pop %si
pop %bp
ret
6: push %bp
mov %sp,%bp
mov 4(%bp),%ax
shl %ax
add $5,%ax
pop %bp
ret
9:
'''
P['branch'] = '''mov $1,%bp
xor %si,%si
1: mov %bp,%ax
2: cmp $1,%ax
je 4f
inc %si
test $1,%al
jnz 3f
shr %ax
jmp 2b
3: mov %ax,%bx
shl %ax
jc 4f
add %bx,%ax
jc 4f
inc %ax
jmp 2b
4: inc %bp
cmp $300,%bp
jne 1b
mov %si,0
'''
P['sieve'] = '''mov $3,%bp
0: push %ds
pop %es
xor %di,%di
mov $4096,%cx
mov $0x0101,%ax
rep stosw
xor %dx,%dx
xor %si,%si
1: cmpb $0,(%si)
je 3f
mov %si,%ax
add %si,%ax
add $3,%ax
mov %si,%bx
add %ax,%bx
2: cmp $8192,%bx
jae 4f
movb $0,(%bx)
add %ax,%bx
jmp 2b
4: inc %dx
3: inc %si
cmp $8192,%si
jb 1b
mov %dx,0xa000
dec %bp
jnz 0b
'''
P['sort'] = '''mov $1200,%cx
xor %bx,%bx
mov $1,%ax
1: imul $0x6255,%ax,%ax
add $0x3619,%ax
mov %ax,(%bx)
add $2,%bx
loop 1b
mov $2048,%dx
2: shr %dx
jz 9f
cmp $1,%dx
je 9f
3: mov %dx,%si
4: cmp $2400,%si
jae 2b
mov (%si),%ax
mov %si,%di
5: mov %di,%bx
sub %dx,%bx
jc 6f
cmp %ax,(%bx)
jbe 6f
mov (%bx),%cx
mov %cx,(%di)
mov %bx,%di
jmp 5b
6: mov %ax,(%di)
add $2,%si
jmp 4b
9:
'''
P['text'] = '''mov $1,%ax
xor %di,%di
mov $12288,%cx
1: imul $0x6255,%ax,%ax
add $0x3619,%ax
mov %ah,%bl
and $15,%bl
add $97,%bl
cmp $108,%bl
jb 2f
mov $32,%bl
2: mov %bl,(%di)
inc %di
loop 1b
push %ds
pop %es
mov $0x4000,%di
mov $1024,%cx
xor %ax,%ax
rep stosw
xor %si,%si
mov $12288,%cx
xor %dx,%dx
3: lodsb
cmp $32,%al
je 4f
xor %ah,%ah
rol $5,%dx
xor %ax,%dx
loop 3b
jmp 9f
4: mov %dx,%bx
and $1023,%bx
shl %bx
incw 0x4000(%bx)
xor %dx,%dx
loop 3b
9:
'''


def mix(seed, nf, iters, span):
    """Many small functions, called in an order that favours a few. It stands for a large
    program, which does not fit in a small cache."""
    r=random.Random(seed); o=[]
    o.append(f'mov ${iters},%cx\nmov $0x1357,%ax\n1: push %cx\n')
    # the main loop calls through a table in data, in an order that favours a few functions
    order=[min(int(r.expovariate(1/ (nf/5))),nf-1) for _ in range(64)]
    for f in order: o.append(f'call f{f}\n')
    o.append('pop %cx\ndec %cx\njz 2f\njmp 1b\n2: mov %ax,0xfff0\njmp fin\n')
    R=['%ax','%bx','%cx','%dx','%si','%di']; B=['%al','%bl','%cl','%dl','%ah','%bh']
    lab=0
    for f in range(nf):
        base=r.randrange(0,span-256)&~1
        o.append(f'f{f}: push %bp\nmov %sp,%bp\nsub $8,%sp\npush %si\nmov ${base},%si\nmov $4,%cx\n')
        loop=r.random()<.35
        if loop: o.append('7:\n')
        for _ in range(r.randrange(8,26)):
            k=r.random(); a,b=r.choice(R[:4]),r.choice(R)
            if loop and a=='%cx': a='%ax'
            g=r.randrange(0,span)&~1
            if k<.16: o.append(f'mov {2*r.randrange(0,60)}(%si),{a}\n')
            elif k<.24: o.append(f'mov {g},{a}\n')
            elif k<.32: o.append(f'mov {a},{2*r.randrange(0,60)}(%si)\n')
            elif k<.38: o.append(f'mov {a},-{2*r.randrange(1,5)}(%bp)\n')
            elif k<.46: o.append(f'mov -{2*r.randrange(1,5)}(%bp),{a}\n')
            elif k<.50: o.append(f'add {b},{2*r.randrange(0,60)}(%si)\n')
            elif k<.72: o.append(f'{r.choice(["add","sub","xor","and","or","adc","mov"])} {b},{a}\n')
            elif k<.80: o.append(f'{r.choice(["add","sub","cmp","xor"])} ${r.randrange(0,65536)},{a}\n')
            elif k<.84: o.append(f'shl {a}\n')
            else:
                lab+=1; o.append(f'cmp {b},{a}\n{r.choice(["jb","jae","je","jne","js"])} l{lab}\nadd $3,{a}\nxor {b},{a}\nmov {a},{g}\nl{lab}:\n')
        if loop: o.append('dec %cx\njz 8f\njmp 7b\n8:\n')
        o.append('pop %si\nmov %bp,%sp\npop %bp\nret\n')
    o.append('fin:\n'); return ''.join(o)


P['app4k']=mix(1,56,20,3000)
P['app12k']=mix(2,170,20,8000)
P['app30k']=mix(3,300,20,20000)


UNITS = {'copyw': 32768, 'copyb': 32768, 'fillw': 32768, 'fillb': 32768}


def build(size):
    subprocess.run([os.path.join(HERE, 'build.sh'), os.path.join(WORK, f'c{size}'), f'CACHE={size}'], check=True, timeout=300)


def run(job):
    size, board, opts, name = job
    clk, ratio, rd, wr = BOARDS[board]
    r = subprocess.run([os.path.join(WORK, f'c{size}', 'tb'), os.path.join(WORK, 'speed', name + '.bin'),
                        f'clk={clk}', f'ratio={ratio}', f'rd={rd}', f'wr={wr}'] + opts,
                       capture_output=True, text=True, timeout=100).stdout
    m = re.search(r'ok clocks (\d+) ideal (\d+) ins (\d+)', r)
    if not m:
        sys.exit(f'{job}: {r}')
    n = UNITS.get(name, int(m[3]))
    return int(m[1]) / n, int(m[2]) / n


def table(rows):
    """rows: (label, size, board, options). Prints clocks, and the time against no waits."""
    jobs = [(s, b, o, n) for _, s, b, o in rows for n in P]
    with ThreadPoolExecutor(8) as ex:
        res = list(ex.map(run, jobs))
    print(f'| {"set-up":32s} | ' + ' | '.join(f'{n:>7s}' for n in P) + ' | x none |')
    print('|---|' + '---|' * (len(P) + 1))
    print(f'| {"none":32s} | ' + ' | '.join(f'{res[i][1]:7.2f}' for i in range(len(P))) + ' |   1.00 |')
    for i, row in enumerate(rows):
        r = res[i * len(P):(i + 1) * len(P)]
        g = math.exp(sum(math.log(a / b) for a, b in r) / len(r))
        print(f'| {row[0]:32s} | ' + ' | '.join(f'{a:7.2f}' for a, _ in r) + f' | {g:6.2f} |', flush=True)


def main():
    sizes = [11, 12, 13, 14, 15]
    if sys.argv[2] == 'build':
        for n, s in P.items():
            asm.assemble(progs.PRE + s + progs.END, n, os.path.join(WORK, 'speed'))
        with ThreadPoolExecutor(5) as ex:
            list(ex.map(build, sizes))
        return
    boards = [b for b in BOARDS if b.startswith(' '.join(sys.argv[3:]))]
    rows = []
    if sys.argv[2] == 'size':
        for b in boards:
            for s in sizes:
                for d in (0, 1):
                    rows.append((f'{b} {1 << s - 10} KB' + (', display' if d else ''), s, b, [f'disp={d}']))
    else:
        for b in boards:
            clk, ratio, rd, _ = BOARDS[b]
            for s in (12, 14):
                for pct in (0, 10, 20, 40, 60):
                    words = int(31778 * pct / 100 / (clk / 1000 / ratio * rd))
                    rows.append((f'{b} {1 << s - 10} KB, {pct}%', s, b, ['disp=0'] if not pct else
                                 [f'words={words}', f'mbs={words * 2 / 30:.2f}', 'lead=700']))
    table(rows)


main()
