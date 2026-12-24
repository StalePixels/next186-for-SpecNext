; Starts FreeDOS from the FAT32 partition of the SD card. It runs no code from the
; card before KERNEL.SYS and never writes to the card.
; You can use and copy source code and binaries under the terms of the
; GNU Public License (GPL), version 2 or newer. See www.gnu.org for more.

; The FAT32 code in fat32lba.inc is from the FreeDOS boot sector boot32lb.asm,
; based on earlier work by FreeDOS kernel hackers, modified heavily by
; Eric Auer and Jon Gentle in 7 / 2003.

%define DRIVE		0x80		; the SD card
%define READ_TRIES	3		; for each sector

; RAM. The kernel can use 00600h to 21FFFh.

%define WORKSEG		0x1FE0
%define LOADSEG		0x0060
%define FATSEG		0x2200

; bp is 7C00h, with DS = SS = WORKSEG
%define bsBytesPerSec	bp+0x0b ; bytes/sector (dw)
%define bsSecPerClust	bp+0x0d	; sectors/allocation unit (db)
%define bsResSectors	bp+0x0e	; # reserved sectors (dw)
%define bsFATs		bp+0x10	; # of fats (db)
%define nHidden		bp+0x1c	; # hidden sectors (dd)
%define xsectPerFat	bp+0x24	; Sectors/Fat (dd)
%define xrootClst	bp+0x2c	; Starting cluster of root directory (dd)
%define drive		bp+0x40	; Drive number
%define fat_sector	bp+0x44	; last accessed FAT sector (dd)
%define fat_start	bp+0x48	; first FAT sector (dd)
%define data_start	bp+0x4c	; first data sector (dd)

%define mbr_copy	0x7E00		; sector 0 (512 bytes)
%define part_table	mbr_copy+0x1BE
%define table_end	mbr_copy+0x1FE
		absolute 0x8000
loadsegoff_60:	resd	1		; LOADSEG:0
filename:	resb	11
tries_left:	resb	1

; Fields of a partition table entry
%define P_ACTIVE	0
%define P_TYPE		4
%define P_START		8
%define P_SECTORS	12

%include "fat32lba.inc"

		section	.text

boot:		cld
		mov	ax, WORKSEG
		mov	ds, ax
		mov	ss, ax
		mov	bp, 0x7C00
		lea	sp, [bp-0x20]
		sti

		mov	word [loadsegoff_60], 0
		mov	word [loadsegoff_60+2], LOADSEG
		push	ds
		pop	es
		mov	si, kernel_name
		mov	di, filename
		mov	cx, 11
		cs	rep movsb

		mov	si, msg_NoCard
		cmp	byte [cs:CardOK], 0
		je	to_fail

; Sector 0. A FAT32 boot sector in it means a card with no partition table.
; The kernel finds no drive on such a card.

		xor	ax, ax
		cwd
		call	read_7c00
		mov	si, msg_NoTable
		call	is_fat32
		je	to_fail

		mov	si, msg_NoFAT32
		cmp	word [es:0x7DFE], 0xAA55
		jne	to_fail
		mov	di, mbr_copy
		call	copy_7c00

; The kernel gives C: to the first active primary partition with a FAT type,
; or to the first one with a FAT type when none is active. It reads CONFIG.SYS
; from C:, so KERNEL.SYS has to come from there too.

		mov	cl, 1			; first round: active only
find_c:		mov	di, part_table
find_c_entry:	mov	al, [di+P_TYPE]
		call	is_dos_type
		jne	find_c_next
		mov	ax, [di+P_SECTORS]
		or	ax, [di+P_SECTORS+2]
		jz	find_c_next
		test	cl, cl
		jz	found_c
		cmp	byte [di+P_ACTIVE], 0
		jne	found_c
find_c_next:	add	di, byte 16
		cmp	di, table_end
		jb	find_c_entry
		dec	cl
		jz	find_c

; The kernel has no use for any entry. Is there a FAT32 partition with a type
; that DOS does not know?

		mov	di, part_table
find_type:	cmp	byte [di+P_TYPE], 0
		je	find_type_next
		call	read_partition
		call	is_fat32
		je	wrong_type
find_type_next:	add	di, byte 16
		cmp	di, table_end
		jb	find_type
		mov	si, msg_NoFAT32
to_fail:	jmp	fail

wrong_type:	mov	si, msg_Type1
		call	print
		mov	al, [di+P_TYPE]
		call	print_hex
		mov	si, msg_Type2
		jmp	fail

; DI is the entry of the partition that DOS will call C:.

found_c:	call	read_partition
		call	is_fat32
		jne	c_not_fat32
		mov	al, [di+P_TYPE]
		cmp	al, 0x0B
		je	c_good
		cmp	al, 0x0C
		jne	wrong_type

c_good:		push	word [di+P_START]
		push	word [di+P_START+2]
		mov	di, bp
		call	copy_7c00
		pop	word [nHidden+2]	; the partition table is right when
		pop	word [nHidden]		; the boot sector does not agree
		mov	byte [drive], DRIVE

		mov	si, msg_Loading
		call	print

		FAT32_LOAD_KERNEL

boot_success:	mov	dl, [drive]		; for Enhanced DR-DOS load
		mov	dh, 0
		mov	bl, dl			; for FreeDOS load
		jmp	far [loadsegoff_60]

;-----------------------------------------------------------------------

c_not_fat32:	mov	si, msg_NotC1
		call	print
		mov	ax, di
		sub	ax, part_table
		mov	cl, 4
		shr	ax, cl
		add	al, '1'
		call	print_char
		mov	si, msg_NotC2
		jmp	short fail

boot_error:	mov	si, msg_NoKernel
		jmp	short fail

read_failed:	mov	si, msg_ReadError

; Print the message at CS:SI and wait for a new key press. The warm reboot
; that follows starts the card again.

fail:		call	print
		mov	si, msg_Key
		call	print
flush_key:	mov	ah, 1
		int	0x16
		jz	wait_key
		xor	ah, ah
		int	0x16
		jmp	short flush_key
wait_key:	xor	ah, ah
		int	0x16

; Warm reboot. INT 19h comes here when DOS is in memory. A new kernel can not go
; in under a running one: the timer interrupt would still go to the old one.

int18:
int19:
reboot:		push	0
		pop	ds
		mov	word [0x472], 0x1234
		jmp	0xFFFF:0

;-----------------------------------------------------------------------

; Is AL a partition type that the kernel takes as FAT?
; output:	ZF set if it is

is_dos_type:	cmp	al, 0x01
		je	idt_done
		cmp	al, 0x04
		je	idt_done
		cmp	al, 0x06
		je	idt_done
		cmp	al, 0x0B
		je	idt_done
		cmp	al, 0x0C
		je	idt_done
		cmp	al, 0x0E
idt_done:	ret

;-----------------------------------------------------------------------

; Is there a FAT32 boot sector at 0:7C00h?
; input:	ES = 0
; output:	ZF set if there is
; modifies	AX

is_fat32:	cmp	word [es:0x7DFE], 0xAA55
		jne	if_done
		cmp	word [es:0x7C0B], 512	; bytes per sector
		jne	if_done
		mov	ax, [es:0x7C11]		; root entries and sectors per
		or	ax, [es:0x7C16]		; FAT are 0 with FAT32 only
		jne	if_done
		cmp	word [es:0x7C52], "FA"
		jne	if_done
		cmp	word [es:0x7C54], "T3"
if_done:	ret

;-----------------------------------------------------------------------

; Read the first sector of the partition with entry DI, or sector DX:AX,
; to 0:7C00h.
; output:	ES = 0
; modifies	AX BX DX SI

read_partition:	mov	ax, [di+P_START]
		mov	dx, [di+P_START+2]
read_7c00:	xor	bx, bx
		mov	es, bx
		mov	bh, 0x7C
		mov	byte [drive], DRIVE
		mov	word [bsBytesPerSec], 512
		jmp	readDisk

;-----------------------------------------------------------------------

; Copy the sector at 0:7C00h to DS:DI.
; output:	ES = 0
; modifies	AX CX SI DI

copy_7c00:	push	ds
		push	ds
		pop	es
		xor	ax, ax
		mov	ds, ax
		mov	si, 0x7C00
		mov	cx, 256
		rep	movsw
		mov	es, ax
		pop	ds
		ret

;-----------------------------------------------------------------------

		FAT32_CLUSTERS

;-----------------------------------------------------------------------

		FAT32_READDISK READ_TRIES

;-----------------------------------------------------------------------

; PRINT - prints string CS:SI
; modifies AX BX SI

print_next:	call	print_char
print:		cs	lodsb
		test	al, al
		jnz	print_next
		ret

; Print AL as two hex digits
; modifies AX BX CX

print_hex:	mov	cl, 4
		push	ax
		shr	al, cl
		call	print_digit
		pop	ax
		and	al, 0x0F
print_digit:	add	al, '0'
		cmp	al, '9'
		jbe	print_char
		add	al, 'A'-'9'-1

; Print the character AL
; modifies AX BX

print_char:	mov	bx, 7			; video page 0
		mov	ah, 0x0E
		int	0x10
		ret

;-----------------------------------------------------------------------

kernel_name	db "KERNEL  SYS"

msg_Loading	db 13,10,"Loading FreeDOS",13,10,0
msg_NoCard	db 13,10,"No SD card found.",0
msg_ReadError	db 13,10,"The SD card has a read error.",0
msg_NoTable	db 13,10,"This SD card has no partition table. DOS needs one.",0
msg_NoFAT32	db 13,10,"No FAT32 partition on the SD card.",0
msg_Type1	db 13,10,"The FAT32 partition has type ",0
msg_Type2	db "h. DOS needs type 0Ch or 0Bh.",0
msg_NotC1	db 13,10,"DOS takes partition ",0
msg_NotC2	db " as drive C:, and it is not FAT32.",0
msg_NoKernel	db 13,10,"No KERNEL.SYS in the root folder of the SD card.",0
msg_Key		db 13,10,"Press a key to try again.",13,10,0
