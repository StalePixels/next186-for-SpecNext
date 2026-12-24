#!/usr/bin/env python3
# Next186 for SpecNext: the start program, and the memory files that hold it.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   boot.py        writes boot4k.hex, boot8k.hex, boot16k.hex and font.hex
#
# Needs clang. Run it after a change to the program, and commit the files.
#
# The FPGA starts with this program in the cache (mem_cache.v), at 0060:0000, and
# with a jump to it at FFFF:0000. Nothing is in the SRAM yet, and a line of the
# cache can be replaced at any time, so the program first writes itself to the SRAM.
#
#   1. Is there SRAM above 1 MB?
#   2. Is the BIOS file in SRAM pages 8 and 9 of 16 KB right? Its bytes add up to 0,
#      and it has a far jump at the CPU's start address.
#   3. Copy it to F8000h, lock it with a write to port 306h, and start it.
#
# When something is wrong, it says so on the screen and stops. After a reset the CPU
# starts at FFFF:0000 again: that is this program until step 3 is done, and then the BIOS.
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'sim'))
import asm

SOURCE = '''
start: cli
cld
mov %cs,%ax
mov %ax,%ds
mov %ax,%es
xor %si,%si
xor %di,%di
mov $0x200,%cx
rep movsw
mov $0xffff,%ax
mov %ax,%ds
mov %ax,%es
xor %si,%si
xor %di,%di
mov $8,%cx
rep movsw

# Without a chip there, a read gives the last value that was on the data pins, so one
# of the two words is wrong.
mov $16,%ax
out %ax,$0x8e
mov $0xe000,%ax
mov %ax,%ds
movw $0xa55a,0
movw $0x5aa5,2
mov 0,%dx
mov 2,%cx
mov $20,%ax
out %ax,$0x8e
mov $(sram_text-start),%bp
cmp $0xa55a,%dx
jne stop
cmp $0x5aa5,%cx
jne stop

mov $0x2000,%ax
mov %ax,%ds
xor %si,%si
xor %bl,%bl
mov $0x4000,%cx
1: lodsw
add %al,%bl
add %ah,%bl
loop 1b
mov $(bios_text-start),%bp
or %bl,%bl
jnz stop
cmpb $0xea,0x7ff0
jne stop

mov $0xf800,%ax
mov %ax,%es
xor %si,%si
xor %di,%di
mov $0x4000,%cx
rep movsw
mov $0x306,%dx
out %al,%dx
ljmp $0xffff,$0

# The 80 x 25 text mode, with grey letters in the middle
stop: mov %cs,%ax
mov %ax,%ds
mov $(crtc-start),%si
xor %bx,%bx
mov $0x3d4,%dx
1: lodsb
mov %al,%ah
mov %bl,%al
out %ax,%dx
inc %bx
cmp $25,%bl
jne 1b
mov $0x3c4,%dx
mov $0x0001,%ax
out %ax,%dx
mov $0x3ce,%dx
mov $0x0005,%ax
out %ax,%dx
mov $0x3da,%dx
in %dx,%al
mov $0x3c0,%dx
mov $(attr_end-attr),%cx
1: lodsb
out %al,%dx
loop 1b
mov $0x3c8,%dx
xor %al,%al
out %al,%dx
inc %dx
out %al,%dx
out %al,%dx
out %al,%dx
dec %dx
mov $7,%al
out %al,%dx
inc %dx
mov $42,%al
out %al,%dx
out %al,%dx
out %al,%dx
mov $0x3c2,%dx
mov $0x67,%al
out %al,%dx
mov $0xb800,%ax
mov %ax,%es
xor %di,%di
mov $2000,%cx
mov $0x0720,%ax
rep stosw
mov $(12*160+50),%di
mov %bp,%si
1: lodsb
or %al,%al
jz 2f
stosw
jmp 1b
2: hlt
jmp 2b

crtc: .byte 0x5f,0x4f,0x50,0x82,0x55,0x81,0xbf,0x1f,0,0x4f,0x20,0,0,0,0,0
.byte 0x9c,0x8e,0x8f,0x28,0x1f,0x96,0xb9,0xa3,0xff
attr: .byte 0,0,7,7,0x10,0,0x13,0,0x14,0,0x20
attr_end:
sram_text: .asciz "This core needs 2 MB of SRAM"
bios_text: .asciz "bios.bin is missing or damaged"
'''


def main():
    out = os.path.join(HERE, '..', 'build', 'boot')
    with open(asm.assemble(SOURCE, 'boot', out), 'rb') as f:
        code = f.read()
    assert len(code) <= 0x400, len(code)
    for kb in (4, 8, 16):
        cache = bytearray(kb * 1024)
        cache[0x600:0x600 + len(code)] = code
        cache[-16:-11] = bytes([0xea, 0, 0, 0x60, 0])       # ljmp 0060:0000
        with open(os.path.join(HERE, f'boot{kb}k.hex'), 'w') as f:
            for i in range(0, len(cache), 4):
                f.write('%08x\n' % int.from_bytes(cache[i:i + 4], 'little'))
    # The 8 x 16 font of the Next186 SoC
    with open(os.path.join(HERE, '../upstream/next186/rtl/font.mif')) as f:
        text = f.read().split('BEGIN')[1]
    font = [0] * 4096
    for a, b, d in re.findall(r'(?m)^\s*\[?([0-9A-Fa-f]+)(?:\.\.([0-9A-Fa-f]+)\])?\s*:\s*([0-9A-Fa-f ]+);', text):
        d = [int(x, 16) for x in d.split()]
        for i in range(int(a, 16), int(b, 16) + 1 if b else int(a, 16) + len(d)):
            font[i] = d[(i - int(a, 16)) % len(d)]
    with open(os.path.join(HERE, 'font.hex'), 'w') as f:
        f.write(''.join('%02x\n' % x for x in font))
    print(len(code), 'bytes of', 0x400)


main()
