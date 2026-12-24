# Next186 for SpecNext: assembles 16-bit AT&T source to a flat binary with clang.
# SPDX-License-Identifier: GPL-3.0-or-later
# The sources use 80186 instructions only. clang turns a conditional jump that is
# too long for the 80186 into an 80386 one, so such a jump is an error here.
import os, struct, subprocess


def assemble(src, name, out):
    os.makedirs(out, exist_ok=True)
    p = os.path.join(out, name)
    with open(p + '.s', 'w') as f:
        f.write('.code16\n.text\n' + src + '\n')
    subprocess.run(['clang', '-target', 'i386-none-elf', '-c', p + '.s', '-o', p + '.o'], check=True)
    with open(p + '.o', 'rb') as f:
        b = f.read()
    off, = struct.unpack_from('<I', b, 32)
    n, = struct.unpack_from('<H', b, 48)
    secs = [struct.unpack_from('<10I', b, off + 40 * i) for i in range(n)]
    assert not any(s[1] in (4, 9) for s in secs), name + ': relocations left'
    t = [s for s in secs if s[1] == 1 and s[2] & 4][0]
    code = b[t[4]:t[4] + t[5]]
    with open(p + '.bin', 'wb') as f:
        f.write(code)
    return p + '.bin'
