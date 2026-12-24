; The SD card: INT 13h for drive 80h, which is the whole card, through the SPI
; port at 300h. For an 80186.
; Copyright (C) 2026 D. Rimron-Soutter, LGPL 2.1 or later, see bios.asm.
;
; Only functions 03h and 43h write to the card.
;
; What the rest of the BIOS uses:
;   int13      the handler
;   disk_init  starts the card at power on. Changes AX BX CX DX SI
;   CardOK     a byte at CS:CardOK, 1 when there is a usable card
;
; What this file needs:
;   DISK_RAM   the offset of DISK_RAM_SIZE bytes of RAM that CS reaches
;   its place in the text section, and the BIOS data area at 40h, where it has
;   the bytes 74h and 75h
; It uses nothing else of the BIOS, no timer and no interrupt.

		absolute DISK_RAM
CSD:		resb	18			; what the card says about itself
CardOK:		resb	1			; 1 when the card is ready
CardBlocks:	resb	1			; 1 when its addresses are blocks
CardSize:	resd	1			; sectors
SdPoll:		resw	1
DISK_RAM_SIZE	equ	$ - DISK_RAM
		section	.text

; BIOS data area
HDLastError	equ	0x74
HDCount		equ	0x75

SD_DATA		equ	0x300			; the control port is 2 higher
; Control bits
SD_SELECT	equ	1
SD_FAST		equ	2
SD_AUTO		equ	4			; a read starts the next transfer

HEADS		equ	255
SECTORS		equ	63

; Status codes
ERR_FUNCTION	equ	0x01
ERR_SECTOR	equ	0x04
ERR_DATA	equ	0x10
ERR_CARD	equ	0x20
ERR_TIMEOUT	equ	0x80
ERR_NOTREADY	equ	0xaa

; Time limits are numbers of bytes, so they need no timer. A byte takes 640 ns or
; more at the full clock and 20 us or more at the start-up clock.
SD_ROUNDS	equ	16			; times SdPoll bytes, 670 ms or 80 ms
SD_POLL_FAST	equ	0			; 65536
SD_POLL_SLOW	equ	250
SD_RESETS	equ	250			; CMD0, 0.1 s when there is no card
SD_STARTS	equ	3000			; ACMD41, more than 1 s

; Set the control port. DX = SD_DATA. Changes AL.
%macro		SD_CONTROL 1
		mov	al, %1
		inc	dx
		inc	dx
		out	dx, al
		dec	dx
		dec	dx
%endmacro

; Send FFh and get a byte to AL
%macro		SD_GET 0
		mov	al, 0xff
		out	dx, al
		in	al, dx
%endmacro

;-----------------------------------------------------------------------

; The routines below have DX = SD_DATA.

; Wait until the card is not busy. Carry: time out. Changes AL.
sd_ready:
		push	cx
		push	bx
		mov	bl, SD_ROUNDS
sd_ready1:
		mov	cx, [cs:SdPoll]
sd_ready2:
		SD_GET
		cmp	al, 0xff
		je	short sd_ready3		; no carry
		loop	sd_ready2
		dec	bl
		jnz	short sd_ready1
		stc
sd_ready3:
		pop	bx
		pop	cx
		ret

; Wait for the start of a data block. Carry: none came, AH is the status.
; Changes AL and CX.
sd_token:
		mov	ah, SD_ROUNDS
sd_token1:
		mov	cx, [cs:SdPoll]
sd_token2:
		SD_GET
		cmp	al, 0xff
		loope	sd_token2
		jne	short sd_token3
		dec	ah
		jnz	short sd_token1
		mov	ah, ERR_TIMEOUT
		stc
		ret
sd_token3:
		cmp	al, 0xfe
		je	short sd_token4
		mov	ah, ERR_DATA
		stc
sd_token4:
		ret

; Send command AH with argument CX:BX. AL = answer, bit 7 is 1 for none.
; Z: the answer is 0.
sd_command:
		cmp	ah, 0x40 + 12
		je	short sd_command1	; it stops a read, the card is not idle
		cmp	ah, 0x40
		je	short sd_command1
		call	sd_ready
		mov	al, 0xff
		jc	short sd_command4
sd_command1:
		mov	al, ah
		out	dx, al
		mov	al, ch
		out	dx, al
		mov	al, cl
		out	dx, al
		mov	al, bh
		out	dx, al
		mov	al, bl
		out	dx, al
		mov	al, 0x95		; the checksum of CMD0
		cmp	ah, 0x40
		je	short sd_command2
		mov	al, 0x87		; CMD8, no other one is checked
sd_command2:
		out	dx, al
		in	al, dx
		push	cx
		cmp	ah, 0x40 + 12
		jne	short sd_command2a
		SD_GET				; a byte of the data that stops
sd_command2a:
		mov	cx, 10
sd_command3:
		SD_GET
		test	al, 0x80
		loopnz	sd_command3
		pop	cx
sd_command4:
		test	al, al
		ret

; ACMD: command AH after CMD55
sd_app:
		push	ax
		push	bx
		push	cx
		xor	bx, bx
		xor	cx, cx
		mov	ah, 0x40 + 55
		call	sd_command
		pop	cx
		pop	bx
		pop	ax
		jmp	short sd_command

; Let go of the card. The extra clocks let it release the line. Changes AL.
sd_release:
		SD_CONTROL SD_FAST
		SD_GET
		ret

;-----------------------------------------------------------------------

disk_init:
		call	card_init
		push	ds
		push	40h
		pop	ds
		mov	al, [cs:CardOK]
		mov	[HDCount], al
		pop	ds
		ret

; Start the card from CMD0 and read its size. Carry: no usable card.
; Changes AX BX CX DX SI.

card_init:
		mov	byte [cs:CardOK], 0
		mov	byte [cs:CardBlocks], 0
		mov	word [cs:SdPoll], SD_POLL_SLOW
		mov	dx, SD_DATA
		SD_CONTROL 0
		mov	cx, 10
card_init1:
		SD_GET
		loop	card_init1

		mov	si, SD_RESETS
card_reset:
		SD_CONTROL SD_SELECT
		SD_GET
		mov	ah, 0x40
		xor	bx, bx
		xor	cx, cx
		call	sd_command
		dec	ax
		test	al, al			; 01h: the card is in its start-up
		jz	short card_v2
		SD_CONTROL 0
		SD_GET
		dec	si
		jnz	short card_reset
		jmp	card_fail

card_v2:
		mov	ah, 0x40 + 8		; 2.7 to 3.6 V, and AAh to send back
		mov	bx, 0x01aa
		call	sd_command
		mov	bx, 0
		cmp	al, 1
		jne	short card_start	; a version 1 card does not know it
		call	sd_long
		cmp	bx, 0x01aa
		jne	short card_fail1
		mov	bx, 0x4000		; version 2 can have more than 2 GB

card_start:
		mov	si, SD_STARTS
		mov	cx, bx
		xor	bx, bx
card_start1:
		mov	ah, 0x40 + 41
		call	sd_app
		jz	short card_started
		dec	si
		jnz	short card_start1
card_fail1:
		jmp	card_fail

card_started:
		jcxz	card_bytes
		mov	ah, 0x40 + 58
		xor	cx, cx
		call	sd_command
		jnz	card_fail
		call	sd_long
		test	ch, 0x40		; addresses are blocks, not bytes
		jz	short card_bytes
		inc	byte [cs:CardBlocks]
		jmp	short card_size
card_bytes:
		mov	ah, 0x40 + 16
		xor	cx, cx
		mov	bx, 512
		call	sd_command
		jnz	card_fail

; Size, from the card's 16 byte CSD
card_size:
		mov	ah, 0x40 + 9
		xor	bx, bx
		xor	cx, cx
		call	sd_command
		jnz	card_fail
		call	sd_token
		jc	card_fail
		xor	bx, bx
card_csd:
		SD_GET
		mov	[cs:CSD+bx], al
		inc	bx
		cmp	bl, 18			; with the checksum
		jb	short card_csd
		call	sd_release
		mov	word [cs:SdPoll], SD_POLL_FAST

		mov	ax, [cs:CSD+8]
		xchg	al, ah
		mov	dh, 0
		mov	dl, [cs:CSD+7]
		test	byte [cs:CSD], 0xc0
		jz	short card_csd1
		and	dl, 0x3f		; version 2: DX:AX + 1 times 1024 blocks
		mov	cx, 10
		jmp	short card_shift

card_csd1:
		and	dl, 0x3f		; version 1: 12 bits, 2 of them in byte 6
		mov	bh, [cs:CSD+6]
		and	bh, 3
		mov	bl, [cs:CSD+7]
		mov	al, ah			; byte 8
		mov	ah, 0
		shr	al, 6
		shl	bx, 2
		or	ax, bx
		xor	dx, dx
		mov	bx, [cs:CSD+9]
		xchg	bl, bh
		shr	bx, 7
		and	bx, 7
		mov	cl, [cs:CSD+5]
		and	cx, 0x0f		; log2 of the block size
		add	cx, bx
		sub	cx, 9 - 2
card_shift:
		add	ax, 1
		adc	dx, 0
card_shift1:
		add	ax, ax
		adc	dx, dx
		loop	card_shift1
		mov	[cs:CardSize], ax
		mov	[cs:CardSize+2], dx
		inc	byte [cs:CardOK]
		clc
		ret

card_fail:
		mov	dx, SD_DATA
		call	sd_release
		stc
		ret

; Read 4 bytes to CX:BX. Changes AL.
sd_long:
		SD_GET
		mov	ch, al
		SD_GET
		mov	cl, al
		SD_GET
		mov	bh, al
		SD_GET
		mov	bl, al
		ret

;-----------------------------------------------------------------------

; Move CX sectors from DX:AX on. ES:BX is the buffer. SI = SdRead, SdWrite or
; SdVerify. Returns the status in AH, and CX = the sectors that are done.
; Changes AX BX DX SI DI BP ES.

card_move:
		mov	di, cx
		mov	bp, cx			; blocks to go
		push	ax
		push	dx
		cmp	byte [cs:CardOK], 0
		jne	short card_move1
		push	bx
		push	si
		call	card_init		; after an error, or when there was no card
		pop	si
		pop	bx
card_move1:
		pop	dx
		pop	ax
		mov	cx, 0
		jc	short card_absent	; the compare above has no carry

		push	ax			; is all of it on the card?
		push	dx
		add	ax, di
		adc	dx, 0
		jc	short card_beyond
		cmp	dx, [cs:CardSize+2]
		jne	short card_move2
		cmp	ax, [cs:CardSize]
		jbe	short card_move3
card_move2:
		cmc				; carry from the compare: below the end
		jc	short card_beyond
card_move3:
		pop	dx
		pop	ax

		mov	cx, bx			; ES:BX to a segment with an offset of 0 to 15
		and	bx, 0x0f
		shr	cx, 4
		push	ax
		mov	ax, es
		add	ax, cx
		mov	es, ax
		pop	ax
		mov	di, bx			; DI is the buffer

		mov	bx, ax
		mov	cx, dx
		cmp	byte [cs:CardBlocks], 0
		jne	short card_move4
		mov	ch, cl			; a small card counts bytes
		mov	cl, bh
		mov	bh, bl
		mov	bl, 0
		add	bx, bx
		adc	cx, cx
card_move4:
		mov	dx, SD_DATA
		SD_CONTROL SD_SELECT + SD_FAST
		push	bp
		jmp	si

card_absent:
		mov	ah, ERR_NOTREADY
		ret
card_beyond:
		pop	dx
		pop	ax
		xor	cx, cx
		mov	ah, ERR_SECTOR
		ret

; The end of a transfer. BP is what is left, the stack has the count.
card_error:
		mov	byte [cs:CardOK], 0	; the next call starts the card again
		call	sd_release
		pop	cx
		sub	cx, bp
		ret
card_done:
		call	sd_release
		mov	ah, 0
		pop	cx
		ret

;---------------- read

; SI becomes the routine that takes 256 words.

SdVerify:
		mov	si, .block		; the data goes nowhere
		jmp	short SdRead1
.block:
		mov	cx, 256
.word:
		in	ax, dx
		loop	.word
		ret
SdRead:
		mov	si, .block
		jmp	short SdRead1
.block:
		mov	cx, 256
		rep	insw
		mov	ax, es
		add	ax, 512 / 16
		mov	es, ax
		sub	di, 512
		ret

SdRead1:
		mov	ah, 0x40 + 17
		cmp	bp, 1
		je	short SdRead2
		inc	ah			; CMD18 reads until it is stopped
SdRead2:
		call	sd_command
		mov	ah, ERR_CARD
		jnz	short card_error
SdRead3:
		call	sd_token
		jc	short SdReadStop
		SD_CONTROL SD_SELECT + SD_FAST + SD_AUTO
		mov	ax, 0xffff
		out	dx, ax
		call	si
		SD_CONTROL SD_SELECT + SD_FAST
		in	ax, dx			; checksum
		dec	bp
		jnz	short SdRead3
		mov	ah, 0
SdReadStop:					; AH is the status
		pop	cx
		push	cx
		dec	cx
		jz	short SdRead4
		push	ax
		mov	ah, 0x40 + 12
		xor	cx, cx
		xor	bx, bx
		call	sd_command
		pop	ax
SdRead4:
		test	ah, ah
		jnz	short card_error
		jmp	short card_done

;---------------- write

SdWrite:
		mov	ah, 0x40 + 24
		cmp	bp, 1
		je	short SdWrite1
		inc	ah			; CMD25
SdWrite1:
		call	sd_command
		mov	ah, ERR_CARD
		jnz	card_error
		push	ds
		push	es
		pop	ds
		mov	si, di
		SD_GET				; one byte between the answer and the data
		pop	es			; the caller's DS
		pop	cx
		push	cx
		mov	bl, 0xfe		; start of a single block
		dec	cx
		jz	short SdWrite2
		mov	bl, 0xfc		; start of one of many
SdWrite2:
		mov	al, bl
		out	dx, al
		mov	cx, 256
		rep	outsw
		mov	ax, 0xffff		; checksum, not used
		out	dx, ax
		in	ax, dx
		SD_GET
		and	al, 0x1f
		cmp	al, 5			; the card has the block
		mov	ah, ERR_DATA
		jne	short SdWriteStop
		mov	ah, ERR_TIMEOUT
		call	sd_ready
		jc	short SdWriteFail
		mov	ax, ds
		add	ax, 512 / 16
		mov	ds, ax
		sub	si, 512
		dec	bp
		jnz	short SdWrite2

		cmp	bl, 0xfc
		jne	short SdWrite3
		mov	al, 0xfd		; end of many blocks
		out	dx, al
		in	al, dx
		SD_GET
		mov	ah, ERR_TIMEOUT
		call	sd_ready
		jc	short SdWriteFail
SdWrite3:
		mov	ah, 0x40 + 13		; did the card keep it?
		xor	bx, bx
		xor	cx, cx
		call	sd_command
		mov	ah, al
		SD_GET
		or	al, ah
		mov	ah, ERR_DATA
		jnz	short SdWriteFail
		push	es
		pop	ds
		jmp	card_done

SdWriteStop:
		cmp	bl, 0xfc
		jne	short SdWriteFail
		push	ax
		mov	ah, 0x40 + 12
		xor	bx, bx
		xor	cx, cx
		call	sd_command
		call	sd_ready
		pop	ax
SdWriteFail:
		push	es
		pop	ds
		jmp	card_error

;-----------------------------------------------------------------------

; INT 13h

; The caller's registers, from BP
		struc	frame
.es:		resw	1
.ds:		resw	1
.di:		resw	1
.si:		resw	1
.bp:		resw	1
.sp:		resw	1
.bx:		resw	1
.dx:		resw	1
.cx:		resw	1
.al:		resb	1
.ah:		resb	1
.ip:		resw	1
.cs:		resw	1
.flags:		resw	1
		endstruc

int13:
		sti
		cld
		pusha
		push	ds
		push	es
		mov	bp, sp
		push	40h
		pop	ds
		cmp	dl, 0x80
		jne	short other_drive
		mov	bl, ah
		mov	bh, 0
		cmp	bl, 0x15
		jbe	short int13_go
		sub	bl, 0x41 - 0x16
		cmp	bl, 0x16
		jb	short int13_bad
		cmp	bl, 0x16 + 7
		ja	short int13_bad
int13_go:
		add	bx, bx
		push	bp
		call	[cs:disktbl+bx]
		pop	bp
int13_exit:					; AH is the status
		push	40h
		pop	ds
		mov	[HDLastError], ah
		mov	[bp+frame.ah], ah
int13_carry:
		and	byte [bp+frame.flags], ~1
		cmp	ah, 0
		je	short int13_ret
		or	byte [bp+frame.flags], 1
int13_ret:
		pop	es
		pop	ds
		popa
		iret
int13_bad:
		mov	ah, ERR_FUNCTION
		jmp	short int13_exit

other_drive:
		cmp	ah, 0x15
		mov	ah, ERR_FUNCTION
		jne	short int13_exit
		mov	ah, 0			; no such drive, and no error
		jmp	short int13_exit

disktbl:	dw	DiskReset, DiskStatus, DiskRead, DiskWrite, DiskVerify, DiskNone, DiskNone, DiskNone
		dw	DiskParams, DiskReady, DiskNone, DiskNone, DiskReady, DiskReset, DiskNone, DiskNone
		dw	DiskReady, DiskReady, DiskNone, DiskNone, DiskReady, DiskType
		dw	ExtCheck, ExtRead, ExtWrite, ExtVerify, DiskNone, DiskNone, DiskReady, ExtParams

DiskNone:
		mov	ah, ERR_FUNCTION
		ret

DiskStatus:
		mov	ah, [HDLastError]
		ret

DiskReset:
		cmp	byte [cs:CardOK], 0
		jne	short DiskReady
		call	card_init
DiskReady:					; also functions that have nothing to do
		mov	ah, 0
		cmp	byte [cs:CardOK], 0
		jne	short DiskReady1
		mov	ah, ERR_NOTREADY
DiskReady1:
		ret

DiskVerify:
		mov	si, SdVerify
		jmp	short DiskMove
DiskWrite:
		mov	si, SdWrite
		jmp	short DiskMove
DiskRead:
		mov	si, SdRead
DiskMove:					; AL sectors, CX and DH the place, ES:BX
		mov	ah, ERR_FUNCTION
		test	al, al
		jz	short DiskMove1
		mov	ah, ERR_SECTOR
		test	cl, 0x3f
		jz	short DiskMove1
		push	ax
		mov	al, ch
		mov	ah, cl
		shr	ah, 6
		mov	bl, dh
		and	cx, 0x3f
		dec	cx
		mov	dx, HEADS
		mul	dx			; at most 1023 * 255, DX is 0 to 3
		mov	bh, 0
		add	ax, bx
		adc	dx, 0
		mov	bx, dx
		mov	di, SECTORS
		mul	di
		add	ax, cx
		adc	dx, 0
		imul	bx, bx, SECTORS
		add	dx, bx
		pop	cx
		mov	ch, 0
		mov	bx, [bp+frame.bx]
		push	bp
		call	card_move
		pop	bp
		mov	[bp+frame.al], cl
DiskMove1:
		ret

DiskParams:
		call	cylinders
		mov	ah, 7
		jc	short DiskParams2
		dec	cx			; the last one
		cmp	cx, 1023
		jbe	short DiskParams1
		mov	cx, 1023
DiskParams1:
		xchg	cl, ch
		shl	cl, 6
		or	cl, SECTORS
		mov	[bp+frame.cx], cx
		mov	word [bp+frame.dx], (HEADS-1) * 256 + 1
		mov	byte [bp+frame.al], 0
		mov	ah, 0
DiskParams2:
		ret

; CX = whole cylinders on the card, up to 65535. Carry: no card. Changes AX DX.
cylinders:
		xor	cx, cx
		cmp	byte [cs:CardOK], 1
		jb	short cylinders2
		mov	ax, [cs:CardSize]
		mov	dx, [cs:CardSize+2]
		mov	cx, HEADS * SECTORS
		cmp	dx, cx
		jae	short cylinders1
		div	cx
		mov	cx, ax
		clc
		ret
cylinders1:
		mov	cx, 0xffff
		clc
cylinders2:
		ret

DiskType:					; a fixed disk, CX:DX sectors
		mov	ah, 0
		cmp	byte [cs:CardOK], 0
		je	short DiskType1
		mov	ax, [cs:CardSize]
		mov	[bp+frame.dx], ax
		mov	ax, [cs:CardSize+2]
		mov	[bp+frame.cx], ax
		mov	ah, 3
DiskType1:
		mov	[bp+frame.ah], ah
no_status:					; leave without a status in AH
		add	sp, 4			; the way back to int13_go, and its BP
		mov	byte [HDLastError], 0
		mov	ah, 0
		jmp	int13_carry

ExtCheck:
		mov	ah, ERR_FUNCTION
		cmp	word [bp+frame.bx], 0x55aa
		jne	short ExtCheck1
		mov	word [bp+frame.bx], 0xaa55
		mov	word [bp+frame.cx], 1	; functions 42h to 44h, 47h and 48h
		mov	byte [bp+frame.ah], 1	; version 1
		jmp	short no_status
ExtCheck1:
		ret

ExtVerify:
		mov	di, SdVerify
		jmp	short ExtMove
ExtWrite:
		mov	di, SdWrite
		jmp	short ExtMove
ExtRead:
		mov	di, SdRead
ExtMove:					; the caller's DS:SI is the packet
		mov	ds, [bp+frame.ds]
		mov	ah, ERR_FUNCTION
		cmp	byte [si], 16
		jb	short ExtMove2
		mov	ah, ERR_SECTOR
		mov	cx, [si+12]
		or	cx, [si+14]
		jnz	short ExtMove1
		mov	cx, [si+2]
		mov	ah, 0
		jcxz	ExtMove2
		les	bx, [si+4]
		mov	ax, [si+8]
		mov	dx, [si+10]
		push	si
		push	bp
		mov	si, di
		call	card_move
		pop	bp
		pop	si
		test	ah, ah
		jz	short ExtMove2
ExtMove1:
		mov	[si+2], cx		; the sectors that are done
ExtMove2:
		ret

ExtParams:
		call	cylinders
		mov	ah, ERR_NOTREADY
		jc	short ExtParams1
		mov	es, [bp+frame.ds]
		mov	di, si
		mov	ah, ERR_FUNCTION
		cmp	word [es:di], 0x1a
		jb	short ExtParams1
		mov	ax, 0x1a
		stosw
		mov	ax, 3			; any buffer will do, the geometry is right
		stosw
		mov	ax, cx
		stosw
		xor	ax, ax
		stosw
		mov	al, HEADS
		stosw
		mov	al, 0
		stosw
		mov	al, SECTORS
		stosw
		mov	al, 0
		stosw
		mov	ax, [cs:CardSize]
		stosw
		mov	ax, [cs:CardSize+2]
		stosw
		xor	ax, ax
		stosw
		stosw
		mov	ax, 512
		stosw
		mov	ah, 0
ExtParams1:
		ret
