#!/bin/bash
# opl3_build.sh <out-dir> : the test bench of rtl/opl3 as <out-dir>/opl3_tb
# SPDX-License-Identifier: GPL-3.0-or-later
# NUKED=<dir> is a copy of https://github.com/nukeykt/Nuked-OPL3. Needs Verilator.
# RTL=<dir> takes opl3.v and opl3.mem from another folder.
set -e
cd "$(dirname "$0")"
: "${NUKED:?is the folder with opl3.c and opl3.h of Nuked OPL3}"
NUKED=$(cd "$NUKED" && pwd); RTL=$(cd "${RTL:-../rtl/opl3}" && pwd); TB=$PWD
mkdir -p "$1"; cd "$1"
cp "$RTL/opl3.mem" .
# The quirk is a difference of one sample between channels on the left. The bench adds it as an option.
cc -O2 -c -DOPL_QUIRK_CHANNELSAMPLEDELAY="${QUIRK:-0}" -o nuked.o "$NUKED/opl3.c"
# PROCASSINIT: power-up values of registers are what the FPGAs load.
verilator --cc --exe --build -O3 -Wall -Wno-fatal -Wno-PROCASSINIT --Mdir obj --top-module opl3 -CFLAGS "-O3 -march=native -std=c++17 -I$NUKED" \
    -o ../opl3_tb "$RTL/opl3.v" "$TB/opl3_tb.cpp" "$PWD/nuked.o" > build.log 2>&1 || { tail -30 build.log; exit 1; }
grep '%Warning' build.log || true
