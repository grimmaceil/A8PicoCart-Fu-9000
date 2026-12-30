/* Boot ROM for A8PicoCart
 * by Robin Edwards/Electrotrains@AtariAge
 * This file builds with MADS into an 8K Atari ROM; tools/mkrom.py assembles it
 * and writes the firmware's rom.h (never by hand)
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
CART_CMD_SAVER = $F		; the screen saver, the bar on entry $D500, $D502 a number by chance: answers as OPEN_ITEM does for a video
CART_CMD_BANNER = $E		; the banner's chunk $D500: $D501 its length (0: no more), $D502 its address less 1, $D504.. (banner_load)
CART_CMD_BASIC = $9		; BASIC for disk images: $D500 = 1 switches it over, 0 leaves it; $D501 = 1 if it's on
CART_CMD_MOUNT_ATR_400 = $24
CART_CMD_BUS_SCAN = $30		; 400/800: the cartridge finds its bus sample point (do_bus_scan)
CART_CMD_RAM_PROBE = $31	; 400/800: the RAM probe starts ($D501 = 1; 0: not a 400/800, its line at $D502)
CART_CMD_RAM_REPORT = $32	; ... its results are at $D510-$D513; the diagnostics' RAM line comes back at $D502
CART_CMD_BANK3 = $33		; 400/800: bank 3 RAM at the next launch: $D500 = 1 switches it over; its line at $D502
CART_CMD_RESET_FLASH = $F0
CART_CMD_NO_CART = $FE		; X=Boot ($D501 = 3: the cartridge stays, in ATR mode with no drives; 0: it goes off)
CART_CMD_ACTIVATE_CART = $FF

DIR_START_ROW = 5			; the list: rows 5-21, 17 entries a page ('?' draws over row 5: show_diag); the type list from row 6, under its header (list_row)
DIR_END_ROW = 21
ITEMS_PER_PAGE = DIR_END_ROW-DIR_START_ROW+1
NAME_WIDTH = 36				; characters of a name in the list: columns 4-39 (MENU_NAME_WIDTH in the firmware)
ENTRY_NAME = $D502			; GET_DIR_ENTRY: the name, NAME_WIDTH characters at most and a 0 ...
ENTRY_TAG = $D528			; ... and the 3 characters left of it (MENU_MARGIN_OFFSET in the firmware)
	.if ENTRY_NAME + NAME_WIDTH + 1 > ENTRY_TAG || 4 + NAME_WIDTH > 40
	.error "the list's names: the window's room, and columns 4-39"
	.endif
HELP_ROW = 22				; the help line (inverse), and under it
SWITCH_ROW = 23				; the switch line (show_switches)
SCROLL_REST = 56			; frames the highlighted name rests before it scrolls, and at its end (~1s)
SCROLL_STEP = 7				; frames per character (NTSC 8.6, PAL 7.1 characters a second)

;@com.wudsn.ide.asm.outputfileextension=.rom

CARTFG_START_CART      = $04       ;Flag value: Jump via CARTAD and then via CARTCS.

COLDSV = $E477				; Coldstart (powerup) entry point
CH = $2FC				; Internal hardware value for the last key pressed
BOOT = $09
CASINI = $02
PORTA = $D300
PORTB = $D301
NMIEN = $D40E
PMBASE = $D407
SDMCTL = $22F
GPRIOR = $26F
PCOLR0 = $2C0
PCOLR1 = $2C1
PCOLR2 = $2C2
PCOLR3 = $2C3
COLOR1 = $2C5
COLOR2 = $2C6
COLOR4 = $2C8

HPosP0	equ $D000
HPosP1	equ $D001
HPosP2	equ $D002
HPosP3	equ $D003
HPosM0	equ $D004
HPosM1	equ $D005
SizeP0	equ $D008
SizeP1	equ $D009
SizeP2	equ $D00A
SizeP3	equ $D00B
SizeM	equ $D00C
Trig0	equ $D010				; (TRIG1 after it: the menu takes either port)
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
diag_banner = $558			; the cartridge's diagnostic line as it was when the menu started: 40 screen codes

	icl 'banner.inc'		; the banner in RAM (banner.asm: BN_ON, BN_OFF, BN_TEXT)

PMBuffer = $800
Player0Data = $A00
Player1Data = $A80
Player2Data = $B00
Player3Data = $B80
MissileData = $980			; (double-line resolution: missiles at PMBASE + $180)
grp_mark = $800				; a byte an entry: GET_DIR_ENTRY's $D501, 1 = the type list's line of the line above's group (output_entry; 0 from read_dir_ok on): PMBASE's first $180 bytes, which ANTIC never fetches in double-line resolution

; ************************ VARIABLES ****************************
num_dir_entries = $80
dir_entry	= $81
ypos		= $82
cur_ypos	= $83
top_item	= $84
cur_item	= $85
search_text_len	= $86
search_results_mode = $87	; 0 a folder, 1 a search's list, 2 the type list (OPEN_ITEM's answer 9: pick_list)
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
bank3_mask	= $a0	// "K=48K" on the switch line: 0 blank, $7F normal (bank 3 RAM off), $FF its "48K" inverse (on): bank3_answer
ball_was	= $a5	// 2 bytes, a port each: its stick lines a look ago, 1 down (sticks)
ball_is		= $a7	// 2: bit 7 a trak-ball has shown itself there, bit 0 a direction's line has changed alone once
ball_roll	= $a9	// 2: its edges since the last line: left and right, up and down
ball_line	= $ab
ball_edge	= $ac
ball_ways	= $ad
ball_port	= $ae
ball_step	= $af	// a line for the menu to go: stick_input's bits
ball_gap	= $b0	// frames to the next
back_ok		= $a2	// the list is a folder's, a search's or the type list: stick left on its first entry goes back as B does (read_dir_ok)
bank3_rem	= $a1	// at the menu's start: a 32K 400/800 (the probe said "free"): bank 3's start-up step follows (bank3_remembered)
diag_on		= $9f	// the timing and diagnostic lines (key ?, show_diag): 1 = shown, 0 = hidden
list_row	= $a3	// the list's first row: DIR_START_ROW; the type list's (mode 2) one lower, under its header (read_dir_ok)
cur_rows	= $a4	// the bar's rows: 1, or a type list group's lines (draw_cursor; v0.3.10)

; XEX loader stuff from Jon Halliday/FJC
LoaderAddress	equ $700
VER_MAJ		equ $01
VER_MIN		equ $02
FMSZPG		equ $43
RTCLOK		equ $12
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
RAMTOP		equ $6A
ATRACT		equ $4D		; the OS's attract mode: its count, colours cycling from $80
VIMIRQ		equ $0216	; IRQ vector: every IRQ, before the OS sorts them out
CDEVIC		equ $023A	; SIO command frame: device, command, aux1, aux2
RAMSIZ		equ $02E4
MEMTOP		equ $02E5
DDEVIC		equ $0300	; DCB: device ($31 disks, $40 printer), then DUNIT
DSTATS		equ $0303	; DCB: bit 7 data to device, bit 6 data from device
STACKP		equ $0318	; SIO: stack pointer at entry
AUDC1		equ $D201
RANDOM		equ $D20A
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
EOF		= 136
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
	mva #BN_TEXT COLOR1	; white text on black, the banner's black
	lda #0
	sta COLOR2
	sta COLOR4
	mva #3 BOOT ; patch reset - from mapping the atari (revised) appendix 11
	mwa #reset_routine CASINI
	
        jsr display_boot_screen
	jsr copy_wait_for_cart
	jsr copy_reboot_to_selected_cart
	jsr setup_pmg
	jsr init_joystick
	jsr do_bus_scan
	jsr do_ram_probe
	jsr banner_load		; (after the scan and the probe: they turn NMIs off)

; Remember, BASIC for disk images and the printer: the cartridge keeps them
; (through RESET, and with Remember on through power-off too). Row 23, the
; switch line, is drawn once they are known (get_switches)
	lda #0
	sta option_was		; OPTION held from the start isn't a tap
	tax
	lda #CART_CMD_REMEMBER
	jsr wait_for_cart_p
	jsr get_switches
	lda $D501		; bit 4: a 32K 400/800: bank 3 RAM on by itself, after
	and #$10		; K's self-test, before anything starts (bank3_remembered)
	sta bank3_rem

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
	lda $D503		; READ_CUR_DIR: 1 in a folder (SEARCH, the type list: anything, its list
	ora search_results_mode	; goes back too): stick left is then B, else a page back
	sta back_ok
	lda search_results_mode	; mode 2 (%10): the list a row lower (show_diag draws its header there)
	and #2
	lsr			; (C = 0)
	adc #DIR_START_ROW
	sta list_row
	lda $D502
	sta num_dir_entries
	lda $D504		; the bar's entry: the file opened last, the folder come from; else 0
	sta cur_item
	lda #0
@	sta top_item		; its page
	clc
	adc #ITEMS_PER_PAGE
	bcs @+
	cmp cur_item
	bcc @-
	beq @-
@	lda #0
	tax
@	sta grp_mark,x		; no line marked till it's listed (output_entry): one not on
	inx			; this page reads 0 (draw_cursor)
	bne @-

; display_directory
display_directory
	jsr clear_screen
	lda num_dir_entries
	bne dir_ok
	jsr output_empty_dir_msg
	jsr hide_pmg_cursor
	jmp diag
dir_ok	jsr output_directory
	jsr draw_cursor
diag	jsr show_diag		; (row 4; over the list's first row while '?' has it on)

main_loop
	jsr wait_for_vsync
	jsr scroll_tick
	jsr check_option
	jsr GetKey
	beq check_joystick
	cmp #'?' ; the timing and diagnostic lines, shown or hidden
	bne _nq
	jmp diag_pressed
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

_4	cmp #$1B ; esc: Find (the type list: back)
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
; a page on or back, as in the text reader: '*' and '+', with CTRL too (cursor right
; and left); B is "back"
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

	lda stick_input		; left: a page back, on the first page to its first entry,
	and #$04		; and only from there back as B where B goes back (a
	beq @+			; folder, a search's list, the type list: back_ok); right: a page on
	lda top_item
	ora cur_item
	bne _pgb
	lda back_ok
	beq _pgb
	jmp back_pressed
@	lda stick_input
	and #$08
	beq to_main_loop
	jmp page_fwd_pressed
	
to_main_loop
	jmp idle

down_pressed			; the next line of another group (a type list's group's lines go together: grp_mark)
	ldx cur_item
@	inx
	cpx num_dir_entries
	bcs to_main_loop
	lda grp_mark,x
	bne @-
	txa
	pha
	jsr scroll_restore	; (the line it was on)
	pla
	sta cur_item
; do we need to page down? (a folder's lines are a group each: one line on)
	sec
	sbc top_item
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
; single row up (into a group: draw_cursor takes its first line)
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
	cmp #8
	beq cas_loaded
	cmp #9
	beq pick_list
	; if we get here, there was an error
	jsr display_error_msg_from_cart
	jmp read_current_directory
directory_changed
	jmp read_current_directory
; a cartridge image without a header that may be one of several types: the
; cartridge has their list where the folder's was ($D502 how many lines, $D503
; 1), the guess's group first, a line a type, a group's lines together (v0.3.10:
; one bar over them, up and down a group at a time: grp_mark, draw_cursor); it's
; listed as a search's is (mode 2: its header on row 5, the list from row 6, its
; keys on the help line; ESC, B and the stick's left go back to the folder), and
; RETURN or fire starts the highlighted group as its fullest type (OPEN_ITEM n)
pick_list
	mva #2 search_results_mode
	jmp check_read_dir
file_loaded
	jsr dl_quiet
	jmp reboot_to_selected_cart
xex_loaded
	jmp launch_xex
; a CAS file: the cartridge has the tape at its first record (CasBoot)
cas_loaded
	jsr disable_pmg
	jsr copy_XEX_loader
	ldy #.len[CasBoot]
@	lda CasBootAt-1,y
	sta CasBoot-1,y
	dey
	bne @-
	jmp CasBoot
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

; nothing pressed: after two minutes (the OS counts them, 256 fields a step: a key and init_joystick's awake clear its
; count) the screen saver, the cartridge's, launched as a video is. Not over a search's list, which would be lost
idle
	lda ATRACT
	cmp #28
	bcc @+
	lda search_results_mode
	bne @+
	mva RANDOM $D502
	ldx cur_item
	lda #CART_CMD_SAVER
	jsr wait_for_cart_p
	jmp opened
@	jmp main_loop

back_pressed
	lda search_results_mode	; a search's list or the type list: the folder again
	bne exit_search_results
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

; '?': the diagnostics: 0 hidden, 1 the banner and the scan's map, 2 the
; banner and the RAM line (over the list's first row: show_diag), 0 again:
; the list again. The highlighted name goes short first: no scrolling while
; '?' is on (scroll_tick)
diag_pressed
	jsr scroll_restore
	ldx diag_on
	inx
	cpx #3
	bcc @+
	ldx #0
@	stx diag_on
	txa
	bne @+
	jmp display_directory
@	jsr show_diag
	jmp main_loop

; K ("K=48K" on the switch line, on a 32K machine): bank 3 RAM. On a 400/800 with 32K (the RAM probe: do_ram_probe)
; the cartridge can be the RAM at $8000-$BFFF for what is started next, a
; disk image, an XEX or X=Boot, so the machine has 48K. The cartridge
; switches it over if it may; the mark shows it (bank3_answer), the RAM line
; ('?' twice) why not. On by itself at every start of the menu
; (bank3_remembered) unless K has switched it off. Before it is on the
; cartridge's RAM is tested from here (below): the first time anything
; reads what it drives.
bank3_pressed
	ldx #1
	lda #CART_CMD_BANK3
	jsr wait_for_cart_p
	jsr bank3_answer
	jsr show_diag		; (the RAM line, while '?' shows it)
	jsr scroll_restore
	jmp main_loop

; Bank 3 RAM at the menu's start (bank3_rem: REMEMBER's bit 4, on a 32K
; 400/800): switched on as K does, after the same self-test, unless K has
; switched it off. Nothing waits for it: a remembered item starts with bank
; 3 as this decided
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
; Then $D501 is the mark's mask (bank3_mask): "K=48K" on the switch line,
; ANDed with it: 0 blank (not a 32K 400/800 whose probe said "free"), $7F
; as it is (off), $FF with "48K" in inverse (on), as the other switches.
; With a mark the RAM line's columns RAM_TAIL-39 come at $D502+RAM_TAIL: the
; self-test's result or the sample point over 57 (ram_map, '?' twice).
; Without one $D502 is 0, or after a watchdog reboot what went wrong
RAM_TAIL = 33				; (a "free" RAM line is 33 characters: the firmware's BANK3_TAIL_COL)
.proc	bank3_answer
	lda $D501
	cmp #2
	bne mark
	sei
	lda #0
	sta NMIEN
	ldx #2
	jsr do_ram_probe.region
	lda text_out_len
	sta $D510
	lda #$C0		; the banner's DLI and the OS's VBI back on
	sta NMIEN
	cli
	ldx #2
	lda #CART_CMD_BANK3
	jsr wait_for_cart_p
	jmp bank3_answer	; (its answer: never 2 again)
mark	sta bank3_mask
	jsr show_switches
	ldx #RAM_TAIL
	lda $D501
	beq @+
	jmp do_ram_probe.ram_text
@	lda $D502
	beq @+
	jmp display_error_msg_from_cart
@	rts
	.endp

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
; removes the last one. On a tune they are the playlist's (/PLAYLIST.M3U). $D501 = 1 if
; the list changed: the page is listed again, for the tags left of the names
add_drive_pressed
	lda #CART_CMD_ADD_DRIVE
	dta $2C			; (BIT abs: over the next lda)
remove_drive_pressed
	lda #CART_CMD_REMOVE_DRIVE
	ldx cur_item
	jsr wait_for_cart_p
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

; an XEX (OPEN_ITEM's or RESUME's answer 2): its size at $D502-$D505 into the
; loader (LoaderSize): the cartridge's feed is the file's pages from flash, with
; no size in front
launch_xex
	jsr disable_pmg
	jsr copy_XEX_loader
	ldy #3
@	lda $D502,y
	sta LoaderSize,y
	dey
	bpl @-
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
	jsr BN_ON
	jsr display_error_msg_from_cart
	jmp read_current_directory
atr_400_ok
	jsr copy_reboot_to_atr400
	jmp reboot_to_atr400
		
search_pressed
	lda search_results_mode	; the type list (mode 2): ESC goes back, as B
	cmp #2
	bne @+
	jmp back_pressed
@	jsr output_search_box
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
	ldx #ball_gap-ball_was
@	sta ball_was,x		; (and the rest of sticks')
	dex
	bpl @-
	mva #$0F ball_ways
	rts
	.endp

.proc read_joystick
	mva #0 trigger_pressed
	mva #0 stick_input
	
	lda stick_timer
	beq @+
	dec stick_timer

@	
	lda Trig0		; port 1 or 2 (0 = pressed)
	and Trig0+1
	cmp trigger_state
	bne trigger_change	; trigger change

	lda ball_gap
	beq @+
	dec ball_gap
	bne @+1
@	lda ball_step
	beq @+
	sta stick_input		; a trak-ball's line on: every third frame at most
	mva #0 ball_step
	mva #3 ball_gap
	bne awake		; (always)
@	lda ball_ways		; port 1 or 2 (a bit 0 = that way)
	cmp stick_state
	bne stick_change	; stick change
	ldy stick_timer
	beq stick_change
	rts
stick_change
	sta stick_state
	ldy #8
	sty stick_timer
	eor #$0F
	sta stick_input
	bne awake		; moved
	rts
trigger_change			; trigger has either gone up or down
	sta trigger_state
	cmp #0
	bne done
	mva #1 trigger_pressed
awake	lda #0			; the OS's attract mode off, as a key does (the OS
	sta ATRACT		; never clears it for the stick or the trigger)
done
	rts
	.endp

; Both ports' sticks to ball_ways, as STICK0 has one (0 = that way), all through the wait for the next frame. A
; trak-ball (switched to trak-ball) shows itself, as on the cartridge (vpad.c, vpad_ways: the rule and why): its motion
; line (down, right) changes while its direction's (up, left) is down, which no stick's does. Its lines are no ways then:
; every BALL_EDGES edges, 4 counts, are a line for the menu (ball_step) the way it is rolled. A direction's line that
; changes twice with no motion between is a stick again. Read once a frame, a roll of 60 counts a second stood still
BALL_EDGES = 8
.proc	sticks
	mva #$0F ball_ways
	lda PORTA
	eor #$FF
	sta ball_port
	:4 lsr
	ldy #1
port	sta ball_line
	eor ball_was,y
	beq known		; (as it was)
	and #$0A
	beq alone
	lsr
	sta ball_edge		; a motion line changed: bit 0 left and right's, bit 2 up and down's
	and ball_line
	and ball_was,y
	beq @+
	lda #$80
@	ora ball_is,y
	and #$80
	sta ball_is,y
	bpl known
	ldx #0
axis	lsr ball_edge
	bcc next
	lda ball_line
	and minus,x		; its direction's line: down is left, up
	beq @+
	dec ball_roll,x
	dec ball_roll,x
@	inc ball_roll,x
	lda ball_roll,x
	cmp #BALL_EDGES
	beq step
	cmp #[256-BALL_EDGES]
	bne next
step	asl			; (carry: minus)
	lda way,x
	bcs @+
	asl
@	sta ball_step
	lda #0			; (the other way's drift is forgotten)
	sta ball_roll
	sta ball_roll+1
next	lsr ball_edge
	inx
	cpx #2
	bcc axis
	bcs known		; (always)
alone	lda ball_is,y
	lsr
	lda #0
	bcs @+			; the second time: a stick
	lda ball_is,y
	ora #1
@	sta ball_is,y
known	lda ball_line
	sta ball_was,y
	lda ball_is,y
	bmi @+
	lda ball_line
	eor #$0F
	and ball_ways
	sta ball_ways
@	dey
	bmi @+
	lda ball_port
	and #$0F
	jmp port
@	rts
minus	.byte 1,4
way	.byte 4,1		; left, up; twice that right, down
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

; Row 23 (SWITCH_ROW), the switch line: the switches the cartridge keeps, each
; beside its key, and each one's word in inverse while it is on: BASIC
; (a tap of OPTION, check_option), PRINTER (key P), REMEMBER (key R) and,
; on a 32K 400/800 only (blank on others), 48K (key K: bank 3 RAM,
; bank3_mask). Drawn when the menu has asked the cartridge (get_switches,
; bank3_answer) and again at each change, not every frame; with its own
; pointer, so it can be called whatever the text routines are doing with theirs.
.proc	show_switches
	clc
	lda sm_ptr
	adc #<[SWITCH_ROW*40]
	sta sw_ptr
	lda sm_ptr+1
	adc #>[SWITCH_ROW*40]
	sta sw_ptr+1
	ldy #39
copy	lda switch_text,y
	cpy #SW_K
	bcc put
	and bank3_mask
put	sta (sw_ptr),y
	dey
	bpl copy
	lda basic_on
	ldy #SW_BASIC+4
	ldx #5
	jsr mark
	lda printer_on
	ldy #SW_PRINTER+6
	ldx #7
	jsr mark
	lda bank3_mask		; ($FF: bit 7 to bit 0)
	asl
	rol
	ldy #SW_K+4
	ldx #3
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
SW_PRINTER = 16
SW_REMEMBER = 26
SW_K = 35			; ("K=48K": "48K" from 37)
; (double quotes: screen codes)
switch_text
	.byte " Option=BASIC P=PRINTER R=REMEMBER K=48K"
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
@	lda VCount
	beq @+
	cmp #124
	bcs @-			; (from line 248 on nothing but the beam: line 0's count is two lines long)
	jsr sticks
	jmp @-
@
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
	
; Before a cartridge's cold start: ANTIC's display list DMA off in this list's first blank lines. The OS's cold
; start turns it off anyway, and ANTIC then repeats the instruction it had last. After a vertical blank (the
; start came straight after one) that is the list's JVB, as a jump: a program that turns the DMA on again in
; the first cycles of a scan line, after the instruction's slot (cycle 1) and before the address's (6 and 7),
; gets that jump run with the first two bytes of its own display list as the address, and its display never
; shows. TheCart's test images do, on an 800 with RAM to $9FFF (bank 3 under an 8K cartridge: the OS clears 8K
; more, and their write to DMACTL comes at cycle 3 of a line instead of 101; docs/cart-survey.md, v0.2.20).
; Turned off in scan lines 12-13, ANTIC has $70 to repeat: no jump, no address, no DLI
.proc	dl_quiet
	lda #6
@	cmp VCOUNT
	bne @-
	lda #0
	sta $D400		; DMACTL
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
	mva list_row ypos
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
; 36 characters (NAME_WIDTH) at $D502 (longer names shortened in the middle, so that the
; extension shows) and, at $D528 (ENTRY_TAG), what goes left of it: "DIR" for a folder,
; "D1:"-"D4:", " 5:"-" 9:" or " 0:" for a disk image in the drive list, or
; nothing; and at $D501 1 for a type list's line of the line above's group
; (grp_mark: draw_cursor)
.proc	output_entry
	lda #CART_CMD_GET_DIR_ENTRY ; request from mcu (the entry number goes to $D500)
	jsr wait_for_cart_p
	lda $D501
	ldx WFC_PARAM		; (the entry: wait_for_cart_p keeps it)
	sta grp_mark,x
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
	lda diag_on		; (not while '?' has the list's first row)
	bne done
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
 ROM as it serves it (the firmware's copy; here there is only 'TXT1', a
 mark the firmware no longer looks for: rom.h is in its image), and changes it after
 ANTIC's last screen fetch of a frame. Here the screen is pointed at the
 page, and then only the keys are read: - and = (with or without CTRL: the
 Atari's cursor up and down) or the stick up and down move one line; + and
 * (with or without CTRL: cursor left and right) or the stick left and
 right move a page back and on; ESC or fire leave.
 The screen: the address in the OS's display list (GRAPHICS 0: three
 blank-line instructions, then $42 and the screen's address, bytes 4 and 5)
 is changed to the page, in the vertical blank; the list itself stays the
 OS's, in RAM, and so does the menu's screen, which is back as it was when
 the address is put back (SAVMSC, sm_ptr). The banner and the PMG are off
 meanwhile (disable_pmg: the OS's display list again), on again after.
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
	jsr disable_pmg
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
	jsr setup_pmg
	jsr BN_ON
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

; the bar on cur_item's group (v0.3.10: a type list's group of lines, marked
; in grp_mark; a folder's line alone): from its first line (cur_item goes
; there), cur_rows lines
.proc 	draw_cursor
	ldx cur_item
@	lda grp_mark,x
	beq @+
	dex
	bne @-			; (line 0 is never marked)
@	stx cur_item
	ldy #1
@	inx
	cpx num_dir_entries
	bcs @+
	lda grp_mark,x
	beq @+
	iny
	bne @-			; (always)
@	sty cur_rows
	lda cur_item
	sec
	sbc top_item
	clc
	adc list_row
	sta cur_ypos
	jsr scroll_restore.reset	; a new line is highlighted
	jmp draw_pmg_cursor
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
	
/*
 The banner (banner.asm, from tools/mkbanner.py; the cart has it as
 banner.h): the cart sends it a chunk at a time (CART_CMD_BANNER, $D500 = the
 chunk: $D501 its length, 0 after the last, $D502 its address less 1, its
 bytes from $D504) into RAM below the OS's screen, and BN_ON shows it: rows
 0-4 of the screen are the art from then on, the DLI's kernel colouring it
 line by line.
*/
.proc	banner_load
	ldx #0
chunk	lda #CART_CMD_BANNER
	jsr wait_for_cart_p
	ldy $D501
	beq on
	lda $D502
	sta tmp_ptr
	lda $D503
	sta tmp_ptr+1
@	lda $D503,y
	sta (tmp_ptr),y
	dey
	bne @-
	ldx WFC_PARAM		; (the chunk's number: wait_for_cart_p keeps it)
	inx
	bne chunk		; (always)
on	jmp BN_ON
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

	mva #$F SizeM		; missiles 0 and 1, quad width, in players 0's and 1's
	mva #$C0 HPosM0		; colour: the bar's last four columns (36-39), after the
	mva #$C8 HPosM1		; players' 4-35
	
	mva #$1 GPRIOR
	mva #$3 GRACTL		; (the cursor, and the banner's star: banner.asm)
	rts
	.endp

; before anything else has the screen: the reader, and every hand-over to a
; program, which then finds the OS's display list, NMIEN and DLI vector
.proc	disable_pmg
	jsr BN_OFF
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
	
; the cursor's bar off: the PMG memory of the text rows cleared (bytes 23-127:
; scan lines 46 on), not the banner's star (player 3's bytes 16-22, banner.asm)
.proc	hide_pmg_cursor
	lda:cmp:req 20	; wait vbl
	lda #0
	ldy #127
@	sta Player0Data,y
	sta Player1Data,y
	sta Player2Data,y
	sta Player3Data,y
	sta MissileData,y
	dey
	cpy #22
	bne @-
	rts
	.endp
	
.proc	draw_pmg_cursor
	jsr hide_pmg_cursor

	lda #$C ; offset row 0
	ldy cur_ypos
	clc
@	adc #4	; skip character lines
	dey
	bpl @-
	tay

	lda cur_rows		; 4 bytes a row (double-line resolution), cur_rows rows (draw_cursor)
	asl
	asl
	tax
@	lda #$FF ; draw
	sta Player0Data,y
	sta Player1Data,y
	sta Player2Data,y
	sta Player3Data,y
	lda #$0F ; (missiles 0 and 1)
	sta MissileData,y
	iny
	dex
	bne @-
	rts
	.endp

; (rows 0-4 of the OS's screen don't show: the banner is there, banner.asm)
.proc	display_boot_screen
	ldx #39			; the cartridge's diagnostic line as it is now: the bus
@	lda diag_text,x		; measurement at power-on, the command log after RESET
	sta diag_banner,x	; (it changes with every command)
	dex
	bpl @-
	mva #0 text_out_x
	mva #HELP_ROW text_out_y
	mwa #menu_text_bottom text_out_ptr
	mva #40 text_out_len
	jsr output_text_internal
	lda #0
	sta diag_on		; the menu starts quiet
	sta bank3_mask		; (K=48K: blank until bank3_answer)
	sta search_results_mode	; (no search yet: page 0 may be a program's after RESET)
	jmp show_diag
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

	
; the error box's wait: a key or fire, newly pressed (read_joystick's edge: the
; fire that opened the file was counted by the main loop, so held on it doesn't
; count). A look a frame, as the main loop: the button's bounce as it lets go
; of that press isn't a new one
.proc	wait_key
	mva #$FF CH		; set last key pressed to none
@	jsr wait_for_vsync
	jsr read_joystick
	lda trigger_pressed
	bne done
	ldx CH
	cpx #$FF
	beq @-
done	mva #$FF CH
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
 A search's list says so on the help line (row 22): "[Search results]" in
 the place of "X=Boot Esc=Find" (the keys still work; the type list of a
 cartridge image without a header, mode 2: " X=Boot Esc=Back", for ESC goes
 back there, and its header "Select ROM/BIN type" on row 5, the list from row
 6: list_row; v0.3.9). And the diagnostics,
 '?' (diag_on 1 and 2, the main loop), over the list's first two rows (5,
 6): the cartridge's diagnostic line (the bus measurement or the command
 log: it writes the first 22 characters of diag_text in this ROM;
 diag_banner is what was there when the menu started), then the
 bus timing scan's map, or the RAM probe's line; the list is drawn again
 when '?' hides them. Every listing calls this after the list. The menu
 starts with them hidden (display_boot_screen), after RESET too.
*/
SEARCH_COL = 24				; the help line's "X=Boot Esc=Find", 16 characters
.proc	show_diag
	mva #HELP_ROW text_out_y
	mva #SEARCH_COL text_out_x
	mva #16 text_out_len
	mwa #menu_text_bottom+SEARCH_COL text_out_ptr
	ldx search_results_mode
	beq @+
	mwa #search_results_text text_out_ptr
	dex
	beq @+
	mwa #pick_type_text text_out_ptr	; (mode 2: the type list: its keys, then its header on row 5 in the names' columns)
	jsr output_text_internal
	mva #4 text_out_x
	mva #DIR_START_ROW text_out_y
	mva #(.len pick_head_text) text_out_len
	mwa #pick_head_text text_out_ptr
@	jsr output_text_internal
	lda diag_on
	beq done
	mva #0 text_out_x
	mva #DIR_START_ROW text_out_y
	mva #40 text_out_len
	mwa #diag_banner text_out_ptr
	jsr output_text_internal
	inc text_out_y
	mwa #scan_map text_out_ptr
	lda diag_on
	lsr
	beq @+
	mwa #ram_map text_out_ptr
@	jmp output_text_internal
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
 kept in ram_map as screen codes ('?' twice shows it on row 5; bank3_answer
 adds its tail on a 32K machine). On an XL/XE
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
text	ldx #0
; the line at $D502, columns X-39, into ram_map as screen codes (0: blank;
; bank3_answer: the tail from RAM_TAIL)
ram_text
@	lda $D502,x
	beq keep
	cmp #96			; ASCII to screen codes, as output_text
	bcs keep
	sec
	sbc #32
keep	sta ram_map,x
	inx
	cpx #40
	bne @-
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
; the diagnostics' row 5 ('?', show_diag): the cartridge writes its
; diagnostic line over the first 22 of these 40 blanks (tools/mkrom.py puts
; their place in rom.h: A8PicoCart_rom_diag_text); diag_banner keeps them as
; they were at the menu's start
	.local diag_text
	.byte "                                        "
	.endl
; row 22 (HELP_ROW), in inverse: the keys ('?', the diagnostics, isn't here: for developers)
	.local menu_text_bottom
	.byte "Ret=Run < >=Drive B=Back X=Boot Esc=Find"*
	.if .len menu_text_bottom <> 40
	.error "the help line is 40 characters"
	.endif
	.endl
	.local search_results_text	; ... a search's list: its end (SEARCH_COL), show_diag
	.byte "[Search results]"*
	.endl
	.local pick_type_text		; ... the type list of a cartridge image without a header (mode 2: ESC goes back)
	.byte " X=Boot Esc=Back"*
	.if .len pick_type_text <> 16
	.error "the help line's end is 16 characters"
	.endif
	.endl
	.local pick_head_text		; ... and its header, row 5 from column 4 (show_diag)
	.byte "Select ROM/BIN type"*
	.endl
	.local starting_text
	.byte 'Starting '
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
LoaderSize	.dword 0	; the file's size: launch_xex puts it here (ClearRAM and the zero page's clear leave it)



; Everything beyond here can be obliterated safely during the load
	
//
//	Loader initialisation
//
	
	.proc InitLoader
	sei
	lda #CART_CMD_ACTIVATE_CART
	sta $D5DF
on					; (CasBoot comes in here)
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
	lda LoaderSize,y
	sta FileSize,y
	dey
	bpl @-
	lda #$FF			; the next byte page 0's first: BufIndex wraps at the first read, and with it the
	sta ReadBuffer.BufIndex		; page, from $FFFF (whose pointer nothing reads)
	sta ReadBuffer.SegmentLo
	sta ReadBuffer.SegmentHi
	rts
	.endp

	
	
	.proc BASICOff
	mva #$01 $3f8
	lda RAMSIZ		; RAMTOP for E: (OpenEditor): $C0 where this ROM leaves RAM behind: the OS counted
	cmp #$A0		; $A0 under it (48K, an XL/XE). Less is a 16K or 32K machine: nothing is at $A000
	bcs top			; then, the program's screen was nowhere;
	bit bank3_mask		; the OS's count stays, unless the cartridge is the RAM at $8000-$BFFF from
	bpl set			; here on ("K=48K" on: $FF; InitLoader clears the byte only after this)
top	lda #$C0
set	sta RAMTOP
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
 cartridge: a tap of OPTION turns BASIC on or off ("BASIC" in the
 menu's bottom row; off at power-on). The stub reads it from AW_SHOW (bit 2), not from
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

; ************************ CAS FILES ****************************
/*
 A CAS file is a program for the OS's cassette boot in a container ('data'
 chunks of 128-byte records: cas.h). Nothing waits for, plays or times a
 tape: the cartridge hands the records over one at a time, straight from the
 file, through the disk trap's hand-over in the $D5xx window (AtrIrq.hooked
 to its rts), and the tape stands still in between. OPEN_ITEM looks part 1
 through and answers 8; cas_loaded runs CasBoot from page 6 (page 1 is the
 stack's, and no record has come yet: LOAD may be anywhere). It sends
 ACTIVATE, hides the cartridge once the window is there, sets the machine up
 with the XEX loader's InitLoader (copied to $0700: GINTLK, BASIC off, E:
 again, RAM cleared), puts VVBLKI on TapeVbi and goes into the window, which
 has all that runs from here on:
 1. Part 1, the boot file: TapeVbi.load asks for a record until the status has
    bit 7. The cartridge says where each goes, LOAD and on (atr_tpl.c's copy
    routine has the address in it); after NREC records it reads one more, the
    end-of-file record, as the OS does ($F35E / $C61B), into the C: handler's
    buffer at $03FD, and ends the loop. The handler's variables for it are at
    AW_DCB+6 from the start: CasBoot stores them.
 2. TapeRun: what the OS does after a cassette boot's last record (OS rev. A
    and B / XL OS rev. 2: the same code at other addresses):
      DOSINI = INIT, from the header        $F323 / $C5DE (CasBoot)
      JSR LOAD+6 (CLC, LOAD+6 to $04/$05,   $F361, $F36C / $C61E, $C629
        JMP ($0004))
      carry set: no boot                    $F364 / $C621 (the OS: BOOT ERROR)
      JSR (DOSINI)                          $F366 / $C623
      BOOT? = 2 (INC, then ASL)             $F369, $F3D6 / $C626, $C695
      CASINI = DOSINI                       $F3D8 / $C697
      JMP (DOSVEC), the cold start's end    $F220 / $C426
    BOOT? is 0 until then, as after the OS's cold start (the menu leaves 3,
    with CASINI at its RESET routine, gone with the menu). Most boot files
    never return from LOAD+6.
 3. Part 2 is the program's own business: it reads C: or calls SIOV with
    device $60. SIO sends no command frame for a tape, so nothing like the
    disk trap's VIMIRQ sees it; it sets CASFLG to $FF (a read alone does,
    after STACKP and CRITIC: $EBB3 / $EBD4) and then waits 10 or 120 frames
    for the tape to run ($EBCB / $EBEC). TapeVbi finds it there.
    C:'s open for reading beeps, takes its key and then waits 576 frames for
    the leader, on timer 3, with 3 in its flag ($EF74-$EF7F / $FD13-$FD1E):
    TapeRun.lead ends that wait in its first frame. The flag alone won't: the
    OS's VBI sets it to $FF in each frame that the timer runs, 0 in the last
    ($E85B-$E866 / $E836-$E841 / $C18F-$C19A). So the 3 is there for one VBI
    only, and that one puts the timer on its last frame: flag and timer are
    then 0, as after the whole wait. No other place in the three ROMs has 3
    there (the open for writing: $FF), and a program's own timer 3 goes on
    unless it starts with just that.
 See docs/atr-400-800.md, "Tapes".
*/
DOSVEC		= $0A
BPTR		= $3D		; the C: handler's: BPTR, FTYPE, FEOF
BLIM		= $028A
CASFLG		= $030F		; SIO: $FF once it reads a cassette record, 0 for any other device
DAUX2		= $030B
CDTMV3		= $021C		; the OS's timer 3, frames
CDTMF3		= $022A		; its flag: 0 once it has run out
VVBLKI		= $0222
PACTL		equ $D302	; PIA CA2 = the cassette's motor: $34 on, $3C off
SYSVBV		equ $E45F
SETVBV		equ $E45C

; ---- the text reader's page, $B400-$B7BF (reader) ----
; The cartridge keeps the page here in its copy of this ROM. 'TXT1' was the
; mark of a ROM with a reader: the firmware no longer looks for it. CasBoot and the window's
; pieces for a tape follow it: the ROM is laid out in the order of its addresses
	.if * > READER_PAGE
	.error "the code runs into the text reader's page"
	.endif
	org READER_PAGE
	.byte 'TXT1'
	.if [READER_PAGE & $F000] <> [[READER_PAGE + 24*40 - 1] & $F000]
	.error "the text reader's page must lie inside one 4K block"
	.endif
	org READER_PAGE + 24*40 - 1	; (a byte here makes MADS fill up to it)
	.byte $FF
CasBootAt
	opt f-
	org AtrStubAddress
	opt f+
.local	CasBoot			; (run at $0600)
	ldx #$FF		; the stack as the OS's cold start leaves it
	txs
	sei			; to InitLoader's cli: no deferred VBI may look at GINTLK
	lda #CART_CMD_ACTIVATE_CART
	sta $D5DF
@	lda AW_SIG		; (as RebootToAtr400Code)
	cmp #'A'
	bne @-
	lda AW_SIG+1
	cmp #'8'
	bne @-
	inx
	stx AW_SHOW		; RD5 low: this ROM is gone from here on
	stx BOOT
	stx CASFLG
	jsr InitLoader.on
	mwa AW_DCB+4 DOSINI	; the header is there until the first request: INIT
	mwa TapeRun.at+1 $04	; LOAD+6
	ldx #2			; the C: handler's with the record after part 1
@	lda AW_DCB+6,x
	sta BPTR,x
	dex
	bpl @-
	mva AW_DCB+9 BLIM
	lda #$FD		; load's jsr, on the empty stack, for done's rts
	sta STACKP
	ldy #<TapeVbi
	ldx #>TapeVbi
	lda #6
	jsr SETVBV
	jmp TapeVbi.load
.endl
	opt f-
	org CasBootAt + .len[CasBoot]
	opt f+

; ---- the window's pieces for a tape ----
; The firmware lays them over its copy of the window (atr400_run): TapeVbi in
; the place of AtrIrq's start, up to hooked, TapeRun in AtrReset's and
; AtrInstall's: a tape session takes no disk, and RESET isn't hooked
TapeHeadAt
	opt f-
	org AtrIrq
	opt f+
.local	TapeVbi			; VVBLKI
	tsx			; over an IRQ or a DLI (I set) it leaves things alone,
	lda $0104,x		; as the OS's deferred VBI does ($0104,X: P, the return
	and #4			; address after it: the NMI has pushed A, X, Y too)
	bne chain
	lda DDEVIC		; is SIO waiting for a tape's record? (DDEVIC: a
	cmp #$60		; game that keeps the OS's VBI may use the rest of
	bne chain		; page 3 for its own)
	ldy CASFLG
	iny
	bne chain
	lda Critic
	beq chain
	sty CASFLG		; once a record; CRITIC off now, so that a load has
	sty Critic		; its deferred VBIs
	lda #<AtrIrq.hooked	; the NMI's RTI goes to the hand-over, not back
	sta $0105,x		; into SIO: done leaves by STACKP, as SIO does. Its
	lda #>AtrIrq.hooked	; timer runs out later and sets TIMFLG, unread
	sta $0106,x
	lda DAUX2		; the motor as SIO leaves it: on for short gaps
	bmi chain
	lda #$3C
	sta PACTL
chain	jmp TapeRun.lead	; (there: no room here)

load	jsr AtrIrq.hooked	; part 1, a record a time (N: the status's bit 7)
	bpl load
	jmp TapeRun
.endl
	opt f-
	org TapeHeadAt + .len[TapeVbi]
	opt f+

TapeTailAt
	opt f-
	org AtrReset
	opt f+
.local	TapeRun
	clc			; (as the OS's sum leaves it)
at	jsr $FFFF		; LOAD+6: the firmware writes it in
	bcs x
	jsr ini
	ldx #2
	stx BOOT
@	lda DOSINI-1,x
	sta CASINI-1,x
	dex
	bne @-
x	jmp (DOSVEC)
ini	jmp (DOSINI)
lead	lda CDTMF3		; TapeVbi's end. 3: the first VBI of C:'s wait for
	eor #3			; the leader, 9.6 seconds; there is none here: the
	bne vbi			; timer's last frame, and the OS's VBI ends it
	sta CDTMV3+1
	lda #1
	sta CDTMV3
vbi	jmp SYSVBV		; the OS's VBI, always (up to AW_DCB: AW_SAVEIRQ and
				; AW_SAVEINI are AtrIrq's and AtrInstall's alone)
.endl
	opt f-
	org TapeTailAt + .len[TapeRun]
	opt f+

; The tape is over (nothing left but an end-of-file record, and no request for
; a while): the firmware puts this into the work area, idle then, and with one
; byte sends TapeRun.vbi's jmp here, to $D55F from $E45F. VVBLKI is the OS's
; again, unless the program has put its own in front: a VBI that ran on through
; the window would run into an empty bus, and jam, at the cartridge's button
TapeEndAt
	opt f-
	org AtrIrq.work+3
	opt f+
.local	TapeEnd
	lda VVBLKI+1
	cmp #>TapeVbi
	bne x
	mwa #SYSVBV VVBLKI
x	jmp SYSVBV
.endl
	opt f-
	org TapeEndAt + .len[TapeEnd]
	opt f+
TapePiecesEnd
	.if .len[TapeVbi] > AtrIrq.hooked - AtrIrq || .len[TapeRun] > AW_DCB - AtrReset || <TapeEnd <> <SYSVBV || .len[TapeEnd] > AW_WORKSIZE - 3 || * > $BCFF
	.error "the tape's pieces: over their places in the window, or into the work area's routines"
	.endif


; ---- the work area's routines (stored at $BD00) ----
/*
 The window ($D5xx) keeps a fixed part: AtrIrq's head, the hand-over (the
 DCB to the cartridge, AW_GO), the wait for the cartridge, SIO's exit with
 the wait for a VBI, and the RESET hook. Its work area, AtrIrq.work, the
 cartridge rewrites for each command while the 6502 waits in AtrIrq.wait: a
 copy of one of the routines below, its operands patched for the command
 (atr_tpl.c). The 6502 never runs bytes that change: it writes AW_GO only from the fixed part,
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
AW_WORKSIZE	= 49		; TplRead2, which runs on into AtrIrq.done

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
	clc
pneg	ldy #0			; 0: 256 bytes
	sty CHKSUM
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
ok				; AtrIrq.done is next: the work area is this long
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
	.if .len[TplRead2] <> AW_WORKSIZE
	.error "TplRead2 doesn't end where the work area does"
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
vbi	lda RTCLOK+2		; SIO is over but for the rts. The OS runs a VBI's
	and #7			; deferred part only between two calls: from a slow
	bne out			; drive one lands there now and then, but a load
	bit VCOUNT		; from here is over in a few frames and may get none
	bvs vbi			; (Mr. Robot, 175 sectors: a crash). So in every 8th
out	tya			; frame the first call that ends in lines 128-255
	rts			; (VCOUNT bit 6) waits for the VBI, at line 248. Back
				; to back a sector takes 46 to 113 lines: one does.
				; VCOUNT ends the wait with the VBI off, too. Y holds
				; the status, whatever that VBI's own SIO calls leave
				; in STATUS and DSTATS; tya: its N and Z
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

