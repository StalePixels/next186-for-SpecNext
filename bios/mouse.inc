; PS/2 mouse: INT 15h function C2h and INT 74h.
; From BIOS_Next186.asm, Copyright (C) 2013 Nicolae Dumitrache, LGPL 2.1 or later,
; see bios.asm.

PS2_MS		equ	25			; a device answers in 20 ms

; Configuration byte of the 8042
KBC_NORMAL	equ	0x03			; both devices, both interrupts
KBC_MOUSE	equ	0x11			; for a command: no keyboard, no mouse interrupt
KBC_NOMOUSE	equ	0x21			; keyboard only

; Set the configuration byte to AL.
kbc_config:
		push	ax
		mov	al, 0x60
		out	0x64, al
		pop	ax
		out	0x60, al
		ret

; Wait until bit BL of port 64h differs from the bit in BH, for PS2_MS.
; Carry: it did not. Changes AL.
kbc_wait:
		push	cx
		push	dx
		mov	cx, PS2_MS
kbc_wait1:
		mov	dx, [cs:LoopsInMs]
		call	kbc_loop
		jnz	short kbc_wait2
		loop	kbc_wait1
		stc
kbc_wait2:
		pop	dx
		pop	cx
		ret

; One round of the wait: DX passes at most. NZ and no carry: the bit has changed.
; LoopsInMs is measured with this loop.
kbc_loop:
		in	al, 0x64
		xor	al, bh
		test	al, bl
		jnz	short kbc_loop1
		dec	dx
		jnz	short kbc_loop
kbc_loop1:
		ret

; Read a byte from the mouse to AL. Carry: none came.
mouse_get:
		push	bx
		mov	bx, 0x0001
		call	kbc_wait
		pop	bx
		jc	short mouse_get1
		in	al, 0x60
mouse_get1:
		ret

; Send AL to the mouse and wait for its FAh. Carry: no answer.
mouse_send:
		push	bx
		push	cx
		push	ax
		mov	bx, 0x0202
		call	kbc_wait
		pop	ax
		jc	short mouse_send2
		push	ax
		mov	al, 0xd4
		out	0x64, al
		pop	ax
		out	0x60, al
		mov	cx, 16			; bytes that were on their way
mouse_send1:
		call	mouse_get
		jc	short mouse_send2
		cmp	al, 0xfa
		je	short mouse_send2	; no carry
		loop	mouse_send1
		stc
mouse_send2:
		pop	cx
		pop	bx
		ret

; Default settings and no reports. The mouse says how long its reports are: the
; one that has a wheel, and was told to use it before, sends 4 bytes.
; Carry: no answer.
mouse_defaults:
		mov	al, 0xf6
		call	mouse_send
		jc	short mouse_defaults1
		call	mouse_id
mouse_defaults1:
		ret

; Read the mouse's type to AL and set PacketSize. Carry: no answer.
mouse_id:
		mov	al, 0xf2
		call	mouse_send
		jc	short mouse_id1
		call	mouse_get
		jc	short mouse_id1
		mov	byte [cs:PacketSize], 3
		cmp	al, 1
		cmc				; carry: not 0
		adc	byte [cs:PacketSize], 0
		clc
mouse_id1:
		ret

; Find the mouse at the start. Interrupts are off. DS = 40h.
; The mouse is not reset, because that takes half a second.
mouse_init:
		mov	al, KBC_MOUSE
		call	kbc_config
		call	kbc_flush
		mov	byte [cs:PacketCount], 0
		mov	word [cs:MouseHandler], 0
		mov	word [cs:MouseHandler+2], 0
		call	mouse_defaults
		mov	al, KBC_NORMAL
		jnc	short mouse_init1
		and	byte [EquipmentWord], ~4
		mov	al, KBC_NOMOUSE
mouse_init1:
		jmp	kbc_config

; Throw away what waits in the 8042.
kbc_flush:
		mov	cx, 16
kbc_flush1:
		in	al, 0x64
		test	al, 1
		jz	short kbc_flush2
		in	al, 0x60
		loop	kbc_flush1
kbc_flush2:
		ret

;-----------------------------------------------------------------------

; INT 15h function C2h. DS = 40h. Returns AH, 0 when it went well.

mouse15:
		test	byte [EquipmentWord], 4
		jnz	short mouse15_there
		mov	ah, 3			; no mouse
		ret
mouse15_there:
		cmp	al, 7
		mov	ah, 1			; no such function
		ja	short mouse15_ret
		push	cx
		push	ax
		mov	al, KBC_MOUSE
		call	kbc_config
		sti				; a waiting interrupt can still come
		nop
		nop
		nop
		cli
		call	kbc_flush
		pop	ax
		mov	cl, al
		mov	ah, 0
		mov	si, ax
		add	si, si
		call	[cs:mouse15_table+si]
		mov	al, KBC_NORMAL
		call	kbc_config
		sti
		mov	al, cl
		mov	byte [cs:PacketCount], 0
		pop	cx
mouse15_ret:
		ret

mouse15_table:	dw	mouse15_enable, mouse15_reset, mouse15_rate, mouse15_resolution
		dw	mouse15_type, mouse15_init, mouse15_extended, mouse15_handler

mouse15_enable:				; BH 0 off, 1 on
		mov	al, 0xf5
		cmp	bh, 1
		ja	short mouse15_bad
		sub	al, bh
mouse15_send:
		call	mouse_send
mouse15_result:
		mov	ah, 0
		jnc	short mouse15_ok
		mov	ah, 3
mouse15_ok:
		ret
mouse15_bad:
		mov	ah, 2			; bad value
		ret

mouse15_init:					; BH bytes for a report: the mouse decides
		call	mouse_defaults
		jmp	short mouse15_result

mouse15_reset:
		call	mouse_defaults
		jc	short mouse15_result
		mov	bx, 0x00aa
		mov	ah, 0
		ret

mouse15_rate:					; BH 0 to 6
		cmp	bh, 6
		ja	short mouse15_bad
		mov	al, 0xf3
		call	mouse_send
		jc	short mouse15_result
		mov	al, bh
		push	bx
		mov	bx, mouse_rates
		cs	xlatb
		pop	bx
		jmp	short mouse15_send
mouse_rates:	db	10, 20, 40, 60, 80, 100, 200

mouse15_resolution:				; BH 0 to 3
		cmp	bh, 3
		ja	short mouse15_bad
		mov	al, 0xe8
		call	mouse_send
		jc	short mouse15_result
		mov	al, bh
		jmp	short mouse15_send

mouse15_type:
		call	mouse_id
		jc	short mouse15_result
		mov	bh, al
		mov	ah, 0
		ret

mouse15_extended:				; BH 0 status to BL, CL, DL, 1 and 2 scaling
		cmp	bh, 2
		ja	short mouse15_bad
		mov	al, 0xe5
		add	al, bh
		test	bh, bh
		jnz	short mouse15_send
		mov	al, 0xe9
		call	mouse_send
		jc	short mouse15_result
		call	mouse_get
		jc	short mouse15_result
		mov	bl, al
		call	mouse_get
		jc	short mouse15_result
		mov	ch, al
		call	mouse_get
		jc	short mouse15_result
		mov	dl, al
		mov	dh, 0
		mov	si, sp
		mov	al, ch
		mov	ah, 0
		mov	[ss:si+2], ax		; the caller's CX
		ret

mouse15_handler:				; ES:BX, 0:0 for none
		mov	[cs:MouseHandler], bx
		mov	[cs:MouseHandler+2], es
		mov	ah, 0
		ret

;-----------------------------------------------------------------------

; INT 74h, a byte from the mouse. A full report goes to the handler as four
; words: buttons, X, Y and wheel.

int74:
		pusha
		push	ds
		push	es
		push	cs
		pop	ds
		cld
		in	al, 0x60
		mov	bl, [PacketCount]
		mov	bh, 0
		test	bl, bl
		jnz	short int74_store
		test	al, 8			; always 1 in the first byte
		jz	short int74_exit
int74_store:
		mov	[Packet+bx], al
		inc	bx
		cmp	bl, [PacketSize]
		jb	short int74_more
		mov	bl, 0
		mov	ax, [MouseHandler]
		or	ax, [MouseHandler+2]
		jz	short int74_more
		mov	[PacketCount], bl
		mov	ah, 0
		mov	al, [Packet]
		push	ax
		mov	al, [Packet+1]
		push	ax
		mov	al, [Packet+2]
		push	ax
		mov	al, 0
		cmp	byte [PacketSize], 4
		jb	short int74_call
		mov	al, [Packet+3]
int74_call:
		push	ax
		sti
		call	far [MouseHandler]
		cli
		add	sp, 8
		jmp	short int74_exit
int74_more:
		mov	[PacketCount], bl
int74_exit:
		mov	al, 0x20
		out	0xa0, al
		out	0x20, al
		pop	es
		pop	ds
		popa
		iret
