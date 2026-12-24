; INT 10h in the graphics modes: characters, scrolling and pixels.
; Copyright (C) 2026 D. Rimron-Soutter, LGPL 2.1 or later, see bios.asm.
;
; Three kinds of memory:
;   CGA     modes 4, 5 and 6. B8000h, 80 bytes for a line, odd lines 8 KB higher
;   planar  modes 0Dh to 12h. A0000h, a byte is 8 dots in all four planes
;   packed  mode 13h. A0000h, a byte for each dot
;
; DS = 40h, and D is clear. Planar modes begin with whatever a program has left in
; the graphics controller, and end with the values of the mode table.

SEQ_PORT	equ	0x3c4
GC_PORT		equ	0x3ce

; BX = twice the page in BH. The modes with one page always have page 0, and in
; mode 13h BH may be a colour.
gfx_page:
		mov	bl, bh
		mov	bh, 0
		and	bl, 7
		add	bl, bl
		cmp	byte [ActiveVideoMode], 0x0d
		jb	short gfx_page0
		cmp	byte [ActiveVideoMode], 0x11
		jb	short gfx_page1
gfx_page0:
		mov	bl, 0
gfx_page1:
		ret

; AX = where the page with twice its number in BX begins. Changes DX.
gfx_base:
		mov	ax, bx
		shr	ax, 1
		mul	word [RegenLength]
		ret

; DS:SI = the glyph of character BL. DS = 40h before. Changes AX.
; A font has 256 characters at INT 43h. In the CGA modes INT 1Fh has the second
; half of them.
glyph:
		mov	al, bl
		cmp	byte [ActiveVideoMode], 0x0d
		jae	short glyph43
		test	al, al
		jns	short glyph43
		and	al, 0x7f
		mul	byte [ScanLinesChar]
		push	0
		pop	ds
		lds	si, [0x1f*4]
		add	si, ax
		ret
glyph43:
		mul	byte [ScanLinesChar]
		push	0
		pop	ds
		lds	si, [0x43*4]
		add	si, ax
		ret

; Set the planar registers to write in colour AH, exclusive-or with bit 7. The planes
; of the colour get what the CPU writes, and the others get 0. Changes AX DX.
planar_on:
		push	ax
		mov	dx, SEQ_PORT
		mov	ax, 0x0f02		; all planes
		out	dx, ax
		mov	dl, GC_PORT & 0xff
		mov	ax, 0x0005		; write mode 0, read mode 0
		out	dx, ax
		mov	ax, 0xff08		; all bits
		out	dx, ax
		mov	ax, 0x0000
		out	dx, ax
		pop	ax
		push	ax
		test	ah, 0x80
		mov	ax, 0x0003		; as it is
		jz	short planar_on1
		mov	ah, 0x18		; exclusive-or
planar_on1:
		out	dx, ax
		pop	ax
		not	ah
		and	ah, 0x0f
		mov	al, 1
		out	dx, ax
		ret

planar_off:
		mov	dx, GC_PORT
		mov	ax, 0x0001
		out	dx, ax
		mov	al, 3
		out	dx, ax
		mov	al, 5
		out	dx, ax
		ret

;---------------- fn 09h and 0Ah: CX times character AL in colour BL

gfx_write:
		pusha
		push	es
		mov	ah, bl
		mov	si, bx			; the background is in its high byte
		call	gfx_page
		mov	dx, [CursorPos+bx]
		cmp	dh, [ScreenRows]
		ja	short gfx_write_end
		mov	bp, dx			; no further than the end of the row
		and	bp, 0xff
		mov	di, [ScreenWidth]
		sub	di, bp
		jbe	short gfx_write_end
		cmp	cx, di
		jbe	short gfx_write1
		mov	cx, di
gfx_write1:
		jcxz	gfx_write_end
		cmp	byte [ActiveVideoMode], 0x13
		jne	short gfx_write2
		xchg	ax, si
		mov	ch, ah
		xchg	ax, si
gfx_write2:
		call	gfx_char
gfx_write_end:
		pop	es
		popa
		ret

; Draw CL times character AL in colour AH, at row DH and column DL of the page with
; twice its number in BX. They have to be on the screen. CH is the background in
; mode 13h. Changes ES.
gfx_char:
		pusha
		push	ds
		mov	si, ax
		mov	al, [ActiveVideoMode]
		cmp	al, 0x13
		je	packed_char
		cmp	al, 0x0d
		jb	cga_char

		push	dx
		call	gfx_base
		mov	di, ax
		pop	dx
		mov	al, dh
		mov	dh, 0
		add	di, dx
		mul	byte [ScanLinesChar]
		mul	word [ScreenWidth]
		add	di, ax
		mov	ax, si
		call	planar_on
		mov	bx, si			; BL character, BH colour
		push	0xa000
		pop	es
		mov	dx, [ScreenWidth]
		sub	dx, cx			; CH is 0
		mov	bp, [ScanLinesChar]
		call	glyph
		test	bh, bh
		js	short planar_xor
		cmp	cx, 1
		je	short planar_one
planar_row1:
		mov	bx, cx
planar_row:
		lodsb
		mov	cx, bx
		rep	stosb
		add	di, dx
		dec	bp
		jnz	short planar_row
		jmp	short planar_done
planar_one:					; one character: 3 bytes of code for each line
		cmp	bp, 16
		ja	short planar_row1
		mov	bx, 16
		sub	bx, bp
		imul	bx, bx, 3
		add	bx, planar_lines
		jmp	bx
planar_lines:
%rep		16
		movsb
		add	di, dx
%endrep
		jmp	short planar_done
planar_xor:
		mov	bx, cx
planar_xor1:
		lodsb
		mov	cx, bx
planar_xor2:
		mov	ah, al
		xchg	[es:di], ah		; the read fills the latches
		inc	di
		loop	planar_xor2
		add	di, dx
		dec	bp
		jnz	short planar_xor1
planar_done:
		call	planar_off
		pop	ds
		popa
		ret

; Mode 13h. A nibble of the glyph chooses four bytes of dot4.
packed_char:
		mov	al, dh
		mul	byte [ScanLinesChar]
		imul	di, ax, 320
		mov	dh, 0
		shl	dx, 3
		add	di, dx
		push	0xa000
		pop	es
		mov	bx, si
		mov	dl, bh			; DX = colour xor background, BP = background
		xor	dl, ch
		mov	dh, dl
		mov	al, ch
		mov	ah, al
		mov	bp, ax
		mov	ch, [ScanLinesChar]
		call	glyph
packed_next:
		push	cx
		push	si
		push	di
packed_line:
		mov	bl, [si]
		and	bx, 0x00f0
		shr	bx, 2
		mov	ax, [cs:dot4+bx]
		and	ax, dx
		xor	ax, bp
		stosw
		mov	ax, [cs:dot4+2+bx]
		and	ax, dx
		xor	ax, bp
		stosw
		lodsb
		and	ax, 0x0f
		mov	bx, ax
		shl	bx, 2
		mov	ax, [cs:dot4+bx]
		and	ax, dx
		xor	ax, bp
		stosw
		mov	ax, [cs:dot4+2+bx]
		and	ax, dx
		xor	ax, bp
		stosw
		add	di, 320 - 8
		dec	ch
		jnz	short packed_line
		pop	di
		pop	si
		pop	cx
		add	di, 8
		dec	cl
		jnz	short packed_next
		pop	ds
		popa
		ret

; CGA modes
cga_char:
		mov	al, dh
		mul	byte [ScanLinesChar]
		mov	dh, 0
		cmp	byte [ActiveVideoMode], 6
		je	short cga_char1
		add	dx, dx			; two bytes for a character
cga_char1:
		call	cga_line
		add	di, dx
		push	0xb800
		pop	es
		mov	bx, si
		sar	si, 15			; SI = what stays of the old dots: all or none
		push	si
		mov	bp, [ScanLinesChar]
		mov	dl, bh
		mov	ch, [ActiveVideoMode]
		call	glyph
		mov	ax, bp
		pop	bp
		cmp	ch, 6
		mov	ch, al
		je	short cga2_colour
		and	dl, 3
		mov	al, 0x55
		mul	dl
		mov	dl, al
		mov	dh, al
cga4_next:
		push	cx
		push	si
		push	di
cga4_line:
		lodsb
		mov	bl, al
		and	bx, 0x0f
		shr	al, 4
		mov	ah, [cs:dot2+bx]
		mov	bl, al
		mov	al, [cs:dot2+bx]
		and	ax, dx
		mov	bx, [es:di]
		and	bx, bp
		xor	ax, bx
		mov	[es:di], ax
		call	cga_down
		dec	ch
		jnz	short cga4_line
		pop	di
		pop	si
		pop	cx
		inc	di
		inc	di
		dec	cl
		jnz	short cga4_next
		pop	ds
		popa
		ret

cga2_colour:
		and	dl, 1
		neg	dl
cga2_next:
		push	cx
		push	si
		push	di
cga2_line:
		lodsb
		and	al, dl
		mov	bl, [es:di]
		and	bx, bp
		xor	al, bl
		mov	[es:di], al
		call	cga_down
		dec	ch
		jnz	short cga2_line
		pop	di
		pop	si
		pop	cx
		inc	di
		dec	cl
		jnz	short cga2_next
		pop	ds
		popa
		ret

; DI = line AX in the CGA memory. Changes AX.
cga_line:
		shr	ax, 1
		sbb	di, di			; carry: an odd line
		and	di, 0x2000
		imul	ax, ax, 80
		add	di, ax
		ret

; DI one line down
cga_down:
		xor	di, 0x2000
		test	di, 0x2000
		jnz	short cga_down1
		add	di, 80
cga_down1:
		ret

; Four dots of a nibble, the leftmost in bit 3: two bits for each, and a byte for each
dot2:		db	0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f
		db	0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff
%assign		n 0
dot4:
%rep		16
		db	-((n >> 3) & 1), -((n >> 2) & 1), -((n >> 1) & 1), -(n & 1)
%assign		n n + 1
%endrep

;---------------- fn 08h: the character at the cursor of page BH to AL
; The dots that are not 0 have to be those of a glyph. An empty place is a space,
; and AL is 0 when there is no such glyph.

gfx_read:
		push	bx
		push	cx
		push	dx
		push	si
		push	di
		push	bp
		push	es
		call	gfx_page
		mov	cx, [CursorPos+bx]
		sub	sp, 32			; the dots, a byte for each line
		mov	bp, sp
		mov	al, ch
		mov	ch, 0
		mul	byte [ScanLinesChar]	; AX = the line, CX = the column
		cmp	byte [ActiveVideoMode], 0x13
		je	short read_packed
		cmp	byte [ActiveVideoMode], 0x0d
		jae	short read_planar

		cmp	byte [ActiveVideoMode], 6
		je	short read_cga
		add	cx, cx
read_cga:
		call	cga_line
		add	di, cx
		push	0xb800
		pop	es
		mov	cx, [ScanLinesChar]
read_cga1:
		mov	al, [es:di]
		cmp	byte [ActiveVideoMode], 6
		je	short read_cga3
		mov	dx, [es:di]
		xchg	dl, dh			; the left dot is in the high bits
		mov	ah, 8
read_cga2:
		mov	bx, dx
		add	dx, dx
		or	bx, dx			; one of the two bits
		add	bx, bx
		rcl	al, 1
		add	dx, dx
		dec	ah
		jnz	short read_cga2
read_cga3:
		mov	[bp], al
		inc	bp
		call	cga_down
		loop	read_cga1
		jmp	short read_match

read_packed:
		imul	di, ax, 320
		shl	cx, 3
		add	di, cx
		push	0xa000
		pop	es
		mov	cx, [ScanLinesChar]
read_packed1:
		mov	ah, 8
read_packed2:
		cmp	byte [es:di], 1		; carry: 0
		cmc
		rcl	al, 1
		inc	di
		dec	ah
		jnz	short read_packed2
		mov	[bp], al
		inc	bp
		add	di, 320 - 8
		loop	read_packed1
		jmp	short read_match

read_planar:
		mul	word [ScreenWidth]
		add	cx, ax
		call	gfx_base
		add	cx, ax
		mov	di, cx
		push	0xa000
		pop	es
		mov	dx, GC_PORT
		mov	ax, 0x0805		; a read compares the planes with colour 0
		out	dx, ax
		mov	ax, 0x0002
		out	dx, ax
		mov	ax, 0x0f07
		out	dx, ax
		mov	cx, [ScanLinesChar]
read_planar1:
		mov	al, [es:di]
		not	al
		mov	[bp], al
		inc	bp
		add	di, [ScreenWidth]
		loop	read_planar1
		mov	ax, 0x0005
		out	dx, ax

read_match:
		mov	bp, sp
		push	ss
		pop	es
		mov	dx, [ScanLinesChar]
		mov	bl, ' '
		mov	di, -1			; the space is first, then 0 to 255
read_match1:
		push	ds
		push	di
		call	glyph
		mov	di, bp
		mov	cx, dx
		repe	cmpsb
		pop	di
		pop	ds
		je	short read_found
		inc	di
		mov	bx, di
		test	bh, bh
		jz	short read_match1
		mov	bl, 0
read_found:
		mov	al, bl
		mov	ah, 0
		add	sp, 32
		pop	es
		pop	bp
		pop	di
		pop	si
		pop	dx
		pop	cx
		pop	bx
		ret

;---------------- fn 06h and 07h, and the teletype at the last row

; The space of gfx_scroll, from BP
		struc	scroll
.step:		resw	1			; to the next line
.bytes:		resw	1			; of a line of the window
.start:		resw	1			; the first line to write
.from:		resw	1			; from there to the line that moves to it
.move:		resw	1			; lines to move
.clear:		resw	1			; lines to clear
.fill:		resw	1
.planar:	resw	1
.segment:	resw	1
.size:
		endstruc

; Scroll the window with its top left at row CH and column CL, DH + 1 rows and DL + 1
; columns, by BL rows. 0, or more than there are, clears it. BH is the colour of the
; new rows, AX the start of the page. SI = 1 moves down, 0 up. Changes all but DS.
gfx_scroll:
		push	ds
		sub	sp, scroll.size
		mov	bp, sp
		mov	[bp+scroll.start], ax

		mov	al, [ScanLinesChar]	; lines for a row
		cbw
		mov	di, ax
		mov	word [bp+scroll.planar], 0
		mov	word [bp+scroll.segment], 0xa000
		mov	al, bh
		mov	ah, al
		mov	[bp+scroll.fill], ax
		inc	dx			; columns, below 256
		push	dx
		mov	dh, 0
		cmp	byte [ActiveVideoMode], 0x13
		je	short scroll_packed
		cmp	byte [ActiveVideoMode], 0x0d
		jb	short scroll_cga
		inc	word [bp+scroll.planar]
		and	byte [bp+scroll.fill+1], 0x0f
		mov	ax, [ScreenWidth]
		mov	[bp+scroll.step], ax
		mov	al, cl
		jmp	short scroll_window

scroll_packed:
		mov	word [bp+scroll.step], 320
		shl	dx, 3
		mov	al, 8
		mul	cl
		jmp	short scroll_window1

scroll_cga:
		mov	word [bp+scroll.segment], 0xb800
		mov	word [bp+scroll.step], 80
		shr	di, 1			; lines for a row in each half of the memory
		mov	al, bh
		and	al, 1
		neg	al			; two colours
		cmp	byte [ActiveVideoMode], 6
		je	short scroll_cga1
		mov	al, bh
		and	al, 3
		mov	ah, 0x55
		mul	ah
		add	cl, cl
		add	dx, dx
scroll_cga1:
		mov	ah, al
		mov	[bp+scroll.fill], ax
		mov	al, cl

scroll_window:
		mov	ah, 0
scroll_window1:
		add	[bp+scroll.start], ax
		mov	[bp+scroll.bytes], dx
		mov	al, ch
		mov	ah, 0
		mul	di
		mul	word [bp+scroll.step]
		add	[bp+scroll.start], ax
		pop	dx
		mov	al, dh			; rows
		mov	ah, 0
		inc	ax
		mov	bh, 0
		test	bx, bx
		jz	short scroll_empty
		cmp	bx, ax
		jb	short scroll_some
scroll_empty:
		mov	bx, ax
scroll_some:
		sub	ax, bx
		mul	di
		mov	[bp+scroll.move], ax
		mov	ax, bx
		mul	di
		mov	[bp+scroll.clear], ax
		mul	word [bp+scroll.step]
		mov	[bp+scroll.from], ax

		test	si, si
		jz	short scroll_ready
		neg	word [bp+scroll.from]	; from the last line up
		mov	ax, [bp+scroll.move]
		add	ax, [bp+scroll.clear]
		dec	ax
		mul	word [bp+scroll.step]
		add	[bp+scroll.start], ax
		neg	word [bp+scroll.step]
scroll_ready:
		mov	ax, [bp+scroll.segment]
		mov	ds, ax
		mov	es, ax
		mov	di, [bp+scroll.start]
		call	scroll_lines
		cmp	word [bp+scroll.segment], 0xb800
		jne	short scroll_end
		mov	di, [bp+scroll.start]	; the odd lines
		add	di, 0x2000
		call	scroll_lines
scroll_end:
		add	sp, scroll.size
		pop	ds
		ret

; Move and clear the lines from DI on. Changes all but BP and the segments.
scroll_lines:
		mov	bx, [bp+scroll.move]
		test	bx, bx
		jz	short scroll_clear
		cmp	word [bp+scroll.planar], 0
		je	short scroll_move1
		mov	dx, SEQ_PORT
		mov	ax, 0x0f02
		out	dx, ax
		mov	dl, GC_PORT & 0xff
		mov	ax, 0x0105		; a write copies the latches: 4 bytes with each
		out	dx, ax
scroll_move1:
		mov	dx, [bp+scroll.bytes]
		mov	ax, [bp+scroll.step]
		cmp	ax, dx
		jne	short scroll_move2
		mov	ax, bx			; whole lines, and the next one follows
		mul	dx
		mov	dx, ax			; at most 64000
		mov	bx, 1
		xor	ax, ax
		jmp	short scroll_move3
scroll_move2:
		sub	ax, dx			; from the end of a line to the next one
scroll_move3:
		mov	si, [bp+scroll.from]
		add	si, di
		cmp	word [bp+scroll.planar], 0
		jne	short scroll_planar
scroll_words:
		mov	cx, dx
		shr	cx, 1
		rep	movsw
		adc	cx, cx
		rep	movsb
		add	si, ax
		add	di, ax
		dec	bx
		jnz	short scroll_words
		jmp	short scroll_clear
scroll_planar:					; the latches hold one address, so no words
		mov	cx, dx
		rep	movsb
		add	si, ax
		add	di, ax
		dec	bx
		jnz	short scroll_planar

scroll_clear:
		cmp	word [bp+scroll.planar], 0
		je	short scroll_clear1
		mov	dx, SEQ_PORT
		mov	ax, 0x0f02
		out	dx, ax
		mov	dl, GC_PORT & 0xff
		mov	ax, 0x0005
		out	dx, ax
		mov	ax, 0x0003
		out	dx, ax
		mov	ax, 0xff08
		out	dx, ax
		mov	ah, [bp+scroll.fill+1]
		mov	al, 0
		out	dx, ax
		mov	ax, 0x0f01		; all planes from the colour
		out	dx, ax
scroll_clear1:
		mov	bx, [bp+scroll.clear]
		mov	si, [bp+scroll.step]
		sub	si, [bp+scroll.bytes]
		mov	ax, [bp+scroll.fill]
scroll_clear2:
		mov	cx, [bp+scroll.bytes]
		shr	cx, 1
		rep	stosw
		adc	cx, cx
		rep	stosb
		add	di, si
		dec	bx
		jnz	short scroll_clear2
		cmp	word [bp+scroll.planar], 0
		je	short scroll_lines1
		mov	dx, GC_PORT
		mov	ax, 0x0001
		out	dx, ax
		dec	ax
		out	dx, ax
scroll_lines1:
		ret

;---------------- fn 0Ch and 0Dh: write and read the dot at column CX, row DX
; AL colour, bit 7 is exclusive-or in all modes but 13h. BH page.

gfx_put:
		pusha
		push	es
		mov	si, ax
		cmp	byte [ActiveVideoMode], 0x13
		je	short put_packed
		cmp	byte [ActiveVideoMode], 0x0d
		jb	short put_cga
		call	planar_dot
		push	dx
		mov	dx, SEQ_PORT
		mov	ax, 0x0f02
		out	dx, ax
		mov	dl, GC_PORT & 0xff
		mov	ax, 0x0205		; write mode 2: the CPU's bits 0 to 3 are the colour
		out	dx, ax
		pop	ax			; the bit mask is in AH
		mov	al, 8
		out	dx, ax
		mov	ax, si
		test	al, al
		mov	ax, 0x0003
		jns	short put_planar
		mov	ah, 0x18
put_planar:
		out	dx, ax
		mov	bx, si
		xchg	[es:di], bl
		mov	ax, 0xff08
		out	dx, ax
		call	planar_off
put_end:
		pop	es
		popa
		ret

put_packed:
		call	packed_dot
		mov	ax, si
		stosb
		jmp	short put_end

put_cga:
		call	cga_dot			; CL shift, CH mask of a dot at bit 0
		mov	ax, si
		mov	ah, al
		and	al, ch
		shl	al, cl
		shl	ch, cl
		mov	bl, [es:di]
		test	ah, ah
		js	short put_cga1
		not	ch
		and	bl, ch
put_cga1:
		xor	al, bl
		mov	[es:di], al
		jmp	short put_end

gfx_get:					; the colour goes to AL
		push	bx
		push	cx
		push	dx
		push	di
		push	es
		push	ax
		cmp	byte [ActiveVideoMode], 0x13
		je	short get_packed
		cmp	byte [ActiveVideoMode], 0x0d
		jb	short get_cga
		call	planar_dot
		mov	ch, dh
		mov	dx, GC_PORT
		mov	ax, 0x0005
		out	dx, ax
		mov	bl, 0
		mov	ax, 0x0304		; plane 3 first
get_planar:
		out	dx, ax
		mov	bh, [es:di]
		and	bh, ch
		cmp	bh, 1			; carry: 0
		cmc
		rcl	bl, 1
		dec	ah
		jns	short get_planar
		mov	ax, 0x0004
		out	dx, ax
		jmp	short get_end
get_packed:
		call	packed_dot
		mov	bl, [es:di]
		jmp	short get_end
get_cga:
		call	cga_dot
		mov	bl, [es:di]
		shr	bl, cl
		and	bl, ch
get_end:
		pop	ax
		mov	al, bl
		pop	es
		pop	di
		pop	dx
		pop	cx
		pop	bx
		ret

; ES:DI = the byte of a dot
planar_dot:					; DH = its bit. Changes AX BX CX DX
		mov	di, dx
		call	gfx_page
		call	gfx_base
		xchg	ax, di
		mul	word [ScreenWidth]
		add	di, ax
		mov	dh, 0x80
		mov	ax, cx
		shr	ax, 3
		add	di, ax
		and	cl, 7
		shr	dh, cl
		push	0xa000
		pop	es
		ret
packed_dot:
		imul	di, dx, 320
		add	di, cx
		push	0xa000
		pop	es
		ret
cga_dot:					; CL = shift, CH = mask. Changes AX
		mov	ax, dx
		call	cga_line
		mov	ax, cx
		cmp	byte [ActiveVideoMode], 6
		je	short cga_dot1
		shr	ax, 2
		not	cl
		and	cl, 3
		add	cl, cl
		mov	ch, 3
		jmp	short cga_dot2
cga_dot1:
		shr	ax, 3
		not	cl
		and	cl, 7
		mov	ch, 1
cga_dot2:
		add	di, ax
		and	di, 0x3fff		; not into the memory above
		push	0xb800
		pop	es
		ret
