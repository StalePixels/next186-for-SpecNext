# The PC as software sees it

## Memory

The CPU has 1 MB in sixteen 64 KB segments. Each segment shows one 64 KB page of the SRAM. The page map can change that.

| PC address | SRAM page at start | Content |
|---|---|---|
| 00000h to 9FFFFh | 0 to 9 | RAM |
| A0000h to BFFFFh | 10, 11 | VGA memory. Planar modes use pages 10 to 13 |
| C0000h to CFFFFh | 18 | EMS page frame, four windows of 16 KB. RAM where a window is off. The page map does not change it |
| D0000h to EBFFFh | 19, 20 | RAM that DOS uses as UMB memory |
| EC000h to EFFFFh | 20 | RAM |
| F0000h to F7FFFh | 21 | RAM. The page map does not change it |
| F8000h to FFFFFh | 21 | BIOS, 32 KB. Writes to it are ignored |

An address above FFFFFh is the same as one from 00000h, as on an 8086.

The Next firmware loads `bios.bin`, 32 KB, into SRAM pages 8 and 9 of 16 KB. A small program in the core copies it to F8000h and checks it before the BIOS starts. Its bytes must add up to 0 (the low 8 bits), and the byte at 7FF0h, where the CPU starts, must be EAh, a far jump.

The core needs 2 MB of SRAM.

EMS memory is SRAM pages 14 to 17: 16 pages of 16 KB, 0 to 15. A higher page number gives one of these again. The KS3 has 4 MB of SRAM, and there EMS is SRAM pages 32 to 63: 128 pages, 0 to 127. The PC does not use SRAM pages 22 to 31. The HDMI build keeps its frames there.

The program in the core uses 00600h to 009FFh. The memory holds other values than 0 when the BIOS starts. A reset does not change the memory, the page map or the EMS windows.

## Ports

| Port | Width | Use |
|---|---|---|
| 20h, 21h, A0h, A1h | byte | Interrupt controllers, as in upstream `PIC_8259.v` |
| 40h to 43h | byte | Timer: counters 0 and 2, modes 0, 2, 3 and 4. Modes 1 and 5 work as 0 and 4 |
| 60h, 64h | byte | Keyboard and PS/2 mouse, 8042, below |
| 61h | byte | Speaker, bits 1 and 0 |
| 70h | word | Interval counter at 1 MHz with INT 70h, as upstream |
| 80h to 8Fh | word | Page map: the SRAM page of segment 0 to 15. Writes to 8Ch and 8Fh are ignored |
| 260h to 263h | byte | EMS: the 16 KB page in window 0 to 3 of C0000h. FFh turns the window off. The layout is that of the Lo-tech EMS card. Write only |
| 300h | byte, word | SD card data, below |
| 302h | byte | SD card control, below |
| 306h | byte | A write locks the BIOS. The program in the core does it |
| 378h | byte, word | Covox. A word is left (low byte) and right |
| 388h to 38Bh | byte | OPL3. AdLib is 388h and 389h. A read takes until the next microsecond, so programs that count reads to wait get about the time of an ISA bus |
| 3B4h, 3B5h, 3BAh, 3C0h to 3CFh, 3D4h, 3D5h, 3DAh | byte, word | VGA, below |

The core looks at ten address bits, as an IBM PC does. A port that is not in the table reads as FFh.

Interrupts: timer IRQ 0, keyboard IRQ 1, interval counter IRQ 8, mouse IRQ 12.

## VGA

The registers mean what they mean on an IBM VGA, and the mode tables of a VGA BIOS work. The differences are:

- The dot clock is always 25 MHz, and a character is always 8 dots wide. 3C2h sets only the polarity of the syncs, bits 7 and 6. 3CCh reads them back.
- Text and the CGA modes show the memory at B8000h, and the other modes the memory at A0000h. The CPU sees B8000h to BFFFFh as plain bytes in every mode. CRTC 17h bit 0 = 0 chooses a CGA mode.
- Modes with 256 colours are 320 dots wide.
- The colours of the CGA modes come from the attribute controller. There is no port 3D9h.
- The font is in a memory of its own, not in plane 2. A word written to 3CBh chooses the character. Each byte written to or read from 3CBh is then its next line, 16 for each character. At power-up the memory has an 8 x 16 font.
- These have no effect: the border colour, the colour plane enable register, the mono underline, the second font and the skew bits.

## Keyboard and mouse

The status at 64h has bit 0 when a byte waits, bit 5 when it is from the mouse, and bit 1 while a byte goes to the mouse. The 8042 has the commands 20h, 60h, A7h, A8h, ADh, AEh, D4h and FEh, which resets the PC. In the configuration byte, bits 0 and 1 turn IRQ 1 and IRQ 12 on, and bits 4 and 5 stop the keyboard and the mouse. After a reset both are stopped, and the interrupts are off.

The keyboard sends set 1 codes and repeats a key that is held. It answers FAh to each byte written to 60h, and does nothing else with it.

## SD card

The core has an SPI port and no disk controller. The BIOS sends the card's commands.

300h, data. A write sends the byte, or the word with its low byte first, and keeps what comes back. A read gives what came back. With auto-read on, a read also starts the next transfer of the same width, sending FFh, so `REP INSW` reads a block. The CPU waits when it comes before the transfer has ended.

302h, control, write:

| Bit | Meaning |
|---|---|
| 0 | 1 selects the card |
| 1 | 1 for the full clock, 0 for the start-up clock of 400 kHz or less |
| 2 | 1 turns auto-read on |

302h, read: bit 0 is 1 while a transfer runs. A write to 302h waits for the end of the transfer.
