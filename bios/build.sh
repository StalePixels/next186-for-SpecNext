#!/bin/sh
# Makes bios/bios.bin. Needs Python 3, and a C compiler for the first run.
#
# The assembler is NASM 2.16.03. The script downloads its source, checks it and
# builds it in build/bios/. Set NASM to use another copy of that version.
set -e
cd "$(dirname "$0")/.."
VERSION=2.16.03
SHA256=1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148
OUT=$PWD/build/bios
SRC=upstream/next186/186Code/BIOS
mkdir -p "$OUT"
if [ -z "$NASM" ]; then
    NASM=$OUT/nasm-$VERSION/nasm
    if [ ! -x "$NASM" ]; then
        TAR=$OUT/nasm-$VERSION.tar.xz
        [ -f "$TAR" ] || curl -fsSL --max-time 300 -o "$TAR" \
            "https://www.nasm.us/pub/nasm/releasebuilds/$VERSION/nasm-$VERSION.tar.xz"
        python3 - "$TAR" $SHA256 <<'END'
import hashlib, os, sys
if hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest() != sys.argv[2]:
    os.remove(sys.argv[1])
    sys.exit("The NASM source has the wrong SHA-256. Run the script again.")
END
        tar -xf "$TAR" -C "$OUT"
        (cd "$OUT/nasm-$VERSION" && ./configure && make nasm) > "$OUT/nasm.log" 2>&1 ||
            { tail -20 "$OUT/nasm.log"; exit 1; }
    fi
fi
case $("$NASM" -v) in "NASM version $VERSION"*) ;; *) echo "$NASM is not version $VERSION" >&2; exit 1 ;; esac

"$NASM" -f bin -Werror -i "$SRC/" -i bios/ -i common/third_party/freedos-kernel/boot/ \
    -o "$OUT/bios.raw" -l "$OUT/bios.lst" "$SRC/bios.asm"
python3 - "$OUT/bios.raw" bios/bios.bin <<'END'
import sys
data = bytearray(open(sys.argv[1], "rb").read())
assert len(data) == 0x8000 and data[0x7FF0] == 0xEA and data[-1] == 0
data[-1] = -sum(data) & 0xFF
open(sys.argv[2], "wb").write(data)
END
echo "bios/bios.bin"
