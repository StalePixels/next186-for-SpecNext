#!/bin/bash
# build.sh <out-dir> [cpu_mem parameter=value ...] : the test bench as <out-dir>/tb
# RTL=<dir> takes the files of rtl/ from another folder, and next186_biu.v too when it
# is there. Needs Verilator.
set -e
cd "$(dirname "$0")"
OUT=$1; shift; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
RTL=${RTL:-../rtl}; UP=../upstream/next186/rtl
BIU=$RTL/next186_biu.v; [ -f "$BIU" ] || BIU=$UP/Next186/next186_biu.v
CPU="$UP/unit186.v $BIU $UP/Next186/Next186_CPU.v $UP/Next186/Next186_ALU.v $UP/Next186/Next186_Regs.v $RTL/page_map.v"
G=; for p in "$@"; do G="$G -G$p"; done
# -Wno-lint and -Wno-style: the CPU's files have many width and style notes
V="verilator --cc -O3 --public-flat-rw -Wno-fatal -Wno-lint -Wno-style --x-initial unique -CFLAGS -O2"
{ $V --build --Mdir "$OUT/ideal" --top-module ideal_mem ideal_mem.v $CPU
  $V --exe --build --Mdir "$OUT/dut" --top-module cpu_mem $G -o ../tb -CFLAGS "-I$OUT/ideal" \
     $RTL/cpu_mem.v $RTL/mem_cache.v $RTL/sram_share.v $RTL/video_fetch.v $CPU tb.cpp "$OUT/ideal/libVideal_mem.a"
} > "$OUT/build.log" 2>&1 || { tail -30 "$OUT/build.log"; exit 1; }
