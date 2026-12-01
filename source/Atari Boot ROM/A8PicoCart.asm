/* Boot ROM for A8PicoCart
 * by Robin Edwards/Electrotrains@AtariAge
 * This file builds with WUDSN/MADS into an 8K Atari ROM
 * The 8k ROM should be converted into a C include file using:
 *  xxd -i A8PicoCart.ROM > rom.h
 */

/*
 Theory of Operation
 -------------------
 Atari sends command to mcu on cart by writing to $D5DF ($D5E0-$D5FF = SDX)
 (extra paramters for the command in $D500-$D5DE)
 Atari must be running from RAM when it sends a command, since the mcu on the cart will
 go away at that point.
 Atari polls $D500 until it reads $11. At this point it knows the mcu is back
 and it is safe to rts back to code in cartridge ROM again.
 Results of the command are in $D501-$D5DF
*/

CART_CMD_OPEN_ITEM = $0
CART_CMD_READ_CUR_DIR = $1
CART_CMD_GET_DIR_ENTRY = $2
CART_CMD_UP_DIR = $3
CART_CMD_ROOT_DIR = $4
CART_CMD_SEARCH = $5
CART_CMD_GET_LONG_NAME = $6	; the whole name of entry n ($D501 = length, $D502.. the name)
CART_CMD_ADD_DRIVE = $7		; entry n is the next disk of the drive list ($D501 = 1: list changed)
CART_CMD_REMOVE_DRIVE = $8	; the drive list's last disk goes ($D501 = 1: list changed)
CART_CMD_REMEMBER = $A		; Remember: $D500 = 1 switches it over, 0 asks; $D501 bit 0 = on, bit 1 = BASIC on,
				; bit 2 = a power-on with something to start (its name at $D502), bit 3 = printer on
CART_CMD_RESUME = $B		; start what was remembered: $D501 as OPEN_ITEM's, or 5 = X=Boot
CART_CMD_PRINTER = $C		; the cartridge's printer: $D500 = 1 switches it over, 0 leaves it; $D501 = 1 if it's on
CART_CMD_READER_CLOSE = $D	; the text reader is left (reader)
CART_CMD_BASIC = $9		; BASIC for disk images: $D500 = 1 switches it over, 0 leaves it; $D501 = 1 if it's on
CART_CMD_MOUNT_ATR_400 = $24
CART_CMD_BUS_SCAN = $30		; 400/800: the cartridge finds its bus sample point (do_bus_scan)
CART_CMD_RAM_PROBE = $31	; 400/800: the RAM probe starts ($D501 = 1; 0: not a 400/800, its line at $D502)
CART_CMD_RAM_REPORT = $32	; ... its results are at $D510-$D513; the diagnostics' RAM line comes back at $D502
CART_CMD_BANK3 = $33		; 400/800: bank 3 RAM at the next launch: $D500 = 1 switches it over; its line at $D502
CART_CMD_RESET_FLASH = $F0
CART_CMD_NO_CART = $FE		; X=Boot ($D501 = 3: the cartridge stays, in ATR mode with no drives; 0: it goes off)
CART_CMD_ACTIVATE_CART = $FF

DIR_START_ROW = 6			; the list: rows 6-21, 16 entries a page (row 5 above it is show_diag's)
DIR_END_ROW = 21
ITEMS_PER_PAGE = DIR_END_ROW-DIR_START_ROW+1
NAME_WIDTH = 34				; characters of a name in the list: columns 4-37 (MENU_NAME_WIDTH in the firmware)
ENTRY_NAME = $D502			; GET_DIR_ENTRY: the name, NAME_WIDTH characters at most and a 0 ...
ENTRY_TAG = $D526			; ... and the 3 characters left of it (MENU_MARGIN_OFFSET in the firmware)
	.if ENTRY_NAME + NAME_WIDTH + 1 > ENTRY_TAG || 4 + NAME_WIDTH > 38
	.error "the list's names: the window's room, and columns 4-37"
	.endif
HELP_ROW = 22				; the help line (inverse), and under it
SWITCH_ROW = 23				; the switch line (show_switches): the user's order, swapped 2026-11-29
SCROLL_REST = 56			; frames the highlighted name rests before it scrolls, and at its end (~1s)
SCROLL_STEP = 7				; frames per character (NTSC 8.6, PAL 7.1 characters a second)

;@com.wudsn.ide.asm.outputfileextension=.rom

;CARTCS	= $bffa                    ;Start address vector, used if CARTFG has CARTFG_START_CART bit set
;CART	= $bffc                    ;Flag, must be zero for modules
;CARTFG	= $bffd                    ;Flags or-ed together, indicating how to start the module.
;CARTAD	= $bffe                    ;Initialization address vector

CARTFG_DIAGNOSTIC_CART = $80       ;Flag value: Directly jump via CARTAD during RESET.
CARTFG_START_CART      = $04       ;Flag value: Jump via CARTAD and then via CARTCS.
CARTFG_BOOT            = $01       ;Flag value: Boot peripherals, then start the module.

COLDSV = $E477				; Coldstart (powerup) entry point
WARMSV = $E474				; Warmstart entry point
CH = $2FC				; Internal hardware value for the last key pressed
BOOT = $09
CASINI = $02
PORTB = $D301
NMIEN = $D40E
PMBASE = $D407
SDMCTL = $22F
GPRIOR = $26F
PCOLR0 = $2C0
PCOLR1 = $2C1
PCOLR2 = $2C2
PCOLR3 = $2C3
COLOR0 = $2C4
COLOR1 = $2C5
COLOR2 = $2C6
COLOR3 = $2C7
COLOR4 = $2C8
STICK0 = $278

HPosP0	equ $D000
HPosP1	equ $D001
HPosP2	equ $D002
HPosP3	equ $D003
HPosM0	equ $D004
HPosM1	equ $D005
HPosM2	equ $D006
HPosM3	equ $D007
SizeP0	equ $D008
SizeP1	equ $D009
SizeP2	equ $D00A
SizeP3	equ $D00B
SizeM	equ $D00C
GrafP0	equ $D00D
GrafP1	equ $D00E
GrafP2	equ $D00F
GrafP3	equ $D010
Trig0	equ $D010
ColPM2	equ $D014
GRACTL	equ $D01D

sm_ptr = $58				; screen memory
search_string = $600
reboot_to_selected_cart = $630		; routine copied here
reboot_to_atr400 = $640			; routine copied here
reader_move = $660			; routine copied here (ReaderMoveCode) while a text file is open
WaitCodeAddress = $680			; wait_for_cart and wait_for_cart_p (WaitCode) copied here
WFC_CMD = $6F0				; wait_for_cart's state (page 6 survives RESET)
WFC_PARAM = $6F1
WFC_HASP = $6F2				; 1: write WFC_PARAM to $D500 with each send
WFC_SEQ = $6F3				; this command's sequence number (never 0)
WFC_TRY = $6F4				; 0 = first send, then re-sends
WFC_RESENDS = $6F5			; re-sends since the menu started
scan_map = $580				; the bus timing scan's map (do_bus_scan), 40 screen codes, for show_diag
ram_map = $5C0				; the RAM probe's line (do_ram_probe), 40 screen codes, for show_diag
diag_banner = $5A8			; the cartridge's banner as it was when the menu started, 22 screen codes
bank3_line = $550			; bank 3 RAM's line (bank3_answer), 40 screen codes, for show_diag's row

PMBuffer = $800
Player0Data = $A00
Player1Data = $A80
Player2Data = $B00
Player3Data = $B80
MissileData = $980			; (double-line resolution: missiles at PMBASE + $180)

; ************************ VARIABLES ****************************
num_dir_entries = $80
dir_entry	= $81
ypos		= $82
cur_ypos	= $83
top_item	= $84
cur_item	= $85
search_text_len	= $86
search_results_mode = $87
trigger_state	= $88
stick_state	= $89
stick_timer	= $8a
trigger_pressed	= $8b
stick_input	= $8c
scroll_timer	= $8d	// the highlighted name's scrolling (scroll_tick): frames to the next step
scroll_pos	= $8e	// ... the name's first character on the line
scroll_len	= $8f	// ... 0, or the whole name's length
tmp_ptr		= $90	// word
text_out_x	= $92	// word
text_out_y	= $94	// word
text_out_ptr	= $96	// word
text_out_len	= $98
basic_on	= $99	// BASIC for disk images, as the cartridge keeps it (CART_CMD_BASIC): 1 = on
option_was	= $9a	// CONSOL's OPTION bit a frame ago (check_option): 4 = up, 0 = held
remember_on	= $9b	// Remember, as the cartridge keeps it: 1 = on (get_switches)
printer_on	= $9c	// the cartridge's printer, as the cartridge keeps it (CART_CMD_PRINTER): 1 = on
sw_ptr		= $9d	// word: row 23, the switch line (show_switches; not tmp_ptr, which the text routines use)
bank3_on	= $a0	// bank 3 RAM is switched on (key K): "48K" in the logo's top line
bank3_rem	= $a1	// at the menu's start: a 400/800 that isn't a 48K machine: bank 3's start-up step follows (bank3_remembered)
diag_on		= $9f	// the timing and diagnostic lines (key ?, show_diag): 1 = shown, 0 = hidden

; XEX loader stuff from Jon Halliday/FJC
LoaderAddress	equ $700
VER_MAJ		equ $01
VER_MIN		equ $02
FMSZPG		equ $43
Critic		equ $42
IOPtr		equ FMSZPG
FileSize	equ FMSZPG+2 ; .ds 4
ptr1		equ FMSZPG
ptr2		equ FMSZPG+2
ptr3		equ FMSZPG+4
DOSINI		equ $0C
MEMLO		equ $02E7
RunVec		equ $02E0
IniVec		equ $02E2
VCOUNT		equ $D40B
WSYNC		equ $D40A
GINTLK		equ $03FA
BASICF		equ $03F8	; XL/XE OS: 0 = BASIC on after RESET, 1 = off
CONSOL		equ $D01F	; bit 2 = 0 while OPTION is held (the menu: a tap switches BASIC over)
TRIG3		equ $D013
SDLSTL		equ $230
CIOV		equ $E456

; 400/800 ATR mode (see "400/800 ATR MODE" below and docs/atr-400-800.md)
TRAMSZ		equ $06		; OS power-up: left cartridge present flag
WARMST		equ $08
POKMSK		equ $10
STATUS		equ $30		; SIO status
CHKSUM		equ $31		; SIO checksum (the trap's copy loops sum here)
BUFRLO		equ $32		; SIO buffer pointer (word)
BFENLO		equ $34		; SIO buffer end (word): our byte count
RAMTOP		equ $6A
VIMIRQ		equ $0216	; IRQ vector: every IRQ, before the OS sorts them out
CDEVIC		equ $023A	; SIO command frame: device, command, aux1, aux2
RAMSIZ		equ $02E4
MEMTOP		equ $02E5
DDEVIC		equ $0300	; DCB: device ($31 disks, $40 printer), then DUNIT
DCOMND		equ $0302	; DCB: command
DSTATS		equ $0303	; DCB: bit 7 data to device, bit 6 data from device
DBUFLO		equ $0304
DBYTLO		equ $0308
STACKP		equ $0318	; SIO: stack pointer at entry
; tapes (CAS files; "TAPES" below)
CKEY		equ $4A		; OS rev. A/B: not 0 at power-up = boot the cassette (START was held)
CKEYXL		equ $03E9	; ... the XL/XE OS's
VVBLKI		equ $0222	; the VBI's first vector
DAUX2		equ $030B
CASFLG		equ $030F	; SIO: $FF while it reads a cassette record (never cleared on its way out)
PACTL		equ $D302	; PIA CA2 = the cassette motor ($3C off, $34 on)
SETVBV		equ $E45C
AUDC1		equ $D201
IRQEN		equ $D20E
IRQST		equ $D20E
PBCTL		equ $D303	; PIA CB2 = SIO command line
AtrStubAddress	equ $0600	; cold start only: hides the cartridge (RD5 low)

; the cartridge's CCTL window in 400/800 ATR mode: $D500-$D5E9 code (copied
; by the firmware from this ROM at $BE00; the work area in it is rewritten
; for each command, from the templates at $BD00), $D5EA-$D5FF registers;
; keep in step with AW_* in the firmware (atari_cart.c, atr_tpl.h)
AW_SAVEIRQ	equ $D5E8	; word: the OS's VIMIRQ, for every other IRQ
AW_SAVEINI	equ $D5EA	; word: the program's DOSINI, run after ours on RESET
AW_DCB		equ $D5EC	; 12 bytes: copy of DDEVIC..DAUX2 ($0300-$030B)
AW_DATA		equ $D5F8	; sector buffer port: each access moves to the next byte
AW_GO		equ $D5F9	; write: $FF a new command, 0 the write data is in;
				; read: 0 while busy, then the SIO status
AW_SHOW		equ $D5FA	; write 1: cartridge (this ROM) visible at $A000 (RD5 high); 0: hidden;
				; 2: the cartridge's BASIC image there instead. Reads: bit 1 = the
				; cartridge has that image, bit 2 = BASIC is wanted (the menu's toggle)
AW_REWIND	equ $D5FB	; write: AW_DATA back to the buffer's first byte
AW_SIG		equ $D5FC	; 'A8PC' while the firmware is in 400/800 ATR mode

;	CIO Error Codes
	.enum IOErr
AlreadyOpen	= 129
NotOpen		= 133
EOF		= 136
NAK		= 139
NoFunction	= 146
BadName		= 165
NotFound	= 170
	.ende
	
	.struct IOCBlock
ID		.byte
DevNum		.byte
Command		.byte
Status		.byte
Address		.word
Put		.word	; put byte address
Len		.word
Aux1		.byte 	
Aux2		.byte
Aux3		.byte
Aux4		.byte
Aux5		.byte
Aux6		.byte
	.ends
	
	org $0340

IOCB	dta IOCBlock [8]

;	CIO commands

	.enum IOCommand
Open	= $03
GetText	= $05
Read	= $07
PutText	= $09
Write	= $0B
Close	= $0C
Status	= $0D
	.ende
	
; ************************ CODE ****************************


        opt h-                     ;Disable Atari COM/XEX file headers

        org $a000                  ;RD5 cartridge base
        opt f+                     ;Activate fill mode

;Cartridge initalization
;Only the minimum of the OS initialization is complete, you don't want to code here normally.
init    .proc
	lda AW_SIG		; 400/800 ATR mode? (in menu mode these read 0)
	cmp #'A'
	bne x
	lda AW_SIG+1
	cmp #'8'
	bne x
	jmp atr400_init
x       rts
        .endp ; proc init
	
;Cartridge start
;RAM, graphics 0 and IOCB no for the editor (E:) are ready
start   .proc
	lda ColPM2
	cmp #1
	beq pal_cols
ntsc_cols
	mva #$6F COLOR1
	mva #$62 COLOR2
	jmp patch_boot
pal_cols
	mva #$4F COLOR1
	mva #$42 COLOR2

patch_boot	
	mva #3 BOOT ; patch reset - from mapping the atari (revised) appendix 11
	mwa #reset_routine CASINI
	
        jsr display_boot_screen
	jsr copy_wait_for_cart
	jsr copy_reboot_to_selected_cart
	jsr setup_pmg
	jsr init_joystick
	jsr do_bus_scan
	jsr do_ram_probe
	mva #0 bank3_on		; (off whenever the menu starts; the logo is drawn without the mark)

; Remember, BASIC for disk images and the printer: the cartridge keeps them
; (through RESET, and with Remember on through power-off too). Row 23, the
; switch line, is drawn once they are known (get_switches)
	lda #0
	sta option_was		; OPTION held from the start isn't a tap
	tax
	lda #CART_CMD_REMEMBER
	jsr wait_for_cart_p
	jsr get_switches
	lda $D501		; bit 4: a 400/800 that isn't a 48K machine: bank 3
	and #$10		; RAM on by itself, after K's self-test, or why not on
	sta bank3_rem		; row 5, before anything starts (bank3_remembered)

; check for trigger pressed on startup to reset flash on cartridge
check_trig
	lda Trig0
	bne @+
	jsr reset_flash_prompt
	jmp no_start		; (bank 3's start-up step too: the reset brings back its default)

; Remember, after a power-on: the cartridge has something to start (bit 2;
; it says so once, and never after its button or a crash, which is the way
; back to the menu). Its name is at $D502. RESUME then answers as OPEN_ITEM
; does for RETURN on that item, and the menu goes the same way
@	lda $D501
	and #4
	beq no_start
	mva #0 text_out_x
	mva #DIR_START_ROW text_out_y
	mwa #starting_text text_out_ptr
	mva #(.len starting_text) text_out_len
	jsr output_text
	mva #(.len starting_text) text_out_x
	mwa #$D502 text_out_ptr
	mva #(40 - .len starting_text) text_out_len	; (the rest of the row: MENU_TITLE_WIDTH in the firmware)
	jsr output_text
	jsr bank3_remembered	; (bank 3 as the start-up decides: the item starts either way)
auto_start
	lda #CART_CMD_RESUME
	jsr wait_for_cart
	lda $D501
	cmp #5			; X=Boot
	bne @+
	jmp disable_pressed
@	jmp opened

no_start
	jsr bank3_remembered
; read directory
read_current_directory
	mva #0 search_results_mode
	lda #CART_CMD_READ_CUR_DIR
	jsr wait_for_cart
check_read_dir
	lda $D501
	cmp #1	; check for error flag
	bne read_dir_ok
	jsr display_error_msg_from_cart
	jmp read_current_directory
	
read_dir_ok
	lda $D502
	sta num_dir_entries
	mva #0 top_item
	mva #0 cur_item
	
; display_directory
display_directory
	jsr show_diag		; (row 5: "[Search results]" for a search's list)
	jsr clear_screen
	
	lda num_dir_entries
	bne dir_ok
	
no_dir	jsr output_empty_dir_msg
	jsr hide_pmg_cursor
	jmp main_loop
	
dir_ok	jsr output_directory
	jsr draw_cursor
	
main_loop
	jsr wait_for_vsync
	jsr scroll_tick
	jsr check_option
	jsr GetKey
	beq check_joystick
	cmp #'?' ; the timing and diagnostic lines, shown or hidden
	bne _nq
	jsr toggle_diag
	jmp main_loop
_nq
	cmp #$1C ; cur up
	beq _up
	cmp #'-'
	bne _nup
_up	jmp up_pressed
_nup

	cmp #$1D ; cur down
	beq _down
	cmp #'='
	bne _ndown
_down	jmp down_pressed
_ndown

	cmp #'>' ; the highlighted disk image is the next drive
	beq _add
	cmp #$9D ; (INSERT: SHIFT and >)
	bne _0
_add	jmp add_drive_pressed
_0	cmp #'<' ; the last drive goes
	beq _rem
	cmp #$7D ; (CLEAR: SHIFT and <)
	bne _00
_rem	jmp remove_drive_pressed
_00
	cmp #'b'
	bne _1
	jmp back_pressed
_1

_2	cmp #$9B ; ret
	bne _3
	jmp return_pressed

_3	cmp #'x'
	bne _4
	jmp disable_pressed

_4	cmp #$1B ; esc
	bne _5
	jmp search_pressed

_5	cmp #'r' ; Remember on or off
	bne _6
	jmp remember_pressed
_6	cmp #'p' ; the cartridge's printer on or off
	bne _7
	jmp printer_pressed
_7	cmp #'k' ; bank 3 RAM (48K on a 32K 400/800) at the next launch, on or off
	bne _7p
	jmp bank3_pressed
; a page on or back, as in the text reader: '*' and '+', with CTRL too (cursor
; right and left; cursor left was a second key for "back" until now: B is)
_7p	cmp #'*'
	beq _pgf
	cmp #$1F ; cur right
	bne _8
_pgf	jmp page_fwd_pressed
_8	cmp #'+'
	beq _pgb
	cmp #$1E ; cur left
	bne _9
_pgb	jmp page_back_pressed
_9
check_joystick
	jsr read_joystick
	lda trigger_pressed
	cmp #1
	beq return_pressed
	
	lda stick_input
	and #$01
	bne up_pressed
	
	lda stick_input
	and #$02
	bne down_pressed

	lda stick_input		; left: a page back, right: a page on
	and #$04
	beq @+
	jmp page_back_pressed
@	lda stick_input
	and #$08
	beq to_main_loop
	jmp page_fwd_pressed
	
to_main_loop
	jmp main_loop

down_pressed
	lda cur_item
	clc
	adc #1
	cmp num_dir_entries
	bcs to_main_loop
; single row down
	jsr scroll_restore
	inc cur_item
; do we need to page down?
	lda cur_item
	sec
	sbc top_item
	clc	
	cmp #ITEMS_PER_PAGE
	beq page_down
	jsr draw_cursor
	jmp main_loop
page_down
	lda top_item
	clc
	adc #ITEMS_PER_PAGE
	sta top_item
	jmp display_directory

up_pressed
	lda cur_item
	cmp #0
	beq to_main_loop
; single row up
	jsr scroll_restore
	dec cur_item
; do we need to page up
	lda cur_item
	cmp top_item
	bmi page_up
	jsr draw_cursor
	jmp main_loop
page_up
	lda top_item
	sec
	sbc #ITEMS_PER_PAGE
	sta top_item
	jmp display_directory
	
return_pressed
	lda num_dir_entries
	bne return_pressed_ok	; check for empty dir
	jmp main_loop
return_pressed_ok
	ldx cur_item
	lda #CART_CMD_OPEN_ITEM
	jsr wait_for_cart_p

opened	lda $D501 ; look at return code from cart
	cmp #0
	beq directory_changed
	cmp #1
	beq file_loaded
	cmp #2
	beq xex_loaded
	cmp #3
	beq atr_loaded
	cmp #6
	beq video_loaded
	cmp #7
	beq text_loaded
	; if we get here, there was an error
	jsr display_error_msg_from_cart
	jmp read_current_directory
directory_changed
	jmp read_current_directory
file_loaded
	jmp reboot_to_selected_cart
xex_loaded
	jmp launch_xex
atr_loaded
	jmp launch_atr
; a text file (.TXT): the cartridge has its first page ready, and its other
; core serves this ROM from now until the next command
text_loaded
	jmp reader
; a video (.A8V, the video player): the cartridge has it open. ATR mode's
; reboot stub sends ACTIVATE, waits for 'A8' at $D5FC (the player's core
; serves it) and cold starts into the player
video_loaded
	jsr disable_pmg
	jsr copy_reboot_to_atr400
	jmp reboot_to_atr400

back_pressed
	lda search_results_mode
	cmp #1
	beq exit_search_results
	lda #CART_CMD_UP_DIR
	jsr wait_for_cart
exit_search_results
	jmp read_current_directory
	
; R: Remember on or off. The cartridge keeps it, in flash: on, a power-on
; starts what was last started (see auto_start), with the drive list and
; BASIC as they were. (The command uses the window: scroll_restore)
remember_pressed
	ldx #1
	lda #CART_CMD_REMEMBER
	jsr wait_for_cart_p
	jsr get_switches
	jsr scroll_restore
	jmp main_loop

; P: the cartridge's printer on or off. The cartridge keeps it (through its
; button too). On, P: prints to a file in /PRINTER on the cartridge, for a disk
; image or X=Boot started next; off, P: is the real SIO bus's.
printer_pressed
	ldx #1
	lda #CART_CMD_PRINTER
	jsr wait_for_cart_p
	mva $D501 printer_on
	jsr show_switches
	jsr scroll_restore
	jmp main_loop

; K (a developer key, not on the switch line): bank 3 RAM. On a 400/800
; with 32K (the RAM probe: do_ram_probe) the cartridge can be the RAM at
; $8000-$BFFF for what is started next, a disk image, an XEX or X=Boot, so
; the machine has 48K. The cartridge switches it over if it may, and says
; what it did, or why not, in a line for row 5, the diagnostics row ($D502;
; '?' takes the row, and gives it back). On by itself at every start of the menu (bank3_remembered) unless
; K has switched it off. Before it says ON the cartridge's RAM is tested
; from here (below): the first time anything reads what it drives.
bank3_pressed
	ldx #1
	lda #CART_CMD_BANK3
	jsr wait_for_cart_p
	jsr bank3_answer
	jsr scroll_restore
	jmp main_loop

; Bank 3 RAM at the menu's start (bank3_rem: REMEMBER's bit 4, on a 400/800
; that isn't a 48K machine): switched on as K does, after the same
; self-test, with its line on row 5 and the mark, unless K has switched it
; off; or the line saying why not ("48K: off", "48K: no, ..."), so that it
; is known that a program will get 32K. Nothing waits for it: a remembered
; item starts with bank 3 as this decided
.proc	bank3_remembered
	lda bank3_rem
	beq ok
	mva #0 bank3_rem
	ldx #3			; $D500 = 3: the start-up's
	lda #CART_CMD_BANK3
	jsr wait_for_cart_p
	jmp bank3_answer
ok	rts
	.endp

; K's answer, and the start-up's: $D501 = 2: the cartridge would switch it on,
; and is the RAM at $8000-$9FFF right now, for a self-test: the RAM probe's
; compares over bank 3 (four addresses, four patterns each,
; do_ram_probe.region), this time of the cartridge's own RAM, written and
; read back through the bus. The count goes back with the command again
; ($D500 = 2, $D510 = the compares passed): it stays on only with all 16.
; Then the line on row 5 (kept in bank3_line) and the mark
.proc	bank3_answer
	lda $D501
	cmp #2
	bne @+
	sei
	lda #0
	sta NMIEN
	ldx #2
	jsr do_ram_probe.region
	lda text_out_len
	sta $D510
	lda #$40		; the OS's VBI back on
	sta NMIEN
	cli
	ldx #2
	lda #CART_CMD_BANK3
	jsr wait_for_cart_p
@	ldy #0			; the line, as screen codes, blanks after its end:
line	lda $D502,y		; kept in bank3_line, as the directory's redraws
	beq pad			; draw the row again (show_diag)
	cmp #96
	bcs @+
	sec
	sbc #32
@	sta bank3_line,y
	iny
	cpy #40
	bne line
	beq show
pad	lda #0
@	sta bank3_line,y
	iny
	cpy #40
	bne @-
show	mva #0 text_out_x
	mva #DIR_START_ROW-1 text_out_y
	mva #40 text_out_len
	mwa #bank3_line text_out_ptr
	jsr output_text_internal
	mva $D501 bank3_on
	jmp show_bank3_mark
	.endp

; Bank 3's mark: "48K" in the gap of the logo's top line while bank 3 RAM is
; switched on (bank3_on), blank otherwise. Three characters at row
; BANK3_MARK_ROW, column BANK3_MARK_COL: the logo's art is untouched. (K's
; message, and why it was refused, is on row 5; the RAM line behind '?'.)
BANK3_MARK_ROW = 0
BANK3_MARK_COL = 17
.proc	show_bank3_mark
	mva #BANK3_MARK_COL text_out_x
	mva #BANK3_MARK_ROW text_out_y
	mva #3 text_out_len
	mwa #blank_text text_out_ptr
	lda bank3_on
	beq @+
	mwa #bank3_mark_text text_out_ptr
@	jmp output_text_internal
	.endp
bank3_mark_text
	.byte "48K"		; (double quotes: screen codes)

; X=Boot: no cartridge image and no drives (the real ones are used), but the
; cartridge stays for the printer and BASIC, as for a disk image: it answers
; 3 and starts ATR mode with no drives. (0: it goes off, as it always did:
; on a 400/800 also when the printer is switched off and there is no BASIC
; to show, as it would have nothing to do)
disable_pressed
	lda #CART_CMD_NO_CART
	jsr wait_for_cart
	lda $D501
	cmp #3
	beq boot_atr
	jmp reboot_to_selected_cart
boot_atr
	jsr disable_pmg
	jmp atr_400_ok

; the drive list (kept by the cartridge): '>' (or INSERT) makes the
; highlighted ATR or XFD the next disk (D1: to D4:, then disks 5 to 9 and 0,
; ten in all: those aren't drives, D1: gets them in turn), '<' (or CLEAR)
; removes the last one. $D501 = 1 if
; the list changed: the page is listed again, for the tags left of the names
add_drive_pressed
	lda num_dir_entries
	beq drive_same
	ldx cur_item
	lda #CART_CMD_ADD_DRIVE
	jsr wait_for_cart_p
	jmp drive_done
remove_drive_pressed
	lda #CART_CMD_REMOVE_DRIVE
	jsr wait_for_cart
drive_done
	lda $D501
	beq drive_same
	jmp display_directory
drive_same
	jsr scroll_restore	; (the command used the window: the name goes back to its start)
	jmp main_loop

; a page on: the next ITEMS_PER_PAGE entries, the highlight on the same row
; (or the list's last entry, if that page is shorter); on the last page the
; highlight goes to the last entry
page_fwd_pressed
	lda num_dir_entries
	beq pg_none
	jsr scroll_restore
	lda top_item
	clc
	adc #ITEMS_PER_PAGE
	bcs pg_last
	cmp num_dir_entries
	bcs pg_last
	sta top_item
	lda cur_item
	clc
	adc #ITEMS_PER_PAGE
	bcs pg_end
	cmp num_dir_entries
	bcc pg_set
pg_end	ldx num_dir_entries
	dex
	txa
pg_set	sta cur_item
	jmp display_directory
pg_last	ldx num_dir_entries
	dex
	stx cur_item
pg_same	jsr draw_cursor
pg_none	jmp main_loop
; a page back, the highlight on the same row; on the first page the highlight
; goes to the first entry
page_back_pressed
	lda num_dir_entries
	beq pg_none
	jsr scroll_restore
	lda top_item
	beq pg_first
	sec
	sbc #ITEMS_PER_PAGE
	sta top_item
	lda cur_item
	sec
	sbc #ITEMS_PER_PAGE
	jmp pg_set
pg_first
	sta cur_item		; (0)
	beq pg_same		; (always)

launch_xex
	jsr disable_pmg
	jsr copy_XEX_loader
	jmp LoadBinaryFile
	
launch_atr
	jsr disable_pmg
	; every machine, XL/XE too: the cartridge traps the ROM OS's own SIO
	; (no replacement OS in the RAM under the ROM, which programs may use)
launch_atr_400
	lda #CART_CMD_MOUNT_ATR_400
	jsr wait_for_cart
	lda $D501
	beq atr_400_ok
	jsr setup_pmg
	jsr display_error_msg_from_cart
	jmp read_current_directory
atr_400_ok
	jsr copy_reboot_to_atr400
	jmp reboot_to_atr400
		
search_pressed
	jsr output_search_box
	jsr get_search_string
	lda search_text_len
	cmp #0
	bne search
	jmp display_directory
search
	; copy search_text_len bytes from search_text to $D5xx
	ldy #0
@	lda search_string,y
	sta $D500,y
	iny
	tya
	cmp search_text_len
	bcc @-
	; null terminate
	lda #0
	sta $D500,y
		
	jsr clear_screen
	jsr output_searching_msg
		
	lda #CART_CMD_SEARCH
	jsr wait_for_cart
	mva #1 search_results_mode
	jmp check_read_dir
        .endp ; proc start


; ************************ SUBROUTINES ****************************
.proc init_joystick
	mva #$01 trigger_state
	mva #$0F stick_state
	mva #0 stick_timer
	rts
	.endp

.proc read_joystick
	mva #0 trigger_pressed
	mva #0 stick_input
	
	lda stick_timer
	beq @+
	dec stick_timer

@	
	lda Trig0
	cmp trigger_state
	bne trigger_change	; trigger change

	lda STICK0
	and #$0F
	cmp stick_state
	bne stick_change	; stick change
	ldy stick_timer
	beq stick_change
	rts
stick_change
	sta stick_state
	EOR #$0F
	sta stick_input
	ldy #8
	sty stick_timer
	rts
trigger_change			; trigger has either gone up or down
	sta trigger_state
	cmp #0
	bne done
	mva #1 trigger_pressed
done
	rts
	.endp

; BASIC for disk images is a switch the cartridge keeps (off at power-on),
; and a tap of OPTION switches it over: OPTION newly held, once a frame from
; the main loop. (Not OPTION held through the start: an XL OS acts on that
; itself.) The command uses the window, so the highlighted name starts again.
.proc	check_option
	lda CONSOL
optkey	and #4			; 0 while OPTION is held
	cmp option_was
	sta option_was
	bcs done		; as it was, or let go
	ldx #1
	lda #CART_CMD_BASIC
	jsr wait_for_cart_p
	mva $D501 basic_on
	jsr show_switches
	jmp scroll_restore
done	rts
	.endp

; Row 23 (SWITCH_ROW), the switch line: the three switches the cartridge keeps, each
; beside its key, and each one's word in inverse while it is on: BASIC
; (a tap of OPTION, check_option), PRINTER (key P) and REMEMBER (key R).
; Drawn when the menu has asked the cartridge (get_switches) and again at
; each change, not every frame; with its own pointer, so it can be called
; whatever the text routines are doing with theirs.
.proc	show_switches
	clc
	lda sm_ptr
	adc #<[SWITCH_ROW*40]
	sta sw_ptr
	lda sm_ptr+1
	adc #>[SWITCH_ROW*40]
	sta sw_ptr+1
	ldy #39
@	lda switch_text,y
	sta (sw_ptr),y
	dey
	bpl @-
	lda basic_on
	ldy #SW_BASIC+4
	ldx #5
	jsr mark
	lda printer_on
	ldy #SW_PRINTER+6
	ldx #7
	jsr mark
	lda remember_on
	ldy #SW_REMEMBER+7
	ldx #8
; A = 1: the X characters that end at column Y in inverse
mark	lsr
	bcc done
@	lda (sw_ptr),y
	ora #$80
	sta (sw_ptr),y
	dey
	dex
	bne @-
done	rts
	.endp

SW_BASIC = 8			; the words' first columns on the switch line
SW_PRINTER = 18
SW_REMEMBER = 30
; (double quotes: screen codes)
switch_text
	.byte " Option=BASIC   P=PRINTER   R=REMEMBER  "
	.if * - switch_text <> 40
	.error "the switch line is 40 characters"
	.endif

; CART_CMD_REMEMBER's answer ($D501): bit 0 Remember, bit 1 BASIC, bit 3 the
; printer; and the switch line shows them
.proc	get_switches
	lda $D501
	and #1
	sta remember_on
	lda $D501
	lsr
	and #1
	sta basic_on
	lda $D501
	and #8
	seq
	lda #1
	sta printer_on
	jmp show_switches
	.endp

.proc wait_for_vsync		; (the menu's main loop, once a frame)
	lda VCount
	rne
	lda VCount
	req
	rts
	.endp

.proc   get_search_string
	mva #0 search_text_len
	jmp output
loop
	jsr GetKey
	beq loop
	cmp #$1B ; esc
	beq cancel
	cmp #$7E; del
	beq delete
	cmp #$9B ; ret
	beq done
	ldy search_text_len
	cpy #14
	beq loop
	jmp newchar
delete	
	lda search_text_len
	beq loop
	; erase character
	clc
	adc #16
	sta text_out_x
	mwa #cursor_text text_out_ptr
	mva #1 text_out_len
	jsr output_text
	
	dec search_text_len
	jmp output
newchar		
	ldy search_text_len
	sta search_string,y
	inc search_text_len
output	
	mva #16 text_out_x
	mva #9 text_out_y
	mwa #search_string text_out_ptr
	mva search_text_len text_out_len
	jsr output_text
	; draw cursor
	lda text_out_x
	clc
	adc text_out_len
	sta text_out_x
	mwa #cursor_text text_out_ptr
	mva #1 text_out_len
	jsr output_text_inverted
	
	jmp loop
cancel	mva #0 search_text_len
done	rts
	.endp
.proc	reset_routine
	mva #3 BOOT
	lda #CART_CMD_ROOT_DIR ; tell the mcu we've done a reset
	jsr wait_for_cart
	rts
	.endp

.proc	display_error_msg_from_cart
	jsr hide_pmg_cursor
	mva #1 text_out_x
	mva #8 text_out_y
	mwa #error_text1 text_out_ptr
	mva #(.len error_text1) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #error_text2 text_out_ptr
	mva #(.len error_text2) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #error_text3 text_out_ptr
	mva #(.len error_text3) text_out_len
	jsr output_text_internal
	; display the actual errro
	mva #8 text_out_x
	mva #9 text_out_y
	mwa #$D502 text_out_ptr
	mva #30 text_out_len
	jsr output_text
	jsr wait_key
	rts
	.endp
	
.proc	reset_flash_prompt
	jsr hide_pmg_cursor
	mva #1 text_out_x
	mva #8 text_out_y
	mwa #reset_flash_text1 text_out_ptr
	mva #(.len reset_flash_text1) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #reset_flash_text2 text_out_ptr
	mva #(.len reset_flash_text2) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #reset_flash_text3 text_out_ptr
	mva #(.len reset_flash_text3) text_out_len
	jsr output_text_internal
@	jsr GetKey
	beq @-
	cmp #'r'
	beq reset
	rts

reset	lda #CART_CMD_RESET_FLASH
	jsr wait_for_cart
	ldx #0			; the switches as the reset left them (all off but
	lda #CART_CMD_REMEMBER	; the printer), on the switch line
	jsr wait_for_cart_p
	jmp get_switches
	.endp
	
.proc	output_directory
	mva top_item dir_entry
	mva #DIR_START_ROW ypos
next_entry
	ldy ypos
	dey
	tya
	cmp #DIR_END_ROW
	beq end_of_page
	lda dir_entry
	cmp num_dir_entries
	beq end_of_page
	tax
	jsr output_entry
	inc ypos
	inc dir_entry
	jmp next_entry
end_of_page
	rts
	.endp

; one line of the list: entry X on row ypos. The cartridge gives the name in
; 34 characters at $D502 (longer names shortened in the middle, so that the
; extension shows) and, at $D526, what goes left of it: "DIR" for a folder,
; "D1:"-"D4:", " 5:"-" 9:" or " 0:" for a disk image in the drive list, or
; nothing
.proc	output_entry
	lda #CART_CMD_GET_DIR_ENTRY ; request from mcu (the entry number goes to $D500)
	jsr wait_for_cart_p
	mva ypos text_out_y
	mva #4 text_out_x
	mwa #ENTRY_NAME text_out_ptr
	mva #NAME_WIDTH text_out_len
	jsr output_text
	mva #0 text_out_x
	mva #3 text_out_len
	mwa #ENTRY_TAG text_out_ptr
	jmp output_text_inverted
	.endp

/*
 The highlighted name, if it's longer than the line: after about a second
 the whole name is fetched (CART_CMD_GET_LONG_NAME: its length in $D501, the
 name at $D502, where it stays: the 6502 keeps no copy) and the line scrolls
 through it, a character every SCROLL_STEP frames; it rests at the end, then
 the line goes back to its short form and it all starts again. Once a frame,
 from the main loop. Any other command uses the window, so whatever sends
 one ends in draw_cursor or scroll_restore, which start this again.
 scroll_len: 0 = not fetched yet, up to NAME_WIDTH = nothing to scroll,
 more = scrolling, scroll_pos the first character on the line.
*/
.proc	scroll_tick
	lda num_dir_entries
	beq done
	lda scroll_len
	beq count
	cmp #NAME_WIDTH+1
	bcc done		; the whole name is on the line
count	dec scroll_timer
	bne done
	lda scroll_len
	bne step
	ldx cur_item		; still for a second: get the whole name
	lda #CART_CMD_GET_LONG_NAME
	jsr wait_for_cart_p
	lda $D501
	cmp #NAME_WIDTH+1
	bcs @+
	lda #1			; (also if the cartridge couldn't get it: don't ask again)
@	sta scroll_len
	lda #SCROLL_STEP
	sta scroll_timer
done	rts
step	inc scroll_pos
	lda scroll_pos
	clc
	adc #NAME_WIDTH
	cmp scroll_len
	beq last
	bcs scroll_restore.redraw	; rested at the end: the short form again
	lda #SCROLL_STEP
	bne draw		; (always)
last	lda #SCROLL_REST	; the end of the name is on the line
draw	sta scroll_timer
	lda scroll_pos
	clc
	adc #<$D502		; (no carry: the name ends by $D5DB)
	sta text_out_ptr
	mva #>$D502 text_out_ptr+1
	mva cur_ypos text_out_y
	mva #4 text_out_x
	mva #NAME_WIDTH text_out_len
	jmp output_text
	.endp

; before the highlight moves, or after another command: the highlighted line
; back to its short form, if it was scrolled, and the wait starts again
.proc	scroll_restore
	lda scroll_pos
	beq reset
redraw	mva cur_ypos ypos
	ldx cur_item
	jsr output_entry
reset	lda #0
	sta scroll_len
	sta scroll_pos
	mva #SCROLL_REST scroll_timer
	rts
	.endp

; ************************ THE TEXT READER ****************************
/*
 RETURN or fire on a .TXT file: OPEN_ITEM answers 7. The cartridge does the
 work: it keeps the page, 24 rows of 40 screen codes, at READER_PAGE in this
 ROM as it serves it (the firmware's copy; here there is only 'TXT1', by
 which the firmware knows that this ROM has a reader), and changes it after
 ANTIC's last screen fetch of a frame. Here the screen is pointed at the
 page, and then only the keys are read: - and = (with or without CTRL: the
 Atari's cursor up and down) or the stick up and down move one line; + and
 * (with or without CTRL: cursor left and right) or the stick left and
 right move a page back and on; ESC or fire leave.
 The screen: the address in the OS's display list (GRAPHICS 0: three
 blank-line instructions, then $42 and the screen's address, bytes 4 and 5)
 is changed to the page, in the vertical blank; the list itself stays the
 OS's, in RAM, and so does the menu's screen, which is back as it was when
 the address is put back (SAVMSC, sm_ptr).
 A move is one write, of the lines to go down (1, or $FF: one up; a page
 is READER_LINES of them, or as many up), to
 $D5E0, made from RAM (ReaderMoveCode, copied to page 6): the 6502 is in
 RAM and on the stack for the next cycles, so the cartridge has time for
 its work after the write before it must answer again (as the video
 player's writes; on a 400/800 it samples each cycle a fixed delay after
 the last one's end).
 Leaving is a command like any other (READER_CLOSE, through wait_for_cart
 in RAM): the cartridge's first core takes over again while the menu waits.
*/
READER_PAGE = $B400
READER_LINES = 23			; a page: the rows of text on the screen

.proc	reader
	jsr hide_pmg_cursor
	ldy #.len[ReaderMoveCode]
@	lda ReaderMoveCode-1,y
	sta reader_move-1,y
	dey
	bne @-
	jsr wait_for_vsync
	lda #<READER_PAGE
	ldx #>READER_PAGE
	jsr set_screen
loop	jsr wait_for_vsync
	jsr GetKey
	beq stick
	cmp #$1B ; esc
	beq leave
	cmp #$1C ; cur up
	beq up
	cmp #'-'
	beq up
	cmp #$1D ; cur down
	beq down
	cmp #'='
	beq down
	cmp #$1F ; cur right: a page on
	beq pgdn
	cmp #'*'
	beq pgdn
	cmp #$1E ; cur left: a page back
	beq pgup
	cmp #'+'
	beq pgup
stick	jsr read_joystick
	lda trigger_pressed
	bne leave
	lda stick_input		; bit 0 up, 1 down, 2 left, 3 right
	lsr
	bcs up
	lsr
	bcs down
	lsr
	bcs pgup
	lsr
	bcc loop
pgdn	lda #READER_LINES
	.byte $2C		; (bit abs: skips the next instruction)
pgup	lda #[256-READER_LINES]
	.byte $2C
down	lda #1
	.byte $2C
up	lda #$FF
	jsr reader_move
	jmp loop
leave	jsr wait_for_vsync
	lda sm_ptr
	ldx sm_ptr+1
	jsr set_screen
	lda #CART_CMD_READER_CLOSE
	jsr wait_for_cart
	jsr scroll_restore	; (the commands used the window: the name starts again)
	jsr draw_pmg_cursor
	jmp start.main_loop
; the screen's address in the display list: A low, X high
set_screen
	ldy SDLSTL
	sty tmp_ptr
	ldy SDLSTL+1
	sty tmp_ptr+1
	ldy #4
	sta (tmp_ptr),y
	iny
	txa
	sta (tmp_ptr),y
	rts
	.endp

; position independent: copied to RAM (reader_move)
.proc	ReaderMoveCode
	sta $D5E0
	rts
	.endp

; clear screen
clear_screen .proc
	mwa sm_ptr tmp_ptr
	ldy #DIR_START_ROW
@	dey
	bmi yend
	adw tmp_ptr #40
	jmp @-
yend
	ldx #ITEMS_PER_PAGE	; number of lines to clear
yloop	lda #0
	ldy #39
xloop	sta (tmp_ptr),y
	dey
	bpl xloop
	adw tmp_ptr #40
	dex
	bne yloop
	rts
	.endp

.proc 	draw_cursor
	lda cur_item
	sec
	sbc top_item
	clc
	adc #DIR_START_ROW
	sta cur_ypos
	jsr scroll_restore.reset	; a new line is highlighted
	jsr draw_pmg_cursor
	rts
	.endp

;	Scan keyboard (returns N = 1 for no key pressed, else ASCII in A)
.proc	GetKey
	ldx CH
	cpx #$FF
	beq NoKey
	mva #$FF CH		; set last key pressed to none
	lda scancodes,x
	cmp #$FF
NoKey
	rts
	.endp
	
.proc	setup_pmg 
	mva #>PMBuffer PMBASE	
	mva #$2E SDMCTL
	
	mva #$3 SizeP0
	mva #$48 PCOLR0
	mva #$40 HPosP0
	
	mva #$3 SizeP1
	mva #$48 PCOLR1
	mva #$60 HPosP1
	
	mva #$3 SizeP2
	mva #$48 PCOLR2
	mva #$80 HPosP2
	
	mva #$3 SizeP3
	mva #$48 PCOLR3
	mva #$A0 HPosP3

	mva #$3 SizeM		; missile 0, quad width, in player 0's colour: the bar's
	mva #$C0 HPosM0		; last two columns (36-37), after the players' 4-35
	
	mva #$1 GPRIOR
	rts
	.endp

.proc	disable_pmg
	mva #34 SDMCTL
	lda #0
	sta GRACTL
	ldy #$0c
@
	sta $D000,y
	dey
	bpl @-
	
	mva #$0 PCOLR0
	mva #$0 PCOLR1
	mva #$0 PCOLR2
	mva #$0 PCOLR3
	
	lda:cmp:req 20	; wait vbl
	rts
	.endp
	
.proc	hide_pmg_cursor
	lda:cmp:req 20	; wait vbl
	mva #$0 GRACTL
	rts
	.endp
	
.proc	draw_pmg_cursor
	lda:cmp:req 20	; wait vbl
	mva #$3 GRACTL
	lda #0 ; clear pmg memory
	ldy #127
@	sta Player0Data,y
	sta Player1Data,y
	sta Player2Data,y
	sta Player3Data,y
	sta MissileData,y
	dey
	bpl @-

	lda #$C ; offset row 0
	ldy cur_ypos
	clc
@	adc #4	; skip character lines
	dey
	bpl @-
	tay
	
	ldx #3
@	lda #$FF ; draw
	sta Player0Data,y
	sta Player1Data,y
	sta Player2Data,y
	sta Player3Data,y
	lda #$03 ; (missile 0 only)
	sta MissileData,y
	iny
	dex
	bpl @-
	rts
	.endp

.proc	display_boot_screen
	mva #0 text_out_x
	mva #0 text_out_y
	mwa #menu_text1 text_out_ptr
	mva #(.len menu_text1) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #menu_text2 text_out_ptr
	mva #(.len menu_text2) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #menu_text3 text_out_ptr
	mva #(.len menu_text3) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #menu_text4 text_out_ptr
	mva #(.len menu_text4) text_out_len
	jsr output_text_internal
	inc text_out_y
	mva #22 text_out_x
	mwa #credit_text text_out_ptr
	mva #(.len credit_text) text_out_len
	jsr output_text_internal
	ldx #21			; the cartridge's banner as it is now: the bus measurement
@	lda diag_text,x		; at power-on, the command log after RESET (it changes
	sta diag_banner,x	; with every command)
	dex
	bpl @-
	lda #0			; bank 3 RAM has said nothing yet
	ldx #39
@	sta bank3_line,x
	dex
	bpl @-
	mva #0 diag_on		; the menu starts quiet: row 4's left part is the name,
	sta search_results_mode	; row 5 is blank (no search yet: page 0 may be a program's after RESET)
	jsr show_diag
	mva #0 text_out_x
	mva #HELP_ROW text_out_y
	mwa #menu_text_bottom text_out_ptr
	mva #(.len menu_text_bottom) text_out_len
	jsr output_text_inverted
	rts
	.endp

.proc	output_empty_dir_msg
	mva #6 text_out_x
	mva #DIR_START_ROW+1 text_out_y
	mwa #empty_dir_text text_out_ptr
	mva #(.len empty_dir_text) text_out_len
	jsr output_text
	rts
	.endp

.proc	output_searching_msg
	mva #12 text_out_x
	mva #9 text_out_y
	mwa #searching_text text_out_ptr
	mva #(.len searching_text) text_out_len
	jsr output_text
	rts
	.endp

.proc	output_search_box
	jsr hide_pmg_cursor
	mva #8 text_out_x
	mva #8 text_out_y
	mwa #search_text1 text_out_ptr
	mva #(.len search_text1) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #search_text2 text_out_ptr
	mva #(.len search_text2) text_out_len
	jsr output_text_internal
	inc text_out_y
	mwa #search_text3 text_out_ptr
	mva #(.len search_text3) text_out_len
	jsr output_text_internal
	rts
	.endp

	
.proc	wait_key
	mva #$FF CH		; set last key pressed to none
@	ldx CH
	cpx #$FF
	beq @-
	mva #$FF CH
	rts
	.endp

; output text in text_out_ptr at (cur_x, cur_y)
.proc	output_text_internal
	mwa sm_ptr tmp_ptr
; add the cursor y offset
	ldy text_out_y
yloop	dey
	bmi yend
	adw tmp_ptr #40
	jmp yloop
yend	adw text_out_x tmp_ptr tmp_ptr ; add the cursor x offset
; text output loop
	ldy #0
nextchar ; text output loop
	lda (text_out_ptr),y
	sta (tmp_ptr),y
	iny
	cpy text_out_len
	bne nextchar
endoftext	
	rts
	.endp

; output text in text_out_ptr at (cur_x, cur_y)
.proc	output_text
	lda text_out_len
	bne ok
	rts
ok	mwa sm_ptr tmp_ptr
; add the cursor y offset
	ldy text_out_y
yloop	dey
	bmi yend
	adw tmp_ptr #40
	jmp yloop
yend	adw text_out_x tmp_ptr tmp_ptr ; add the cursor x offset
; text output loop
	ldy #0
nextchar ; text output loop
	lda (text_out_ptr),y
	beq endoftext ; end of line?
	cmp #96; convert ascii->internal
	bcs lower
	sec
	sbc #32
lower	sta (tmp_ptr),y
	iny
	cpy text_out_len
	bne nextchar
endoftext	
	rts
	.endp

; output text in text_out_ptr at (cur_x, cur_y)
output_text_inverted .proc 
	mwa sm_ptr tmp_ptr
; add the cursor y offset
	ldy text_out_y
yloop	dey
	bmi yend
	adw tmp_ptr #40
	jmp yloop
yend	adw text_out_x tmp_ptr tmp_ptr ; add the cursor x offset
; text output loop
	ldy #0
nextchar ; text output loop
	lda (text_out_ptr),y
	beq endoftext ; end of line?
	cmp #96; convert ascii->internal
	bcs lower
	sec
	sbc #32
lower	ora #$80
	sta (tmp_ptr),y
	iny
	cpy text_out_len
	bne nextchar
endoftext	
	rts
	.endp

/*
 Bus timing scan: on a 400/800 the cartridge times each bus cycle from pin S
 (RASTIME) and samples the bus a set delay later. Here it finds the best
 delay on this machine: while it steps the delay, ScanLoop (in RAM, with
 IRQs and NMIs off) reads a pattern from $D5A0-$D5AF and from $BF00-$BF0F
 and writes each byte back ($D5B0+i, $D5C0+i), so the cartridge sees what
 the 6502 got. It stops when $D5D0 reads $A5, and the cartridge's map of the
 scan ($D560, 40 characters) is kept in scan_map, as screen codes, for row 5
 (show_diag: the menu's later commands use the window). On an XL/XE it ends
 at once.
*/
.proc	do_bus_scan
	ldy #.len[ScanLoopCode]
@	lda ScanLoopCode-1,y
	sta search_string-1,y	; (free until a search)
	dey
	bne @-
	lda #CART_CMD_BUS_SCAN
	jsr wait_for_cart
	sei
	lda #0
	sta NMIEN
	jsr search_string	; ScanLoopCode, until the cartridge says done
	lda #$40		; the OS's VBI back on
	sta NMIEN
	cli
	ldy #39
@	lda $D560,y
	beq keep		; (0: blank)
	cmp #96			; ASCII to screen codes, as output_text
	bcs keep
	sec
	sbc #32
keep	sta scan_map,y
	dey
	bpl @-
	jmp show_diag
	.endp

/*
 The timing and diagnostic lines: the cartridge's banner (the bus measurement
 or the command log: it writes the 22 characters of diag_text in this ROM;
 diag_banner is what was there when the menu started) on row 4, left of the
 credit, and the bus timing scan's map on row 5, the row between the title
 and the list (row 23 is the switch line). They are hidden
 until '?' is pressed, and '?' hides them again; hidden, row 4 has the
 fork's name and "M.Grimm 2026" (menu_text5) and row 5 is blank, or has
 bank 3 RAM's line (bank3_line: what the start-up's step or K said; blank
 on a 48K machine and an XL/XE), or for a
 search's list it says "[Search results]" in inverse (the list has no header
 line of its own: display_directory calls this for row 5). The menu
 starts with them hidden (display_boot_screen), after RESET too.
*/
.proc	toggle_diag
	ldx diag_on		; 0 hidden, 1 the banner and the scan's map, 2 the
	inx			; banner and the RAM probe's line
	cpx #3
	bcc @+
	ldx #0
@	stx diag_on
	jmp show_diag
	.endp

.proc	show_diag
	mva #0 text_out_x
	mva #4 text_out_y
	mva #22 text_out_len
	lda diag_on
	bne shown
	mwa #menu_text5 text_out_ptr
	jsr output_text_internal
	mwa #bank3_line text_out_ptr	; (blank, unless bank 3 RAM has said something)
	lda search_results_mode
	beq @+
	mwa #blank_text text_out_ptr
@	jsr row5
	lda search_results_mode
	beq done
	mva #12 text_out_x	; (16 characters, in the middle)
	mwa #search_results_text text_out_ptr
	mva #(.len search_results_text) text_out_len
	jmp output_text_inverted
shown	mwa #diag_banner text_out_ptr
	jsr output_text_internal
	mwa #scan_map text_out_ptr
	lda diag_on
	cmp #2
	bne row5
	mwa #ram_map text_out_ptr
row5	mva #0 text_out_x
	mva #DIR_START_ROW-1 text_out_y
	mva #40 text_out_len
	jmp output_text_internal
done	rts
	.endp

/*
 The RAM probe (400/800; docs/superpowers/specs/2026-11-29-bank3-design.md):
 what RAM is at $4000-$5FFF, $6000-$7FFF (bank 2's halves) and $8000-$9BFF
 (bank 3: RD4 is low here, so a RAM card in the third slot answers), for the
 cartridge to know whether it may be bank 3's RAM itself (only on a 32K
 machine). At four addresses of each: the byte is read and kept, four
 patterns are written and compared, the byte is put back; IRQs and NMIs are
 off meanwhile. The addresses are below the OS's display list and screen
 (the top 1K of RAM), and their high bytes are none of the patterns: an
 address nothing answers reads as the last byte on the bus, its own high
 byte. The cartridge watches the bank 3 cycles go by (it drives none) and
 gets the compares passed per region (0-16) at $D510-$D512, the OS's
 RAMSIZ at $D513, the addresses per region that read as open bus (0-4) at
 $D514-$D516, and at $D517 bank 3's compares passed with RD4 held high; its line for the diagnostics ($D502, 40 characters) is
 kept in ram_map as screen codes ('?' twice shows it on row 5). On an XL/XE
 there is no probe, only the line. The patterns and their order are the
 firmware's too (bank3.h).
*/
.proc	do_ram_probe
	lda #CART_CMD_RAM_PROBE
	jsr wait_for_cart
	lda $D501
	beq text
	sei
	lda #0
	sta NMIEN
	ldx #2
@	jsr region
	lda text_out_len
	sta $D510,x		; compares passed
	lda text_out_ptr
	sta $D514,x		; addresses that read as open bus
	dex
	bpl @-
; Bank 3 again with RD4 held high by the cartridge (a write of 1 to $D51E;
; it drives nothing else, and doesn't log this pass): a machine that
; switches its RAM at $8000-$9FFF off for RD4 now passes no compare, which
; is what lets a cartridge answer there at all. In the vertical blank, as a
; 48K machine's screen and display list are in that RAM (lines 248-252)
@	lda VCOUNT
	cmp #124
	bne @-
	lda #1
	sta $D51E
	ldx #2
	jsr region
	lda #0
	sta $D51E
	lda text_out_len
	sta $D517
; ... and the same writes at $A000-$BFFF, where this ROM is (RD5 is high, as
; always in the menu): they change nothing, and the cartridge, which doesn't
; drive a write while the probe runs, logs them as it would latch them
	ldx #3
	jsr region
	lda RAMSIZ
	sta $D513
	lda #$40		; the OS's VBI back on
	sta NMIEN
	cli
	lda #CART_CMD_RAM_REPORT
	jsr wait_for_cart
text	ldy #39
@	lda $D502,y
	beq keep		; (0: blank)
	cmp #96			; ASCII to screen codes, as output_text
	bcs keep
	sec
	sbc #32
keep	sta ram_map,y
	dey
	bpl @-
	rts

; region X (kept): text_out_len = the compares passed at its four addresses,
; text_out_ptr = how many of them read as their own high byte at first
; (nothing answers: the last byte on the bus). Each STA (zp),Y also reads
; the address, in the cycle before its write (the firmware's log expects
; that: bank3.h)
region	stx text_out_x		; (the text routines' variables are free here)
	lda #0
	sta text_out_len
	sta text_out_ptr
	ldy #3
addr	sty text_out_y
	lda probe_lo,y
	sta tmp_ptr
	lda probe_hi,y
	ora probe_base,x
	sta tmp_ptr+1
	ldy #0
	lda (tmp_ptr),y
	pha
	cmp tmp_ptr+1
	bne @+
	inc text_out_ptr
@	ldx #3
pat	lda probe_pat,x
	sta (tmp_ptr),y
	cmp (tmp_ptr),y
	bne @+
	inc text_out_len
@	dex
	bpl pat
	pla
	sta (tmp_ptr),y
	ldx text_out_x
	ldy text_out_y
	dey
	bpl addr
	rts
probe_base
	.byte $40, $60, $80, $A0
probe_lo
	.byte $00, $A5, $5A, $FF
probe_hi
	.byte $00, $0A, $13, $1B
probe_pat
	.byte $55, $AA, $0F, $F0	; (written from the last to the first)
	.endp

; position independent: copied to RAM
.proc	ScanLoopCode
scan	ldx #15
loop	lda $D5A0,x
	sta $D5B0,x
	lda $BF00,x
	sta $D5C0,x
	dex
	bpl loop
	lda $D5D0
	cmp #$A5
	bne scan
	rts
	.endp

.proc	copy_wait_for_cart
	ldy #[EndWaitCode-WaitCode]
@
	lda WaitCodeStart-1,y
	sta WaitCodeAddress-1,y
	dey
	bne @-
	; carry on from the cartridge's last sequence number, so a command after
	; a RESET (or a cold start with the cart still powered) is never taken
	; for a re-send of an old one
	lda $D5DD
	sta WFC_SEQ
	mva #0 WFC_RESENDS
	rts
	.endp

/*
 The command handshake, run from RAM (the cartridge stops answering while it
 works on a command). wait_for_cart: A = command. wait_for_cart_p: A =
 command, X = its parameter, written to $D500 with each send.
 Each command gets a sequence number in $D5DE ($D5DC = the re-send count);
 the cartridge echoes the last one it ran in $D5DD and doesn't run a re-sent
 one twice. If $D500 = $11 with the echo doesn't come within ~0.5s, the
 command is sent again: a missed $D5DF write no longer hangs the menu.
*/
WaitCodeStart
	opt f-
	org WaitCodeAddress
	opt f+
WaitCode
wait_for_cart
	ldy #0
	beq wfc_go		; (always)
wait_for_cart_p
	ldy #1
wfc_go	sta WFC_CMD
	stx WFC_PARAM
	sty WFC_HASP
	mva #0 WFC_TRY
	inc WFC_SEQ
	bne wfc_send
	inc WFC_SEQ		; 0 means "no sequence number"
wfc_send
	lda WFC_HASP
	beq @+
	lda WFC_PARAM
	sta $D500
@	lda WFC_TRY
	sta $D5DC
	lda WFC_SEQ
	sta $D5DE
	lda WFC_CMD
	sta $D5DF		; send cmd to the cart
	ldx #0
	ldy #0			; 65536 polls, ~0.5s
wfc_poll
	lda $D500
	cmp #$11		; wait for the cart to signal it's back
	bne wfc_next
	lda $D5DD
	cmp WFC_SEQ		; ... having run this command
	beq wfc_done
wfc_next
	dey
	bne wfc_poll
	dex
	bne wfc_poll
	inc WFC_TRY
	inc WFC_RESENDS
	jmp wfc_send
wfc_done
	rts
EndWaitCode
	opt f-
	org WaitCodeStart + [EndWaitCode-WaitCode]
	opt f+

.proc	copy_reboot_to_selected_cart
	ldy #.len[RebootToSelectedCartCode]
@
	lda RebootToSelectedCartCode-1,y
	sta reboot_to_selected_cart-1,y
	dey
	bne @-
	rts
	.endp
	
.proc RebootToSelectedCartCode
	sei				; prevent GINTLK check in deferred vbi
	lda #CART_CMD_ACTIVATE_CART	; tell the cart we're ready for it switch ROM
	sta $D5DF
	jmp COLDSV
	.endp

.proc	copy_reboot_to_atr400
	ldy #.len[RebootToAtr400Code]
@
	lda RebootToAtr400Code-1,y
	sta reboot_to_atr400-1,y
	dey
	bne @-
	rts
	.endp

; 400/800 ATR mode: the cartridge switches to it (its second core serves the
; bus from then on), shown by the window signature; then cold start, so the
; OS finds the cartridge and calls init (atr400_init)
.proc RebootToAtr400Code
	sei
	lda #CART_CMD_ACTIVATE_CART
	sta $D5DF
@	lda AW_SIG
	cmp #'A'
	bne @-
	lda AW_SIG+1
	cmp #'8'
	bne @-
	jmp COLDSV
	.endp

; ************************ XEX LOADER ****************************

.proc copy_XEX_loader
	mwa #LoaderCodeStart ptr1
	mwa #LoaderAddress ptr2
	mwa #[EndLoaderCode-LoaderCode] ptr3
	jmp UMove
	.endp
	
; Move bytes from ptr1 to ptr2, length ptr3
.proc UMove
	lda ptr3
	eor #$FF
	adc #1
	sta ptr3
	lda ptr3+1
	eor #$FF
	adc #0
	sta ptr3+1
	
	ldy #0
Loop
	lda (ptr1),y
	sta (ptr2),y
	iny
	bne @+
	inc ptr1+1
	inc ptr2+1
@
	inc ptr3
	bne Loop
	inc ptr3+1
	bne Loop
	rts
	.endp


; ************************ DATA ****************************
	.local menu_text1
	.byte "   _   ___ ___ _       ___          _   "
	.endl
	.local menu_text2
	.byte "  /_\ ( _ ) _ (_)__ _ / __|__ _ _ _| |_ "
	.endl
	.local menu_text3
	.byte " / _ \/ _ \  _/ / _/_\ (__/ _' | '_|  _|"
	.endl
	.local menu_text4
	.byte "/_/ \_\___/_| |_\__\_/\___\__,_|_|  \__|"
	.endl
; row 4: the fork's name and "M.Grimm 2026" together in inverse on the left
; (" Fu 9000 M.Grimm 2026 ", columns 0-21: 22 characters); the credit on the
; right (22-39). Between them in this ROM, not on the screen: the 22 blanks
; the cartridge writes its diagnostic banner over (it looks for the 22
; characters before the first "Electrotrains 2023"); show_diag puts the
; banner as it was at the menu's start in the place of these 22 while '?' has
; the diagnostics on
	.local menu_text5
	.byte " "+$80,"F"+$80,"u"+$80," "+$80,"9"+$80,"0"+$80,"0"+$80,"0"+$80," "+$80,"M"+$80,"."+$80,"G"+$80,"r"+$80,"i"+$80,"m"+$80,"m"+$80," "+$80,"2"+$80,"0"+$80,"2"+$80,"6"+$80," "+$80
	.endl
	.local diag_text
	.byte "                      "
	.endl
	.local credit_text
	.byte "Electrotrains 2023"
	.endl
	.local blank_text
:40	.byte 0
	.endl
; row 22 (HELP_ROW), in inverse: the keys ('?', the diagnostics, isn't here: for developers)
	.local menu_text_bottom
	.byte 'Ret=Run < >=Drive B=Back X=Boot Esc=Find'
	.if .len menu_text_bottom <> 40
	.error "the help line is 40 characters"
	.endif
	.endl
	.local starting_text
	.byte 'Starting '
	.endl
	.local search_results_text	; row 5, for a search's list (show_diag)
	.byte '[Search results]'
	.endl
	
	.local error_text1
	.byte 81,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,69
	.endl
	.local error_text2
	.byte 124,"Error:",0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,124
	.endl
	.local error_text3
	.byte 90,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,"P"+$80,"r"+$80,"e"+$80,"s"+$80,"s"+$80," "+$80,"a"+$80," "+$80,"k"+$80,"e"+$80,"y"+$80,67
	.endl
	
	.local search_text1
	.byte 81,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,69
	.endl
	.local search_text2
	.byte 124,"Search:",0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,124
	.endl
	.local search_text3
	.byte 90,82,82,82,82,82,82,82,82,82,82,82,82,"E"+$80,"S"+$80,"C"+$80," "+$80,"C"+$80,"a"+$80,"n"+$80,"c"+$80,"e"+$80,"l"+$80,67
	.endl

	.local reset_flash_text1
	.byte 81,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,69
	.endl
	.local reset_flash_text2
	.byte 124,"Reset flash memory?                 ",124
	.endl
	.local reset_flash_text3
	.byte 90,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,82,"P"+$80,"r"+$80,"e"+$80,"s"+$80,"s"+$80," "+$80,"R"+$80," "+$80,"t"+$80,"o"+$80," "+$80, "r"+$80, "e"+$80, "s"+$80, "e"+$80, "t"+$80,67
	.endl

	
	.local empty_dir_text
	.byte 'No valid files to display'
	.endl
	
	.local searching_text
	.byte 'Searching....'
	.endl
	
	.local cursor_text
	.byte ' '
	.endl
	
	.local test_text
	.byte 'Hello',0
	.endl
scancodes
	ins 'keytable.bin'
	
	
LoaderCodeStart

	opt f-
	org LoaderAddress
	opt f+
	
LoaderCode
	.byte 'L'
	.byte VER_MAJ
	.byte VER_MIN

	.proc LoadBinaryFile
	jsr InitLoader
Loop
	mwa #Return IniVec	; reset init vector
	jsr ReadBlock
	bmi Error
	cpw RunVec #Return
	bne @+
	mwa BStart RunVec	; set run address to start of first block
@
	jsr DoInit
	jmp Loop
Error
	jmp (RunVec)
Return
	rts
	.endp
	
	
//
//	Jump through init vector
//
	
	.proc DoInit
	jmp (IniVec)
	.endp


//
//	Read block from executable
//

	.proc ReadBlock
	jsr ReadWord
	bmi Error
	lda HeaderBuf
	and HeaderBuf+1
	cmp #$ff
	bne NoSignature
	jsr ReadWord
	bmi Error
NoSignature
	mwa HeaderBuf BStart
	jsr ReadWord
	bmi Error
	sbw HeaderBuf BStart BLen
	inw BLen
	mwa BStart IOPtr
	jsr ReadBuffer
Error
	rts
	.endp
	
	
	
	
//
//	Read word from XEX
//

	.proc ReadWord
	mwa #HeaderBuf IOPtr
	mwa #2 BLen		; fall into ReadBuffer
	.endp



//
//	Read buffer from XEX
//	Returns Z=1 on EOF
//
	
	.proc ReadBuffer
	jsr SetSegment
Loop
	lda BLen
	ora BLen+1
	beq Done
	
	lda FileSize		; first ensure we're not at the end of the file
	ora FileSize+1
	ora FileSize+2
	ora FileSize+3
	beq EOF

	inc BufIndex
	bne NoBurst			; don't burst unless we're at the end of the buffer
	
BurstLoop
	inc SegmentLo			; bump segment if we reached end of buffer
	bne @+
	inc SegmentHi
@
	jsr SetSegment

	lda Blen+1		; see if we can burst read the next 256 bytes
	beq NoBurst
	lda FileSize+1	; ensure buffer and remaining bytes in file are both >= 256
	ora FileSize+2
	ora FileSize+3
	beq NoBurst

	ldy #0			; read a whole page into RAM
@
	lda $D500,y		; doesn't matter about speculative reads (?)
	sta (IOPtr),y
	iny
	bne @-
	inc IOPtr+1		; bump address for next time

	ldx #3			; y is already 0
	sec
@
	lda FileSize,y	; reduce file size by 256
	sbc L256,y
	sta FileSize,y
	iny
	dex
	bpl @-
	dec Blen+1		; reduce buffer length by 256
	dec BufIndex
	bne ReadBuffer

NoBurst
	lda $D500
BufIndex	equ *-2
	ldy #0
	sta (IOPtr),y
	inw IOPtr
	dew BLen
	
	ldx #3		; y is already 0
	sec
@
	lda FileSize,y
	sbc L1,y
	sta FileSize,y
	iny
	dex
	bpl @-
	bmi Loop
	
Done
	ldy #1
	rts
EOF
	ldy #IOErr.EOF
	rts
	
SetSegment
	ldy #0
SegmentLo equ *-1
	ldx #0
SegmentHi equ *-1
	sty $D500
	stx $D501
	rts
L1
	.dword 1
L256
	.dword 256
	.endp


HeaderBuf	.word 0
BStart		.word 0
BLen		.word 0



; Everything beyond here can be obliterated safely during the load
	
//
//	Loader initialisation
//
	
	.proc InitLoader
	sei
	lda #CART_CMD_ACTIVATE_CART
	sta $D5DF

	jsr SetGintlk
	jsr BasicOff
	cli
	jsr OpenEditor
	mwa #EndLoaderCode MEMLO
	mwa #LoadBinaryFile.Return RunVec	; reset run vector
	ldy #0
	tya
@
	sta $80,y
	iny
	bpl @-
	jsr ClearRAM
	
	ldy #3
@
	lda $D500,y
	sta FileSize,y
	dey
	bpl @-
	mva #3 ReadBuffer.BufIndex
	rts
	.endp

	
	
	.proc BASICOff
	mva #$01 $3f8
	mva #$C0 $6A
	lda portb
	ora #$02
	sta portb
	rts
	.endp
	
	

	.proc SetGintlk
	sta WSYNC
	sta WSYNC
	lda TRIG3
	sta GINTLK
	rts
	.endp
	
	
	
	.proc ClearRAM
	mwa #EndLoaderCode ptr1
;	sbw $c000 ptr1 ptr2
	sbw SDLSTL ptr1 ptr2		; clear up to display list address
	
	lda ptr2
	eor #$FF
	clc
	adc #1
	sta ptr2
	lda ptr2+1
	eor #$FF
	adc #0
	sta ptr2+1
	ldy #0
	tya
Loop
	sta (ptr1),y
	iny
	bne @+
	inc ptr1+1
@
	inc ptr2
	bne Loop
	inc ptr2+1
	bne Loop
	rts
	.endp
	
	
	
	.proc OpenEditor
	ldx #0
	lda #$0c
	sta iocb[0].Command
	jsr ciov
	mwa #EName iocb[0].Address
	mva #$0C iocb[0].Aux1
	mva #$00 iocb[0].Aux2
	mva #$03 iocb[0].Command
	jmp ciov

EName
	.byte 'E:',$9B

	.endp
	


	.if 0
//
//	Wait for sync
//

	.proc WaitForSync2
	lda VCount
	rne
	lda VCount
	req
	rts
	.endp
	
	.endif
	

	

EndLoaderCode ; end of relocated code

LoaderCodeSize	= EndLoaderCode-LoaderCode
	
	opt f-
	org LoaderCodeStart + LoaderCodeSize
	opt f+

; ************************ 400/800 ATR MODE ****************************
/*
 Every machine uses this now, XL/XE too (the XL OS's SIO, at $C933, wraps
 the same SIO code at $E971: STACKP, CDEVIC and BUFRLO as in rev. A/B; its
 deferred VBI halts if TRIG3 no longer matches GINTLK, so AtrRamStub sets
 GINTLK again). A 400/800 has no RAM under its OS ROM, so the XL/XE way (a patched OS copied
 there) can't work. Instead the cartridge traps the ROM OS's own SIO routine
 for D1:. SIO sends a command frame from CDEVIC; the "serial output needed"
 IRQ for its first byte lands in AtrIrq (VIMIRQ, which every IRQ goes
 through, in OS rev. A and B), which does the whole command through the
 cartridge and leaves SIO the way SIO itself returns. Every other IRQ, and
 any other device, goes on to the OS's IRQ handler and the real SIO bus.
 (VIMIRQ, not VSEROR: DOS 2.0S and others put their own serial handlers in
 VSERIN/VSEROR, but still call the ROM's SIO.)

 AtrIrq runs in the CCTL window ($D500-$D5FF), which the firmware's second
 core keeps serving while its first core reads and writes the ATR file, so
 it costs no Atari RAM. The window's code is assembled here for $D500 and
 stored in this ROM at $BE00, where the firmware copies it from.

 Start-up: after CART_CMD_MOUNT_ATR_400 and CART_CMD_ACTIVATE_CART the
 cartridge shows this ROM at $A000 and the window, and the 6502 cold starts.
 The OS finds the cartridge and calls init, before it boots disks:
 atr400_init hooks VIMIRQ, then (from RAM) hides the cartridge and, on an
 800 with 48K, gives the program the RAM at $A000-$BFFF the way the OS would
 have, and tells the OS there's no cartridge (TRAMSZ = 0). The OS then boots
 D1: through the trap and runs DOSVEC. RESET resets VIMIRQ: AtrIrq keeps
 AtrReset in DOSINI (in front of the program's own) to hook it again.
 On an XL/XE the stub turns BASIC off first, so that RAM is there too: most
 boot disks are games, and with BASIC on they end in READY, ERROR 12 or
 "remove cartridge". For BASIC disks the menu has a switch, kept by the
 cartridge: a tap of OPTION turns BASIC on or off ("BASIC" at the top of the
 menu; off at power-on). The stub reads it from AW_SHOW (bit 2), not from
 the OPTION key: an XL OS acts on OPTION held at the cold start itself. With
 BASIC on, the XL/XE's own BASIC stays: the OS then boots D1: and starts
 BASIC (TRAMSZ = 1), as it would without this cartridge. A 400/800's BASIC
 is a cartridge, and a 1200XL has none, so there the cartridge shows the
 user's BASIC image (from /BASIC-ROM on it; AW_SHOW bit 1) at $A000 instead
 of this ROM, if it has one; the rest is as on the XL/XE.
 X=Boot (CART_CMD_NO_CART) is the same start with no drives: the trap takes
 only P: (D1:-D4: are the real SIO bus's), and BASIC follows the switch.
 See docs/atr-400-800.md.
*/

.proc	atr400_init		; from the OS's power-up, in this ROM (RD5 high)
	jsr AtrInstall
	lda WARMST
	bne warm
	ldy #0			; cold start: page 6 is free
@	lda AtrStubStart,y
	sta AtrStubAddress,y
	iny
	cpy #.len[AtrRamStub]
	bne @-
	jmp AtrRamStub
warm	lda #0			; RESET with the cartridge visible (no RAM under
	sta TRAMSZ		; it): no cartridge, so the OS runs DOSINI, DOSVEC
	rts
	.endp

AtrStubStart
	opt f-
	org AtrStubAddress
	opt f+

.proc	AtrRamStub		; cold start, from RAM: hide the cartridge
	php			; XL/XE: with I set the OS skips its deferred VBI,
	sei			; whose TRIG3 = GINTLK check would halt the machine
				; until GINTLK is set again below
	lda AW_SHOW		; BASIC, as the menu's switch says (not the OPTION
	and #6			; key): bit 2 = wanted (off: most boot disks are
	tay			; games), bit 1 = the cartridge has a BASIC image
				; (/BASIC-ROM). Y = 6: wanted, and there's an image
	lda COLDSV+2		; an XL/XE OS? (its cold start is below $D800, where
	cmp #$D8		; a 400/800's OS ROM starts)
	bcs hide
	tya			; XL/XE: its own BASIC. BASICF keeps it so through
	and #4			; RESET (the XL OS's warm start sets PORTB from it)
	eor #4
	lsr
	sta $04			; 2 = off
	lsr
	sta BASICF		; 1 = off, 0 = on
	lda PORTB
	and #$FD
	ora $04
	sta PORTB		; bit 1 = 1: BASIC off
hide	lda #0
	sta AW_SHOW		; RD5 low
	lda #$A0		; RAM at $A000-$BFFF now (an 800 with 48K, an XL/XE
				; with BASIC off or with none: a 1200XL)?
	jsr ramtest
	bne noram
	lda #$BF
	jsr ramtest
	bne noram
	cpy #6			; RAM, and BASIC is wanted (so the machine has none
	beq image		; of its own): the cartridge's image, if it has one
	lda #0			; clear it, as the OS clears the RAM it finds
	tay
	sta $04
	ldx #$A0
	stx $05
@	sta ($04),y
	iny
	bne @-
	inc $05
	ldx $05
	cpx #$C0
	bne @-
	lda #$C0		; 48K, as the OS would have sized it
	sta RAMSIZ
	sta MEMTOP+1
	sta RAMTOP
	lda #0
	sta MEMTOP
	tax			; TRAMSZ = 0: no cartridge, the OS boots D1:, then
	beq done		; runs DOSVEC
noram	ldx #1
	lda $BFFC		; a ROM there instead (BASIC)?
	beq done		; $00, the OS's own cartridge test: keep this one
				; hidden; TRAMSZ = 1: the OS boots D1:, then starts
				; BASIC, as without this cartridge
	cpy #6			; nothing there (open bus: a 400/800 with under 48K)
	bne show
image	lda #2			; BASIC wanted, none in the machine: the cartridge
	sta AW_SHOW		; shows its image at $A000 instead of this ROM (it's
	bne noram		; the BASIC cartridge as well; its $BFFC is 0)
show	stx AW_SHOW		; stay visible, no RAM to conflict with; TRAMSZ = 0
	dex
done	sta WSYNC		; XL/XE: TRIG3 follows RD5, and the OS's VBI halts if
	sta WSYNC		; it no longer matches GINTLK (a 400/800 doesn't use
	lda TRIG3		; $03FA)
	sta GINTLK
	stx TRAMSZ
	txa			; a tape (AW_SHOW reads bit 3), and no BASIC stays:
	bne nocas		; the OS boots the cassette next, as with START held
	lda AW_SHOW		; at power-on. (With BASIC: CLOAD, RUN "C:" ...)
	and #8
	beq nocas
	lda COLDSV+2		; the flag START sets: the XL/XE OS's is elsewhere
	cmp #$D8
	lda #1
	bcs oldos
	sta CKEYXL
	bcc nocas
oldos	sta CKEY
nocas
	.if CAS_DIAG		; (the tape diagnostic: see CAS_DIAG)
	lda AW_SHOW
	and #8
	beq nomark
	txa
	beq @+
	lda #$40
@	ora #$88
	sta AW_SAVEIRQ+1
nomark
	.endif
	plp
	txa
	beq basx
	jmp ($BFFE)		; BASIC's init: the OS called this cartridge's instead
basx	rts

ramtest	sta $05			; Z = 1 if page A holds $55 and $AA (Y is kept)
	ldx #0
	stx $04
	lda #$55
	sta ($04,x)
	cmp ($04,x)
	bne x
	lda #$AA
	sta ($04,x)
	cmp ($04,x)
x	rts
	.endp

	.if .len[AtrRamStub] > 256
	.error "AtrRamStub is over a page"
	.endif
	opt f-
	org AtrStubStart + .len[AtrRamStub]
	opt f+

; ************************ TAPES (CAS FILES) ****************************
/*
 The OS's cassette handler (C:) and its cassette boot ask SIO for one
 record at a time (DDEVIC = $60). For those SIO sends no command frame, so
 the IRQ AtrIrq waits for never comes: SIO sets CASFLG, starts a timer for
 the gap before the record, and listens to POKEY. But the VBI comes, through
 VVBLKI. So for a tape the firmware lays the two pieces below over its copy
 of the window (from CasPatch, at ROM offset $1C00: 'C', a version, then
 for each piece its window offset, its length and its bytes; a length of 0
 ends the list):
   - in AtrIrq's place, CasStub and CasTake. CasStub is not run there: it
     is the VBI routine, which CasInstall copies to RAM (CasRam). Every
     VBI runs it: with CASFLG and CRITIC both set and DDEVIC = $60 the 6502
     is inside SIO's cassette read (SIO sets STACKP, then CRITIC, then
     CASFLG; the XL/XE OS's wrapper sets CRITIC before STACKP, which is why
     CASFLG is the one that counts), and it jumps to CasTake in the window;
     else to the OS's VBI (SYSVBV). So the window is run only inside a
     cassette read, as it is only inside a disk command for disks: a VBI
     routine in the window itself would run an undriven bus at the first
     VBI after the cart's reset button goes down, 1/60 s later at most.
     CasTake clears CASFLG (SIO never does, and the next VBI must pass),
     leaves the motor as SIO would, keeps AtrReset in DOSINI, and goes on
     in AtrIrq.hooked: the DCB to the cartridge, the record back through
     the work area's routine (TplRead for DBYT bytes), SIO's exit, to SIO's
     caller. That leaves the NMI without an RTI, so the OS's VBI isn't run
     for that one frame.
   - CasInstall, in AtrInstall's place: CasStub to CasRam, and VVBLKI to
     it with the OS's SETVBV (an NMI can't be kept out while the two bytes
     change). It can run twice in a row (init and AtrReset at one RESET):
     the stub goes on to SYSVBV, not to a saved vector, so nothing loops.
 CasRam is the bottom of the stack page, $0100-$0115: 22 bytes of the
 Atari's RAM, for as long as a tape is mounted (the user's decision: the
 only RAM the trap takes; the stack would have to be 234 bytes deep to
 reach it, and the OS's warm start leaves page 1 alone). A RESET puts the
 OS's own VVBLKI back, and the stub then lies unused until AtrReset.
 So a tape has no IRQ trap: D1:-D4: and P: are the real SIO bus's then.
 Writes to C: aren't taken (CASFLG stays 0): they go to a real recorder.
 The start-up stub (AtrRamStub) makes the OS boot the tape, unless BASIC
 stays. After the boot the OS copies DOSINI to CASINI and calls that at
 every RESET, which is AtrReset: the trap is hooked again. In BASIC nothing
 was booted, the OS calls neither, and after RESET C: is a real recorder's
 again until the tape is chosen in the menu once more. CAS_RESET_BOOT = 1
 would have CasTake set the OS's "a disk was booted" flag (BOOT? bit 0)
 while nothing was booted, so that RESET calls DOSINI: off, because it
 changes a flag of the OS that a program can read (the user's decision;
 it needs 6 bytes the head doesn't have: the motor's lines would go).
 See docs/atr-400-800.md, "Tapes".
*/
CAS_RESET_BOOT	= 0
; CAS_DIAG = 1: the tape diagnostic build. With a tape (only then) two
; marks go into the window's AW_SAVEIRQ, which a tape doesn't use, for the
; firmware to keep and show on the menu's `?` map line after the cart's
; button (atari_cart.c, tape_diag): the start-up stub writes $88 (the OS was
; told to boot the tape) or $C8 (BASIC stays: no boot) to $D5E9, and
; CasInstall writes VVBLKI's high byte as it is after SETVBV to $D5E8 (1:
; the VBI goes to the routine at $0100). Nothing else changes.
CAS_DIAG	= 1
BOOTQ		= $09		; BOOT?: bit 0 a disk was booted, bit 1 a cassette
CasRam		= $0100		; the VBI routine's place in RAM (CasStub)
SYSVBV		= $E45F		; the OS's VBI

; ---- the text reader's page, $B400-$B7BF (reader) ----
; The cartridge keeps the page here in its copy of this ROM. 'TXT1' tells
; the firmware that this ROM has a reader, and where. It comes before the
; tape's pieces at $BC00 (CasPatch): the ROM is laid out in the order of
; its addresses
	.if * > READER_PAGE
	.error "the code runs into the text reader's page"
	.endif
	org READER_PAGE
	.byte 'TXT1'
	.if READER_PAGE + 24*40 > $BBFF || [READER_PAGE & $F000] <> [[READER_PAGE + 24*40 - 1] & $F000]
	.error "the text reader's page must lie below $BBFF (the tape's pieces), inside one 4K block"
	.endif

	org $BBFF		; (a byte here makes MADS fill up to it)
	.byte $FF
CasPatch
	.byte 'C', 1
	.byte <AtrIrq, .len[CasStub] + .len[CasTake]
CasStubAt
	opt f-
	org CasRam
	opt f+
.local	CasStub			; VVBLKI: every VBI (run at CasRam, stored in the window)
	lda CASFLG
	beq pass
	lda Critic
	beq pass
	lda DDEVIC
	cmp #$60
	bne pass
	jmp CasTakeWin		; SIO is reading a cassette record: the cartridge's
pass	jmp SYSVBV
.endl
	opt f-
	org CasStubAt + .len[CasStub]
	opt f+
CasTakeAt
	opt f-
	org AtrIrq + .len[CasStub]
	opt f+
.local	CasTake
	lda #0
	sta CASFLG
	.if CAS_RESET_BOOT
	lda BOOTQ
	bne booted
	inc BOOTQ
booted	lda #$3C
	sta PACTL
	.else
	bit DAUX2		; the motor, as SIO leaves it: off, unless the
	bmi motor		; handler asked for short gaps (bit 7)
	lda #$3C
	sta PACTL
motor
	.endif
	lda DOSINI+1		; keep AtrReset first in line for RESET
	cmp #>AtrReset
	beq hk
	mwa DOSINI AW_SAVEINI
	mwa #AtrReset DOSINI
hk				; (AtrIrq.hooked follows)
.endl
CasTakeWin	= AtrIrq + .len[CasStub]
	opt f-
	org CasTakeAt + .len[CasTake]
	opt f+
	.byte <AtrInstall, .len[CasInstall]
CasInstallAt
	opt f-
	org AtrInstall
	opt f+
.local	CasInstall		; the VBI routine to RAM, VVBLKI -> it
	lda #0			; (a record SIO read by itself, while the trap was
	sta CASFLG		; unhooked, has left it set)
	ldx #.len[CasStub]-1
@	lda AtrIrq,x
	sta CasRam,x
	dex
	bpl @-
	ldy #<CasRam
	ldx #>CasRam
	lda #6
	jsr SETVBV
	.if CAS_DIAG
	lda VVBLKI+1
	sta AW_SAVEIRQ
	.endif
	rts
.endl
	opt f-
	org CasInstallAt + .len[CasInstall]
	opt f+
	.byte 0, 0
	.if .len[CasStub] + .len[CasTake] <> AtrIrq.hooked - AtrIrq
	.error "CasStub and CasTake must end where AtrIrq.hooked starts"
	.endif
	.if AtrInstall + .len[CasInstall] > AW_SAVEIRQ
	.error "CasInstall overlaps the window's registers"
	.endif

; ---- the work area's routines (stored at $BD00) ----
/*
 The window ($D5xx) keeps a fixed part: AtrIrq's head, the hand-over (the
 DCB to the cartridge, AW_GO), the wait for the cartridge, SIO's exit, and
 the RESET hook. Its work area, AtrIrq.work, the cartridge rewrites for
 each command while the 6502 waits in AtrIrq.wait: a copy of one of the
 routines below, its operands patched for the command (atr_tpl.c). The 6502
 never runs bytes that change: it writes AW_GO only from the fixed part,
 and goes into the work area only once the status is there.
   TplNoData  no data phase, or the command failed: SIO's exit
   TplRead1   AW_DATA -> DBUF, 1-256 bytes, adding them up; on a sum that
   TplRead2   ... 257-512 bytes    isn't the cartridge's, again from the
                                   first byte (AW_REWIND); $8F (SIO's
                                   checksum error) after three tries
   TplSend1   DBUF -> AW_DATA, 1-256 bytes, then their sum; then AW_GO = 0
   TplSend2   ... 257-512 bytes    (the data is in: the cartridge does the
                                   command, or asks for the data again)
 A copy loop counts Y up from (256 - n) & $FF to 0, from its buffer
 address less that; the sum adds each byte and the carry of the last
 addition (atr_sum6502 in atr_tpl.c).
 The table at AtrTpl: 'T', version (2), the work area's offset in the
 window and its size, the window offsets of AtrIrq's two operands the
 firmware patches at mount (the number of drives, the printer's device);
 then for each routine, in the order above, 8 bytes: its
 offset from AtrTpl, its length, and the offsets in it of the operands to
 patch, $FF for none: loop 1's ldy # and buffer address, loop 2's, the
 sum's cmp #; and a 0.
*/
AW_WORKSIZE	= 62

	org $BCFF		; (a byte here makes MADS fill up to it)
	.byte $FF
AtrTpl
	.byte 'T', 2, <AtrIrq.work, AW_WORKSIZE, <AtrIrq.pdrv+1, <AtrIrq.pprn+1
	.byte TplNoDataAt-AtrTpl, .len[TplNoData], $FF, $FF, $FF, $FF, $FF, 0
	.byte TplRead1At-AtrTpl, .len[TplRead1], TplRead1.pneg+1-TplRead1, TplRead1.pbuf+1-TplRead1, $FF, $FF, TplRead1.psum+1-TplRead1, 0
	.byte TplRead2At-AtrTpl, .len[TplRead2], TplRead2.pneg+1-TplRead2, TplRead2.pbuf+1-TplRead2, TplRead2.pneg2+1-TplRead2, TplRead2.pbuf2+1-TplRead2, TplRead2.psum+1-TplRead2, 0
	.byte TplSend1At-AtrTpl, .len[TplSend1], TplSend1.pneg+1-TplSend1, TplSend1.pbuf+1-TplSend1, $FF, $FF, $FF, 0
	.byte TplSend2At-AtrTpl, .len[TplSend2], TplSend2.pneg+1-TplSend2, TplSend2.pbuf+1-TplSend2, TplSend2.pneg2+1-TplSend2, TplSend2.pbuf2+1-TplSend2, $FF, 0

TplNoDataAt
	opt f-
	org AtrIrq.work
	opt f+
.local	TplNoData
	jmp AtrIrq.done
.endl
	opt f-
	org TplNoDataAt + .len[TplNoData]
	opt f+

TplRead1At
	opt f-
	org AtrIrq.work
	opt f+
.local	TplRead1
	ldx #3			; tries
again	sta AW_REWIND
	lda #0
	sta CHKSUM
	clc
pneg	ldy #0			; (256 - n) & $FF
loop	lda AW_DATA
pbuf	sta $FFFF,y		; DBUF less that
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop
psum	cmp #0			; the cartridge's sum
	beq ok
	dex
	bne again
	lda #$8F
	sta STATUS
ok	jmp AtrIrq.done
.endl
	opt f-
	org TplRead1At + .len[TplRead1]
	opt f+

TplRead2At
	opt f-
	org AtrIrq.work
	opt f+
.local	TplRead2
	ldx #3			; tries
again	sta AW_REWIND
	lda #0
	sta CHKSUM
	clc
pneg	ldy #0			; 0: 256 bytes
loop	lda AW_DATA
pbuf	sta $FFFF,y		; DBUF
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop
pneg2	ldy #0			; (512 - n) & $FF
loop2	lda AW_DATA
pbuf2	sta $FFFF,y		; DBUF + 256 less that
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop2
psum	cmp #0			; the cartridge's sum
	beq ok
	dex
	bne again
	lda #$8F
	sta STATUS
ok	jmp AtrIrq.done
.endl
	opt f-
	org TplRead2At + .len[TplRead2]
	opt f+

TplSend1At
	opt f-
	org AtrIrq.work
	opt f+
.local	TplSend1
	lda #0
	sta CHKSUM
	clc
pneg	ldy #0			; (256 - n) & $FF
loop
pbuf	lda $FFFF,y		; DBUF less that
	sta AW_DATA
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop
	sta AW_DATA		; the sum, after the data
	lda #0			; AW_GO = 0: the data is in
	jmp AtrIrq.go
.endl
	opt f-
	org TplSend1At + .len[TplSend1]
	opt f+

TplSend2At
	opt f-
	org AtrIrq.work
	opt f+
.local	TplSend2
	lda #0
	sta CHKSUM
	clc
pneg	ldy #0			; 0: 256 bytes
loop
pbuf	lda $FFFF,y		; DBUF
	sta AW_DATA
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop
pneg2	ldy #0			; (512 - n) & $FF
loop2
pbuf2	lda $FFFF,y		; DBUF + 256 less that
	sta AW_DATA
	adc CHKSUM
	sta CHKSUM
	iny
	bne loop2
	sta AW_DATA		; the sum, after the data
	lda #0			; AW_GO = 0: the data is in
	jmp AtrIrq.go
.endl
	opt f-
	org TplSend2At + .len[TplSend2]
	opt f+

	.if .len[TplNoData] > AW_WORKSIZE
	.error "TplNoData is longer than the work area"
	.endif
	.if .len[TplRead1] > AW_WORKSIZE
	.error "TplRead1 is longer than the work area"
	.endif
	.if .len[TplRead2] > AW_WORKSIZE
	.error "TplRead2 is longer than the work area"
	.endif
	.if .len[TplSend1] > AW_WORKSIZE
	.error "TplSend1 is longer than the work area"
	.endif
	.if .len[TplSend2] > AW_WORKSIZE
	.error "TplSend2 is longer than the work area"
	.endif

; ---- the CCTL window, $D500-$D5FF (stored at $BE00) ----
	org $BDFF		; (a byte here makes MADS fill up to it)
	.byte $FF
AtrWinStart
	opt f-
	org $D500
	opt f+

.proc	AtrIrq			; VIMIRQ: every IRQ
	pha
	lda IRQST
	and #$10
	bne chain		; not "serial output needed"
	lda BUFRLO+1
	cmp #>CDEVIC
	bne chain
	lda BUFRLO
	cmp #<CDEVIC
	bne chain		; not the first byte of a command frame
	lda CDEVIC		; ours? P: ($40), or D1: to Dn:, n the drives
pprn	cmp #$40		; mounted (the firmware patches both operands
	beq d1			; before the 6502 can run this)
	sbc #$30		; (C = 0 here unless CDEVIC > pprn's operand)
; With the cart's printer switched off the firmware puts $FF in pprn's
; operand, not $40: no SIO device is $FF, so P: goes on to the OS's SIO (the
; real bus), and the compare still leaves C = 0 for $31-$34 (0 would set it,
; and D1: would be 1)
pdrv	cmp #1			; D1: = 0 ... Dn: = n-1
	bcc d1
chain	pla
	jmp (AW_SAVEIRQ)	; the OS's IRQ handler (for SIO: the real SIO bus)

d1	lda DOSINI+1		; keep AtrReset first in line for RESET (only
	cmp #>AtrReset		; this window's code is at $D5xx)
	beq hooked
	mwa DOSINI AW_SAVEINI
	mwa #AtrReset DOSINI
hooked	ldx #11			; the DCB (SIO built the command frame from it):
@	lda DDEVIC,x		; device, unit, command, direction, buffer,
	sta AW_DCB,x		; length, aux
	dex
	bpl @-
	lda CONSOL		; a new command: bit 7, and the console keys
	ora #$80		; (bits 0-2, 0 = held: SELECT swaps D1:'s disk)
go	sta AW_GO		; ... or 0 (from TplSend*): its data is in
wait	lda AW_GO		; 0 while the cartridge works, then the status.
	beq wait		; Read twice: the cartridge writes the work area
	cmp AW_GO		; first, and a misread would run half a routine
	bne wait
	sta STATUS
work	jmp done		; the work area: this command's routine (TplNoData
	org work + AW_WORKSIZE	; until the first one)

done	lda POKMSK		; leave SIO as SIO leaves (ROM $EA0D): serial
	and #$C7		; IRQs and sound off, CRITIC off, Y = STATUS,
	sta POKMSK		; returning to SIO's caller
	sta IRQEN
	lda #0
	sta Critic
	ldx #6
@	sta AUDC1,x
	dex
	dex
	bpl @-
	lda #$3C
	sta PBCTL		; command line off
	ldx STACKP
	txs
	ldy STATUS
	sty DSTATS
	cli
	rts
	.endp

.proc	AtrReset		; DOSINI: hook SIO again, then the program's DOSINI
	jsr AtrInstall
	jmp (AW_SAVEINI)
	.endp

.proc	AtrInstall		; VIMIRQ -> AtrIrq, once
	lda VIMIRQ+1
	cmp #>AtrIrq
	beq x
	php
	sei
	mwa VIMIRQ AW_SAVEIRQ
	mwa #AtrIrq VIMIRQ
	plp
x	rts
	.endp

AtrWinCodeEnd
	.if AtrWinCodeEnd > AW_SAVEIRQ
	.error "400/800 ATR window code overlaps its registers"
	.endif
	org AW_SIG
	.byte 'A8PC'		; the firmware serves its own copy; this marks the image

	opt f-
	org AtrWinStart + $100
	opt f+

; $BF00: pattern for the bus timing scan (do_bus_scan); none of $00, $FF or
; the bytes an undriven bus would show
ScanPatternROM
	.byte $5A, $61, $2C, $EB, $B6, $7D, $38, $C7, $82, $49, $14, $D3, $9E, $A5, $60, $2F


; ************************ THE RESET SLED ****************************
/*
 The cartridge's reset button resets only the cartridge (the Pico's RUN
 pin): the Atari keeps running whatever it ran, and on a 400/800 its RESET
 key is only an interrupt (an NMI to the OS's warm start), which doesn't
 undo much: the OS then calls what the program left in CASINI and DOSINI,
 and a 6502 that has run into a jam opcode doesn't take it at all. So after
 its button the cartridge doesn't show this ROM on a 400/800. It shows the
 "reset sled" (the firmware's reset_sled.c): every byte at $A000-$BFFF and
 $D500-$D5FF a NOP, a JMP ResetSled at the end of each page, the code below
 at its address here, and this ROM's vectors at $BFFA. Whatever brings the
 6502 there ends in ResetSled: a program or an interrupt routine that was in
 a cartridge's ROM or in the RAM under it, the SIO trap's IRQ and RESET
 hooks in the window (AtrIrq, AtrReset), or, after RESET, the OS's call of
 the cartridge's init routine, which comes before its calls of CASINI and
 DOSINI. ResetSled turns interrupts off and, from the stack page (the sled
 goes away under it), tells the cartridge to show this ROM again (any write
 to $D5DF; the menu sends its commands there, later) and cold starts the
 Atari. The firmware takes the code from here: 'S', a version, the code's
 length, then the code, which must be at $BFC0 and end before $BFF7.
*/
	org $BFBD
	.byte 'S', 1, ResetSledEnd-ResetSled
ResetSled
	sei
	ldx #$FF
	txs
	lda #0
	sta NMIEN		; (the RESET key's interrupt can't be turned off)
	ldx #ResetSledEnd-tramp-1
@	lda tramp,x
	sta $0100,x
	dex
	bpl @-
	jmp $0100
tramp	sta $D5DF		; (run at $0100) the menu's ROM again
	jmp COLDSV
ResetSledEnd
	.if ResetSled <> $BFC0 || ResetSledEnd > $BFF7
	.error "the reset sled's code must be at $BFC0-$BFF6"
	.endif

; ************************ CARTRIDGE CONTROL BLOCK *****************

        org $bffa                 ;Cartridge control block
        .word start               ;CARTCS
        .byte 0                   ;CART
        .byte CARTFG_START_CART   ;CARTFG
        .word init                ;CARTAD

