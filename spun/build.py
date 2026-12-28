#!/usr/bin/env python3
# Next186 for SpecNext: makes the SPUN package, build/spun/next186-<version>.zip.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the SPUN package, build/spun/next186-<version>.zip.

spun/build.py [<core folder> [<FreeDOS zip>]]

<core folder> has the files for /machines/next186, and is core/build/out unless
another is given. <FreeDOS zip> is common/build/dos/freedos.zip unless another is
given, and common/dos/build.py makes that one.

SPUN has names of its own in the root of a package:

    next186.core/   goes to /machines/next186/
    everything else stays in the install directory, which is /home/next186
    unless the user chooses another: bootdrive.zip, the FreeDOS files for the
    root of the card, and README.TXT
"""
import pathlib
import re
import sys
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
TOP = HERE.parent
CORE_FILES = ("core.bit", "core2.bit", "core3.bit",
              "core-compat.bit", "core2-compat.bit", "core3-compat.bit",
              "core.cfg", "shell.cfg", "bios.bin", "NOTICES.TXT", "core.nxi")
LIMIT = 4 * 1024 * 1024         # of a package on SPUN
UNPACKED_LIMIT = 16 * 1024 * 1024

core = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else TOP / "core" / "build" / "out"
dos = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else TOP / "common" / "build" / "dos" / "freedos.zip"
text = (TOP / "core" / "core.ini").read_text()
version = re.search(r"^version = (\S+)$", text, re.M)[1]

files = {f"next186.core/{name}": core / name for name in CORE_FILES}
files["next186.core/CREDITS.TXT"] = TOP / "bios" / "CREDITS.TXT"
files["next186.core/LICENSE.TXT"] = TOP / "LICENSE"
files["bootdrive.zip"] = dos
files["README.TXT"] = HERE / "README.TXT"
missing = [str(path) for path in files.values() if not path.is_file()]
if missing:
    sys.exit("spun/build.py: missing " + ", ".join(missing))
if not (HERE / "README.TXT").read_text().isascii():
    sys.exit("spun/build.py: README.TXT must be plain ASCII")
if sum(path.stat().st_size for path in files.values()) > UNPACKED_LIMIT:
    sys.exit("spun/build.py: the files are larger than 16 MB")

out = TOP / "build" / "spun" / f"next186-{version}.zip"
out.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
    for name, path in files.items():
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        package.writestr(info, path.read_bytes())
if out.stat().st_size > LIMIT:
    sys.exit(f"spun/build.py: {out.name} is larger than 4 MB")
print(out)
