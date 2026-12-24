# Next186 for SpecNext: the 80186 programs of the test bench.
# SPDX-License-Identifier: GPL-3.0-or-later
# Every program is loaded at 0100:0000 and ends with HLT. DS is 2000, ES 3000, SS 9000.
import random

PRE = '''start: cli
cld
mov $0x9000,%ax
mov %ax,%ss
mov $0xfffe,%sp
mov $0x2000,%ax
mov %ax,%ds
mov $0x3000,%ax
mov %ax,%es
xor %ax,%ax
mov %ax,%bx
mov %ax,%cx
mov %ax,%dx
mov %ax,%si
mov %ax,%di
mov %ax,%bp
'''
END = '\n9: hlt\njmp 9b\n' + 'nop\n' * 16     # an interrupt can end the HLT


def random_mix(seed):
    """Random instructions. Data addresses are few and far apart by powers of two, so lines
    push each other out. Some data sits between the instructions, and some writes change
    the operand of an instruction further on."""
    r = random.Random(seed)
    o, lab, patch = ['sti\n'] if seed % 3 == 0 else [], 0, []
    regs = ['%ax', '%bx', '%cx', '%dx', '%bp']
    bases = [r.randrange(0x100, 0x7f0) for _ in range(3)]
    far = [0, 0x1000, 0x2000, 0x4000, 0x8000]

    def mem():
        k = r.random()
        a = r.choice(bases) + r.randrange(-6, 40) + r.choice(far)
        seg = r.choice(['', '%es:', '%ss:'])
        if k < .3:
            return f'{seg}{a}'
        if k < .7:
            return f'{seg}{a}(%si)' if r.random() < .5 else f'{seg}{a}(%di)'
        return f'%cs:(d{r.randrange(nd)}-start+{r.randrange(0, 12)})'
    nd = 24
    blocks = 60
    o.append(f'movw ${r.randrange(3, 6)},0xeff0\n')
    o.append('again:\n')
    for b in range(blocks):
        for _ in range(r.randrange(4, 14)):
            a, c = r.choice(regs), r.choice(regs)
            b8 = r.choice(['%al', '%ah', '%bl', '%bh', '%cl', '%ch', '%dl', '%dh'])
            k = r.random()
            if k < .16: o.append(f'mov {mem()},{a}\n')
            elif k < .30: o.append(f'mov {a},{mem()}\n')
            elif k < .36: o.append(f'movb {b8},{mem()}\n')
            elif k < .40: o.append(f'movb {mem()},{b8}\n')
            elif k < .46: o.append(f'{r.choice(["add", "xor", "sub", "adc", "or"])}w {a},{mem()}\n')
            elif k < .50: o.append(f'{r.choice(["incw", "decw", "incb", "notw", "shlw", "rorb"])} {mem()}\n')
            elif k < .54: o.append(f'movw ${r.randrange(65536)},{mem()}\n')
            elif k < .58: o.append(f'push {a}\npop {c}\n')
            elif k < .61: o.append(f'pusha\npopa\n')
            elif k < .72: o.append(f'{r.choice(["add", "sub", "xor", "and", "adc", "sbb", "cmp"])} {a},{c}\n')
            elif k < .76: o.append(f'mov ${r.randrange(0, 64)},%{r.choice(["si", "di"])}\n')
            elif k < .80: o.append(f'xchg {a},{mem()}\n')
            elif k < .84:
                op = r.choice(['movsb', 'movsw', 'stosb', 'stosw', 'lodsw', 'lodsb'])
                o.append(f'push %cx\nmov ${r.randrange(1, 20)},%cx\nmov ${r.choice(bases) + r.choice(far)},%di\n'
                         f'mov ${r.choice(bases) + r.choice(far)},%si\nrep {op}\npop %cx\nmov $4,%si\nmov $9,%di\n')
            elif k < .90:
                lab += 1; patch.append(lab)
                o.append(f'p{lab}: mov $0x{r.randrange(65536):04x},{r.choice(regs[:4])}\n')
            elif k < .97:
                o.append(f'{r.choice(["movw", "xorw", "addw"])} ${r.randrange(65536)},%cs:(P@-start+1)\n'
                         if r.random() < .6 else f'movb {b8},%cs:(P@-start+{r.randrange(1, 3)})\n')
            else: o.append(f'imul ${r.randrange(1, 99)},{a},{c}\n')
        k = r.random()
        if k < .4 and b < blocks - 1:
            o.append(f'j{r.choice(["b", "e", "s", "o", "a", "g"])} 1f\njmp b{b}\n1:\n' if r.random() < .3 else f'cmp %ax,%bx\njb b{b}\n')
        elif k < .6:
            o.append(f'call f{r.randrange(4)}\n')
        if b < nd:
            o.append(f'jmp b{b}\nd{b}: .byte ' + ','.join(str(r.randrange(256)) for _ in range(r.randrange(14, 19))) + '\n')
        o.append(f'b{b}:\n')
    o.append('decw 0xeff0\njz 1f\njmp again\n1: jmp stop\n')
    for f in range(4):
        o.append(f'f{f}: push %bp\nmov %sp,%bp\nadd 2(%bp),%ax\nxor %ax,{mem()}\nmov {mem()},%dx\npop %bp\nret\n')
    o.append('stop: mov %ax,0xeff2\nmov %bx,0xeff4\nmov %dx,0xeff6\n')
    s = ''.join(o)
    while 'P@' in s:                    # each write goes to some operand, near or far
        i = s.index('P@')
        s = s[:i] + f'p{r.choice(patch)}' + s[i + 2:]
    return s


def changed_code(seed):
    """Each case changes the operand of an instruction ahead, then runs it. DS:0 counts the
    cases that ran the old operand. One instruction is always between the two."""
    r = random.Random(seed)
    o = ['movw $0,0\npush %cs\npop %es\n']
    n = 0
    for gap in list(range(1, 34)) * 2:
        for how in range(6):
            n += 1
            old, new = r.randrange(256), r.randrange(256)
            o.append('nop\n' * r.randrange(4))
            t = f't{n}-start+1'
            if how == 0: o.append(f'movb ${new},%cs:({t})\n')
            elif how == 1: o.append(f'mov ${new},%al\nmov ${t},%di\nstosb\n')
            elif how == 2: o.append(f'xorb ${old ^ new},%cs:({t})\n')
            elif how == 3: o.append(f'mov ${new},%cl\nmov %cl,%cs:({t})\n')
            elif how == 4: o.append(f'mov ${new},%al\nmov %al,%cs:({t})\n')
            else: o.append(f'movw $0x{new:02x}b3,%cs:(t{n}-start)\n')  # B3 is the opcode there
            o.append('nop\n' * gap)
            o.append(f't{n}: mov ${old},%bl\ncmp ${new},%bl\nje 1f\nincw 0\n1:\n')
    return ''.join(o)


def pages():
    """The same memory through two segments of the page map."""
    return '''mov $0x10e,%dx
mov $13,%ax
out %ax,%dx
mov $0x10d,%dx
mov $13,%ax
out %ax,%dx
mov $0xd000,%ax
mov %ax,%ds
mov $0xe000,%ax
mov %ax,%es
mov $300,%cx
mov $3,%si
1: mov %cx,(%si)
mov %es:(%si),%ax
cmp %ax,%cx
je 2f
incw %ss:0x100
2: add %ax,%es:4096(%si)
mov 4096(%si),%bx
add $3,%si
loop 1b
mov $0x10e,%dx
mov $14,%ax
out %ax,%dx
mov %es:(3),%bx
mov %bx,(5)
'''


def planar(seed):
    """Reads and writes of VGA memory in planes, with random VGA registers."""
    r = random.Random(seed)
    o = ['mov $0xa000,%ax\nmov %ax,%es\nmov $1,%ax\nmov $0x110,%dx\nout %ax,%dx\n']
    lim = {1: 16, 2: 4, 3: 256, 4: 8, 5: 16, 6: 16, 7: 4, 8: 16, 9: 16, 10: 8}
    for _ in range(300):
        for _ in range(r.randrange(3)):
            k = r.randrange(1, 11)
            o.append(f'mov ${0x110 + k},%dx\nmov ${r.randrange(lim[k])},%ax\nout %ax,%dx\n')
        a = r.choice([0x100, 0x1100, 0x4100, 0x8100]) + r.randrange(24)
        o.append(r.choice([f'mov %es:{a},%al\n', f'mov %es:{a},%bx\n', f'mov %al,%es:{a}\n', f'mov %bx,%es:{a}\n',
                           f'movb ${r.randrange(256)},%es:{a}\n', f'xorb %bl,%es:{a}\n', f'xchg %al,%es:{a}\n',
                           f'mov ${a},%di\nmov $9,%cx\nrep stosb\n', f'mov %bx,{a}\n', f'mov {a},%bx\n']))
    return ''.join(o)
