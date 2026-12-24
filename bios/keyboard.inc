; Keyboard: INT 9 and INT 16h.
; From BIOS_Next186.asm, Copyright (C) 2013 Nicolae Dumitrache, LGPL 2.1 or later,
; see bios.asm.
;
; The core makes the scan codes itself, in set 1. It has no way to send to the
; keyboard, so there are no commands for the lights or the repeat rate.

; KbdFlags1
RShfDown	equ	1
LShfDown	equ	2
CtrlDown	equ	4
AltDown		equ	8
ScrLock		equ	10h
NumLock		equ	20h
CapsLock	equ	40h
Insert		equ	80h

; KbdFlags2
LCtrDown	equ	1
LAltDown	equ	2
PauseOn		equ	8
ScrLockDown	equ	10h

; KbdFlags3
LastE1		equ	1
LastE0		equ	2
RCtrDown	equ	4
RAltDown	equ	8

int09:
		pusha
		push	ds
		push	es
		push	40h
		pop	ds
		cld
		in	al, 60h			; scan code, set 1
		mov	ah, 4fh
		stc
		int	15h
		jnc	int09Exit
		mov	dx, [KbdFlags1]
		mov	cx, [KbdFlags3]
		cmp	al, 0e0h
		jne	short noE0
		or	cl, LastE0
		jmp	short SetFlags1
noE0:
		cmp	al, 0e1h
		jne	short noE1
		or	cl, LastE1
SetFlags1:
		jmp	SetFlags
noE1:
		cmp	al, 53h	; is DEL?
		jne	short noDEL
		mov	ah, dl
		and	ah, CtrlDown | AltDown
		cmp	ah, CtrlDown | AltDown
		je	short CtrlAltDel
		jmp	NormalKey
CtrlAltDel:
		mov	word [ResetFlag], 1234h	; warm boot flag
		jmp	0ffffh:0
noDEL:
		test	cl, LastE0
		jnz	short noRSUp	; ignore fake shifts
		cmp	al, 2ah	; left shift
		jne	short noLSDown
		or	dl, LShfDown
		jmp	short SetFlagsKey2
noLSDown:
		cmp	al, 2ah | 80h
		jne	short noLSUp
		and	dl, ~LShfDown
		jmp	short SetFlagsKey2
noLSUp:
		cmp	al, 36h	; right shift
		jne	short noRSDown
		or	dl, RShfDown
		jmp	short SetFlagsKey2
noRSDown:
		cmp	al, 36h | 80h
		jne	short noRSUp
		and	dl, ~RShfDown
		jmp	short SetFlagsKey2
noRSUp:
		cmp	al, 38h	; ALT
		jne	short noALTDown
		test	cl, LastE0
		jz	short LALTDn
		or	cl, RAltDown
		or	dl, AltDown
		jmp	short SetFlagsKey2
LALTDn:
		or	dx, (LAltDown << 8) | AltDown
		jmp	short SetFlagsKey2
noALTDown:
		cmp	al, 38h | 80h
		jne	short noALTUp
		test	cl, LastE0
		jz	short LALTUp
		and	cl, ~RAltDown
		and	dl, ~AltDown
		jmp	short ALTUp
LALTUp:
		and	dx, ~((LAltDown << 8) | AltDown)
ALTUp:
		xor	ax, ax
		xchg	al, [AltKpd]
		test	al, al
		jz	short SetFlagsKey2
		jmp	pushKey
noALTUp:
		cmp	al, 1dh	; CTL
		jne	short noCTLDown
		test	cl, LastE0
		jz	short LCTLDn
		or	cl, RCtrDown
		or	dl, CtrlDown
SetFlagsKey2:
		jmp	short SetFlagsKey1
LCTLDn:
		or	dx, (LCtrDown << 8) | CtrlDown
		jmp	short SetFlagsKey1
noCTLDown:
		cmp	al, 1dh | 80h
		jne	short noCTLUp
		test	cl, LastE0
		jz	short LCTLUp
		and	cl, ~RCtrDown
		and	dl, ~CtrlDown
		jmp	short SetFlagsKey1
LCTLUp:
		and	dx,   ~((LCtrDown << 8) | CtrlDown)
		jmp	short SetFlagsKey1
noCTLUp:
		mov	bx, 3a00h + CapsLock
		call	KeyLock
		jnc	short SetFlagsKey1

		mov	bx, 4600h + ScrLock
		push	dx	; save ScrLock state bit (dl)
		call	KeyLock
		pop	bx	; restore ScrLock state bit (bl)
		jc	short noScrLock
		test	dl, CtrlDown
		jz	short SetFlagsKey1	; no break, just ScollLock
		mov	dl, bl	; restore ScrLock flag
		test	bh, ScrLockDown
		jnz	short SetFlagsKey1
		mov	byte [CtrlBreak], 80h	; CTRL+BREAK flag
		mov	ax, [Buffer]
		mov	[HeadPtr], ax
		mov	[TailPtr], ax
		int	1bh
		xor	ax, ax
		jmp	pushKey
noScrLock:
		test	cl, LastE0	; INS
		jnz	short testINS
		test	dl, RShfDown | LShfDown
		jnz	short testINS
		test	dl, NumLock
		jnz	short noIns
testINS:
		mov	bx, 5200h + Insert
		call	KeyLock
noIns:
		mov	bx, 4500h + NumLock
		push	dx	; save NumLock state bit (dl)
		call	KeyLock
		pop	bx	; restore NumLock state bit (bl)
		jc	short NormalKey	; CTRL+NumLock = Pause
		test	dl, CtrlDown
		jz	short SetFlagsKey1
		mov	dl, bl	; restore NumLock flag
		or	dh, PauseOn	; set Pause bit
SetFlagsKey1:
		jmp	SetFlagsKey
E0Key:
		mov	di, E0KeyList
		push	cx
		mov	cx, E0KeyIndex - E0KeyList
		push	cs
		pop	es
		repne	scasb
		pop	cx
		jne	short SetFlagsKey
		mov	al, [es:di + E0KeyIndex - E0KeyList - 1]
		jmp	short KeyDown
NormalKey:
		test	al, 80h
		jnz	short SetFlagsKey	; key up
		test	cl, LastE0
		jnz	short E0Key
		cmp	al, 59h
		sbb	ah, ah
		and	al, ah
		mov	bx, KeyIndex
		cs	xlatb
KeyDown:
		xor	bx, bx
		test	dl, RShfDown | LShfDown
		jz	short noShift
		mov	bl, 2
noShift:
		cmp	al, 26
		ja	short noCaps
		test	dl, CapsLock
		jz	short noNum
		xor	bl, 2
		jmp	short noNum
noCaps:
		cmp	al, 37
		ja	short noNum
		test	dl, NumLock
		jnz	short NumDown
		mov	bl, 2
NumDown:
		xor	bl, 2
noNum:
		test	dl, CtrlDown
		jz	short noCtrl
		mov	bl, 4
noCtrl:
		test	dl, AltDown
		jz	short noAlt
		mov	bl, 6
noAlt:
		cbw
		shl	ax, 3
		add	bx, ax
		mov	ax, [cs:KeyCode+bx]
		cmp	ax, 000ah
		ja	short pushKey
		dec	ax
		js	short SetFlagsKey	; ax was 0
		mov	ah, [AltKpd]
		aad
		mov	[AltKpd], al
		jmp	short SetFlagsKey
pushKey:
		push	cx
		mov	cx, ax
		mov	ah, 5
		int	16h
		pop	cx
		and	dh, ~PauseOn	; clear Pause bit
SetFlagsKey:
		and	cl, ~(LastE0 | LastE1)	; not prefix key code, clear all prefixes
SetFlags:
		mov	[KbdFlags1], dx
		mov	[KbdFlags3], cx

int09Exit:
		mov	al, 20h
		out	20h, al
		pop	es
		pop	ds
		popa
		iret

; A lock key: BH = its scan code, AL = this scan code, BL = its flag.
; Carry: it is another key.
KeyLock:
		xor	bh, al
		jnz	short KeyLock1
		mov	ah, dh
		or	dh, bl	; set flag
		xor	ah, dh	; get flag difference
		xor	dl, ah	; toggle only if key was not already down
		ret
KeyLock1:
		cmp	bh, 80h
		stc
		jne	short KeyLockExit
		xor	dh, bl	; key up
KeyLockExit:
		ret

;-----------------------------------------------------------------------

; INT 16h

int16:
		push	ds
		push	si
		push	40h
		pop	ds
		cld
		test	ah, 0efh		; 00h, 10h: get a key
		jz	short GetKey
		cmp	ah, 1			; 01h, 11h: is there a key?
		je	short TestKey
		cmp	ah, 11h
		je	short TestKey
		cmp	ah, 2
		je	GetStatus
		cmp	ah, 5
		je	short StoreKey
		cmp	ah, 12h
		je	short ExtStatus
		cmp	ah, 9
		je	short KeyFuncs
		cmp	ah, 92h			; the KEYB of some DOS versions asks this
		je	short Key92
int16Exit:
		pop	si
		pop	ds
		iret

KeyFuncs:
		mov	al, 20h			; 10h to 12h are there
		jmp	short int16Exit
Key92:
		mov	ah, 80h
		jmp	short int16Exit

GetKeyWait:
		sti
		hlt
GetKey:
		cli
		mov	si, [HeadPtr]
		cmp	si, [TailPtr]
		je	short GetKeyWait
		lodsw
		cmp	si, [EndBuf]
		jb	short GetKey1
		mov	si, [Buffer]
GetKey1:
		mov	[HeadPtr], si
		jmp	short int16Exit

TestKey:
		cli
		mov	si, [HeadPtr]
		cmp	si, [TailPtr]		; ZF = 1 when there is none
		jz	short TestKey1
		mov	ax, [si]
TestKey1:
		sti
		pop	si
		pop	ds
		retf	2

StoreKey:					; fn 05h: CX goes into the buffer
		pushf
		cli
		mov	si, [TailPtr]
		mov	[si], cx
		inc	si
		inc	si
		cmp	si, [EndBuf]
		jb	short StoreKey1
		mov	si, [Buffer]
StoreKey1:
		mov	al, 1			; no room
		cmp	si, [HeadPtr]
		je	short StoreKey2
		mov	[TailPtr], si
		dec	ax
StoreKey2:
		popf
		jmp	short int16Exit

ExtStatus:					; fn 12h
		mov	al, [KbdFlags2]
		and	al, 01110111b
		test	al, 100b		; SysReq is bit 7 in the answer
		jz	short ExtStatus1
		sub	al, 10000100b
ExtStatus1:
		mov	ah, [KbdFlags3]
		and	ah, 1100b		; right Alt and Ctrl
		or	ah, al
GetStatus:					; fn 02h
		mov	al, [KbdFlags1]
		jmp	short int16Exit

;-----------------------------------------------------------------------

; KeyIndex gives the row of KeyCode for a scan code. A row has the key's code
; plain, with Shift, with Ctrl and with Alt. Codes 1 to 10 are the digits of
; Alt and the keypad, plus 1.

KeyIndex:
		db	0, 82, 49, 50, 52, 51, 54, 55 ; 0-7
		db 56, 57, 60, 59, 65, 68, 72, 47 ; 8-f
		db	1,  5,  9, 13, 12, 18, 21, 23 ; 10-17
		db 24, 26, 67, 70, 69,  0,  4,  3 ; 18-1f
		db	8, 11, 17, 16, 20, 22, 25, 64 ; 20-27
		db 66, 48,  0, 71,  2,  7,  6, 10 ; 28-2f
		db 15, 14, 19, 58, 61, 62,  0, 87 ; 30-37
		db	0, 53,  0, 40, 41, 39, 46, 38 ; 38-3f
		db 45, 90, 44, 79, 43,  0, 89, 29 ; 40-47
		db 34, 36, 86, 28, 37, 33, 84, 27 ; 48-4f
		db 32, 35, 30, 31,  0,  0,	0, 83 ; 50-57
		db 42
E0KeyList:
	db	35h, 1ch, 4fh, 4bh, 47h, 52h, 53h, 50h, 4dh, 48h, 51h, 49h

E0KeyIndex:
	db	63,  69,  73,  74,  75,  76,  77,  78,  80,  81,  85,  88

KeyCode:
; Keys affected by CapsLock
;		norm   shft   ctrl   alt
		dw	0000h, 0000h, 0000h, 0000h ; 17 - <0>
		dw	1071h, 1051h, 1011h, 1000h ; Q, (E0)PrevTrack <1>
		dw	2c7ah, 2c5ah, 2c1ah, 2c00h ; Z <2>
		dw	1f73h, 1f53h, 1f13h, 1f00h ; S <3>
		dw	1e61h, 1e41h, 1e01h, 1e00h ; A <4>
		dw	1177h, 1157h, 1117h, 1100h ; W <5>
		dw	2e63h, 2e43h, 2e03h, 2e00h ; C, (E0)Volume Down <6>
		dw	2d78h, 2d58h, 2d18h, 2d00h ; X <7>
		dw	2064h, 2044h, 2004h, 2000h ; D, (E0)Mute <8>
		dw	1265h, 1245h, 1205h, 1200h ; E <9>
		dw	2f76h, 2f56h, 2f16h, 2f00h ; V <10>
		dw	2166h, 2146h, 2106h, 2100h ; F, (E0)Calculator <11>
		dw	1474h, 1454h, 1414h, 1400h ; T <12>
		dw	1372h, 1352h, 1312h, 1300h ; R <13>
		dw	316eh, 314eh, 310eh, 3100h ; N <14>
		dw	3062h, 3042h, 3002h, 3000h ; B, (E0)Volume Up <15>
		dw	2368h, 2348h, 2308h, 2300h ; H <16>
		dw	2267h, 2247h, 2207h, 2200h ; G, (E0)Play/Pause <17>
		dw	1579h, 1559h, 1519h, 1500h ; Y <18>
		dw	326dh, 324dh, 320dh, 3200h ; M, (E0)WWW Home <19>
		dw	246ah, 244ah, 240ah, 2400h ; J, (E0)Stop <20>
		dw	1675h, 1655h, 1615h, 1600h ; U <21>
		dw	256bh, 254bh, 250bh, 2500h ; K <22>
		dw	1769h, 1749h, 1709h, 1700h ; I <23>
		dw	186fh, 184fh, 180fh, 1800h ; O <24>
		dw	266ch, 264ch, 260ch, 2600h ; L <25>
		dw	1970h, 1950h, 1910h, 1900h ; P, (E0)Next Track <26>
; keys affected by NumLock
		dw	4f00h, 4f31h, 7500h, 0002h ; KP1 <27>
		dw	4b00h, 4b34h, 7300h, 0005h ; KP4 <28>
		dw	4700h, 4737h, 7700h, 0008h ; KP7 <29>
		dw	5200h, 5230h, 9200h, 0001h ; KP0 <30>
		dw	5300h, 532eh, 9300h, 0000h ; KP. <31>
		dw	5000h, 5032h, 9100h, 0003h ; KP2 <32>
		dw	4d00h, 4d36h, 7400h, 0007h ; KP6 <33>
		dw	4800h, 4838h, 8d00h, 0009h ; KP8 <34>
		dw	5100h, 5133h, 7600h, 0004h ; KP3 <35>
		dw	4900h, 4939h, 8400h, 000ah ; KP9 <36>
		dw	4c00h, 4c35h, 8f00h, 0006h ; KP5 <37>
; keys unaffected by CapsLock or N
		dw	3f00h, 5800h, 6200h, 6c00h ; F5 <38>
		dw	3d00h, 5600h, 6000h, 6a00h ; F3 <39>
		dw	3b00h, 5400h, 5e00h, 6800h ; F1 <40>
		dw	3c00h, 5500h, 5f00h, 6900h ; F2 <41>
		dw	8600h, 8800h, 8a00h, 8c00h ; F12 <42>
		dw	4400h, 5d00h, 6700h, 7100h ; F10 <43>
		dw	4200h, 5b00h, 6500h, 6f00h ; F8 <44>
		dw	4000h, 5900h, 6300h, 6d00h ; F6 <45>
		dw	3e00h, 5700h, 6100h, 6b00h ; F4 <46>
		dw	0f09h, 0f00h, 9400h, 0000h ; TAB <47>
		dw	2960h, 297eh, 0000h, 2900h ; ` ~ <48>
		dw	0231h, 0221h, 0000h, 7800h ; 1 ! <49>
		dw	0332h, 0340h, 0300h, 7900h ; 2 @ <50>
		dw	0534h, 0524h, 0000h, 7b00h ; 4 $ <51>
		dw	0433h, 0423h, 0000h, 7a00h ; 3 # <52>
		dw	3920h, 3920h, 3920h, 3920h ; SPC <53>
		dw	0635h, 0625h, 0000h, 7c00h ; 5 % <54>
		dw	0736h, 075eh, 071eh, 7d00h ; 6 ^ <55>
		dw	0837h, 0826h, 0000h, 7e00h ; 7 & <56>
		dw	0938h, 092ah, 0000h, 7f00h ; 8 * <57>
		dw	332ch, 333ch, 0000h, 3300h ; , < <58>
		dw	0b30h, 0b29h, 0000h, 8100h ; 0 ) <59>
		dw	0a39h, 0a28h, 0000h, 8000h ; 9 ( <60>
		dw	342eh, 343eh, 0000h, 3400h ; . > <61>
		dw	352fh, 353fh, 0000h, 3500h ; / ? <62>
		dw	0e02fh, 0e02fh, 9500h, 0a400h ; (e0)KP/ <63>
		dw	273bh, 273ah, 0000h, 2700h ; ;  : <64>
		dw	0c2dh, 0c5fh, 0c1fh, 8200h ; - _ <65>
		dw	2827h, 2822h, 0000h, 2800h ;   <66>
		dw	1a5bh, 1a7bh, 1a1bh, 1a00h ; [ { <67>
		dw	0d3dh, 0d2bh, 0000h, 8300h ; = + <68>
		dw	1c0dh, 1c0dh, 1c0ah, 1c00h ; Enter, (E0)KPEnter <69>
		dw	1b5dh, 1b7dh, 1b1dh, 1b00h ; ] } <70>
		dw	2b5ch, 2b7ch, 2b1ch, 2b00h ; \ | <71>
		dw	0e08h, 0e08h, 0e7fh, 0e00h ; BKSP <72>
		dw	4f00h, 4f00h, 7500h, 9f00h ; (E0)END <73>
		dw	4b00h, 4b00h, 7300h, 9b00h ; (E0)LEFT <74>
		dw	4700h, 4700h, 7700h, 9700h ; (E0)HOME <75>
		dw	5200h, 5200h, 9200h, 0a200h ; (E0)INS <76>
		dw	5300h, 5300h, 9300h, 0a300h ; (E0)DEL <77>
		dw	5000h, 5000h, 9100h, 0a000h ; (E0)DOWN <78>
		dw	4300h, 5c00h, 6600h, 7000h ; F9 <79>
		dw	4d00h, 4d00h, 7400h, 9d00h ; (E0)RIGHT <80>
		dw	4800h, 4800h, 8d00h, 9800h ; (E0)UP <81>
		dw	011bh, 011bh, 011bh, 0100h ; ESC <82>
		dw	8500h, 8700h, 8900h, 8b00h ; F11 <83>
		dw	4e2bh, 4e2bh, 9000h, 4e00h ; KP+ <84>
		dw	5100h, 5100h, 7600h, 0a100h ; (E0)PGDN <85>
		dw	4a2dh, 4a2dh, 8e00h, 4a00h ; KP- <86>
		dw	372ah, 372ah, 9600h, 3700h ; KP* <87>
		dw	4900h, 4900h, 8400h, 9900h ; (E0)PGUP <88>
		dw	4600h, 4600h, 4600h, 4600h ; SCRL <89>
		dw	4100h, 5a00h, 6400h, 6e00h ; F7 <90>
