#!/bin/bash
# pc_build.sh <out-dir> [ks1|ks2|ks3] [pc parameter=value ...]
#
# Builds the simulator of the whole PC as <out-dir>/pc, with the clocks and the
# cache of one board (ks3 when not given: it needs the least time for a program).
# Needs Verilator on the path. pc.cpp says how to run it.
set -e
OUT=$1; BOARD=${2:-ks3}; shift; [ $# -gt 0 ] && shift
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
cd "$(dirname "$0")"
RTL=../rtl; UP=../upstream/next186/rtl
case $BOARD in                          # SRAM clocks: in 40 ns, for each bus clock, read, write
  ks1) G="-GMHZ25=2"; C="-DMEM=4 -DRATIO=2 -DRD=3 -DWR=4" ;;
  ks2) G='-GMHZ25=3'; C="-DMEM=6 -DRATIO=2 -DRD=5 -DWR=5" ;;
  ks3) G='-GMHZ25=4 -GPA=22'; C="-DMEM=4 -DRATIO=1 -DRD=3 -DWR=4" ;;
  *) echo "unknown board: $BOARD" >&2; exit 2 ;;
esac
for p in "$@"; do G="$G -G$p"; done
# -Wno-lint and -Wno-style: the CPU's files have many width and style notes
verilator --cc --exe --build -j 4 -O3 --x-assign fast --x-initial unique --public-flat-rw \
  -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD -Wno-UNOPTFLAT $G --Mdir "$OUT/pc.dir" --top-module pc -o ../pc \
  -CFLAGS "-O3 -march=native $C" -LDFLAGS -lz -I$RTL $RTL/pc.v $RTL/vga_card.v $RTL/timer.v $RTL/kbd_mouse.v \
  $RTL/ps2_port.v $RTL/sd_port.v $RTL/cpu_mem.v $RTL/mem_cache.v $RTL/sram_share.v \
  $RTL/video_fetch.v $RTL/page_map.v $UP/unit186.v $UP/Next186/next186_biu.v $UP/Next186/Next186_CPU.v \
  $UP/Next186/Next186_ALU.v $UP/Next186/Next186_Regs.v $UP/PIC_8259.v $RTL/opl3/opl3.v pc.cpp \
  > "$OUT/build.log" 2>&1 || { tail -30 "$OUT/build.log"; exit 1; }
# the program reads these from the folder where it is
cp $RTL/*.hex $RTL/opl3/opl3.mem "$OUT"/
grep -E "^%Warning" "$OUT/build.log" | grep -vE "UPSTREAM" || true
