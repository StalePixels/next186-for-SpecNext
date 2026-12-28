# Next186 for SpecNext

An 80186 PC core for the ZX Spectrum Next. One source tree builds it for all three boards.

**[The core's page](https://www.stalepixels.com/fpga/next186/)** says how to install and use it. On a Next with [SPUN](https://spun.nextbestnetwork.com/catalogue/sxr1gi):

```
.spun get sxr1gi
```

| Board | FPGA | Toolchain | Bitstreams |
|---|---|---|---|
| KS1 (Issue 2) | `xc6slx16` | Xilinx ISE 14.7 | `core.bit`, `core-compat.bit` |
| KS2 (Issue 4) | `xc7a15tcsg324-1` | Vivado 2022.2 | `core2.bit`, `core2-compat.bit` |
| KS3 (Issue 5) | `xc7a35tcsg324-2` | Vivado 2022.2 | `core3.bit`, `core3-compat.bit` |

The PC has an 80186 with a cache, VGA, OPL3 sound, which is an AdLib too, Covox and speaker, a PS/2 mouse, EMS memory, and a hard disk. The disk is the Next's SD card. The PC reads and writes the whole card by sector, and shares the card's FAT32 filesystem with the Next.

It needs 2 MB of SRAM. With less, it says so on the screen and stops.

The PC runs on the shell of the StalePixels FPGA Framework. Sound goes to the audio socket, not to HDMI.

## The two builds

There are two builds for each board. The VGA port has the PC's own timing in both, and neither has sound on HDMI.

- **`core.bit`, `core2.bit`, `core3.bit`.** The HDMI socket sends the PC's own timing too, up to 70 Hz, as DVI. The display must take it.
- **`core-compat.bit`, `core2-compat.bit`, `core3-compat.bit`.** For displays that show nothing with the first one. The HDMI socket sends HDMI at 640 x 480 and 60 Hz, whatever the PC does, so it shows some of the PC's frames twice or not at all.

The Next loads `core.bit` on a KS1, `core2.bit` on a KS2 and `core3.bit` on a KS3. To use the other build, change the names in `/machines/next186/`. On a KS2, for example:

1. Rename `core2.bit` to `core2-dvi.bit`.
2. Rename `core2-compat.bit` to `core2.bit`.
3. Install the core in its slot again.

## Install

The card needs an MBR partition table and a FAT32 partition of type 0Ch or 0Bh. [`bios/README.md`](bios/README.md) says which partition the PC starts from.

1. Copy the core's files into `/machines/next186/` on the Next's SD card:

   | File | Use |
   |---|---|
   | the bitstreams | Above |
   | `core.cfg` | Tells the Next firmware the name of the core and the BIOS file to load |
   | `bios.bin` | The PC's BIOS |
   | `shell.cfg` | The shell's settings for the menu |
   | `CREDITS.TXT`, `NOTICES.TXT`, `LICENSE.TXT` | The authors and licences of the parts. Keep them with the bitstreams |

2. Extract the FreeDOS zip, `bootdrive.zip` in the SPUN package, into the root of the card. The files are the same as for [PCXT](https://github.com/StalePixels/PCXT-for-SpecNext), and one copy serves both cores.
3. Hold C during a hard reset to open the core menu. Choose a free slot, press SPACE, choose Next186 PC and press ENTER.
4. Press ENTER on the slot to start it.

DOS runs from the Next's own SD card, as drive C, and sees all the files on it. Do not run `SYS`, `FDISK` or `FORMAT`, and wait for the prompt before you reset or switch off. [`common/dos/README.md`](https://github.com/StalePixels/dos-for-SpecNext/blob/main/dos/README.md) has more about this, and what is in the zip.

## Keyboard and mouse

A PS/2 keyboard and the Next's own keyboard both work, also at the same time. The Pause key of a PS/2 keyboard does nothing.

The Next's own keyboard types what is printed on its keys, for DOS with the US keyboard layout.

| Next | PC |
|---|---|
| SYMBOL SHIFT and a key | the symbol on that key |
| CAPS SHIFT | Shift |
| EXTEND | Ctrl |
| GRAPH | Alt |
| DELETE | Backspace |
| SYMBOL SHIFT and DELETE | Delete |
| NMI and `1` to `9`, `0` | F1 to F10 |
| NMI, SYMBOL SHIFT and `1` or `2` | F11 or F12 |
| EXTEND, GRAPH and DELETE | Ctrl+Alt+Delete |

The README of `framework/` has the full layout, under PC symbols.

A PS/2 mouse in the Next is a PS/2 mouse for the PC, and FreeDOS loads the driver for it. The keyboard and the mouse share the Next's PS/2 socket. The Next's `ps2` setting says which of its two ports is which.

## Buttons

- DRIVE opens the menu, with Resume, Reset core, Exit to Next and About. DRIVE again closes it.
- A short press of RESET restarts the PC. Hold RESET for a second and release it to go back to the Next.

## Limits

- The PC has no clock with a battery, so DOS starts with the same date each time.
- The FreeDOS zip has no driver for the EMS memory.
- There is no mode 7, the text mode of the MDA and Hercules cards, and there are no VESA modes.

`docs/hardware.md` and `bios/README.md` have the rest.

## Source

```
git clone --recurse-submodules https://github.com/StalePixels/next186-for-SpecNext.git
```

| Folder | Contents |
|---|---|
| `rtl/` | The parts of the PC that this project adds |
| `bios/` | The BIOS image, the parts of the BIOS that this project adds, and the credits |
| `core/` | The build description for the framework. `core.ini` is the KS1, `ks2.ini` and `ks3.ini` change it for the other boards, and `hdmi.ini` for the compatibility build |
| `docs/` | `hardware.md`: the hardware as software sees it |
| `sim/` | Test benches |
| `art/` | The core's picture in the Next's core menu, and the script that draws it (it needs Pillow) |
| `spun/` | The script that makes the package for SPUN, the Next's package manager |
| `common/` | Submodule with the FreeDOS files, never edited here |
| `framework/` | Submodule with the shell, never edited here |
| `upstream/next186` | Submodule with the CPU and the rest of the BIOS, never edited here |

`upstream/next186` is [Next186](https://github.com/gyurco/Next186), from the branch `specnext` of [our fork](https://github.com/StalePixels/next186-soc-for-SpecNext). The fork has the versions of the CPU files and the BIOS for the Next.

## Build

Run these commands from the top of the repository, the ones for a board with its vendor tool's environment loaded. The others need Python 3.9 or later. Each `prepare` sets up one build, and the line after it makes that build.

KS1:

```
python3 framework/tools/shelltool.py prepare core
xtclsh framework/shell/boards/issue2/build.tcl core
python3 framework/tools/shelltool.py prepare core hdmi.ini
xtclsh framework/shell/boards/issue2/build.tcl core
```

KS2:

```
python3 framework/tools/shelltool.py prepare core ks2.ini
vivado -mode batch -source framework/shell/boards/issue4/build.tcl -tclargs core
python3 framework/tools/shelltool.py prepare core ks2.ini hdmi.ini ks2-hdmi.ini
vivado -mode batch -source framework/shell/boards/issue4/build.tcl -tclargs core
```

KS3:

```
python3 framework/tools/shelltool.py prepare core ks3.ini
vivado -mode batch -source framework/shell/boards/issue5/build.tcl -tclargs core
python3 framework/tools/shelltool.py prepare core ks3.ini hdmi.ini
vivado -mode batch -source framework/shell/boards/issue5/build.tcl -tclargs core
```

A build ends with an error when timing is not met.

The framework names the bitstreams for the kind of output, `core2-direct.bit` and `core2-stored.bit` for example. Give them the names of a release, and add the other files:

```
cd core/build/out
for board in core core2 core3; do
  mv $board-direct.bit $board.bit
  mv $board-stored.bit $board-compat.bit
done
cd ../../..
cp bios/bios.bin bios/CREDITS.TXT core/build/out/
cp LICENSE core/build/out/LICENSE.TXT
```

`core/build/out/` then has everything for `/machines/next186/`.

`bios/bios.bin` is in the repository. After a change to the BIOS, `bios/build.sh` makes it again. `bios/README.md` says what that needs.

### FreeDOS and SPUN

```
python3 common/dos/build.py
python3 spun/build.py
```

The first downloads the FreeDOS programs and makes `common/build/dos/freedos.zip`. The second makes `build/spun/next186-<version>.zip` from `core/build/out/` and the FreeDOS zip. In the package the core is in `next186.core/`, which SPUN installs to `/machines/next186/`. The FreeDOS zip is `bootdrive.zip`. It stays in the install directory, `/home/next186/`, and the user extracts it into the root of the card.

### Tests

```
python3 sim/pc_test.py build/pc_test
python3 sim/run.py build/run
```

`pc_test.py` runs the whole PC, and `run.py` the CPU with its cache. Both simulate all three boards, and need Verilator and clang. `run.py` also needs GNU `timeout`.

## Licence

GPL-3, the licence of the upstream core. See `LICENSE`. The Next186 CPU is LGPL 2.1 or later. [`bios/CREDITS.TXT`](bios/CREDITS.TXT) names the authors and licences of the parts. The shell has its own licence, in [`framework/LICENSE`](framework/LICENSE).
