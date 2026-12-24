#!/usr/bin/env python3
# Next186 for SpecNext: makes opl3.mem, the first contents of the RAM of opl3.v.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   opl3_mem.py > opl3.mem
#
# The two tables are those of the YMF262's ROMs. The formulas are from "OPLx decapsulated"
# by Matthew Gambrell and Olli Niemitalo, and give the ROMs' values exactly.
from math import log2, pi, sin

logsin = [round(-log2(sin((i + 0.5) * pi / 512)) * 256) for i in range(256)]
exp = [round(2 ** ((255 - i) / 256) * 1024) for i in range(256)]
for v in logsin + exp + [0] * 512:
    print("%05x" % v)
