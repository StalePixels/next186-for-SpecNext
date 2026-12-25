#!/usr/bin/env python3
# Next186 for SpecNext: the test of cpu_mem.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   run.py <work-folder> [seeds] [--broken]
#
# Runs directed and random 80186 programs on each board's set-up and on a 1 KB
# cache, which loses lines much more often. --broken also builds copies of the RTL
# with one fault each. Every one of them must fail some program.
# Needs Verilator, clang and GNU timeout. The simulations run as in pc_test.py.
import os, shutil, subprocess, sys

import asm, progs

HERE = os.path.dirname(os.path.abspath(__file__))
RTL = os.path.join(HERE, '..', 'rtl')
CPU = os.path.join(HERE, '..', 'upstream', 'next186', 'rtl', 'Next186')
ARGS = [a for a in sys.argv[1:] if a[0] != '-']
WORK = os.path.abspath(ARGS[0])
SPLIT = os.environ.get('SPLIT', os.path.join(HERE, 'local.py'))
SEEDS = int(ARGS[1]) if len(ARGS) > 1 else 40

# name: parameters of the build, clocks and SRAM times of the run
BOARDS = {
    'ks1': (['CACHE=14'], ['clk=20000', 'ratio=2', 'rd=3', 'wr=4']),
    'ks2': (['CACHE=14'], ['clk=13333', 'ratio=2', 'rd=5', 'wr=5']),
    'ks3': (['CACHE=14', 'PA=22'], ['clk=10000', 'ratio=1', 'rd=3', 'wr=4']),
    'small1': (['CACHE=10'], ['clk=20000', 'ratio=2', 'rd=3', 'wr=4']),
    'small2': (['CACHE=10'], ['clk=10000', 'ratio=1', 'rd=3', 'wr=4']),
}

# name: file, text, replacement, and the board if the 1 KB cache does not show it
BROKEN = {
    'queue not refilled after a write to code': ('next186_biu.v', 'wire qflush = FLUSH || stale;', 'wire qflush = FLUSH;'),
    'only a write to the last 8 bytes refills the queue': ('next186_biu.v', '~|qdist[18:3]', '~|qdist[18:1]'),
    'write hit does not change the cache': ('mem_cache.v', '{4{hit & ~rom}} & r_mask', '4\'h0'),
    'write hit without the tag': ('mem_cache.v', '{4{hit & ~rom}} & r_mask', 'r_mask'),
    'byte mask ignored in the cache': ('mem_cache.v', '{4{hit & ~rom}} & r_mask', '{4{hit}}'),
    'valid bits ignored': ('mem_cache.v', 'look & tag_ok & tag_q[r_addr[3:2]]', 'look & tag_ok & |tag_q[3:0]'),
    'read does not wait for the writes': ('sram_share.v', '(rd_half | ~wq_any)', '1\'b1'),
    'write during a fill not noticed': ('mem_cache.v', 'if (r_wr & same_line & r_addr[3:2] == f_idx) f_drop <= 1\'b1;', ''),
    'write queue overflows': ('mem_cache.v', '& ~(r_wr & wq_full)', ''),
    'write joins one that has started': ('mem_cache.v', 'count[2:1] != 2\'d0', 'count != 3\'d0'),
    'fill beside a write that looks up its tag': ('mem_cache.v', '| (mreq & |wmask & ~(r_rd & ~look))', ''),
    'look beside a change of a tag trusted': ('mem_cache.v', 'look & r_rd & ~hit & ~installed', 'look & r_rd & ~hit'),
    'halves of a dword exchanged': ('sram_share.v', '{sram_rdata, low}', '{low, sram_rdata}'),
    'answer given to the owner of now': ('sram_share.v', 'ended <= owner;', 'ended = owner;'),
    'extra user gets the display\'s place': ('sram_share.v', '& ~v_now;', ';'),
    'tags not cleared in a reset': ('mem_cache.v', '.we(install | (reset & BOOT == 0))', '.we(install)', 'ks2'),
    'display never urgent': ('sram_share.v', 'wire v_now  = vid_req & vid_urgent;', 'wire v_now  = 1\'b0;'),
}


def tests():
    """(name, program file, options)"""
    d = os.path.join(WORK, 'programs')
    jobs = [(f'random{i}', progs.random_mix(i), (['irq=97'] if i % 3 == 0 else []) + (['wait=15'] if i % 4 == 1 else [])
             + ([] if i % 5 else ['mbs=30', 'words=440']) + (['ext=16'] if i % 3 == 2 else []) + (['again=9000'] if i % 4 == 2 else []) + (['cut=1', 'line=9000', 'words=60'] if i % 7 == 3 else [])) for i in range(SEEDS)]
    jobs += [(f'code{i}', progs.changed_code(i), ['smc=1']) for i in range(3)]
    jobs += [(f'planar{i}', progs.planar(i), []) for i in range(max(4, SEEDS // 4))]
    jobs += [('pages', progs.pages(), []), ('fill', 'xor %di,%di\nmov $6000,%cx\nrep stosw\nmov $6000,%cx\nrep stosb\n', ['mbs=40', 'words=480'])]
    files = [asm.assemble(progs.PRE + j[1] + progs.END, j[0], d) for j in jobs]
    return [(j[0], f, j[2] + [f'seed={i}']) for i, (j, f) in enumerate(zip(jobs, files))]


def main():
    os.makedirs(WORK, exist_ok=True)
    bad = 0
    todo = tests()
    broken = []
    if '--broken' in sys.argv:
        for i, (what, (file, old, new, *on)) in enumerate(BROKEN.items()):
            d = os.path.join(WORK, f'broken{i}-rtl')
            shutil.rmtree(d, ignore_errors=True)
            shutil.copytree(RTL, d)
            p = os.path.join(d, file)
            if not os.path.exists(p):
                shutil.copy(os.path.join(CPU, file), p)
            with open(p, encoding='latin1') as f:
                s = f.read()
            assert s.count(old) == 1, what
            with open(p, 'w', encoding='latin1') as f:
                f.write(s.replace(old, new))
            broken.append((what, f'broken{i}', d, on[0] if on else 'small2'))
    # One job runs all programs on one build. The last line of each program's output is
    # its result.
    sets = [(None, b, None, b) for b in BOARDS] + broken
    build, jobs = [], []
    for what, name, rtl, board in sets:
        params = ' '.join(f"'{p}'" for p in BOARDS[board][0])
        build.append((f'RTL={rtl} ' if rtl else '') + f'"$SIM"/build.sh "$BIN"/{name} {params}')
        out = os.path.join(WORK, 'out', name)
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        with open(os.path.join(out, 'job.sh'), 'w') as f:
            for test in todo:
                f.write(f'timeout 100 "$BIN"/{name}/tb {test[1]} {" ".join(BOARDS[board][1] + test[2])} 2>&1 | tail -1 > {out}/{test[0]}\n')
        jobs.append(f'bash {out}/job.sh')
    if subprocess.run([SPLIT, WORK, ' && '.join(build)], input='\n'.join(jobs) + '\n', text=True).returncode:
        sys.exit('some jobs did not run to their end')
    for what, name, _, _ in sets:
        fails = []
        for test in todo:
            with open(os.path.join(WORK, 'out', name, test[0])) as f:
                r = f.read().strip() or 'FAIL no result'
            if not r.startswith('ok'):
                fails.append((test[0], r))
        if what:
            print(f'broken: {what}: {len(fails)} programs fail' + (f', {fails[0][0]}: {fails[0][1]}' if fails else '  <-- NOT FOUND'))
            bad += not fails
        else:
            print(f'{name}: {len(todo) - len(fails)} of {len(todo)} programs right')
            for f in fails[:5]:
                print('   ', *f)
            bad += len(fails)
    sys.exit(bad != 0)


main()
