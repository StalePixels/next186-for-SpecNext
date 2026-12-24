#!/usr/bin/env python3
# Next186 for SpecNext: runs the simulations of pc_test.py and run.py on this computer.
# SPDX-License-Identifier: GPL-3.0-or-later
#
#   local.py <work-folder> <build-command> < jobs
#
# Each line of the input is one job, a shell command. The build command runs first,
# and then the jobs, one for each processor at a time, or JOBS at a time. All start in
# the work folder, with SIM as this folder and BIN as the folder for the programs that
# the build makes. The output goes to <work-folder>/logs. The exit status is 1 when the
# build or a job fails.
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

if len(sys.argv) != 3:
    sys.exit('usage: local.py <work-folder> <build-command> < jobs')
WORK = os.path.abspath(sys.argv[1])
LOGS = os.path.join(WORK, 'logs')
ENV = dict(os.environ, SIM=os.path.dirname(os.path.abspath(__file__)), BIN=os.path.join(WORK, 'bin'))


def run(name, command):
    """True when the command ends well."""
    path = os.path.join(LOGS, name + '.log')
    with open(path, 'w') as log:
        code = subprocess.run(['bash', '-c', command], cwd=WORK, env=ENV, stdin=subprocess.DEVNULL,
                              stdout=log, stderr=log).returncode
    if code:
        print(f'{name}: exit {code}, see {path}', flush=True)
    return code == 0


jobs = [line.strip() for line in sys.stdin if line.strip()]
os.makedirs(LOGS, exist_ok=True)
os.makedirs(ENV['BIN'], exist_ok=True)
if not run('build', sys.argv[2]):
    sys.exit(1)
with ThreadPoolExecutor(int(os.environ.get('JOBS') or os.cpu_count())) as pool:
    good = list(pool.map(run, map(str, range(len(jobs))), jobs))
sys.exit(not all(good))
