; BIOS of Next186 for SpecNext, 32 KB at F8000h. For an 80186.
;
; Copyright (C) 2013 Nicolae Dumitrache, with changes by Gyorgy Szombathelyi:
; BIOS_Next186.asm of the Next186 SoC PC project, http://opencores.org/project,next186
; Changed for Next186 for SpecNext, December 2026: it is for NASM, it runs from
; ROM, and it has the core's SD card and start from KERNEL.SYS.
;
; This source file may be used and distributed without restriction provided that
; this copyright statement is not removed from the file and that any derivative
; work contains the original copyright notice and the associated disclaimer.
;
; This source file is free software; you can redistribute it and/or modify it
; under the terms of the GNU Lesser General Public License as published by the Free
; Software Foundation; either version 2.1 of the License, or (at your option) any
; later version.
;
; This source is distributed in the hope that it will be useful, but WITHOUT ANY
; WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
; PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details.
;
; You should have received a copy of the GNU Lesser General Public License along
; with this source; if not, download it from http://www.opencores.org/lgpl.shtml
;
; boot.inc and fat32lba.inc are under the GPL, version 2 or newer. The BIOS as a
; whole is under the GPL, version 3, as the core is.

		cpu	186

BIOS_SEG	equ	0xf000

; The BIOS's own RAM, just below the ROM. CS reaches it.
BIOS_RAM	equ	0x7f00
DISK_RAM	equ	0x7f40			; for disk.inc
		absolute BIOS_RAM
LoopsInMs:	resw	1			; rounds of kbc_loop in a millisecond
DisplayCode:	resw	1
MouseHandler:	resd	1
Packet:		resb	4
PacketCount:	resb	1
PacketSize:	resb	1

; BIOS data area, with DS = 40h
EquipmentWord	equ	0x10
MemorySize	equ	0x13
KbdFlags1	equ	0x17
KbdFlags2	equ	0x18
AltKpd		equ	0x19
HeadPtr		equ	0x1a
TailPtr		equ	0x1c
ActiveVideoMode	equ	0x49
ScreenWidth	equ	0x4a
RegenLength	equ	0x4c
PageOffset	equ	0x4e			; of the page that shows
CursorPos	equ	0x50			; column and row for each of 8 pages
CursorShape	equ	0x60
ActivePage	equ	0x62
PortAddress	equ	0x63
CrtPalette	equ	0x66
Ticks		equ	0x6c
Midnight	equ	0x70
CtrlBreak	equ	0x71
ResetFlag	equ	0x72
Buffer		equ	0x80			; start and end of the keyboard buffer
EndBuf		equ	0x82
ScreenRows	equ	0x84			; last row
ScanLinesChar	equ	0x85
EgaMiscInfo	equ	0x87
EgaMiscInfo2	equ	0x88
VgaFlags	equ	0x89
KbdFlags3	equ	0x96
UFPtr		equ	0x98
WaitCount	equ	0x9c
UWaitFlag	equ	0xa0
SaveTable	equ	0xa8

; The pages of the SRAM that the segments C000h to F000h have. The others have
; the page with their own number.
HIGH_PAGE	equ	18
VGA_SEG		equ	10			; A000h, on the first page of the VGA memory

		section	.text
		org	0x8000

		db	'Next186 for SpecNext BIOS', 0

;-----------------------------------------------------------------------

; Power on, reset, Ctrl+Alt+Del and INT 19h

start:
		cli
		cld
		mov	ax, cs
		mov	ss, ax
		mov	sp, BIOS_RAM

		mov	dx, 0x80		; page map
		xor	ax, ax
start_map:
		out	dx, ax
		inc	ax
		inc	dx
		cmp	dl, 0x8c
		jne	short start_map1
		mov	al, HIGH_PAGE
start_map1:
		cmp	dl, 0x90
		jb	short start_map
		mov	dx, 0x260		; no EMS page in any window
		mov	al, 0xff
start_ems:
		out	dx, al
		inc	dx
		cmp	dl, 0x64
		jb	short start_ems

		mov	al, 0xff		; no interrupts
		out	0x21, al
		out	0xa1, al
		xor	ax, ax
		out	0x70, ax		; interval counter off
		out	0x61, al		; speaker off
		mov	al, 0x36		; 18.2 Hz
		out	0x43, al
		mov	al, 0
		out	0x40, al
		out	0x40, al
		mov	cx, 4			; end what a warm start has interrupted
		mov	al, 0x20
start_eoi:
		out	0xa0, al
		out	0x20, al
		loop	start_eoi

; Interrupt table

		push	0
		pop	es
		xor	di, di
		mov	cx, 256
start_vectors:
		mov	ax, defint
		stosw
		mov	ax, cs
		stosw
		loop	start_vectors
		mov	di, 0x60*4		; 60h to 67h are for programs
		mov	cx, 16
		xor	ax, ax
		rep	stosw
		mov	ax, irqflush
		mov	[es:8*4], ax
		mov	[es:9*4], ax
		mov	[es:0x70*4], ax
		mov	[es:0x74*4], ax

; BIOS data area

		push	40h
		pop	ds
		push	ds
		pop	es
		xor	di, di
		xor	ax, ax
		mov	cx, 0x80
		rep	stosw
		mov	byte [EquipmentWord], 0x24	; 80x25 colour, PS/2 mouse
		mov	word [MemorySize], 640
		mov	al, 0x1e
		mov	[HeadPtr], al
		mov	[TailPtr], al
		mov	[Buffer], al
		mov	byte [EndBuf], 0x3e
		mov	word [PortAddress], 0x3d4
		mov	word [EgaMiscInfo], 0x0960	; 256 KB, switches of a colour display
		mov	word [VgaFlags], 0x0b31		; 400 lines, blinking, VGA
		mov	byte [KbdFlags3], 0x10		; 101 keys
		mov	word [SaveTable], savetable
		mov	[SaveTable+2], cs
		mov	word [cs:DisplayCode], 8	; colour VGA

; Throw away what the 8042 and the interrupt controllers still have.

		mov	al, KBC_NOMOUSE
		call	kbc_config
		call	kbc_flush
		mov	al, 0
		out	0x21, al
		out	0xa1, al
		mov	cx, 32
		sti
start_flush:
		loop	start_flush
		cli

; How fast is kbc_loop? The counter goes down by 2 at 1.193182 MHz.

		xor	bx, bx			; a wait that nothing ends
		mov	dx, 20
		call	kbc_loop
		call	read_timer
		mov	cx, ax
		mov	dx, 1000
		call	kbc_loop
		call	read_timer
		sub	cx, ax
		mov	dx, 2386364 >> 16
		mov	ax, 2386364 & 0xffff
		cmp	cx, 40			; the quotient has to fit
		jae	short start_speed
		mov	cx, 40
start_speed:
		div	cx
		mov	[cs:LoopsInMs], ax

		push	0
		pop	es
		mov	si, vectors
start_vector:
		cs	lodsw
		test	ax, ax
		jz	short start_video
		xchg	ax, di
		cs	lodsw
		mov	[es:di], ax
		jmp	short start_vector

start_video:
		mov	ax, 3
		int	0x10
		mov	al, KBC_NORMAL
		call	kbc_config
		sti				; keys count from here

		call	disk_init
		cli				; the core has set the mouse's pins by now
		call	mouse_init
		jmp	boot

; Latch and read counter 0 to AX
read_timer:
		mov	al, 0
		out	0x43, al
		in	al, 0x40
		mov	ah, al
		in	al, 0x40
		xchg	al, ah
		ret

vectors:
		dw	0x07*4, int07, 0x08*4, int08, 0x09*4, int09, 0x10*4, int10
		dw	0x11*4, int11, 0x12*4, int12, 0x13*4, int13, 0x14*4, int14
		dw	0x15*4, int15, 0x16*4, int16, 0x17*4, int17, 0x18*4, int18
		dw	0x19*4, int19, 0x1a*4, int1a, 0x1f*4, font8x8+128*8, 0x43*4, font8x16
		dw	0x70*4, int70, 0x74*4, int74, 0

savetable:	times	7 dd 0			; no tables of a program

defint:
		iret

irqflush:
		push	ax
		mov	al, 0x20
		out	0xa0, al
		out	0x20, al
		pop	ax
		iret

;-----------------------------------------------------------------------

; INT 07h: there is no 8087. Skip its instruction.

int07:
		push	ax
		push	bx
		push	ds
		push	bp
		mov	bp, sp
		lds	bx, [bp+8]
int07_prefix:
		mov	al, [bx]
		inc	bx
		and	al, 0xf8
		cmp	al, 0xd8		; ESC
		jne	short int07_prefix
		cmp	byte [bx], 0xc0		; mod, reg and r/m
		sbb	al, al
		and	al, [bx]
		and	ax, 0xc7
		cmp	al, 6
		jne	short int07_length
		mov	al, 0x80
int07_length:
		shr	al, 6			; bytes of the address
		inc	ax
		add	ax, bx
		mov	[bp+8], ax
		pop	bp
		pop	ds
		pop	bx
		pop	ax
		iret

;-----------------------------------------------------------------------

; INT 08h, 18.2 times a second

int08:
		push	ds
		push	ax
		push	40h
		pop	ds
		add	word [Ticks], 1
		adc	word [Ticks+2], 0
		cmp	word [Ticks+2], 0x18
		jne	short int08_user
		cmp	word [Ticks], 0xb0	; 24 hours
		jne	short int08_user
		xor	ax, ax
		mov	[Ticks], ax
		mov	[Ticks+2], ax
		inc	ax
		mov	[Midnight], al
int08_user:
		int	0x1c
		mov	al, 0x20
		out	0x20, al
		pop	ax
		pop	ds
		iret

;-----------------------------------------------------------------------

; INT 11h, equipment, and INT 12h, memory in KB

int11:
		push	ds
		push	40h
		pop	ds
		mov	ax, [EquipmentWord]
		pop	ds
		iret
int12:
		push	ds
		push	40h
		pop	ds
		mov	ax, [MemorySize]
		pop	ds
		iret

; INT 14h and INT 17h: there are no serial and printer ports

int14:
		mov	ah, 0x80		; time out
		iret
int17:
		mov	ah, 1			; time out
		iret

;-----------------------------------------------------------------------

; INT 15h

int15:
		cmp	ah, 0x4f		; a key: leave it as it is
		je	short int15_ret
		push	bp
		mov	bp, sp
		push	ds
		push	si
		push	40h
		pop	ds
		cmp	ah, 0xc2
		je	short int15_mouse
		cmp	ah, 0x86
		je	short int15_wait
		cmp	ah, 0x83
		je	short int15_event
		cmp	ah, 0x88
		je	short int15_extended
		cmp	ah, 0xc0
		je	short int15_config
		cmp	ah, 0x80		; 80h to 82h, 90h and 91h: nothing to do
		jb	short int15_none
		cmp	ah, 0x83
		jb	short int15_ok
		cmp	ah, 0x90
		je	short int15_ok
		cmp	ah, 0x91
		je	short int15_ok
int15_none:
		mov	ah, 0x86
int15_error:
		or	byte [bp+6], 1		; carry in the caller's flags
		jmp	short int15_exit
int15_ok:
		mov	ah, 0
int15_good:
		and	byte [bp+6], ~1
int15_exit:
		pop	si
		pop	ds
		pop	bp
int15_ret:
		iret

int15_mouse:
		call	mouse15
		test	ah, ah
		jz	short int15_good
		jmp	short int15_error

int15_extended:					; no memory above 1 MB
		xor	ax, ax
		jmp	short int15_good

int15_config:
		push	cs
		pop	es
		mov	bx, SysParams
		jmp	short int15_ok

; 83h: AL=0 sets bit 7 of ES:BX in CX:DX microseconds. AL=1 stops that.
int15_event:
		test	al, al
		jnz	short int15_cancel
		call	start_wait
		jc	short int15_none
		jmp	short int15_ok
int15_cancel:
		mov	byte [UWaitFlag], 0
		xor	ax, ax
		out	0x70, ax
		jmp	short int15_ok

; 86h: wait CX:DX microseconds
int15_wait:
		push	es
		push	bx
		push	ds
		pop	es
		mov	bx, UWaitFlag
		call	start_wait
		pop	bx
		pop	es
		jc	short int15_none
int15_wait1:
		sti
		hlt
		test	byte [UWaitFlag], 0x80
		jz	short int15_wait1
		mov	byte [UWaitFlag], 0
		jmp	short int15_ok

; Carry: there is a wait already.
start_wait:
		cli
		test	byte [UWaitFlag], 1
		stc
		jnz	short start_wait1
		mov	byte [UWaitFlag], 1
		mov	[UFPtr], bx
		mov	[UFPtr+2], es
		mov	[WaitCount], dx
		mov	[WaitCount+2], cx
		mov	ax, 1000 - 1
		out	0x70, ax
		clc
start_wait1:
		sti
		ret

SysParams:	dw	8			; length
		db	MODEL, 0, 0
		db	0x50			; two interrupt controllers, INT 15h with each key
		db	0x40			; INT 16h function 09h
		db	0, 0, 0

;-----------------------------------------------------------------------

; INT 1Ah: the timer ticks. There is no clock with a battery.

int1a:
		push	bp
		mov	bp, sp
		push	ds
		push	40h
		pop	ds
		and	byte [bp+6], ~1
		cmp	ah, 1
		ja	short int1a_none
		je	short int1a_set
		mov	dx, [Ticks]
		mov	cx, [Ticks+2]
		mov	al, [Midnight]
		jmp	short int1a_exit
int1a_set:
		mov	[Ticks], dx
		mov	[Ticks+2], cx
int1a_exit:
		mov	byte [Midnight], 0
int1a_ret:
		pop	ds
		pop	bp
		iret
int1a_none:
		or	byte [bp+6], 1
		jmp	short int1a_ret

;-----------------------------------------------------------------------

; INT 70h, each millisecond while a wait runs

int70:
		push	ds
		push	ax
		push	40h
		pop	ds
		test	byte [UWaitFlag], 1
		jz	short int70_stop
		sub	word [WaitCount], 1000
		sbb	word [WaitCount+2], 0
		jnc	short int70_exit
		mov	byte [UWaitFlag], 0
		push	bx
		push	ds
		lds	bx, [UFPtr]
		or	byte [bx], 0x80
		pop	ds
		pop	bx
int70_stop:
		xor	ax, ax
		out	0x70, ax
int70_exit:
		mov	al, 0x20
		out	0xa0, al
		out	0x20, al
		pop	ax
		pop	ds
		iret

;-----------------------------------------------------------------------

%include "keyboard.inc"
%include "mouse.inc"
%include "video.inc"
%include "graphics.inc"
%include "disk.inc"
%include "boot.inc"
%include "palette.inc"
%include "fonts.inc"

;-----------------------------------------------------------------------

MODEL		equ	0xfb			; an XT with the big keyboard

		times	0x7ff0 - ($ - $$) db 0
		jmp	BIOS_SEG:start		; F000:FFF0
		db	'12/22/26'
		db	0
		db	MODEL
		db	0			; build.sh makes the sum of all bytes 0
