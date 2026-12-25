# The BIOS

`bios.bin` is the PC's BIOS, 32 KB at F8000h. It starts FreeDOS from the FAT32 partition of the Next's SD card.

`./build.sh` makes `bios.bin` again, byte for byte. It needs Python 3, and a C compiler for the first run, when it downloads and builds NASM 2.16.03. A build of the core needs no assembler, because `bios.bin` is in the repository.

The files that come from the BIOS of the Next186 SoC are in `upstream/next186/186Code/BIOS/`: `bios.asm`, `video.inc`, `palette.inc`, `keyboard.inc` and `mouse.inc`. The others are in this folder.

| File | Contents |
|---|---|
| `bios.asm` | Start, timer, INT 11h, 12h, 15h and 1Ah |
| `video.inc`, `palette.inc`, `fonts.inc` | INT 10h: modes, text, colours and fonts |
| `graphics.inc` | INT 10h in the graphics modes: characters, scrolling and pixels |
| `keyboard.inc` | INT 09h and 16h |
| `mouse.inc` | PS/2 mouse, INT 15h function C2h |
| `disk.inc` | SD card, INT 13h. It uses nothing of the other files, and its first lines say how to use it |
| `boot.inc` | Finds and loads `KERNEL.SYS`, with `common/third_party/freedos-kernel/boot/fat32lba.inc` |

`docs/hardware.md` describes the hardware that it uses.

## The card

SD, SDHC and SDXC cards work. The whole card is drive 80h. It needs a partition table and a FAT32 partition of type 0Ch or 0Bh, with `KERNEL.SYS` in the root folder. With more than one partition, the BIOS takes the one that FreeDOS calls C:, as `boot/README.md` of PCXT for SpecNext describes. When something is missing, a message says what, and a key press tries again.

Only the write functions of INT 13h, 03h and 43h, write to the card.

## Limits

- There is no mode 7. Its programs write to B0000h, and the VGA card shows text from B8000h only.
- In mode 0Fh, colour 4 does not blink. It is bright, like colour 5.
- There are no VESA modes.
- The bell character makes no sound.
- There is no clock with a battery, so DOS starts with the same date each time.
- The keyboard's lights and repeat rate can not be set.
- The PC calls itself an XT, model FBh, because it has no AT clock at port 70h.

## Licence

The BIOS comes from `BIOS_Next186.asm`, Copyright (C) 2013 Nicolae Dumitrache, under the LGPL, version 2.1 or later. `boot.inc` and `fat32lba.inc` come from the FreeDOS boot sector, under the GPL, version 2 or newer. The mode table in `video.inc` has the values of SeaBIOS, under the LGPL, version 3. The fonts are in the public domain. The whole is under the GPL, version 3.
