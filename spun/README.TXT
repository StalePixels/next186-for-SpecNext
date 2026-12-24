NEXT186 PC FOR THE ZX SPECTRUM NEXT

An 80186 PC with VGA and OPL3 sound that boots FreeDOS from the Next's SD card. It needs a Next with 2 MB of SRAM.

The PC uses the Next's own SD card, as drive C. The card needs an MBR partition table and a FAT32 partition.

1. PUT FREEDOS ON THE CARD

bootdrive.zip has the FreeDOS files. They go in the root of the card. In NextBASIC:

CD "C:/"
.UNZIP /home/next186/bootdrive.zip

If you installed the PC in another directory, use that path. These are the same files as for PCXT.

2. INSTALL THE CORE

SPUN puts the core in /machines/next186. Hold C during a hard reset. Choose a free slot, press SPACE, choose Next186 PC and press ENTER. Then press ENTER on the slot to start it.

3. IF HDMI SHOWS NOTHING

The PC sends its own picture timing to HDMI, up to 70 Hz. Some displays do not take it. For those there is another build, which sends 640 x 480 at 60 Hz. In /machines/next186, rename two files for your board:

KS1: core.bit to core-dvi.bit, then core-compat.bit to core.bit
KS2: core2.bit to core2-dvi.bit, then core2-compat.bit to core2.bit
KS3: core3.bit to core3-dvi.bit, then core3-compat.bit to core3.bit

Then install the core in its slot again.

HDMI has no sound in either build. Use the audio socket.

4. IN THE PC

DRIVE opens the menu, and DRIVE again closes it.
RESET: a short press restarts the PC. Hold it for a second and release it to go back to the Next.
SYMBOL SHIFT types the symbols on the keys. EXTEND is Ctrl and GRAPH is Alt.
NMI and 1 to 9 or 0: F1 to F10. NMI, SYMBOL SHIFT and 1 or 2: F11 or F12.

Wait for the DOS prompt before you reset or switch off. Do not run SYS, FDISK or FORMAT on the card.

MORE

www.stalepixels.com/fpga/next186

SOURCE AND LICENCES

https://github.com/StalePixels/next186-for-SpecNext

The core is GPL version 3. CREDITS.TXT and NOTICES.TXT in /machines/next186 name everyone. The source of the FreeDOS programs is freedos-sources.zip, in the 0.1.2 release at https://github.com/StalePixels/PCXT-for-SpecNext
