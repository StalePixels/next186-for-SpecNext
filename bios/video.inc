; INT 10h, for the VGA of rtl/vga_card.v.
; From BIOS_Next186.asm, Copyright (C) 2013 Nicolae Dumitrache, LGPL 2.1 or later,
; see bios.asm.
;
; Every function gets DS = 40h, and CS is F000h. The BIOS's own variables are in
; the RAM below the ROM and are reached with CS.

int10:
		sti
		cld
		push	ds
		push	si
		push	40h
		pop	ds
		cmp	ah, 0x0e		; DOS uses it for each character
		je	short int10_tty
		cmp	ah, 0x1b
		ja	short int10_exit
		mov	si, ax
		shr	si, 7
		and	si, 0x1fe
		call	[cs:vidtbl+si]
int10_exit:
		pop	si
		pop	ds
		iret
int10_tty:
		call	write_tty
		pop	si
		pop	ds
		iret

vidtbl:
		dw	setmode, setcursor, curpos, getcurpos, lightpen, apage, scrollup, scrolldn
		dw	readchar, writecharattr, writechar, setcolorpalette, writepixel, readpixel, write_tty, readmode
		dw	pal, chargen, special, writestr, nullproc, nullproc, nullproc, nullproc
		dw	nullproc, nullproc, getdcc, querystatus

;---------------- fn 00h, set video mode

; One row for each mode, with the register values of the IBM VGA. They are the
; values in SeaBIOS (vgasrc/stdvgamodes.c, LGPL 3).
		struc	mode
.number:	resb	1
.misc:		resb	1
.sequencer:	resb	4			; registers 1 to 4
.crtc:		resb	25
.attr:		resb	20
.gc:		resb	9
.regen:		resw	1
.palette:	resw	1
.size:
		endstruc

ModeTab:
		db	0x00
		db	0x67, 0x08, 0x03, 0x00, 0x02
		db	0x2d, 0x27, 0x28, 0x90, 0x2b, 0xa0, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x14, 0x1f, 0x96, 0xb9, 0xa3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x0c, 0x00, 0x0f, 0x08
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x0f, 0xff
		dw	0x0800, PalVGA
		db	0x01
		db	0x67, 0x08, 0x03, 0x00, 0x02
		db	0x2d, 0x27, 0x28, 0x90, 0x2b, 0xa0, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x14, 0x1f, 0x96, 0xb9, 0xa3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x0c, 0x00, 0x0f, 0x08
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x0f, 0xff
		dw	0x0800, PalVGA
		db	0x02
		db	0x67, 0x00, 0x03, 0x00, 0x02
		db	0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x28, 0x1f, 0x96, 0xb9, 0xa3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x0c, 0x00, 0x0f, 0x08
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x0f, 0xff
		dw	0x1000, PalVGA
		db	0x03
		db	0x67, 0x00, 0x03, 0x00, 0x02
		db	0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x28, 0x1f, 0x96, 0xb9, 0xa3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x0c, 0x00, 0x0f, 0x08
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x0f, 0xff
		dw	0x1000, PalVGA
		db	0x04
		db	0x63, 0x09, 0x03, 0x00, 0x02
		db	0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xa2, 0xff
		db	0x00, 0x13, 0x15, 0x17, 0x02, 0x04, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x01, 0x00, 0x03, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x0f, 0x0f, 0xff
		dw	0x4000, PalEGA
		db	0x05
		db	0x63, 0x09, 0x03, 0x00, 0x02
		db	0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xa2, 0xff
		db	0x00, 0x13, 0x15, 0x17, 0x02, 0x04, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x01, 0x00, 0x03, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x0f, 0x0f, 0xff
		dw	0x4000, PalEGA
		db	0x06
		db	0x63, 0x01, 0x01, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xc2, 0xff
		db	0x00, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x01, 0x00, 0x01, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x0f, 0xff
		dw	0x4000, PalEGA
		db	0x0d
		db	0x63, 0x09, 0x0f, 0x00, 0x06
		db	0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xe3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x01, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0x2000, PalEGA
		db	0x0e
		db	0x63, 0x01, 0x0f, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xe3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x01, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0x4000, PalEGA
		db	0x0f			; bits 0 and 2 of a colour choose, as planes 1 and 3 do not count
		db	0xa3, 0x01, 0x0f, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x83, 0x85, 0x5d, 0x28, 0x0f, 0x63, 0xba, 0xe3, 0xff
		db	0x00, 0x08, 0x00, 0x08, 0x18, 0x18, 0x18, 0x18, 0x00, 0x08, 0x00, 0x08, 0x18, 0x18, 0x18, 0x18, 0x01, 0x00, 0x05, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0x8000, PalMono
		db	0x10
		db	0xa3, 0x01, 0x0f, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x83, 0x85, 0x5d, 0x28, 0x0f, 0x63, 0xba, 0xe3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x01, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0x8000, PalVGA
		db	0x11
		db	0xe3, 0x01, 0x0f, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xea, 0x8c, 0xdf, 0x28, 0x00, 0xe7, 0x04, 0xe3, 0xff
		db	0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x00, 0x3f, 0x01, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0xa000, PalVGA
		db	0x12
		db	0xe3, 0x01, 0x0f, 0x00, 0x06
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xea, 0x8c, 0xdf, 0x28, 0x00, 0xe7, 0x04, 0xe3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x01, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff
		dw	0xa000, PalVGA
		db	0x13
		db	0x63, 0x01, 0x0f, 0x00, 0x0e
		db	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x9c, 0x8e, 0x8f, 0x28, 0x40, 0x96, 0xb9, 0xa3, 0xff
		db	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x41, 0x00, 0x0f, 0x00
		db	0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x05, 0x0f, 0xff
		dw	0x0000, Pal256
ModeTabEnd:

setmode:
		pusha
		push	es
		mov	bl, al			; bit 7: keep the memory
		and	al, 0x7f
		mov	si, ModeTab
setmode_find:
		cmp	al, [cs:si+mode.number]
		je	short setmode_found
		add	si, mode.size
		cmp	si, ModeTabEnd
		jb	short setmode_find
		jmp	setmode_exit

setmode_found:
		mov	[ActiveVideoMode], al
		add	bl, bl
		rcl	byte [EgaMiscInfo], 1
		ror	byte [EgaMiscInfo], 1

		mov	dx, 0x3c2
		mov	al, [cs:si+mode.misc]
		out	dx, al
		mov	dl, 0xc4		; sequencer
		mov	ax, 0x0300
		out	dx, ax
		lea	bx, [si+mode.sequencer]
		mov	cx, 4
		inc	ax
		call	setregs
		mov	dl, 0xd4		; CRTC
		mov	ax, 0x0011		; registers 0 to 7 can be written
		out	dx, ax
		lea	bx, [si+mode.crtc]
		mov	cl, 25
		mov	al, 0
		call	setregs
		mov	dl, 0xce		; graphics controller
		lea	bx, [si+mode.gc]
		mov	cl, 9
		mov	al, 0
		call	setregs
		mov	dl, 0xda		; attribute controller
		in	al, dx
		mov	dl, 0xc0
		lea	bx, [si+mode.attr]
		mov	ah, 0
setmode_attr:
		mov	al, ah
		out	dx, al
		mov	al, [cs:bx]
		out	dx, al
		inc	bx
		inc	ah
		cmp	ah, 20
		jb	short setmode_attr
		mov	al, 0x14		; colour select
		out	dx, al
		mov	al, 0
		out	dx, al
		mov	al, 0x20
		out	dx, al
		mov	dl, 0xc6
		mov	al, 0xff
		out	dx, al

		mov	al, [cs:si+mode.crtc+1]
		mov	ah, 0
		inc	ax
		cmp	byte [ActiveVideoMode], 0x13
		jne	short setmode_width
		shr	ax, 1			; a character of the CRTC is 4 dots here
setmode_width:
		mov	[ScreenWidth], ax
		mov	ax, [cs:si+mode.regen]
		mov	[RegenLength], ax
		xor	ax, ax
		mov	[PageOffset], ax
		mov	[ActivePage], al
		push	ds
		pop	es
		mov	di, CursorPos
		mov	cx, 8
		rep	stosw			; every page's cursor at 0

		mov	dx, 0x80 + VGA_SEG
		mov	ax, VGA_SEG
		out	dx, ax
		inc	dx
		inc	ax
		out	dx, ax

		test	byte [EgaMiscInfo], 0x80
		jnz	short setmode_font0

; Clear the memory.
		mov	al, [ActiveVideoMode]
		push	0xb800
		pop	es
		mov	cx, 0x4000
		xor	di, di
		cmp	al, 0x0d
		mov	ax, 0
		jae	short setmode_a000
		cmp	byte [ActiveVideoMode], 4
		jae	short setmode_clear
		mov	ax, 0x0720
setmode_clear:
		rep	stosw
		jmp	short setmode_font0
setmode_a000:					; the CPU's 64 KB are all four planes, or mode 13h
		push	0xa000
		pop	es
		mov	ch, 0x80
		rep	stosw

setmode_font0:
		cmp	byte [ActiveVideoMode], 4
		mov	ax, 0x1114		; 8x16 text font
		jb	short setmode_font
		mov	al, 0x23		; 8x8, 8x14 or 8x16 for graphics
		cmp	byte [ActiveVideoMode], 0x0f
		jb	short setmode_font
		mov	al, 0x22
		cmp	byte [ActiveVideoMode], 0x11
		jb	short setmode_font
		mov	al, 0x24
		cmp	byte [ActiveVideoMode], 0x13
		jb	short setmode_font
		mov	al, 0x23
setmode_font:
		int	0x10
		mov	ah, 1
		mov	cx, 0x0607
		int	0x10			; cursor

		test	byte [VgaFlags], 8	; no default palette?
		jnz	short setmode_color
		push	cs
		pop	es
		mov	dx, [cs:si+mode.palette]
		mov	cx, 0x40
		cmp	dx, Pal256
		jne	short setmode_dac
		mov	ch, 1
		mov	cl, 0
setmode_dac:
		xor	bx, bx
		mov	ax, 0x1012
		int	0x10
setmode_color:
		mov	byte [CrtPalette], 0x30
setmode_exit:
		pop	es
		popa
nullproc:
		ret

; Writes CX values from CS:BX to the registers from AL on, at port DX.
setregs:
		mov	ah, [cs:bx]
		out	dx, ax
		inc	bx
		inc	ax
		loop	setregs
		ret

;---------------- fn 01h, set cursor shape
; CH = first line, bit 5 hides the cursor. CL = last line. Lines of an 8 line
; character are stretched when the font has 16.
setcursor:
		push	ax
		push	dx
		push	cx
		mov	[CursorShape], cx
		test	byte [ScanLinesChar], 0x10
		jz	short setcursor1
		test	cx, 0x1818
		jnz	short setcursor1
		mov	al, ch
		and	al, 0x20
		and	ch, 7
		add	cx, cx
		test	ch, ch
		jz	short setcursor2
		inc	ch			; 6 to 7 becomes 13 to 14
setcursor2:
		or	ch, al
setcursor1:
		mov	dx, 0x3d4
		mov	al, 0x0a
		mov	ah, ch
		out	dx, ax
		inc	ax
		mov	ah, cl
		out	dx, ax
		pop	cx
		pop	dx
		pop	ax
		ret

;---------------- fn 02h, set cursor position: BH page, DH row, DL column
curpos:
		push	bx
		shr	bx, 7
		and	bx, 0x0e
		mov	[CursorPos+bx], dx
		shr	bl, 1
		cmp	bl, [ActivePage]
		jne	short curpos_exit
		call	hwcursor
curpos_exit:
		pop	bx
		ret

; Puts the cursor of the CRTC at DX. Changes BX.
hwcursor:
		cmp	byte [ActiveVideoMode], 3
		ja	short hwcursor2
		push	ax
		push	dx
		mov	al, dh
		mul	byte [ScreenWidth]
		mov	dh, 0
		add	ax, dx
		mov	bx, [PageOffset]
		shr	bx, 1
		add	bx, ax
		mov	dx, 0x3d4
		mov	ah, bl
		mov	al, 0x0f
		out	dx, ax
		mov	ah, bh
		dec	ax
		out	dx, ax
		pop	dx
		pop	ax
hwcursor2:
		ret

;---------------- fn 03h, get cursor position and shape
getcurpos:
		push	bx
		shr	bx, 7
		and	bx, 0x0e
		mov	dx, [CursorPos+bx]
		mov	cx, [CursorShape]
		pop	bx
		ret

;---------------- fn 04h, light pen: not there
lightpen:
		mov	ah, 0
		ret

;---------------- fn 05h, show page AL
; The start address counts characters in a text mode, and bytes of a plane in a
; planar mode. The other modes have one page.
apage:
		pusha
		and	ax, 7
		mov	bl, [ActiveVideoMode]
		cmp	bl, 4
		jb	short apage_text
		cmp	bl, 0x0d
		jb	short apage_exit
		cmp	bl, 0x11
		jae	short apage_exit
		mov	[ActivePage], al
		mul	word [RegenLength]
		mov	[PageOffset], ax
		jmp	short apage1
apage_text:
		mov	[ActivePage], al
		shl	ax, 12
		mov	[PageOffset], ax
		shr	ax, 1
apage1:
		mov	bx, ax
		mov	dx, 0x3d4
		mov	ah, bh
		mov	al, 0x0c
		out	dx, ax
		mov	ah, bl
		inc	ax
		out	dx, ax
		mov	bl, [ActivePage]
		mov	bh, 0
		add	bx, bx
		mov	dx, [CursorPos+bx]
		call	hwcursor
apage_exit:
		popa
		ret

;---------------- fn 06h and 07h, scroll a window up or down
; AL lines, 0 clears. BH attribute of the new lines. CX top left, DX bottom right.
scrollup:
		pusha
		push	es
		mov	si, 0
		call	scr_params
		jc	short scroll_exit
		jmp	short scroll_go
scrolldn:
		pusha
		push	es
		mov	si, 1
		call	scr_params
		jc	short scroll_exit
		mov	al, ch			; start at the last row and go up
		cbw
		push	dx
		mul	dx
		pop	dx
		add	di, ax
		neg	dx
		neg	si
; DI row to write, CL columns, CH rows - 1, SI distance to the source, DX bytes
; for a row, BL lines to scroll, BH attribute.
scroll_go:
		push	0xb800
		pop	es
		push	es
		pop	ds
		sub	ch, bl			; rows to move - 1
		jb	short scroll_all
		test	bl, bl
		jz	short scroll_all
		add	si, di
		mov	bp, cx
scroll_row:
		push	si
		push	di
		mov	cx, bp
		mov	ch, 0
		rep	movsw
		pop	di
		pop	si
		add	si, dx
		add	di, dx
		sub	bp, 0x100
		jnc	short scroll_row
		mov	cx, bp			; CH = -1
scroll_all:					; clear CH + BL + 1 rows
		add	bl, ch
		mov	al, ' '
		mov	ah, bh
		mov	bh, cl
scroll_blank:
		push	di
		mov	cl, bh
		mov	ch, 0
		rep	stosw
		pop	di
		add	di, dx
		dec	bl
		jns	short scroll_blank
scroll_exit:
		pop	es
		popa
		ret

; Turns the window into the registers of scroll_go. Carry: nothing to do, or a
; graphics mode, and then the work is done. SI = 1 is for down.
scr_params:
		mov	bl, al
		cmp	dl, [ScreenWidth]	; keep the window on the screen
		jb	short scr_col
		mov	dl, [ScreenWidth]
		dec	dx
scr_col:
		cmp	dh, [ScreenRows]
		jbe	short scr_row
		mov	dh, [ScreenRows]
scr_row:
		sub	dl, cl			; columns - 1
		jc	short scr_ret
		sub	dh, ch			; rows - 1
		jc	short scr_ret
		cmp	byte [ActiveVideoMode], 4
		jb	short scr_text
		mov	ax, [PageOffset]
		call	gfx_scroll
		stc
		ret
scr_text:
		mov	al, ch
		mul	byte [ScreenWidth]
		mov	ch, 0
		add	ax, cx
		add	ax, ax
		add	ax, [PageOffset]
		mov	di, ax
		mov	cx, dx
		inc	cx			; the columns are 1 to 128
		mov	al, bl
		mul	byte [ScreenWidth]
		add	ax, ax
		mov	si, ax
		mov	dx, [ScreenWidth]
		add	dx, dx
		clc
scr_ret:
		ret

;---------------- fn 08h, read character and attribute at the cursor of page BH
readchar:
		cmp	byte [ActiveVideoMode], 4
		jae	gfx_read
		push	bx
		call	textaddr
		mov	ax, [bx]
		pop	bx
		ret

; Input: BH page, DS = 40h. Output: DS:BX, the character at the page's cursor.
textaddr:
		push	ax
		push	dx
		and	bx, 0x700
		mov	dx, bx			; page * 256
		shr	bx, 7
		mov	bx, [CursorPos+bx]
		mov	al, bh
		mul	byte [ScreenWidth]
		mov	bh, 0
		add	bx, ax
		add	bx, bx
		shl	dx, 4			; 4 KB for a page
		add	bx, dx
		push	0xb800
		pop	ds
		pop	dx
		pop	ax
		ret

;---------------- fn 09h, write CX times character AL with attribute BL
writecharattr:
		cmp	byte [ActiveVideoMode], 4
		jae	gfx_write
		pusha
		push	es
		mov	ah, bl
		call	textaddr
		push	ds
		pop	es
		mov	di, bx
		rep	stosw
		pop	es
		popa
		ret

;---------------- fn 0Ah, write CX times character AL
writechar:
		cmp	byte [ActiveVideoMode], 4
		jae	gfx_write
		jcxz	wc_exit
		push	bx
		push	cx
		call	textaddr
wc_next:
		mov	[bx], al
		add	bx, 2
		loop	wc_next
		pop	cx
		pop	bx
wc_exit:
		ret

;---------------- fn 0Bh, CGA colours: BH=0 background BL, BH=1 palette BL
; The colours are in the attribute registers 0 to 3. Bit 4 makes one bright.
setcolorpalette:
		pusha
		mov	dx, [CrtPalette]	; DL bits 0 to 4 background, bit 5 palette
		test	bh, bh
		jnz	short scp_palette
		and	dl, 0x20
		and	bl, 0x1f
		jmp	short scp_set
scp_palette:
		and	dl, 0x1f
		shl	bl, 5
		and	bl, 0x20
scp_set:
		or	dl, bl
		mov	[CrtPalette], dl
		mov	cl, dl
		mov	bl, 0
		mov	bh, cl			; colour 8 to 15 is 10h to 17h here
		and	bh, 0x0f
		test	bh, 8
		jz	short scp_back
		add	bh, 8
scp_back:
		call	setonereg
		cmp	byte [ActiveVideoMode], 6
		jae	short scp_exit
		mov	bh, cl
		and	bh, 0x10
		shr	cl, 5
		and	cl, 1
		or	bh, cl			; 2, 4, 6 or 3, 5, 7
scp_next:
		add	bh, 2
		inc	bx
		call	setonereg
		cmp	bl, 3
		jb	short scp_next
scp_exit:
		popa
		ret

; fn 0Ch and 0Dh, write and read a dot: gfx_put and gfx_get for the graphics modes
writepixel:
		cmp	byte [ActiveVideoMode], 4
		jae	gfx_put
		ret
readpixel:
		cmp	byte [ActiveVideoMode], 4
		jae	gfx_get
		ret

;---------------- fn 0Eh, write character AL as on a teletype. BL is its colour in a
; graphics mode
write_tty:
		push	ax
		push	bx
		push	cx
		push	dx
		push	es
tty_pause:
		test	byte [KbdFlags2], PauseOn
		jnz	short tty_pause
		mov	ah, bl
		mov	bl, [ActivePage]
		mov	bh, 0
		add	bx, bx
		mov	dx, [CursorPos+bx]
		mov	cx, 0
		call	tty
		mov	[CursorPos+bx], dx
		call	hwcursor
		pop	es
		pop	dx
		pop	cx
		pop	bx
		pop	ax
		ret

; Writes AL at DX and moves DX. CL = 1 also writes the attribute AH. In a graphics
; mode AH is the colour.
; BX is twice the page. Changes AX, ES.
tty:
		cmp	al, 0x0d
		ja	short tty_char
		je	short tty_cr
		cmp	al, 0x0a
		je	short tty_lf
		cmp	al, 8
		je	short tty_bs
		cmp	al, 7
		je	short tty_ret
tty_char:
		cmp	byte [ActiveVideoMode], 4
		jae	short tty_graphics
		push	di
		push	0xb800
		pop	es
		mov	di, ax
		mov	al, dh
		mul	byte [ScreenWidth]
		add	al, dl
		adc	ah, 0
		add	ax, ax
		xchg	ax, di			; DI place in the page, AX character
		push	bx
		shl	bx, 11
		add	di, bx
		pop	bx
		mov	[es:di], al
		test	cl, cl
		jz	short tty_noattr
		mov	[es:di+1], ah
tty_noattr:
		pop	di
tty_next:
		inc	dx
		cmp	dl, [ScreenWidth]
		jb	short tty_ret
		mov	dl, 0
tty_lf:
		cmp	dh, [ScreenRows]
		jae	short tty_scroll
		inc	dh
tty_ret:
		ret
tty_cr:
		mov	dl, 0
		ret
tty_bs:
		sub	dl, 1
		adc	dl, 0
		ret

; Move the page one row up. The new row gets the attribute at the cursor.
tty_scroll:
		cmp	byte [ActiveVideoMode], 4
		jae	short tty_gscroll
		pusha
		push	ds
		mov	al, dh
		mul	byte [ScreenWidth]
		mov	cx, ax			; words to move
		mov	di, bx
		shl	di, 11
		mov	dx, [ScreenWidth]
		mov	si, di
		add	si, dx
		add	si, dx
		push	0xb800
		pop	es
		push	es
		pop	ds
		rep	movsw
		mov	ah, [di+1]
		mov	al, ' '
		mov	cx, dx
		rep	stosw
		pop	ds
		popa
		ret

tty_graphics:
		cmp	dh, [ScreenRows]
		ja	tty_next
		cmp	dl, [ScreenWidth]
		jae	tty_next
		push	cx
		mov	cx, 1
		call	gfx_char
		pop	cx
		jmp	tty_next

tty_gscroll:					; the new row is black
		pusha
		call	gfx_base
		mov	bx, 1
		xor	cx, cx
		xor	si, si
		mov	dl, [ScreenWidth]
		dec	dx
		mov	dh, [ScreenRows]
		call	gfx_scroll
		popa
		ret

;---------------- fn 0Fh, get mode
readmode:
		mov	al, [EgaMiscInfo]
		and	al, 0x80
		or	al, [ActiveVideoMode]
		mov	ah, [ScreenWidth]
		mov	bh, [ActivePage]
		ret

;---------------- fn 10h, palette
paltable:
		dw	setonereg, palexit, setallreg, setblink, palexit, palexit, palexit, readonereg
		dw	readoverscan, readallreg, palexit, palexit, palexit, palexit, palexit, palexit
		dw	setoneDAC, palexit, setblockDAC, paging, palexit, readoneDAC, palexit, readblockDAC
		dw	setPELmask, getPELmask, getpaging, grayscale

pal:
		cmp	al, 0x1b
		ja	short palexit
		mov	si, ax
		add	si, si
		jmp	[cs:paltable+si-0x2000]
palexit:
		ret

setonereg:
		pusha
		mov	dx, 0x3da
		in	al, dx
		mov	dx, 0x3c0
		mov	al, bl
		out	dx, al
		mov	al, bh
		out	dx, al
		popa
		ret

setallreg:
		pusha
		mov	si, dx
		mov	dx, 0x3da
		in	al, dx
		mov	dx, 0x3c0
		mov	bl, 0
setallreg1:
		mov	al, bl
		out	dx, al
		es	lodsb
		out	dx, al
		inc	bx
		cmp	bl, 16
		jb	short setallreg1
		popa
		ret

setblink:
		pusha
		mov	dx, 0x3da
		in	al, dx
		mov	dx, 0x3c0
		mov	al, 0x10
		out	dx, al
		inc	dx
		in	al, dx
		dec	dx
		shl	bl, 3
		xor	al, bl
		and	al, ~8
		xor	al, bl
		out	dx, al
		shl	al, 2
		xor	al, [VgaFlags]
		and	al, 0x20
		xor	[VgaFlags], al
		popa
		ret

readonereg:
		push	dx
		push	ax
		mov	dx, 0x3da
		in	al, dx
		mov	dx, 0x3c0
		mov	al, bl
		out	dx, al
		inc	dx
		in	al, dx
		dec	dx
		out	dx, al
		mov	bh, al
		pop	ax
		pop	dx
		ret

readallreg:
		pusha
		mov	di, dx
		mov	bl, 0
readallreg1:
		call	readonereg
		mov	al, bh
		stosb
		inc	bx
		cmp	bl, 16
		jne	short readallreg1
		mov	al, 0			; border colour
		stosb
		popa
		ret

readoverscan:
		mov	bh, 0
		ret

setoneDAC:
		push	ax
		push	dx
		xchg	ax, dx
		mov	al, bl
		mov	dx, 0x3c8
		out	dx, al
		inc	dx
		mov	al, ah
		out	dx, al
		mov	al, ch
		out	dx, al
		mov	al, cl
		out	dx, al
		pop	dx
		pop	ax
		ret

setblockDAC:
		pusha
		mov	si, dx
		mov	dx, 0x3c8
		xchg	ax, bx
		out	dx, al
		inc	dx
		imul	cx, cx, 3
		es	rep outsb
		popa
		ret

paging:					; BL=0: BH chooses 4 pages of 64 or 16 of 16
		pusha
		mov	cx, bx
		mov	bl, 0x10
		call	readonereg
		test	cl, cl
		jnz	short paging1
		add	bh, bh
		ror	ch, 1
		rcr	bh, 1
		call	setonereg
		popa
		ret
paging1:					; BL=1: page BH
		test	bh, bh
		mov	bh, ch
		js	short paging2
		shl	bh, 2
paging2:
		mov	bl, 0x14
		call	setonereg
		popa
		ret

readoneDAC:
		push	ax
		push	dx
		mov	al, bl
		mov	dx, 0x3c7
		out	dx, al
		inc	dx
		inc	dx
		in	al, dx
		mov	ah, al
		in	al, dx
		mov	ch, al
		in	al, dx
		mov	cl, al
		pop	dx
		mov	dh, ah
		pop	ax
		ret

readblockDAC:
		pusha
		mov	di, dx
		mov	dx, 0x3c7
		xchg	ax, bx
		out	dx, al
		inc	dx
		inc	dx
		imul	cx, cx, 3
		rep	insb
		popa
		ret

setPELmask:
		push	dx
		xchg	ax, bx
		mov	dx, 0x3c6
		out	dx, al
		xchg	ax, bx
		pop	dx
		ret

getPELmask:
		push	dx
		xchg	ax, bx
		mov	dx, 0x3c6
		in	al, dx
		xchg	ax, bx
		pop	dx
		ret

getpaging:
		mov	bl, 0x14
		call	readonereg
		push	bx
		mov	bl, 0x10
		call	readonereg
		mov	bl, bh
		pop	ax			; AH page
		shr	bl, 7
		and	ah, 0x0f
		mov	bh, ah
		test	bl, bl
		jnz	short getpaging2
		shr	bh, 2
getpaging2:
		mov	ax, 0x101a
		ret

grayscale:
		jcxz	grayscale2
		pusha
		mov	bh, cl
grayscale1:
		call	readoneDAC
		shr	dx, 8
		imul	si, dx, 77
		mov	dl, ch
		imul	dx, dx, 151
		mov	ch, 0
		imul	cx, cx, 28
		add	dx, si
		add	dx, cx
		mov	ch, dh
		mov	cl, dh
		call	setoneDAC
		inc	bl
		dec	bh
		jne	short grayscale1
		popa
grayscale2:
		ret

;---------------- fn 11h, fonts
chargen:
		test	al, ~0x10		; 00h, 10h: from ES:BP
		jz	short loadfont
		test	al, ~0x11		; 01h, 11h: 8x14
		jz	short loadfont14
		test	al, ~0x12		; 02h, 12h: 8x8
		jz	short loadfont8
		test	al, ~0x14		; 04h, 14h: 8x16
		jz	short loadfont16
		cmp	al, 0x20
		jb	short chargen_exit
		je	short set1f
		cmp	al, 0x24
		jbe	setgraphfont
		cmp	al, 0x30
		je	getfontinfo
chargen_exit:
		ret

loadfont8:
		pusha
		mov	bh, 8
		mov	bp, font8x8
		jmp	short loadfontROM
loadfont14:
		pusha
		mov	bh, 14
		mov	bp, font8x14
		jmp	short loadfontROM
loadfont16:
		pusha
		mov	bh, 16
		mov	bp, font8x16
loadfontROM:
		mov	cx, 0x100
		xor	dx, dx
		push	es
		push	cs
		pop	es
		and	al, 0x10
		call	loadfont
		pop	es
		popa
		ret

; CX characters from DX on, BH lines for each, font at ES:BP. The font memory has
; 16 bytes for each character. AL bit 4 also fits the screen to the font.
loadfont:
		pusha
		mov	di, cx
		mov	cl, bh
		mov	ch, 0
		mov	ax, dx
		mov	dx, 0x3cb
		mov	si, bp
		test	di, di
		jz	short loadfont2
loadfont1:
		out	dx, ax			; a word sets the character number
		push	cx
		es	rep outsb
		pop	cx
		inc	ax
		dec	di
		jnz	short loadfont1
loadfont2:
		popa
		test	al, 0x10
		jz	short chargen_exit
		pusha
		mov	ax, 400
		div	bh
		dec	ax
		mov	[ScreenRows], al
		mov	[ScanLinesChar], bh
		mov	dx, 0x3d4		; lines for a character
		mov	ah, bh
		add	ax, 0x3f00		; bit 6 belongs to the split screen
		mov	al, 9
		out	dx, ax
		mov	cx, [CursorShape]
		call	setcursor
		popa
		ret

set1f:
		push	ds
		push	0
		pop	ds
		mov	[0x1f*4], bp
		mov	[0x1f*4+2], es
		pop	ds
		ret

; The font of the graphics modes. 21h: ES:BP, CX lines. 22h: 8x14, 23h: 8x8,
; 24h: 8x16.
setgraphfont:
		pusha
		push	es
		cmp	al, 0x21
		je	short setgraphfont1
		push	cs
		pop	es
		mov	bp, font8x14
		mov	cx, 14
		cmp	al, 0x22
		je	short setgraphfont1
		mov	bp, font8x8
		mov	cl, 8
		cmp	al, 0x23
		je	short setgraphfont0
		mov	bp, font8x16
		mov	cl, 16
		jmp	short setgraphfont1
setgraphfont0:
		push	ds
		push	0
		pop	ds
		mov	word [0x1f*4], font8x8 + 128*8
		mov	[0x1f*4+2], cs
		pop	ds
setgraphfont1:
		jcxz	setgraphfont3
		push	ds
		push	0
		pop	ds
		mov	[0x43*4], bp
		mov	[0x43*4+2], es
		pop	ds
		mov	[ScanLinesChar], cx
		mov	al, [ActiveVideoMode]
		mov	dx, 200
		cmp	al, 0x0f
		jb	short setgraphfont2
		mov	dx, 350
		cmp	al, 0x11
		jb	short setgraphfont2
		mov	dx, 480
		cmp	al, 0x13
		jb	short setgraphfont2
		mov	dx, 200
setgraphfont2:
		xchg	ax, dx
		div	cl
		dec	ax
		mov	[ScreenRows], al
setgraphfont3:
		pop	es
		popa
		ret

getfontinfo:
		mov	cx, [ScanLinesChar]
		mov	dl, [ScreenRows]
		cmp	bh, 1
		ja	short getfontinfo1
		push	0
		pop	ds
		les	bp, [0x43*4]
		je	short getfontinfo2
		les	bp, [0x1f*4]
getfontinfo2:
		ret
getfontinfo1:
		cmp	bh, 7
		ja	short getfontinfo2
		mov	si, bx
		shr	si, 8
		add	si, si
		mov	bp, [cs:fontinfo+si-4]
		push	cs
		pop	es
		ret

fontinfo:	dw	font8x14, font8x8, font8x8+128*8, font8x14, font8x16, font8x16

;---------------- fn 12h, special functions
special:
		cmp	bl, 0x10
		jne	short special1
		mov	cl, [EgaMiscInfo2]	; switches
		and	cx, 15			; CH: no feature bits
		mov	bx, 3			; colour, 256 KB
		ret
special1:
		cmp	ax, 0x1202		; text modes with 400 lines: they always have them
		jne	short special3
		cmp	bl, 0x30
		je	short special4
special3:
		cmp	bl, 0x31
		jne	short special2
		neg	al
		xor	al, [VgaFlags]
		and	al, 8			; no default palette
		xor	[VgaFlags], al
special4:
		mov	al, 0x12
		ret
special2:
		mov	al, 0			; not supported
		ret

;---------------- fn 13h, write string
; AL bit 0: move the cursor, bit 1: attributes in the string. BL attribute,
; BH page, CX characters, DX position, ES:BP string.
writestr:
		jcxz	writestr3
		pusha
		push	es
		mov	di, cx
		mov	si, bp
		mov	bp, ax
		mov	ah, bl
		mov	bl, bh
		and	bx, 7
		cmp	byte [ActiveVideoMode], 4
		jb	short writestr0
		mov	bh, bl
		call	gfx_page
		jmp	short writestr5
writestr0:
		add	bx, bx
writestr5:
		mov	cl, 1
writestr1:
		es	lodsb
		test	bp, 2
		jz	short writestr2
		mov	ah, [es:si]
		inc	si
writestr2:
		push	es
		push	ax
		call	tty
		pop	ax
		pop	es
		dec	di
		jnz	short writestr1
		test	bp, 1
		jz	short writestr4
		mov	[CursorPos+bx], dx
		shr	bl, 1
		cmp	bl, [ActivePage]
		jne	short writestr4
		call	hwcursor
writestr4:
		pop	es
		popa
writestr3:
		ret

;---------------- fn 1Ah, display combination
getdcc:
		cmp	al, 1
		ja	short getdcc_exit
		mov	al, ah
		je	short setdcc
		mov	bx, [cs:DisplayCode]
		ret
setdcc:
		mov	[cs:DisplayCode], bx
getdcc_exit:
		ret

;---------------- fn 1Bh, state of the video system, 64 bytes to ES:DI
querystatus:
		pusha
		mov	ax, staticfunctable
		stosw
		mov	ax, cs
		stosw
		mov	si, ActiveVideoMode
		mov	cx, 30
		rep	movsb			; 49h to 66h of the BDA
		mov	si, ScreenRows
		movsb
		movsw
		mov	ax, 8			; colour VGA, no second display
		stosw
		mov	bl, [ActiveVideoMode]
		mov	ax, 16			; colours
		mov	dx, 0x0208		; 400 lines, 8 pages
		cmp	bl, 4
		jb	short querystatus1
		mov	dx, 0x0001		; 200 lines
		mov	al, 4
		cmp	bl, 6
		jb	short querystatus1
		mov	al, 2
		je	short querystatus1
		mov	al, 16
		cmp	bl, 0x0d
		jb	short querystatus1
		mov	dl, 8
		je	short querystatus1
		mov	dl, 4
		cmp	bl, 0x0f
		jb	short querystatus1
		mov	dx, 0x0102
		cmp	bl, 0x10
		je	short querystatus1
		mov	al, 2
		jb	short querystatus1
		mov	al, 16
		mov	dx, 0x0301
		cmp	bl, 0x12
		je	short querystatus1
		mov	al, 2
		jb	short querystatus1
		mov	ax, 256
		mov	dh, 0
querystatus1:
		stosw
		mov	al, dl
		mov	ah, dh
		stosw
		xor	ax, ax			; font blocks
		stosw
		mov	al, [VgaFlags]
		and	ax, 0x2f
		stosb
		xor	ax, ax
		stosw
		stosb
		mov	al, 3			; 256 KB
		stosb
		mov	cx, 14
		mov	al, 0
		rep	stosb
		popa
		mov	al, 0x1b
		ret

staticfunctable:
		db	0x7f, 0xe0, 0x0f, 0, 0, 0, 0	; modes 0 to 6, 0Dh to 13h
		db	0x07			; 200, 350 and 400 lines
		db	1, 1			; font blocks, and how many can be active
		db	0xef, 0x0c		; functions
		db	0, 0, 0, 0
