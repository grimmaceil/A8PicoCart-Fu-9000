/**
 *    _   ___ ___ _       ___          _   
 *   /_\ ( _ ) _ (_)__ _ / __|__ _ _ _| |_ 
 *  / _ \/ _ \  _/ / _/_\ (__/ _` | '_|  _|
 * /_/ \_\___/_| |_\__\_/\___\__,_|_|  \__|
 *                                         
 * 
 * Atari 8-bit cartridge for Raspberry Pi Pico
 *
 * Robin Edwards 2023
 *
 * Needs to be a release NOT debug build for the cartridge emulation to work
 * 
 * Changes from UnoCart:
 * - Attempts to get S4/S5, RD4/RD5 MMU behaviour correct on 400/800
 *   https://forums.atariage.com/topic/241888-ultimate-cart-sd-multicart-technical-thread/page/10/#comment-4266797
 * - Adds 4k carts (CAR type 58)
 * - Adds Turbsoft carts (CAR types 50,51)
 * - Adds ATRAX 128k carts (CAR type 17)
 * - Adds Microcalc/Utracart (CAR type 52)
 * - Adds Standard 2k cars (CAR type 57)
 * - Adds Phoenix 8k cars (CAR type 39)
 * - Adds Blizzard 4k cars (CAR type 46)
 *
 * A8PicoCart-400-800 fork:
 * - Works with the stock Atari 400/800, whose cartridge pin S is RASTIME rather
 *   than PHI2: measures pin S at start-up and, on a 400/800, times each bus
 *   cycle from PHI2's falling edge instead (bus_timing.h, cart_engines.h).
 *   The XL/XE's menu and XEX loops are upstream's, unchanged.
 * - Every cartridge image, on both machines, is served from flash by one
 *   engine (bigcart.h, bigcart.c, bc800.S): upstream's loop for each type
 *   is gone (v0.2.16: a 400/800; v0.2.19: an XL/XE).
 * - Boots ATR files on a 400/800 ("400/800 ATR mode" below, atr_sio.c,
 *   docs/atr-400-800.md): the boot ROM traps the ROM OS's SIO routine for
 *   D1:-D4: and P:, core 1 serves the bus and core 0 the ATR files.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/irq.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/timer.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/psm.h"
#include "hardware/structs/vreg_and_chip_reset.h"

#include "ff.h"
#include "fatfs_disk.h"
#include "flash_fs.h"
#include "atari_cart.h"
#include "bus_timing.h"
#include "atr_sio.h"
#include "atr_dev.h"
#include "prn_files.h"
#include "atr_tpl.h"
#include "atx.h"
#include "cas.h"
#include "basic_rom.h"
#include "menu_names.h"
#include "remember.h"
#include "reset_sled.h"
#include "video.h"
#include "vplayer.h"
#include "nplayer.h"
#include "cplayer.h"
#include "bigcart.h"
#include "bank3.h"
#include "reader.h"
#include "nes_video.h"
#include "arena.h"
#include "vpad.h"

#define ALL_GPIO_MASK   	0x3FFFFFFF
#define ADDR_GPIO_MASK  	0x00001FFF
#define DATA_GPIO_MASK  	0x001FE000
#define CCTL_GPIO_MASK  	0x00200000  // gpio 21
#define PHI2_GPIO_MASK  	0x00400000  // gpio 22
#define RW_GPIO_MASK    	0x00800000  // gpio 23
#define S4_GPIO_MASK    	0x01000000  // gpio 24
#define S5_GPIO_MASK    	0x02000000  // gpio 25

#define S4_S5_GPIO_MASK 	0x03000000
#define CCTL_RW_GPIO_MASK 	0x00A00000

#define RD4_PIN         26
#define RD5_PIN         27

#define RD4_LOW             gpio_put(RD4_PIN, 0)
#define RD4_HIGH            gpio_put(RD4_PIN, 1)
#define RD5_LOW             gpio_put(RD5_PIN, 0)
#define RD5_HIGH            gpio_put(RD5_PIN, 1)
#define SET_DATA_MODE_OUT   gpio_set_dir_out_masked(DATA_GPIO_MASK)
#define SET_DATA_MODE_IN    gpio_set_dir_in_masked(DATA_GPIO_MASK)

#define RD_GPIO_MASK		((1u << RD4_PIN) | (1u << RD5_PIN))

// Was the last reset the cart's reset button (the Pico's RUN pin), not a
// power-on or a watchdog reboot (diag_reboot, cmd_watch; CHIP_RESET keeps
// HAD_RUN through those)?
bool atari_cart_button_reset(void)
{
	return !watchdog_caused_reboot() && (vreg_and_chip_reset_hw->chip_reset & VREG_AND_CHIP_RESET_CHIP_RESET_HAD_RUN_BITS);
}

/*
 Power-on, RD5 first. An 800's OS reads $A000 in its RAM test ~0.25ms after
 the 6502 starts (~35-40ms after power-on). If RD5 is still low then, the RAM
 there answers, the OS sizes RAM to 48K and never looks for a cartridge. With
 RD5 high the OS instead waits until its cartridge check, ~329ms after a cold
 start, before it needs the menu ROM; the bus floats until the cart serves it,
 which the OS tolerates (Altirra with the real OS ROMs: docs/atr-400-800.md,
 "The OS's deadlines for a cartridge"). So main() raises RD5 before anything else, and
 atari_cart_main() leaves RD4/RD5 alone. On an XL/XE it only makes TRIG3 agree
 a few ms sooner with what the cart will be.

 The 800 pulls RD4/RD5 down with 680 ohms (R108/R109, into the 74LS32 RAM
 disable gates): 4.9mA at 3.3V, more than the default 4mA pad drive.

 Not after the cart's reset button: then the Atari is running a program, and
 RD5 was low while the button was down (the Pico's pins float, the 800 pulls
 it down). It stays low until the cart serves $A000 again, some ms from now
 (emulate_reset_sled or emulate_boot_rom raise it): RD5 high with nothing
 driving the data bus would take the RAM at $A000 from under a 48K program
 and give it, and the OS's RESET, a floating bus instead.
*/
// RD4 as the machine holds it, read once before the cart drives it: an 800
// pulls it low (R108, 680 ohms); a cartridge in the 800's right slot ties
// it to +5V. High: a right slot cartridge is there, a ROM at $8000-$9FFF,
// and the cart must never be the RAM there (bank3.h: no verdict "free")
bool right_slot_seen;

void atari_cart_power_on(void)
{
	gpio_init_mask(RD_GPIO_MASK);	// SIO, input, output latch 0
	right_slot_seen = gpio_get(RD4_PIN);	// (the one read: before the pins become outputs, below)
	gpio_set_drive_strength(RD4_PIN, GPIO_DRIVE_STRENGTH_12MA);
	gpio_set_drive_strength(RD5_PIN, GPIO_DRIVE_STRENGTH_12MA);
	if (!atari_cart_button_reset())
		gpio_put(RD5_PIN, 1);		// RD4 low, RD5 high (the menu is an 8K cart)
	// Both outputs, as upstream, whatever RD4 read: whether this is a
	// 400/800, the only machine with a right slot, isn't known yet. An XL/XE
	// drives RD4 exactly as upstream does from here on (16K cartridges map
	// with it); on a 400/800 with a right slot cartridge atari_cart_main lets
	// RD4 go once measure_bus_timing has said so (right_slot_release)
	gpio_set_dir_out_masked(RD_GPIO_MASK);
}

// main() found no Atari clock: we're on USB, so stop driving RD4/RD5
void atari_cart_clock(void)
{
	// the core at 1.15 V first: it is there while the PLL locks. At the reset's 1.10 V a core stopped within seconds with
	// D0-D7 switching hard (docs/measurements/2026-12-24-margin.txt). The button's reset puts it back to 1.10 V, the watchdog's doesn't
	hw_write_masked(&vreg_and_chip_reset_hw->vreg, 0x0Cu << VREG_AND_CHIP_RESET_VREG_VSEL_LSB, VREG_AND_CHIP_RESET_VREG_VSEL_BITS);
	set_sys_clock_pll(CART_CLK_VCO_MHZ * MHZ, CART_CLK_DIV1, CART_CLK_DIV2);
}

void atari_cart_usb_mode(void)
{
	gpio_set_dir_in_masked(RD_GPIO_MASK);
	gpio_put(RD5_PIN, 0);
}

/*
 * Bus cycle framing for XL/XE (pin S = PHI2) and stock 400/800 (pin S = RASTIME).
 * See bus_timing.h for the hardware background.
 *
 * The PHI2-driven emulation loops live in cart_engines.h and frame each bus
 * cycle with
 *   WAIT_PHI2_HIGH(pins)       start of a bus cycle: returns the sampled bus in pins
 *   WAIT_PHI2_LOW()            end of a bus cycle (PHI2 falling)
 *   CAPTURE_WRITE(pins, last)  end of a write cycle: last = bus while data was valid
 * The file is compiled twice (see the two passes below): once with these as the
 * original XL/XE loops, so that machine code is unchanged, and once as NAME_ras
 * for the 400/800, where a cycle starts at the pin S fall (= PHI2 falling) and
 * the bus is sampled ras_sample_delay core cycles later, just before PHI2 rises.
 * CALL_ENGINE() picks the version for the machine measure_bus_timing() found.
 */
#define SYSTICK_MASK	0x00FFFFFFu

bool ras_mode = false;				// set once by measure_bus_timing()
uint32_t ras_sample_delay = 0;		// core cycles from a pin S fall to the bus sample
uint32_t ras_late_delay = 0;		// ... the latest a late select is still looked for (set_ras_delay)
uint32_t ras_first_delay = 0;		// the starting sample point for this measurement (bus_timing_classify): the scan's first
uint32_t measured_s_low = 0, measured_s_period = 0;	// raw measurement, for debugging

#define CALL_ENGINE(name, ...)	(ras_mode ? name##_ras(__VA_ARGS__) : name(__VA_ARGS__))

/*
 * Power-on: a 400/800 holds the 6502 in reset for only ~30-40ms (RC into a
 * CD4050) and then the OS looks for a cartridge at once. Before main() the
 * Pico runs at its ~6.5MHz ring oscillator while crt0 copies .data from
 * flash and zeroes .bss, so keep both small:
 * - the menu ROM stays in flash (rom.h, const) and is copied to RAM (boot_rom)
 *   after the clock is raised
 * - cart_ram is uninitialised and cleared after the clock is raised
 * - RAM code is loaded by state (ov_load: atari_cart.h, memmap_custom.ld):
 *   crt0 copies only the resident set; the menu's loops are copied by
 *   atari_cart_main() after the clock is raised, a run state's when it is
 *   picked. .ram_deferred.<name> is what memmap_custom.ld picks a set by
 */
#define __ram_deferred_func(name)	__attribute__((section(".ram_deferred." __STRING(name)))) name

#include "rom.h"

unsigned char __uninitialized_ram(boot_rom)[8192];	// RAM copy of A8PicoCart_rom
unsigned char __uninitialized_ram(cart_ram)[ARENA_SIZE];	// the arena: every session's places in arena.h (a reset keeps the trace)
unsigned char cart_d5xx[256] = {0};
// The menu's work area at the arena's end (memmap_custom.ld's .arena_work, arena.h's AR_WORK): errorBuf, fno,
// atr_buf, atari_cart_main's namePath, each made and used inside one command, never read across a state change.
// Real objects (bigcart.c writes errorBuf; the disks' bus loops name atr_buf), not crt0's to zero: each is written
// before it is read
#define ARENA_WORK	__attribute__((section(".arena_work")))
_Static_assert(40 + sizeof(FILINFO) + REMEMBER_PROGRAM_SIZE + DRIVE_PATH_MAX + 16 == AR_WORK_SIZE, "the menu's work area: the four");
char ARENA_WORK errorBuf[40];

/*
 The text reader (docs/superpowers/specs/2026-11-29-printer-reader-design.md):
 .TXT files in the menu's list; RETURN or fire opens one, ESC or fire leaves.
 The page ANTIC shows is 24 rows of 40 screen codes in the menu's ROM as the
 cart serves it: RD_PAGE_SIZE bytes of boot_rom at RD_PAGE_OFFSET ($B400-
 $B7BF, in the ROM's free space; READER_PAGE in A8PicoCart.asm, which has
 'TXT1' there: a ROM without it has no reader, and then .TXT files aren't
 listed). While a file is open core 1 serves the bus (emulate_reader in
 cart_engines.h) and core 0 works on the page (reader_run); the menu's own
 loop, emulate_boot_rom on core 0, is as it was.
*/
#define RD_PAGE_OFFSET	0x1400
#define RD_COLS			40
#define RD_ROWS			24
#define RD_PAGE_SIZE	(RD_ROWS * RD_COLS)
#define RD_PAGE_LAST	(RD_PAGE_OFFSET + RD_PAGE_SIZE - 1)	// ANTIC's last screen fetch of a frame
#define RD_REG_MOVE		0xE0	// $D5E0, written: lines to move down, signed
#define RD_FRAME_WAIT_US	50000	// for that fetch, before the page is changed anyway
#define rd_page			(&boot_rom[RD_PAGE_OFFSET])
// core 1's, for core 0 (not static: the bus simulation finds them in the map file)
volatile uint32_t rd_frames;	// last screen fetches seen
volatile int32_t rd_moves;		// the 6502's moves, added up
volatile uint8_t rd_cmd;		// the menu command that ended the serving ...
volatile uint8_t rd_closed;		// ... once this is 1

static bool reader_rom_ok(void)
{
	return memcmp(&A8PicoCart_rom[RD_PAGE_OFFSET], "TXT1", 4) == 0;
}

#define CART_CMD_OPEN_ITEM			0x00	// $D501: 0 a folder, 1 a cartridge, 2 an XEX, 3 a disk, 4 an error (its text at $D502), 6 a
											// video (a console's game too: the same launch), 7 a text, 8 a CAS, 9 the type list (cart_pick:
											// $D502 how many, $D503 1)
#define CART_CMD_READ_CUR_DIR		0x01
#define CART_CMD_GET_DIR_ENTRY		0x02	// entry n's name at $D502, its margin; $D501 1: a type list's line of the line above's group
#define CART_CMD_UP_DIR				0x03
#define CART_CMD_ROOT_DIR			0x04
#define CART_CMD_SEARCH				0x05
#define CART_CMD_GET_LONG_NAME		0x06	// the whole name of entry n, for the menu to scroll
#define CART_CMD_ADD_DRIVE			0x07	// entry n (an ATR or XFD) is the next drive of the drive list
#define CART_CMD_REMOVE_DRIVE		0x08	// the drive list loses its last drive
#define CART_CMD_BASIC				0x09	// BASIC for disk images: $D500 = 1 switches it over, 0 leaves it; $D501 = 1 if on
#define CART_CMD_REMEMBER			0x0A	// Remember: $D500 = 1 switches it over, 0 leaves it; $D501 = REMEMBER_ANSWER_*
#define CART_CMD_RESUME				0x0B	// start what was remembered: answers as OPEN_ITEM, or 5 for X=Boot
#define CART_CMD_PRINTER			0x0C	// the cart's printer: $D500 = 1 switches it over, 0 leaves it; $D501 = 1 if on
#define CART_CMD_READER_CLOSE		0x0D	// the text reader is left (any command ends it: this one does nothing more)
#define CART_CMD_BANNER				0x0E	// the menu's banner, chunk $D500 (banner.c)
// $10, $11, $21-$23: upstream's XL/XE ATR path (a patched OS in the RAM under
// the OS ROM), removed: every machine uses the SIO trap ("400/800 ATR mode")

// emulate_boot_rom's atrMode (RD5 low while serving): only upstream's XL/XE ATR
// path set it, so it's always 0 now. A global, not a constant, so the compiler
// keeps emulate_boot_rom the upstream function rather than a specialised copy
// (tests/xl_identity.sh)
int boot_rom_atr_mode;
#define CART_CMD_MOUNT_ATR_400		0x24	// 400/800: mount the selected ATR for the SIO trap
#define CART_CMD_BUS_SCAN			0x30	// 400/800: find the bus sample point with the menu's help (bus_scan)
#define CART_CMD_RAM_PROBE			0x31	// 400/800: the menu's RAM probe starts (bank3.h): $D501 = 1; 0: not a 400/800
#define CART_CMD_RAM_REPORT			0x32	// ... and its results are at $D510: $D501 = the verdict, the diagnostics' line at $D502
#define CART_CMD_BANK3				0x33	// 400/800: bank 3 RAM at the next launch: $D500 = 1 switches it over, 0 leaves it; $D501 the menu's mark (bank3_tail)
#define CART_CMD_RESET_FLASH		0xF0
#define CART_CMD_NO_CART			0xFE
#define CART_CMD_ACTIVATE_CART  	0xFF

#define CART_TYPE_NONE				0
#define CART_TYPE_BIG				34	// a cartridge image: served from flash (bigcart.h, bc800.S)
#define CART_TYPE_GAME				251	// a console's game opened for its session (session.c: game_open)
#define CART_TYPE_VIDEO				252	// an .A8V opened for the video player
#define CART_TYPE_ATR_400			253	// ATR mounted for the 400/800 ATR mode
#define CART_TYPE_ATR				254
#define CART_TYPE_XEX				255

// On an 800 with a cartridge in the right slot (right_slot_seen), which
// answers at $8000-$9FFF itself, a cartridge that shows ROM there (bigcart.h,
// bc_lo) would drive against it: load_file refuses it (BIGCART_MSG_SLOT)

// The menu's list at cart_ram's start: a folder's entries, a search's results or the type list, DIR_ENTRIES at most.
// A search's folders after it (search_dirs: each NUL-ended, once, as scan_files met them); a result names its own by
// at. (docs/superpowers/specs/2026-12-19-cart-ram-shrink-design.md step 1: 54 bytes an entry, was 256 with a path
// of 205 in each)
typedef struct {
	uint8_t isDir;			// a folder (a search's score while it sorts)
	char filename[13];		// 8.3 (the type list: its group's type in [0], cart_pick)
	char long_filename[MENU_NAME_WIDTH + 1];	// as the menu lists it (menu_short_name)
	uint16_t at;			// a search result's folder: its offset in search_dirs; 0 the current folder (curPath)
} DIR_ENTRY;
_Static_assert(sizeof(DIR_ENTRY) == 54, "a directory entry is 54 bytes");
#define DIR_ENTRIES			255
#define SEARCH_DIRS_SIZE	4096
#define search_dirs			((char *)&cart_ram[AR_DIRS])	// (arena.h: right after the list)
#define FOLDER_PATH_MAX		242	// a folder's path: "/" and an 8.3 name after it fit a 256-byte path
#define entry_dir(e, cur)	((e)->at ? search_dirs + (e)->at : (cur))

int num_dir_entries = 0; // how many entries in the current directory
// The list in cart_ram is the type list of a cartridge file without a header (load_file made it; OPEN_ITEM's
// answer 9): a line a type (bigcart_lines), its isDir 0, its name the type's (bigcart_types), its filename its group's
// row's CAR type as a one-byte name (1-111, PICK_VCS: no folder code takes it for a file: no extension,
// no drive list's image), the file in OPEN_ITEM's path. A group's lines follow each other (GET_DIR_ENTRY's mark: the
// menu's bar spans them). OPEN_ITEM n starts the file as row n's type;
// a new list (read_directory, search_directory), UP_DIR, ROOT_DIR end it
static bool cart_pick;

// The menu's drive list: the disk images MOUNT_ATR_400 mounts ('>' and '<'
// in the menu), up to ten: the first four are D1:-D4:, and D1: gets every
// one of them in turn (the SELECT key, auto-flip: atr_dev.h). Empty at power-on, unless Remember has it; kept
// over directory changes and searches. With ten paths it's 2.5K, and RAM is
// short, so there is one copy of it: the one in Remember's state
// (remember_state, set by remember_restore before any menu command).
static remember_state_t remember_state;
#define drive_list	(remember_state.drives)

// BASIC for disk images and X=Boot: the menu's switch (a tap of OPTION,
// CART_CMD_BASIC). Off when the Pico starts, unless Remember has it (remember_restore);
// the start-up stub reads it from AW_SHOW.
static bool basic_wanted = false;

// The printer switch (key P in the menu, CART_CMD_PRINTER). On: the SIO trap
// takes P: and prints to a file in /PRINTER. Off: the trap leaves P: alone, so it
// goes to the real SIO bus (a real printer, or one behind an SIO2PC). On
// after a power-on, unless Remember has it off; kept through every other
// reset of the Pico, the cart's button too, in printer_kept (remember.h,
// printer_start: RAM that start-up leaves alone)
static bool cas_loaded;			// ATR mode has a tape (tape_open), no drives and no printer: the menu's answer 8
static bool printer_on = true;
printer_keep_t __uninitialized_ram(printer_kept);	// (not static: the bus simulation finds it in the map file)

// Path of a file entry: the search result's folder, or the current one, and
// the 8.3 name
static void entry_path(char *out, size_t size, const char *curPath, const DIR_ENTRY *entry)
{
	snprintf(out, size, "%s/%s", entry_dir(entry, curPath), entry->filename);
}

int entry_compare(const void* p1, const void* p2)
{
	DIR_ENTRY* e1 = (DIR_ENTRY*)p1;
	DIR_ENTRY* e2 = (DIR_ENTRY*)p2;
	if (e1->isDir && !e2->isDir) return -1;
	else if (!e1->isDir && e2->isDir) return 1;
	else return strcasecmp(e1->long_filename, e2->long_filename);
}

char *get_filename_ext(char *filename) {
    char *dot = strrchr(filename, '.');
    if(!dot || dot == filename) return "";
    return dot + 1;
}

// an ATX (VAPI) image: a protected disk with its sectors' places and status (atx.h)
static int is_atx_file(const char *filename) {
	return strcasecmp(get_filename_ext((char *)filename), "ATX") == 0;
}

// a disk image: ATR, XFD (the same without the 16-byte header), or ATX
int is_disk_file(char *filename) {
	char *ext = get_filename_ext(filename);
	return strcasecmp(ext, "ATR") == 0 || strcasecmp(ext, "XFD") == 0 || is_atx_file(filename);
}

// a video for the video player (tools/a8video)
int is_video_file(char *filename) {
	return strcasecmp(get_filename_ext(filename), "A8V") == 0;
}

// a text file for the reader, if the menu's ROM has the reader
int is_text_file(char *filename) {
	return strcasecmp(get_filename_ext(filename), "TXT") == 0 && reader_rom_ok();
}

// a CAS file (cas.h): a tape for ATR mode (tape_open)
int is_cas_file(const char *filename) {
	return strcasecmp(get_filename_ext((char *)filename), "CAS") == 0;
}

// (a cartridge image is a .CAR, .ROM or .BIN, whatever is in it: load_file goes by its bytes)
int is_valid_file(char *filename) {
	char *ext = get_filename_ext(filename);
	if (strcasecmp(ext, "CAR") == 0 || strcasecmp(ext, "ROM") == 0 || strcasecmp(ext, "BIN") == 0
			|| strcasecmp(ext, "XEX") == 0 || is_disk_file(filename) || is_cas_file(filename) || is_video_file(filename)
			|| is_text_file(filename) || is_game_file(filename))
		return 1;
	return 0;
}

FILINFO ARENA_WORK fno;
char search_fname[FF_LFN_BUF + 1];

// search_dirs' next free byte, from 1 (at 0: the current folder); SEARCH_DIRS_SIZE: full, the search ends there (as
// at DIR_ENTRIES results)
static uint16_t search_end;

// The search in folder path and every folder under it (a folder whose own path would pass FOLDER_PATH_MAX isn't
// entered): each match a result, its folder's path put in search_dirs at its first match
int scan_files(char *path, char *search)
{
    FRESULT res;
    DIR dir;
    UINT i;
	uint16_t at = 0;	// this folder's place in search_dirs, from its first result

	res = f_opendir(&dir, path);
	if (res == FR_OK) {
		for (;;) {
			if (num_dir_entries == DIR_ENTRIES || search_end == SEARCH_DIRS_SIZE) break;
			res = f_readdir(&dir, &fno);
			if (res != FR_OK || fno.fname[0] == 0) break;
			if (fno.fattrib & (AM_HID | AM_SYS)) continue;
			if (fno.fattrib & AM_DIR) {
				i = strlen(path);
				if (i > FOLDER_PATH_MAX - 13) continue;	// ("/" and 12 more would pass it)
				strcat(path, "/");
				strcat(path, fno.altname[0] ? fno.altname : fno.fname);	// (no altname when the name is 8.3)
				res = scan_files(path, search);
				if (res != FR_OK) break;
				path[i] = 0;
			}
			else if (is_valid_file(fno.fname))
			{
				char *match = stristr(fno.fname, search);
				if (match) {
					if (!at) {	// the folder's first result: its path into search_dirs
						i = strlen(path) + 1;
						if (search_end + i > SEARCH_DIRS_SIZE) {
							search_end = SEARCH_DIRS_SIZE;
							break;
						}
						memcpy(search_dirs + search_end, path, i);
						at = search_end;
						search_end += i;
					}
					DIR_ENTRY *dst = (DIR_ENTRY *)&cart_ram[0] + num_dir_entries;
					dst->isDir = match == fno.fname;	// a "score" while it sorts
					menu_short_name(fno.fname, dst->long_filename);
					// 8.3 name
					if (fno.altname[0])
						strcpy(dst->filename, fno.altname);
					else {	// no altname when lfn is 8.3
						strncpy(dst->filename, fno.fname, 12);
						dst->filename[12] = 0;
					}
					dst->at = at;
					num_dir_entries++;
				}
			}
		}
		f_closedir(&dir);
	}
	return res;
}

int search_directory(char *path, char *search) {
	char pathBuf[256];
	strcpy(pathBuf, path);
	num_dir_entries = 0;
	search_end = 1;
	cart_pick = false;
	int i;
	FATFS FatFs;
	if (f_mount(&FatFs, "", 1) == FR_OK) {
		if (scan_files(pathBuf, search) == FR_OK) {
			// sort by score, name
			qsort((DIR_ENTRY *)&cart_ram[0], num_dir_entries, sizeof(DIR_ENTRY), entry_compare);
			DIR_ENTRY *dst = (DIR_ENTRY *)&cart_ram[0];
			// reset the "scores" back to 0
			for (i=0; i<num_dir_entries; i++)
				dst[i].isDir = 0;
			return 1;

		}
	}
	strcpy(errorBuf, "Problem searching flash");
	return 0;
}

int read_directory(char *path) {
	int ret = 0;
	num_dir_entries = 0;
	cart_pick = false;
	DIR_ENTRY *dst = (DIR_ENTRY *)&cart_ram[0];

    if (!fatfs_is_mounted())
       mount_fatfs_disk();

	FATFS FatFs;
	if (f_mount(&FatFs, "", 1) == FR_OK) {
		DIR dir;
		if (f_opendir(&dir, path) == FR_OK) {
			while (num_dir_entries < DIR_ENTRIES) {
				if (f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == 0)
					break;
				if (fno.fattrib & (AM_HID | AM_SYS))
					continue;
				dst->isDir = fno.fattrib & AM_DIR ? 1 : 0;
				if (!dst->isDir)
					if (!is_valid_file(fno.fname)) continue;
				// copy file record to first ram block
				// long file name
				menu_short_name(fno.fname, dst->long_filename);
				// 8.3 name
				if (fno.altname[0])
		            strcpy(dst->filename, fno.altname);
				else {	// no altname when lfn is 8.3
					strncpy(dst->filename, fno.fname, 12);
					dst->filename[12] = 0;
				}
				dst->at = 0;	// (the current folder's)
	            dst++;
				num_dir_entries++;
			}
			f_closedir(&dir);
		}
		else
			strcpy(errorBuf, "Can't read directory");
		f_mount(0, "", 1);
		qsort((DIR_ENTRY *)&cart_ram[0], num_dir_entries, sizeof(DIR_ENTRY), entry_compare);
		ret = 1;
	}
	else
		strcpy(errorBuf, "Can't read flash memory");
	return ret;
}

// The whole long name of a directory entry, for the menu's window: out gets
// up to MENU_LONG_NAME_MAX characters and a NUL. Returns the length, 0 if
// it can't be read. The entry is found in its folder by its 8.3 name, as
// DIR_ENTRY keeps it (f_stat on the 8.3 path gives the 8.3 name back, not
// the long one).
static size_t read_long_name(const char *dirPath, const char *filename, char *out)
{
	size_t len = 0;
	FATFS FatFs;
	out[0] = 0;
	if (f_mount(&FatFs, "", 1) == FR_OK) {
		DIR dir;
		if (f_opendir(&dir, dirPath) == FR_OK) {
			while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
				// (as read_directory and scan_files make DIR_ENTRY's filename)
				if (fno.altname[0] ? strcasecmp(fno.altname, filename) == 0 : strncasecmp(fno.fname, filename, 12) == 0) {
					len = menu_long_name(fno.fname, out);
					break;
				}
			}
			f_closedir(&dir);
		}
		f_mount(0, "", 1);
	}
	return len;
}

/*
 Remember (remember.h has the record). Key R in the menu switches it over
 (CART_CMD_REMEMBER). With it on, whatever is started (a CAR or ROM, an XEX,
 the drive list or one disk image, X=Boot), and every change of the drive
 list, the BASIC switch or the printer switch, goes to flash, and comes back
 whenever the Pico starts: the switches, the drive list, and the menu in the
 item's folder.
 After a power-on the menu then starts the item again by itself: it asks
 (CART_CMD_REMEMBER answers "auto-start pending", once) and sends
 CART_CMD_RESUME, which does what RETURN on the item would. Not after a
 watchdog reboot (a crash, a stalled command, a UF2): that ends in the menu,
 with Remember as it was.

 The cart's button (the Pico's RUN pin) forgets, every time, whenever the
 cart is powered: the Pico starts with Remember off, the BASIC switch off,
 no drive list and the root folder, as after a power-on with Remember off,
 and never starts anything. Only the printer switch stays as it was
 (printer_kept; with nothing whole there, as the record had it). The record
 in flash is switched off at once, first thing in main()
 (atari_cart_button_forget), before the Pico decides between the Atari and
 USB, so it holds whether or not the menu comes back (a program that never
 touches the cartridge, a 6502 that locked up while the button was down,
 the power switched off next): the next power-on
 shows the plain menu, until R switches Remember on again. Switched off by
 striking the records out (remember_strike: a page program each, about a
 millisecond, no erase). Nothing serves the Atari's bus then anyway: after
 the button RD5 stays low until the cart serves again (atari_cart_power_on).
*/
#define REMEMBER_ANSWER_ON		1	// $D501 of CART_CMD_REMEMBER: Remember is on
#define REMEMBER_ANSWER_BASIC	2	// ... the BASIC switch is on
#define REMEMBER_ANSWER_PENDING	4	// ... this is a power-on with something to start: its name is at $D502
#define REMEMBER_ANSWER_PRINTER	8	// ... the printer switch is on
#define REMEMBER_ANSWER_BANK3	16	// ... a 32K 400/800 (the probe's "free"): the menu sends BANK3 with $D500 = 3 (bank3_offer)
#define RESUME_NO_CART			5	// $D501 of CART_CMD_RESUME: X=Boot, the menu sends NO_CART

static bool remember_on;
// Bank 3 RAM switched off with key K: the user's choice, which the menu's
// start-up then keeps (bank 3 on by itself otherwise: BANK3_AUTO). Set by
// K's off, cleared by K's on (its self-test passed); a refusal or a failed
// self-test leaves it. Through RESET in the menu (the Pico's RAM stays);
// with Remember on also through a power-off (the record's flags bit 4).
// A power-on without Remember, the cart's button (it forgets Remember) and
// the flash reset bring back the default: on
static bool bank3_user_off;
static bool remember_forget;	// the cart's button came with Remember on in flash: the record is still to be switched off
static uint8_t remember_kind;	// REMEMBER_*: what was last started
#define remember_item	(remember_state.item)	// its path (in the state, as the drive list is)
// The record is made in RAM (flash is programmed from RAM): in atr_buf,
// which ATR mode alone uses otherwise, and ATR mode stores no record
extern uint8_t atr_buf[];
#define remember_record	atr_buf

// The state as it is now goes to flash, unless that's what is there already
// (remember_plan). Only from a menu command: core 1 isn't serving the bus
// then, and the 6502 waits in RAM
static void remember_store(void)
{
	remember_state.remember = remember_on;
	remember_state.basic = basic_wanted;
	remember_state.printer = printer_on;
	remember_state.bank3_off = bank3_user_off;
	remember_state.kind = remember_kind;	// (the item and the drive list are in it already)
	int sector = remember_plan(flash_remember_sector(0), flash_remember_sector(1), &remember_state, remember_record);
	// (if it doesn't read back, once more: the other sector has the old state)
	if (sector >= 0 && !flash_remember_write(sector, remember_record))
		flash_remember_write(sector, remember_record);
}

// The cart's button came with Remember on in flash: the records there are
// struck out, the older first (remember.h). If one won't go (it still reads
// as a record), the old way: the "off" record, with its erase
static void remember_strike(void)
{
	int sectors[REMEMBER_SECTORS];
	int n = remember_strike_plan(flash_remember_sector(0), flash_remember_sector(1), sectors);
	remember_strike_page(remember_record);	// (in RAM: flash is programmed from it)
	for (int i = 0; i < n; i++)
		if (!flash_remember_strike(sectors[i], remember_record))
			flash_remember_strike(sectors[i], remember_record);
	if (remember_newest(flash_remember_sector(0), flash_remember_sector(1), NULL, NULL) >= 0)
		remember_store();
}

// The cart's button: Remember is forgotten now (see "Remember" above).
// Called first thing in main() after a RUN-pin reset, before the cart
// serves anything (core 1 isn't running, nothing reads flash meanwhile)
void atari_cart_button_forget(void)
{
	bool forget = remember_start(flash_remember_sector(0), flash_remember_sector(1), true, &remember_state);
	// the printer switch outlives the button: as RAM kept it, and if RAM
	// kept nothing whole, as the record has it, kept in RAM now, before the
	// record is struck out (remember_restore then finds it there)
	printer_keep_set(&printer_kept, printer_start(&printer_kept, false, &remember_state));
	if (forget)
		remember_strike();
}

// Something was started: with Remember on, that's what a power-on starts
// (car_type: the type picked from the list for a file without a header; 0 else)
static void remember_started(int kind, const char *item, uint8_t car_type)
{
	if (!remember_on)
		return;
	remember_kind = kind;
	remember_state.car_type = car_type;
	strncpy(remember_item, item, REMEMBER_PATH_MAX - 1);
	remember_item[REMEMBER_PATH_MAX - 1] = 0;
	remember_store();
}

// Nothing is remembered and Remember is off (not written: RESET_FLASH erases)
static void remember_clear(void)
{
	remember_on = false;
	remember_kind = REMEMBER_NOTHING;
	remember_item[0] = 0;
}

// When the Pico starts: with a valid record and Remember on, the BASIC
// switch and the drive list are as they were, and curPath is the folder of
// what was last started. True if there is something to start. Not after the
// cart's button: then nothing is as it was (Remember off, the BASIC switch
// off, no drives, the root), and if the record has Remember on it's still
// to be switched off (remember_forget: at CART_CMD_REMEMBER). The printer
// switch: from the record after a power-on, else as it was (printer_start;
// after the button atari_cart_button_forget has kept it in RAM)
static bool remember_restore(char *curPath, bool button, bool power_on)
{
	remember_clear();
	remember_forget = remember_start(flash_remember_sector(0), flash_remember_sector(1), button, &remember_state);
	printer_on = printer_start(&printer_kept, power_on, &remember_state);
	printer_keep_set(&printer_kept, printer_on);
	bank3_user_off = remember_state.remember && remember_state.bank3_off;
	if (!remember_state.remember) {
		drive_list.count = 0;	// (a record with Remember off holds nothing else: to be sure)
		remember_item[0] = 0;
		return false;
	}
	remember_on = true;
	basic_wanted = remember_state.basic;
	remember_kind = remember_state.kind;	// (the item and the drive list are in the state)
	remember_folder(remember_item, curPath);
	return remember_kind != REMEMBER_NOTHING;
}

// What the menu shows after "Starting": the item's name, shortened as the
// list's are but to the rest of that row (for a drive list, D1:'s).
// out: MENU_TITLE_WIDTH + 1 bytes
static void remember_title(char *out)
{
	// (scratch: the record's, which no one is making now)
	_Static_assert(REMEMBER_PROGRAM_SIZE >= REMEMBER_PATH_MAX + MENU_LONG_NAME_MAX + 1, "the scratch has room");
	char *folder = (char *)atr_buf, *whole = folder + REMEMBER_PATH_MAX;
	if (remember_kind == REMEMBER_NO_CART) {
		strcpy(out, "no cartridge (X=Boot)");
		return;
	}
	const char *item = remember_kind == REMEMBER_DISKS && drive_list.count ? drive_list.path[0] : remember_item;
	remember_folder(item, folder);
	// the long name, if the file is there; else the path's 8.3 name
	if (!read_long_name(folder, remember_base(item), whole))
		menu_long_name(remember_base(item), whole);
	menu_shorten(whole, MENU_TITLE_WIDTH, out);
}

static bool dir_exists(const char *path)
{
	bool ok = false;
	FATFS FatFs;
	if (f_mount(&FatFs, "", 1) == FR_OK) {
		DIR dir;
		if (f_opendir(&dir, path) == FR_OK) {
			ok = true;
			f_closedir(&dir);
		}
		f_mount(0, "", 1);
	}
	return ok;
}

/* ATR Handling */

// ATR format: the header and where the sectors are, see atr_sio.h
typedef struct {
	const char *path;	// the file (the drive list's entry, or OPEN_ITEM's path: not a copy), NULL: not mounted
	atr_geometry_t geom;
	FIL fil;		// (its size is the image file's: f_size)
	bool readOnly;	// the header's write-protect flag, or the file is read-only
	bool is_atx;	// an ATX image: atx serves it, with the drive's timing (its state: mounted_atx)
} MountedATR;

// The drive list's disks, mountedATRs[0] first: num_drives of them are
// mounted (MOUNT_ATR_400: the menu's drive list, or the one image), and
// atr400_run serves them: the first four as D1:-D4:, and all of them to D1:
// in turn (atr_dev.h). (The name is from when every disk was a drive.) In
// the arena above the menu's list (AR_ATRS): a session after a mount that
// wasn't started (the reader, a cartridge, a tape) writes over them, so they
// are forgotten, never closed (unmount_drives)
_Static_assert(DRIVE_LIST_MAX == ATR_MAX_DISKS && DRIVE_LIST_DRIVES == ATR_MAX_DRIVES, "the menu's drive list is ATR mode's disks");
#define mountedATRs		((MountedATR *)(void *)&cart_ram[AR_ATRS])	// (only the first num_drives are ever used)
int num_drives = 0;	// of them mounted, 1-10 (0: X=Boot)

FATFS FatFs;
int doneFatFsInit = 0;

// ATX state in the arena after the disks: an atx_t a disk, the one track kept
// (atx_cache), a sector for atx_plain_read. Above the menu's directory list
// (a failed mount leaves it whole), below bank 3's RAM; free from a mount on
#define mounted_atx(m)	(&((atx_t *)(void *)&cart_ram[AR_ATX])[(m) - mountedATRs])
#define atx_cache		(*(atx_cache_t *)(void *)&cart_ram[AR_ATX_CACHE])
#define atx_sec			(&cart_ram[AR_ATX_SEC])	// 256 bytes
#define tape			(*(cas_t *)(void *)&cart_ram[AR_ATX])	// a tape has no ATX; its file is mountedATRs[0].fil
#define tape_log		((tape_log_t *)(void *)&cart_ram[AR_TAPE_LOG])

// An ATX image's bytes (atx_read_fn; ctx: its MountedATR)
static int atx_file_read(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	MountedATR *m = ctx;
	UINT br;
	return f_lseek(&m->fil, off) != FR_OK || f_read(&m->fil, buf, n, &br) != FR_OK || br != n;
}

int mount_atr(int drive, const char *filename) {
	// drive: the disk's place in the list, 0 = D1: ... 3 = D4:, 4-9 = disks 5-10
	// returns 0 for success or error code
	// 1 = no media, 2 = no file, 3 = bad atr
	if (!doneFatFsInit) {
		if (f_mount(&FatFs, "", 1) != FR_OK)
			return 1;
		doneFatFsInit = 1;
	}
	MountedATR *mountedATR = &mountedATRs[drive];
	mountedATR->path = NULL;
	// a read-only file is a write-protected disk (and FatFs won't open it
	// for writing)
	if (f_stat(filename, &fno) != FR_OK)
		return 2;
	bool readOnly = fno.fattrib & AM_RDO;
	mountedATR->is_atx = is_atx_file(filename);
	if (mountedATR->is_atx)
		readOnly = true;	// the cart doesn't write ATX images
	if (f_open(&mountedATR->fil, filename, readOnly ? FA_READ : FA_READ|FA_WRITE) != FR_OK)
		return 2;
	UINT br;
	uint8_t hdr[ATR_HEADER_SIZE];
	_Static_assert(ATR_PAD_SIZE <= REMEMBER_PROGRAM_SIZE, "the pad fits atr_buf");
	uint8_t *pad = atr_buf;
	atr_geometry_t *g = &mountedATR->geom;
	bool ok;
	if (mountedATR->is_atx) {
		// the track records' places; the geometry by the density (for the
		// drive list: the sectors themselves come from atx_command)
		atx_t *atx = mounted_atx(mountedATR);
		ok = atx_mount(atx, &atx_cache, atx_file_read, mountedATR, f_size(&mountedATR->fil));
		g->data_offset = 0;
		g->sector_size = atx->sector_size;
		g->num_sectors = ok ? atx_num_sectors(atx) : 0;
		g->boot_layout = ATR_BOOT_LOGICAL;
		g->write_protected = true;
	}
	else if (strcasecmp(get_filename_ext((char *)filename), "XFD") == 0)	// no header
		ok = atr_xfd_geometry(f_size(&mountedATR->fil), g);
	else
		ok = f_read(&mountedATR->fil, hdr, sizeof(hdr), &br) == FR_OK && br == sizeof(hdr) &&
			atr_header_geometry(hdr, f_size(&mountedATR->fil), g);
	// 256-byte boot sector slots: which of the two layouts
	if (ok && g->boot_layout != ATR_BOOT_LOGICAL) {
		ok = f_lseek(&mountedATR->fil, g->data_offset + ATR_PAD_OFFSET) == FR_OK &&
			f_read(&mountedATR->fil, pad, ATR_PAD_SIZE, &br) == FR_OK && br == ATR_PAD_SIZE;
		if (ok)
			atr_set_boot_layout(g, pad);
	}
	if (!ok) {
		f_close(&mountedATR->fil);
		return 3;
	}
	mountedATR->readOnly = readOnly || g->write_protected;
	// success
	mountedATR->path = filename;
	return 0;
}

// A CAS file's bytes (cas.h): ctx is its FIL
static int cas_file_read(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	UINT br;
	return f_lseek(ctx, off) != FR_OK || f_read(ctx, buf, n, &br) != FR_OK || br != n;
}

// No drive is mounted: an earlier mount's disks (one that wasn't started)
// are forgotten, not closed (the RAM design's rule). f_close has nothing to
// do: ATR mode never returns (atr400_run; the menu comes back only through
// a reboot), so these disks were never written (and ATR mode syncs each
// write at once: write_atr_sector, atr400_format), and FF_FS_LOCK is 0 (no
// open count to drop). And the bytes may no longer be a FIL: the reader's
// state, a cartridge's views or a tape's file may lie there now, and f_close
// would follow their words as a pointer (validate: obj->fs->fs_type)
static void unmount_drives(void)
{
	num_drives = 0;
	cas_loaded = false;
}

// A CAS file (OPEN_ITEM, RESUME) as ATR mode's tape: its file stays open in D1:'s place, part 1 is looked through and
// the tape rewound (cas.h); atr400_run hands its records over. CART_TYPE_ATR_400, or NONE: errorBuf says why
static int __attribute__((noinline)) tape_open(const char *path)
{
	FIL *fil = &mountedATRs[0].fil;
	int bad;
	bigcart_forget();	// (cart_ram gets the tape)
	unmount_drives();
	doneFatFsInit = 0;	// the menu's directory reads unmount the volume
	if (f_mount(&FatFs, "", 1) != FR_OK || f_open(fil, path, FA_READ) != FR_OK) {
		strcpy(errorBuf, "Can't open file");
		return CART_TYPE_NONE;
	}
	doneFatFsInit = 1;
	int r = cas_mount(&tape, cas_file_read, fil, f_size(fil));
	if (r == CAS_OK && cas_boot(&tape, atr_buf, &bad)) {
		cas_loaded = true;
		return CART_TYPE_ATR_400;
	}
	if (r == CAS_OK)
		snprintf(errorBuf, sizeof errorBuf, "CAS boot record %d is bad", bad);
	else
		strcpy(errorBuf, r == CAS_TURBO ? "CAS file has turbo data" : r == CAS_NO_DATA ? "No records in the CAS file" : "Bad CAS file");
	return CART_TYPE_NONE;
}

// Mounts the drive list, D1: first, or with an empty list the one image as
// D1:. Returns 0 and sets num_drives, or mount_atr's error code with
// *failed = the disk (0 = D1:) that gave it, and then no disk is mounted
// (num_drives 0: the disks before it forgotten as unmount_drives forgets).
static int mount_drives(const drive_list_t *list, const char *single, int *failed)
{
	int n = list->count ? list->count : 1;
	unmount_drives();
	atx_cache.owner = NULL;	// (no track yet: cart_ram there may hold anything)
	for (int i = 0; i < n; i++) {
		int ret = mount_atr(i, list->count ? list->path[i] : single);
		if (ret) {
			*failed = i;
			return ret;
		}
	}
	num_drives = n;
	return 0;
}

/*
 BASIC for ATRs on a 400/800 (basic_rom.h): its BASIC is a cartridge, and
 this cart has the slot, so the user puts an 8K image in /BASIC-ROM. Loaded
 when an ATR is mounted (the file system is mounted then) into the arena
 after the disks' state (AR_BASIC); emulate_atr400 serves it at $A000
 when the start-up stub writes AW_SHOW = 2 (BASIC is wanted, basic_wanted,
 and the machine has none: a 400/800, a 1200XL).
 NULL if there's none, or it isn't an 8K cartridge image.
*/
static const uint8_t *load_basic_rom(void)
{
	enum { BEST_SIZE = sizeof(BASIC_ROM_DIR) + 1 + FF_MAX_LFN + 1 };
	_Static_assert(BEST_SIZE <= REMEMBER_PROGRAM_SIZE, "the path fits atr_buf");
	char *best = (char *)atr_buf;
	uint8_t *image = &cart_ram[AR_BASIC];
	int best_rank = 3;
	DIR dir;
	FILINFO fno;
	if (f_opendir(&dir, BASIC_ROM_DIR) != FR_OK)
		return NULL;
	while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0]) {
		int rank = basic_rom_rank(fno.fname);
		if (!(fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) && rank >= 0 && rank < best_rank) {
			best_rank = rank;
			snprintf(best, BEST_SIZE, "%s/%s", BASIC_ROM_DIR, fno.fname);
		}
	}
	f_closedir(&dir);
	if (best_rank > 2)
		return NULL;
	FIL fil;
	uint8_t head[CAR_HEADER_SIZE] = {0};
	UINT br;
	if (f_open(&fil, best, FA_READ) != FR_OK)
		return NULL;
	bool ok = f_read(&fil, head, sizeof(head), &br) == FR_OK;
	int offset = ok ? basic_rom_offset(best, f_size(&fil), head) : -1;
	ok = offset >= 0 && f_lseek(&fil, offset) == FR_OK &&
		f_read(&fil, image, BASIC_ROM_SIZE, &br) == FR_OK && br == BASIC_ROM_SIZE;
	f_close(&fil);
	return ok && basic_rom_image_ok(image) ? image : NULL;
}

// A new file with this text, if there's no such file. Written from RAM:
// FatFs writes whole sectors straight from the caller's buffer, and flash
// can't be read while it's being programmed (a const in flash hung the Pico
// here). cart_ram is free on USB.
static void make_text_file(const char *path, const char *text)
{
	FILINFO fno;
	FIL fil;
	UINT bw;
	if (f_stat(path, &fno) != FR_NO_FILE || f_open(&fil, path, FA_WRITE | FA_CREATE_NEW) != FR_OK)
		return;
	size_t n = strlen(text);
	memcpy(cart_ram, text, n);
	f_write(&fil, cart_ram, n, &bw);
	f_close(&fil);
}

// /BASIC-ROM and its README, and the print files' folder /PRINTER
// (atr_dev.h), whichever isn't there, so the user knows where the 400/800's
// BASIC goes and where printed text ends up: at every USB start, and after
// each create_fatfs_disk (a fresh drive, as its WELCOME.TXT; the user: "It
// should automatically make the BASIC-ROM folder like the welcome.txt is
// made on a fresh cart"). Not inside it: its 1K of buffers on top of a flash
// erase's 4K would leave core 0's stack too little. (/PRINTER.TXT, the one print
// file of earlier builds, is left as it is.)
void cart_files_init(void)
{
	FILINFO fno;
	if (f_mount(&FatFs, "", 1) != FR_OK)
		return;
	FRESULT r = f_stat(BASIC_ROM_DIR, &fno);
	if (r == FR_NO_FILE)
		r = f_mkdir(BASIC_ROM_DIR);
	if (r == FR_OK)
		make_text_file(BASIC_ROM_DIR "/README.TXT", basic_rom_readme);
	prn_dir_make();
	f_mount(0, "", 1);
}

int read_atr_sector(MountedATR *mountedATR, uint16_t sector, uint8_t page, uint8_t *buf) {
	// returns 0 for success or error code
	// 1 = no ATR mounted, 2 = invalid sector
	if (!mountedATR->path) return 1;
	if (sector == 0) return 2;

	int offset = atr_sector_offset(&mountedATR->geom, sector, page);
	// check we're not reading beyond the end of the file..
	if (offset > ((int)f_size(&mountedATR->fil) - 128)) {
		memset(buf, 0 , 128);	// return blank sector?
		return 0;
	}
	UINT br;
	if (f_lseek(&mountedATR->fil, offset) != FR_OK || f_read(&mountedATR->fil, buf, 128, &br) != FR_OK || br != 128)
		return 2;
	return 0;
}

int write_atr_sector(MountedATR *mountedATR, uint16_t sector, uint8_t page, uint8_t *buf) {
	// returns 0 for success or error code
	// 1 = no ATR mounted, 2 = write error
	if (!mountedATR->path) return 1;
	if (sector == 0) return 2;

	int offset = atr_sector_offset(&mountedATR->geom, sector, page);
	// check we're not writing beyond the end of the file..
	if (offset > ((int)f_size(&mountedATR->fil) - 128))
		return 2;
	UINT bw;
	if (f_lseek(&mountedATR->fil, offset) != FR_OK || f_write(&mountedATR->fil, buf, 128, &bw) != FR_OK || f_sync(&mountedATR->fil) != FR_OK  || bw != 128)
		return 2;
	return 0;
}

/* CARTRIDGE/XEX HANDLING */

extern bool bank3_next;
extern uint8_t *const bank3_mem;
static bool bank3_ready(void);

// The file the menu opened (OPEN_ITEM) or Remember's (RESUME): an XEX for the loader's feed, or a cartridge
// image made ready in cart_ram (a tape: tape_open). A cartridge image, a .CAR, .ROM or .BIN alike, is what its bytes say
// (docs/superpowers/specs/2026-12-18-cart-type-pick-design.md): its CAR header's type; a console game's
// header (session.c's game_magic): GAME; without one a type
// of its size this machine serves, each as its group's row (bigcart_candidates; a record from before v0.3.9 may have a
// member's, 13: its group's, 34): type, if it's one of them (the user's pick, or Remember's);
// else with ask and two or more lines, "Atari 2600" one of them for a size those cartridges have, nothing yet: their
// list in cart_ram for the user to pick from (cart_pick, and OPEN_ITEM's answer 9 at $D501-$D503: 9, how many, 1), the
// first type whose start block the file has at its top (v0.3.24; none: "Atari 2600", then the size's guess); else the size's guess. Returns the CART_TYPE_* it is, GAME for a size only a 2600's has (not
// opened: game_open's), or NONE: errorBuf says why (or the list is there). Not inlined: its FATFS would join atari_cart_main's frame,
// which is under every command's calls (tests/stack_room.sh: core 0's deepest is a flash write from the menu)
int __attribute__((noinline)) load_file(char *filename, uint8_t type, bool ask) {
	FATFS FatFs;
	int cart_type = CART_TYPE_NONE;
	int xex_file = 0;
	uint8_t h[BIGCART_CAR_HEADER] = {0};	// the file's first bytes: a CAR header or not
	UINT br, size = 0;

	bigcart_forget();	// (cart_ram gets this file)
	bank3_next = false;
	if (strncasecmp(filename+strlen(filename)-4, ".XEX", 4) == 0)
		xex_file = 1;

	if (f_mount(&FatFs, "", 1) != FR_OK) {
		strcpy(errorBuf, "Can't read flash memory");
		return 0;
	}
	FIL fil;
	if (f_open(&fil, filename, FA_READ) != FR_OK) {
		strcpy(errorBuf, "Can't open file");
		goto cleanup;
	}
	// Every cartridge image, with a CAR header or without, is served from
	// flash by the one engine on both machines (bigcart.h, bc800.S), on a
	// 400/800 with bank 3's RAM where it shows nothing (bank3_ready). Nothing
	// of it is loaded here. (right_slot_seen: a cartridge in an 800's right
	// slot; never set on an XL/XE)
	if (!xex_file) {
		uint8_t c[BIGCART_PICK_MAX];
		uint32_t fsize = f_size(&fil);
		f_read(&fil, h, sizeof h, &br);	// (a shorter file, a read that fails: zeros, no header; bigcart_load reads it all again)
		const bigcart_type_t *bt = bigcart_header(h, fsize);
		uint32_t hdr = bt ? BIGCART_CAR_HEADER : 0;
		int n = bt ? 0 : bigcart_candidates(fsize, right_slot_seen, !ras_mode, c);
		const bigcart_type_t *rt = bigcart_find(type);
		if (rt && rt->as)
			type = rt->as;		// (a record from before v0.3.9)
		bool picked = memchr(c, type, n), vcs = ask && vcs_size(fsize);	// (type 0, none: no candidate is 0)
		if (!bt && ask && game_magic(&fil))
			cart_type = CART_TYPE_GAME;
		else if (!bt && !memcmp(h, "CART", 4))
			strcpy(errorBuf, "CAR file is wrong size");		// a header with something wrong in it: bigcart_load's message
		else if (!bt && !picked && ask && n + vcs > 1) {	// the list: the guess's group first, as the menu highlights it
			DIR_ENTRY *e = (DIR_ENTRY *)(void *)cart_ram;
			uint8_t l[BIGCART_LINES_MAX + 1];
			bool top = !bigcart_first(&fil, c, n) && vcs;	// (no Atari type starts: most likely a 2600's)
			int k = bigcart_lines(c, n, l + top);
			if (vcs)
				l[top ? 0 : k] = PICK_VCS;
			k += vcs;
			memset(e, 0, k * sizeof *e);
			for (int i = 0; i < k; i++) {	// each member of a group its line, its group's row the type (any line of a group starts it alike)
				const bigcart_type_t *t = bigcart_find(l[i]);
				e[i].filename[0] = t && t->as ? t->as : l[i];
				strcpy(e[i].long_filename, t ? t->name : PICK_VCS_NAME);
			}
			num_dir_entries = k;
			cart_pick = true;
			cart_d5xx[0x01] = 9;
			cart_d5xx[0x02] = k;
			cart_d5xx[0x03] = 1;	// (as READ_CUR_DIR in a folder; the menu's mode 2 sets back_ok anyway)
		}
		else {	// no list: the type picked (allowed here), else the guess; refused here, the guess's message says why (never a
			// silent start as another type: a remembered 256K XEGS dump on an 800 with a right-slot cart isn't J(atari)Cart); no type that size
			if (!bt)
				bt = bigcart_find(picked ? type : bigcart_guess(fsize));
			const char *no = bt ? bigcart_refused(bt, right_slot_seen, !ras_mode) : "Unsupported ROM size ";
			if (!bt && vcs)
				cart_type = CART_TYPE_GAME;
			else if (no)
				strcpy(errorBuf, no);
			else if (bigcart_load(&fil, bt, hdr, bank3_ready(), bank3_mem))
				cart_type = CART_TYPE_BIG;
		}
		goto closefile;
	}

	// an XEX: from flash, for the loader's feed (bigcart.h: its sector list and the preflight; up to 4 MB, was 128K
	// read into cart_ram before v0.3.14); its size at $D502-$D505 for OPEN_ITEM's and RESUME's answer (2): the menu
	// gives it to the loader, the feed has none in it
	if (bigcart_feed(&fil)) {
		size = f_size(&fil);
		memcpy(&cart_d5xx[0x02], &size, 4);
		cart_type = CART_TYPE_XEX;
	}

closefile:
	f_close(&fil);
cleanup:
	f_mount(0, "", 1);

	return cart_type;
}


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

/*
 400/800 ATR mode
 ----------------
 Every machine, XL/XE included (upstream's XL/XE way, a patched OS copied
 into the RAM under the OS ROM, is gone: a 400/800 has no such RAM, and
 programs on an XL/XE may want it): the boot ROM traps the ROM OS's own SIO
 routine for D1: to D4: and P: (A8PicoCart.asm, "400/800 ATR MODE";
 docs/atr-400-800.md). Its trap
 code runs in the CCTL window, so here the window must stay served while the
 ATR file is read or written, which takes the flash file system tens of
 microseconds to many milliseconds: core 1 serves the bus (emulate_atr400 in
 cart_engines.h) and core 0 does the commands (atr400_run; atr_sio.c the
 drives, atr_dev.c the drive list and the printer).

 The window, $D5xx (keep in step with AW_* in A8PicoCart.asm):
   $00-$E7  the trap's code, copied from the boot ROM at $1E00. The 6502's
            writes here are ignored. The boot ROM's table at $1D00 says
            where core 0 writes in it (atr_tpl.c):
            - two operands, once, before core 1 starts: the number of
              drives (the trap takes D1: to Dn: and leaves the others to
              the real SIO bus) and the printer's device ($40, as it is);
            - the work area ($5C-$8C): a routine for each command, while
              the 6502 waits for the status in the fixed part: no data, or
              a copy loop to or from DBUF with the command's addresses and
              length patched in
   $E8-$EB  AW_SAVEIRQ, AW_SAVEINI: bytes the 6502 writes and reads back (a tape: TapeRun's end)
            (saved vectors)
   $EC-$F7  AW_DCB: the 6502's copy of the DCB, DDEVIC..DAUX2 ($0300-$030B):
            device, unit, command, direction, buffer, timeout, length, aux
   $F8      AW_DATA: the sector buffer, moving on one byte per read or write
   $F9      AW_GO: a write starts a command and puts AW_DATA back to the
            first byte; the byte written (atr_go_arg): bit 7 set = a new
            command, its DCB in AW_DCB, bits 0-2 the console keys (CONSOL,
            0 = held: SELECT is the disk swap key); 0 = that command's data
            for the device is in the buffer, followed by the 6502's sum of
            it. Reads give 0 until core 0 is done, then the SIO status
   $FA      AW_SHOW: write 1: the boot ROM visible at $A000 (RD5 high); 2:
            the BASIC image there instead (load_basic_rom); 0: nothing.
            Reads (basic_rom_show_bits) bit 1 = there is that image, bit 2 =
            BASIC is wanted (basic_wanted, the menu's switch)
   $FB      AW_REWIND: write: AW_DATA back to the first byte
   $FC-$FF  'A8PC'
 A tape (tape_open) is a session of its own with the same hand-over: the ROM's
 pieces for it lie over the trap's start and its RESET hook ("the window's
 pieces for a tape" there), and every command is a request for the next record
*/
#define ATR_WIN_ROM_OFFSET	0x1E00
#define ATR_TPL_ROM_OFFSET	0x1D00	// the work area routines' table (atr_tpl.h)
#define AW_REGS			0xE8	// first register; writes below it are ignored
#define AW_SAVEIRQ		0xE8
#define AW_SAVEINI		0xEA
#define AW_DCB			0xEC	// the DCB's 12 bytes:
enum { DCB_DDEVIC, DCB_DUNIT, DCB_DCOMND, DCB_DSTATS, DCB_DBUFLO, DCB_DBUFHI,
	DCB_DTIMLO, DCB_DUNUSE, DCB_DBYTLO, DCB_DBYTHI, DCB_DAUX1, DCB_DAUX2 };
#define AW_DATA			0xF8
#define AW_GO			0xF9
#define AW_SHOW			0xFA
#define AW_REWIND		0xFB
#define AW_SIG			0xFC
#define ATR_BUF_SIZE	1024	// a power of two, >= 512 (atr_sio_command)

/*
 atr_buf, one work area for uses that never meet (in the menu's work area,
 above). ATR mode: [0, 1024) the
 sector the trap's data port reads and writes (the bus loops mask their
 index with ATR_BUF_SIZE - 1; a 512-byte sector and its sum need 513), then
 the printer's text (prn_buf), then a format's sector of zeros. The menu
 (core 1 isn't in ATR mode): Remember's record, remember_title's names, a
 mount's boot layout bytes, the BASIC image's path.
*/
#define PRN_BUF_SIZE	(PRN_PIECE + ATR_TPL_MAX_BYTES + 1)	// a piece and one more record's text
uint8_t atr_win[256];
uint8_t ARENA_WORK atr_buf[REMEMBER_PROGRAM_SIZE];
volatile uint32_t atr_go_seq;	// core 1 counts AW_GO writes; core 0 answers the latest
volatile uint8_t atr_go_arg;	// ... and keeps the byte written (stored before the count)
const uint8_t *atr_basic_rom;	// the 400/800's BASIC from /BASIC-ROM, or NULL

// The reset sled (reset_sled.h), served by emulate_reset_sled before the
// menu: at the arena's start (AR_SLED), dead once the 6502 writes $D5DF;
// the menu's first list then writes over it
#define reset_sled	(&cart_ram[AR_SLED])

/*
 Video player (video.h): core 1 serves emulate_video from what core 0 keeps
 ready, in cart_ram (no cartridge is loaded, and the menu lists its
 directory again when it comes back): the two windows, the ring of fields,
 and core 0's stream (arena.h).
*/
uint8_t *vid_win[4];				// $A000-$BFFF: two pictures (shown, filled), each as is and swapped
vid_field_t *vid_ring;				// VID_RING fields, field n in n % VID_RING
uint8_t *vid_img;					// the 6502's player, its RAM image's 2 pages (vplayer.h; a NES session's nplayer.h), served at $D5xx: page 0 till VID_REG_START
volatile uint32_t vid_seq;			// the field core 1 plays
volatile uint32_t vid_ready;		// fields core 0 has made (0 to vid_ready - 1)
volatile uint32_t vid_underruns;	// fields core 1 played again, waiting for core 0
volatile uint8_t vid_stop_req;		// the 6502 saw a key
volatile uint8_t vid_quit_req;		// the 6502 went back to the menu
volatile uint8_t vid_mstd;			// the machine, from the 6502 (VID_REG_START): 0 not yet, else 0x80 | VID_M_*
volatile bool vid_active;			// a video plays: a fault paints the screen red (video_fault_paint)
// The menu after a video: the Pico hasn't restarted, and the sample point
// the last scan chose is kept, with no scan (CART_CMD_BUS_SCAN). It was
// kept because the scan then started from the point in use and moved it
// later each time; bus_scan starts from the measured start now, but the
// video stays as it was tested on the 800. (vid_active and this: session.c's too)
bool scan_keep;

// Bank 3 RAM (bank3.h): what the menu's RAM probe found in this run of the
// Pico. Only BANK3_FREE (a 32K 400/800) lets the cart serve $8000-$BFFF as
// RAM; a restart of the Pico forgets it
bank3_verdict_t bank3_verdict;	// (not static: the bus simulation finds it in the map file)
// The menu's switch (CART_CMD_BANK3): what is started next gets bank 3 RAM.
// Only ever on with the verdict BANK3_FREE, at a sample point of
// BANK3_DELAY_MAX or earlier, and after the menu's self-test of the RAM.
// BANK3_AUTO (1, the user's decision of 2026-11-30): on by itself at every
// start of the menu (a power-on, RESET in the menu, the cart's button) on a
// 32K 400/800, unless K has switched it off (bank3_user_off): the RAM
// probe's report offers it (bank3_offer), the menu's first REMEMBER says
// so, and the menu sends BANK3 with $D500 = 3, which runs K's self-test.
// Where it can't come on (a late sample point, a failed self-test) the
// mark is in normal video and the RAM line's tail says why. 0: K alone
// switches it on
#ifndef BANK3_AUTO
#define BANK3_AUTO	1
#endif
// Detection only (step 1's build): the probe and its line, and K refuses
#ifndef BANK3_DETECT_ONLY
#define BANK3_DETECT_ONLY	0
#endif
// (Until the scan drift's fix, finding 11, bank 3 came only with the first
// bus timing scan's sample point, as each scan after RESET in the menu moved
// it later. Every scan starts from the same point now, and bank 3 takes
// whatever point this start's scan chose, if it is BANK3_DELAY_MAX or
// earlier: checked at each command and at the launch)
bool bank3_wanted;	// (not static: the bus simulation sets it, b3on)
// The start-up's bank 3 step (BANK3_AUTO): on a 32K 400/800 (the verdict
// "free") the menu's first REMEMBER after the RAM probe says so
// (REMEMBER_ANSWER_BANK3), and the menu then sends CART_CMD_BANK3 with
// $D500 = 3 before it starts anything: K's self-test and bank 3 on, unless
// K switched it off
static bool bank3_offer;
// ... and this launch has it (bank3_prepare): the loops are the *_b3 ones
bool bank3_next;
// Its 16K: at AR_BANK3, right after the cartridge engine (arena.h), above every image a launch has (a
// cartridge's views, which hold this address; an XEX's sector list; a tape's state): no image can take it.
// Three timed loops have the address as a literal word, so it never moves with another session's layout
uint8_t *const bank3_mem = &cart_ram[AR_BANK3];

// The probe's log (ram_probe_loop): in the arena after the menu's list and a
// search's folders (AR_PROBE), no RAM of its own
#define bank3_log	((uint32_t *)&cart_ram[AR_PROBE])
uint32_t bank3_log_n;	// S4 cycles seen (all of them: the log keeps the first BANK3_LOG_SIZE)
uint32_t bank3_log5_n;	// ... and the writes at $A000-$BFFF, in the log's second BANK3_LOG_SIZE words

// (the bank 3 commands are functions of their own, not inlined: their locals
// stay out of atari_cart_main's frame, as load_file's)
static bool __attribute__((noinline)) bank3_ready(void)
{
	return !BANK3_DETECT_ONLY && ras_mode && bank3_verdict == BANK3_FREE && bank3_delay_ok(ras_sample_delay) && bank3_wanted;
}

// A launch is decided (the menu waits for this command's answer; ACTIVATE
// follows): does it get bank 3 RAM? Only on a 400/800 whose RAM probe, in
// this run of the Pico, said 32K (BANK3_FREE), with the switch on.
// The RAM is cleared here, not at ACTIVATE: that takes longer than the
// 6502 gives the cart then
static void __attribute__((noinline)) bank3_prepare(void)
{
	if ((bank3_next = bank3_ready()))
		memset(bank3_mem, 0, BANK3_SIZE);
}

// CART_CMD_RAM_PROBE. True: the probe follows (ram_probe_loop)
static bool __attribute__((noinline)) bank3_cmd_probe(void)
{
	bank3_verdict = ras_mode ? BANK3_UNKNOWN : BANK3_NOT_800;
	// (the menu has started again: the switch is off until this probe's
	// verdict, and K after it; nothing is prepared)
	bank3_wanted = bank3_next = bank3_offer = false;
	cart_d5xx[0x01] = ras_mode;
	memset(&cart_d5xx[0x02], 0, 40);
	if (!ras_mode)
		strcpy((char*)&cart_d5xx[0x02], "RAM: XL/XE, no bank 3 RAM");
	return ras_mode;
}

// CART_CMD_RAM_REPORT. probed: the probe's loop ran just before it
static void __attribute__((noinline)) bank3_cmd_report(bool probed)
{
	char text[41] = "RAM: no probe";
	bank3_verdict = BANK3_UNKNOWN;
	bank3_wanted = false;
	if (probed) {
		bank3_report_t report = { cart_d5xx[0x10], cart_d5xx[0x11], cart_d5xx[0x12], cart_d5xx[0x13],
			cart_d5xx[0x16], cart_d5xx[0x17] };	// ($D514-$D516: open bus reads per region; bank 3's)
		// the log is of the probe's pass with RD4 high
		bank3_view_t high;
		bank3_view_from_log(bank3_log, bank3_log_n, &high);
		bank3_view_t upper;
		bank3_view_from_log(bank3_log + BANK3_LOG_SIZE, bank3_log5_n, &upper);
		bank3_verdict = bank3_decide(&report, &high, &upper);
		// a cartridge in the right slot (RD4 read high at the Pico's start):
		// to the probe its ROM is an empty bank. Never "free"
		if (right_slot_seen && bank3_verdict == BANK3_FREE)
			bank3_verdict = BANK3_ROM;
		// the start-up's bank 3 step (BANK3_AUTO): only where it can come on.
		// Never on here: CART_CMD_BANK3 decides, after its self-test
		bank3_offer = BANK3_AUTO && !BANK3_DETECT_ONLY && bank3_verdict == BANK3_FREE;
		bank3_text(text, &report, &high, &upper, bank3_verdict, right_slot_seen);
	}
	cart_d5xx[0x01] = bank3_verdict;
	memset(&cart_d5xx[0x02], 0, 40);
	strcpy((char*)&cart_d5xx[0x02], text);
}

// K's choice (bank3_user_off): Remember stores it with Remember on, when it
// changes
static void bank3_off_set(bool off)
{
	if (bank3_user_off == off)
		return;
	bank3_user_off = off;
	if (remember_on)
		remember_store();
}

// CART_CMD_BANK3 (key K). $D500 = 1: the key; 0: only asks; 3: the menu's
// start-up (BANK3_AUTO: as 1, but only to switch it on, and not if K has
// switched it off); 2: the menu's self-test is done, its compares passed at
// $D510 (tested: the self-test's loop ran just before this command). Before
// the switch goes on the cart is the RAM at $8000-$9FFF for the menu to
// test (bank3_selftest_loop: the first time the 6502 reads what the cart
// drives there): $D501 = 2 and true ask for that; it is on only after all
// 16 compares. Else $D501 is the menu's mark and $D502 the RAM line's tail
// (bank3_tail)
static bool __attribute__((noinline)) bank3_cmd_switch(bool tested)
{
	uint8_t what = cart_d5xx[0x00], n = tested ? cart_d5xx[0x10] : 0, answer = BANK3_MARK_OFF;
	char *tail = (char *)&cart_d5xx[0x02 + BANK3_TAIL_COL];
	memset(&cart_d5xx[0x02], 0, 40);
	if (BANK3_DETECT_ONLY || bank3_verdict != BANK3_FREE)
		bank3_wanted = false, answer = 0;
	// (the scan chose a sample point bank 3's loops can't keep up with:
	// BANK3_DELAY_MAX; this start's scan, whichever it is)
	else if (!bank3_delay_ok(ras_sample_delay)) {
		bank3_wanted = false;
		bank3_tail(tail, true, ras_sample_delay);
	}
	else if (what == 2) {
		// (a failed self-test leaves K's choice as it was)
		bank3_wanted = n == BANK3_PROBE_PASSES;
		bank3_tail(tail, false, n);
		if (bank3_wanted)
			bank3_off_set(false);
	}
	else if (what == 1 && bank3_wanted) {
		bank3_wanted = false;
		bank3_off_set(true);
	}
	// K (1), or the menu's start-up (3: offered with REMEMBER_ANSWER_BANK3)
	// unless K has switched it off: first the self-test
	else if (what == 1 || (what == 3 && !bank3_user_off && !bank3_wanted)) {
		memset(bank3_mem, 0, BANK3_SIZE);
		answer = 2;
	}
	cart_d5xx[0x01] = bank3_wanted ? BANK3_MARK_ON : answer;
	return answer == 2;
}
// The video trace (atari_cart.h): at AR_VT, after the video's file (arena.h)
#define vt	((vtrace_t *)(void *)&cart_ram[AR_VT])
/*
 The trace's two halves. Core 1 (emulate_video) pushes a traced access into the inter-core FIFO once its
 cycle's work is done: VT, one store to SIO (whose address the loop has in a register), as the pins were
 (A0-A12, CCTL bit 21: 0 for $D5xx, R/W bit 23) with the byte in D0-D7's place (the 6502's, or the cart's:
 VT_DATA, still in SIO's GPIO_OUT). Not the ring's work there: ~35 cycles, after which a 400/800's next
 sample (ras_delay, ~45 after the fall) came late, and the next cycle is often a cart read (a block's
 second byte; in the sim the 6502 got the byte before). Core 0 keeps the ring, vt_irq, at SIO_IRQ_PROC0
 (video_run: from core 1's launch to the end): ~100 cycles a push, ~16,000 a second (a line's block
 start each), under 1% of core 0; the FIFO's 8 hold a burst while it's late. Each into its entry:
 counted on the newest if the same access (bits 9-31), else a new entry with the timer. (game_run's too.)
 nplayer's inputs, a write to $D5E0-$D5E9 (CCTL and R/W low: A0-A12 less $15E0 under RAW_REGS; a marker
 read, a window access and the hand-back's TOKEN_AT from $D5EB fall outside), are kept apart, never in the
 ring (decision 5, Task E4): the sticks a scan line (PORTA, every step's) and the record a field, into
 vpad_irq (vpad.h: vpad_in, inline, PORTA's change through the encoders' decoders, SKSTAT held for the
 KBCODE written after it), about 122 cycles a write with PORTA unchanged, 77 more changed: a field 262
 (PAL 312) more interrupts, 0.77% of core 0 at 250 MHz with idle sticks, 1.25% at the decoders' top rate.
 In the ring a write a line would leave 3.9 fields; so a NES field is 2 entries (the top's markers, the
 bottom's), 3 with a VID_START
*/
void __not_in_flash_func(vt_irq)(void)
{
	vtrace_t *t = vt;
	while (sio_hw->fifo_st & SIO_FIFO_ST_VLD_BITS) {
		uint32_t v = sio_hw->fifo_rd, r = (v & (ADDR_GPIO_MASK | CCTL_GPIO_MASK | RW_GPIO_MASK)) - (0x1500 | VID_REG_IN);
		if (r < RAW_REGS) {		// nplayer's inputs ($D5E0-$D5E9 written: CCTL, R/W low): kept apart (vpad.h), not in the ring
			vpad_in(r, (uint8_t)(v >> 13));
			continue;
		}
		uint32_t *e = t->e[t->head % VT_N];
		uint32_t k = (v & (ADDR_GPIO_MASK | DATA_GPIO_MASK)) << 9 | (~v & RW_GPIO_MASK) << 7 | (v & CCTL_GPIO_MASK) << 10;
		if ((e[1] ^ k) >> 9)
			e = t->e[++t->head % VT_N], e[0] = timer_hw->timerawl, e[1] = k;
		else if ((e[1] + 1) & 511)
			e[1]++;
	}
	sio_hw->fifo_st = 0xFF;		// (its sticky flags)
}
#if A8_LOG
#define VT(k)			(sio_hw->fifo_wr = (k))
#define VT_DATA			(sio_hw->gpio_out & DATA_GPIO_MASK)
#define VT_NOTE(f, v)	(vt->f = (v))	// the header's snapshot
#define VT_HIDE(k)		__asm volatile ("" : "+l"(k))	// k's value unknown to the compiler from here
// core 1's raw ring, a bus cycle's word w: the slot's address from its own interpolator 0 (video_core1 sets it:
// lane 0 adds 4 a pop, masked to the ring's bytes; POP_FULL is BASE2 = raw plus that), one IOPORT load and no
// register kept through the loop; w, and RAW_MARK after it; at a turn of the ring (ACCUM0 reached RAW_N * 4)
// the timer into seen. ~11 cycles
#define RAW(w) do { uint32_t *_p = (uint32_t *)sio_hw->interp[0].pop[2]; _p[0] = (w); _p[1] = RAW_MARK; \
	if (__builtin_expect(sio_hw->interp[0].accum[0] & RAW_N * 4, 0)) vt->seen = timer_hw->timerawl; } while (0)
#else
#define VT(k)			((void)(k))
#define VT_DATA			0
#define VT_NOTE(f, v)	((void)0)
#define VT_HIDE(k)		((void)0)
#define RAW(w)			((void)(w))
#endif

/* ---- Pass 1, XL/XE: pin S is PHI2. Exactly the original loops. ---- */
#define ENGINE(name)				name
#define BUS_CYCLE_VARS
#define WAIT_PHI2_HIGH(pins)		while (!((pins = gpio_get_all()) & PHI2_GPIO_MASK))
#define WAIT_PHI2_LOW()				while (gpio_get_all() & PHI2_GPIO_MASK)
#define CAPTURE_WRITE(pins, last)	last = pins; while ((pins = gpio_get_all()) & PHI2_GPIO_MASK) last = pins
#include "cart_engines.h"
#undef ENGINE
#undef BUS_CYCLE_VARS
#undef WAIT_PHI2_HIGH
#undef WAIT_PHI2_LOW
#undef CAPTURE_WRITE

/* ---- Pass 2, stock 400/800: pin S is RASTIME, falling with PHI2. ---- */
#define ENGINE(name)				name##_ras
#define ENGINE_NO_CARTS

#define BUS_CYCLE_VARS \
	const uint32_t ras_delay = ras_sample_delay; \
	const uint32_t ras_late = ras_late_delay; \
	bool fell = false;		/* this cycle's PHI2 fall already seen */ \
	uint32_t t_fall = 0;	/* SysTick at that fall */

// Wait for PHI2 to fall (unless this cycle's handler already saw it), then
// for ras_delay more core cycles, just before PHI2 rises, with the address
// valid. S4/S5 (74LS42 on the motherboard) are valid by then too, but CCTL
// comes through one more decoder on the 800's personality board (74LS138 after
// the 74LS42's S6) and can settle later: a missed $D5DF write leaves the menu
// waiting for $D500 = $11 for ever. So while no select is active, keep
// sampling until ras_late (~70ns after PHI2 rises, still in time to answer a
// read) and act on the first one that appears.
#define BUS_SELECT_MASK	(CCTL_GPIO_MASK | S4_GPIO_MASK | S5_GPIO_MASK)
#define WAIT_PHI2_HIGH(pins) do { \
	if (!fell) { while (gpio_get_all() & PHI2_GPIO_MASK) ; t_fall = systick_hw->cvr; } \
	fell = false; \
	while (((t_fall - systick_hw->cvr) & SYSTICK_MASK) < ras_delay) ;	/* SysTick counts down */ \
	pins = gpio_get_all(); \
	if (__builtin_expect((pins & BUS_SELECT_MASK) == BUS_SELECT_MASK, 0)) \
		while (((pins = gpio_get_all()) & BUS_SELECT_MASK) == BUS_SELECT_MASK && \
		       ((t_fall - systick_hw->cvr) & SYSTICK_MASK) < ras_late) ; \
} while (0)

// Pin S is low for only ~100ns, so if this cycle's fall was already seen
// (by CAPTURE_WRITE) don't wait for another one.
#define WAIT_PHI2_LOW() do { \
	if (!fell) { while (gpio_get_all() & PHI2_GPIO_MASK) ; t_fall = systick_hw->cvr; fell = true; } \
} while (0)

// RASTIME falls ~10ns after PHI2 (one gate), so keep the bus sample from one
// poll before the fall to stay inside the CPU's write data hold time.
#define CAPTURE_WRITE(pins, last) do { \
	uint32_t _p1 = pins, _p2 = pins; \
	while ((pins = gpio_get_all()) & PHI2_GPIO_MASK) { _p2 = _p1; _p1 = pins; } \
	t_fall = systick_hw->cvr; fell = true; \
	last = _p2; \
} while (0)

#include "cart_engines.h"
#include "bank3_engines.h"	// 400/800 only: no XL/XE versions
#undef ENGINE
#undef BUS_CYCLE_VARS
#undef WAIT_PHI2_HIGH
#undef WAIT_PHI2_LOW
#undef CAPTURE_WRITE

void emulate_cartridge(int cartType) {
	// every cartridge, on both machines: the one engine (on a 400/800 with bank 3's RAM in its views)
	if (cartType == CART_TYPE_BIG) bigcart_run();
	else if (cartType == CART_TYPE_XEX) bigcart_feed_run(bank3_next);	// (an XEX's pages: bigcart.h, "the feed")
	else if (ras_mode || cartType == CART_TYPE_NONE)
	{	// no cartridge (cartType = 0)
		if (bank3_next)
			emulate_bank3(BANK3_ONLY);	// ... but the RAM at $8000-$BFFF (never returns)
		RD4_LOW;
		RD5_LOW;
		while (1) ;
	}
	while (1) ;
}

/*
 The latest point in the cycle a late select (BUS_SAMPLE_LATE_CYCLES) is still
 looked for: a read found later than this can't be answered before PHI2
 falls (~30 cycles to the data, plus the 6502's setup time).
*/
#define BUS_LATE_BEFORE_END	45
static uint32_t ras_late_limit(void) { return measured_s_period > BUS_LATE_BEFORE_END ? measured_s_period - BUS_LATE_BEFORE_END : 0; }

static void set_ras_delay(uint32_t delay)
{
	ras_sample_delay = delay;
	ras_late_delay = delay + BUS_SAMPLE_LATE_CYCLES;
	if (ras_late_delay > ras_late_limit()) ras_late_delay = ras_late_limit() > delay ? ras_late_limit() : delay;
}

/*
 Measure pin S (PHI2 on XL/XE, RASTIME on a stock 400/800): average low time
 and period over MEASURE_CYCLES bus cycles, in core clock cycles, timed with
 SysTick, plus the shortest and longest low time (a short minimum would mean
 glitches on pin S).

 At power-on the Atari's clock may still be starting (the 800's 3.58MHz
 oscillator runs off its +12V rail) while the Pico, which now boots in a few
 ms, is already measuring. So measure_bus_timing() repeats the measurement
 until two in a row agree and the period is plausible, rather than falling
 back to XL/XE timing on the first odd reading.

 After a power-on it also keeps measuring until MEASURE_SETTLE_MS after the
 Pico's boot, and uses the last steady measurement from then: the first one,
 ~13ms after power-on, is taken while the 800's supplies are still coming up
 (an 800 needs a quick power off/on, which keeps the Pico and its first
 measurement, to start reliably). The first steady low time is kept for the
 banner (eN). With RD5 high from power-on (atari_cart_power_on) an 800's OS
 needs the menu ROM only at its cartridge check, ~329ms after its 6502
 starts, which is itself ~35-40ms after power-on (Altirra: the bus may float
 until then). After a reboot with the Atari already running (the cart's
 reset button, a watchdog reboot) it doesn't wait.

 It stops at MEASURE_DEADLINE_MS after the Pico's boot whatever it has, and
 takes the last plausible measurement, or XL/XE timing if there was none (no
 clock: nothing to serve yet anyway).
*/
#define MEASURE_CYCLES		128		// ~72us per attempt
#define MEASURE_TIMEOUT		200000	// polls, ~6ms at 250MHz; pin S toggles every ~0.56us
#define MEASURE_SETTLE_MS	200		// after a power-on: measure until then
#define MEASURE_DEADLINE_MS	250		// ms since the Pico's boot: the menu is served by then
uint32_t measured_s_low_min, measured_s_low_max, measured_tries, measured_at_ms;
uint32_t measured_early_low;		// the first steady measurement's low time
bool measured_stable;				// false: stopped by MEASURE_DEADLINE_MS

typedef struct { uint32_t low, period, low_min, low_max; } pin_s_timing_t;

// Wait for pin S to reach a level; t = SysTick then. Inlined, so a fall can
// be followed straight away by polling for the rise: RASTIME is low for only
// ~25 cycles, and work done in between would make it look longer.
#define WAIT_PIN_S(level, t) ({ 	uint32_t _n = MEASURE_TIMEOUT; 	while (_n && (((gpio_get_all() & PHI2_GPIO_MASK) != 0) != (level))) _n--; 	(t) = systick_hw->cvr; 	_n != 0; })

static bool __not_in_flash_func(measure_pin_s)(pin_s_timing_t *m)
{
	uint32_t t_rise, t_fall, t_prev_fall, low = 0, period = 0;
	uint32_t low_min = ~0u, low_max = 0;
	bool ok = WAIT_PIN_S(true, t_rise) && WAIT_PIN_S(false, t_prev_fall);
	for (int i = 0; ok && i < MEASURE_CYCLES; i++) {
		// pin S low: only poll for the rise
		ok = WAIT_PIN_S(true, t_rise);
		if (!ok) break;
		// pin S high (most of the cycle): book the low just ended
		uint32_t l = (t_prev_fall - t_rise) & SYSTICK_MASK;
		low += l;
		if (l < low_min) low_min = l;
		if (l > low_max) low_max = l;
		ok = WAIT_PIN_S(false, t_fall);
		period += (t_prev_fall - t_fall) & SYSTICK_MASK;
		t_prev_fall = t_fall;
	}
	if (!ok) return false;
	m->low = low / MEASURE_CYCLES;
	m->period = period / MEASURE_CYCLES;
	m->low_min = low_min;
	m->low_max = low_max;
	return true;
}

static bool close_to(uint32_t a, uint32_t b, uint32_t d) { return a + d >= b && b + d >= a; }

void __not_in_flash_func(measure_bus_timing)(uint32_t settle_ms)
{
	pin_s_timing_t prev = {0}, cur = {0};
	bool have_prev = false, stable = false, have_early = false;
	uint32_t irq = save_and_disable_interrupts();
	// SysTick: 24-bit down counter on the core clock, no interrupt
	systick_hw->csr = 0;
	systick_hw->rvr = SYSTICK_MASK;
	systick_hw->cvr = 0;
	systick_hw->csr = 0x5;	// ENABLE | CLKSOURCE=processor

	// the timer counts us since boot, with interrupts off too
	uint32_t tries = 0;
	while (1) {
		tries++;
		if (measure_pin_s(&cur)) {
			bool plausible = cur.period >= BUS_PERIOD_MIN_CYCLES && cur.period <= BUS_PERIOD_MAX_CYCLES;
			stable = plausible && have_prev && close_to(cur.period, prev.period, 2) && close_to(cur.low, prev.low, 3);
			prev = cur;
			have_prev = plausible;
			if (stable && !have_early) { measured_early_low = cur.low; have_early = true; }
		}
		else
			have_prev = stable = false;
		uint32_t now = time_us_32();
		if (stable && now >= settle_ms * 1000u)
			break;
		if (tries >= 2 && now >= MEASURE_DEADLINE_MS * 1000u)
			break;
	}
	restore_interrupts(irq);

	measured_tries = tries;
	measured_stable = stable;
	measured_at_ms = to_ms_since_boot(get_absolute_time());
	if (have_prev) {
		measured_s_low = prev.low;
		measured_s_period = prev.period;
		measured_s_low_min = prev.low_min;
		measured_s_low_max = prev.low_max;
	}
	bus_timing_t t = bus_timing_classify(measured_s_low, measured_s_period);
	ras_mode = t.ras_mode;
	ras_first_delay = t.sample_delay;
	set_ras_delay(t.sample_delay);
}

/*
 A status line for the menu, written into the boot ROM's 22 blank characters
 at diag_text (rom.h's A8PicoCart_rom_diag_text, from the menu's labels; the
 menu shows them, as they were when it started, on row 5 while its '?' key
 has the diagnostics on). Until
 the first command, the bus
 measurement, e.g.
     R37/35-43 139 e37 t200
 R = 400/800 (RASTIME) timing, X = XL/XE (PHI2) timing; then pin S low time
 average/min-max and period, in 4ns core clock cycles; eN = the low time of
 the first steady measurement, ~13ms after power-on (the one used before
 MEASURE_SETTLE_MS), or dN = none steady by MEASURE_DEADLINE_MS; tN = ms from
 the Pico's boot to the menu being served.
 Once commands have come, the command log, which the menu shows when it draws
 its title again (RESET), e.g.
     R37 n12 r1 d0 01 02
 n12 = commands since power-on; r1 = commands the menu had to send again;
 d0 = of those, ones already run (only the answer was lost); then the last
 two commands, the newest last.
*/
#ifndef SHOW_BUS_TIMING_IN_MENU
#define SHOW_BUS_TIMING_IN_MENU 1
#endif

uint32_t cmd_count;		// commands received since power-on (kept over a watchdog reboot)
uint32_t cmd_last4;		// the last four command bytes, the newest in the low byte
uint32_t cmd_resends;	// commands the menu had to send again (no answer in ~0.5s)
uint32_t cmd_dups;		// ... of them, ones already run (only the answer was missed)

static uint8_t atascii_to_internal(char c)
{
	return (c >= 0x20 && c < 0x60) ? c - 0x20 : (c < 0x20 ? c + 0x40 : c);
}

static void show_status_in_menu(void)
{
	const size_t gap = 22, at = A8PicoCart_rom_diag_text;	// diag_text's 22 blanks (tools/mkrom.py, from the menu's labels)
	char text[23];	// up to the 22 blank characters, and the NUL
	if (cmd_count == 0)
		snprintf(text, sizeof text, "%c%lu/%lu-%lu %lu %c%lu t%lu", ras_mode ? 'R' : 'X',
			(unsigned long)measured_s_low, (unsigned long)measured_s_low_min, (unsigned long)measured_s_low_max,
			(unsigned long)measured_s_period, measured_stable ? 'e' : 'd',
			(unsigned long)(measured_stable ? measured_early_low : (measured_tries < 99 ? measured_tries : 99)),
			(unsigned long)measured_at_ms);
	else
		snprintf(text, sizeof text, "%c%lu s%lu n%lu r%lu d%lu %02lX", ras_mode ? 'R' : 'X',
			(unsigned long)measured_s_low, (unsigned long)ras_sample_delay, (unsigned long)cmd_count,
			(unsigned long)cmd_resends, (unsigned long)cmd_dups, (unsigned long)(cmd_last4 & 0xFF));
	size_t n = strlen(text);
	for (size_t k = 0; k < gap; k++)
		boot_rom[at + k] = atascii_to_internal(k < n ? text[k] : ' ');
}

/* 400/800 ATR mode (see above) */

// (ctx: the disk's MountedATR)
static int atr400_read_page(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf)
{
	MountedATR *m = ctx;
	if (m->is_atx) {
		// (only the drive list's auto-flip reads an ATX this way: a
		// sector's first good copy, no timing)
		uint8_t *sec = atx_sec;
		if (page > 1 || atx_plain_read(mounted_atx(m), sector, sec))
			return 2;
		memcpy(buf, &sec[page * 128], 128);
		return 0;
	}
	return read_atr_sector(ctx, sector, page, buf);
}

static int atr400_write_page(void *ctx, uint32_t sector, uint8_t page, const uint8_t *buf)
{
	return write_atr_sector(ctx, sector, page, (uint8_t *)buf);
}

static int atr400_format(void *ctx)
{
	// zeros in RAM, not const: flash can't be read while it's programmed.
	// After the printer's text, which may be waiting
	enum { ZERO_SIZE = 512 };
	_Static_assert(ATR_BUF_SIZE + PRN_BUF_SIZE + ZERO_SIZE <= sizeof(atr_buf), "the zeros fit atr_buf");
	uint8_t *zero = &atr_buf[ATR_BUF_SIZE + PRN_BUF_SIZE];
	MountedATR *m = ctx;
	UINT bw;
	memset(zero, 0, ZERO_SIZE);
	if (f_lseek(&m->fil, m->geom.data_offset) != FR_OK)
		return 1;
	for (int left = (int)f_size(&m->fil) - m->geom.data_offset; left > 0; left -= ZERO_SIZE) {
		UINT n = left < ZERO_SIZE ? (UINT)left : ZERO_SIZE;
		if (f_write(&m->fil, zero, n, &bw) != FR_OK || bw != n)
			return 1;
	}
	return f_sync(&m->fil) != FR_OK;
}

// The boot ROM holds the window's code (A8PicoCart.asm, AtrWin) and marks
// it, and the table of the work area's routines: an older ROM (a stale
// rom.h) has no table, or one this firmware can't use
bool atr400_rom_ok(void)
{
	return memcmp(&boot_rom[ATR_WIN_ROM_OFFSET + AW_SIG], "A8PC", 4) == 0
		&& atr_tpl_ok(boot_rom, sizeof(boot_rom), ATR_TPL_ROM_OFFSET, AW_REGS);
}

/*
 The printer: the text of P:'s records (atr_dev.c) goes to the cart, each
 print to its own file, /PRINTER/TEXTFILE0001.TXT, TEXTFILE0002.TXT, ...
 (atr_dev.h, "the print files": the user's choice, 2026-11-29; until then
 one appended /PRINTER.TXT, which is left alone if it's there). A new file
 starts at the first record after ATR mode starts, and at a record that
 comes 10 s or more after the last one; its number is the highest in the
 folder + 1. The folder is made when the cart starts on USB
 (cart_files_init), or here if it's missing. The text gathers in RAM (so the
 6502 doesn't wait for the flash at every line, and FatFs writes whole
 sectors from RAM: flash can't be read while it's programmed) one 512-byte
 piece at a time (prn_text_write, prn_files.c): a whole piece is written
 when it has gathered (PRN_PIECE), the file is synced when PRN_SYNC_AT
 bytes have been written since the last sync, and what is left is written
 and synced when the printer has been idle for PRN_IDLE_US, so little is
 lost when the Atari is switched off. (The buffer held 4K until the file
 buffers were cut: nothing needs more than a piece.)
 All of it on core 0, while core 1 serves the bus from RAM (emulate_atr400).
*/
#define PRN_IDLE_US		2000000
#define prn_buf			(&atr_buf[ATR_BUF_SIZE])	// in ATR mode's work area, after the sector
_Static_assert(ATR_BUF_SIZE + PRN_BUF_SIZE <= sizeof(atr_buf), "the printer's text fits the work area");
// ATR mode's own state, in the disks' row (arena.h's AR_ATR_RUN, above BASIC): all of it set at atr400_run's start
// (prn_last_us is read before it is set only with prn_printed false, which ignores it), dead after it: ATR mode
// never returns
typedef struct {
	atr_disk_t disks[ATR_MAX_DISKS];	// atr400_run's
	uint64_t last_us;		// the last record's time
	FIL fil;
	prn_text_t text;		// the text gathered, and how much of the file isn't synced
	bool printed;			// a record came since ATR mode started
	uint8_t state;			// PRN_*
} atr_run_t;
enum { PRN_NO_FILE, PRN_OPEN, PRN_FAILED };
#define atr_run			(*(atr_run_t *)(void *)&cart_ram[AR_ATR_RUN])
#define prn_text		(atr_run.text)
#define prn_len			(prn_text.len)
#define prn_unsynced	(prn_text.unsynced)
#define prn_last_us		(atr_run.last_us)
#define prn_printed		(atr_run.printed)
#define prn_state		(atr_run.state)
#define prn_fil			(atr_run.fil)
// the folder's numbers while a new file is made: at cart_ram's start (the
// menu's directory list, dead in ATR mode), below the disks (arena.h)
#define prn_scan	((atr_prn_scan_t *)&cart_ram[0])

// The text to the file: the whole pieces, or all of it and synced
static void prn_write(bool all)
{
	if (!prn_text_write(prn_state == PRN_OPEN ? &prn_fil : NULL, prn_buf, &prn_text, all)
			&& prn_state == PRN_OPEN)
		prn_state = PRN_FAILED;	// (full, most likely)
}

// The next print file (prn_files.c): the last one's text written and the
// file closed first. PRN_FAILED if it can't be made (no number left, the
// flash full): the records are then refused until the next file is due.
static void prn_new_file(void)
{
	if (prn_state == PRN_OPEN) {
		prn_write(true);
		f_close(&prn_fil);
	}
	prn_len = 0;
	prn_unsynced = 0;
	prn_state = prn_file_create(&prn_fil, prn_scan, &fno) ? PRN_OPEN : PRN_FAILED;
}

// One command for the printer, its data (n bytes, 0 = none) in atr_buf
static uint8_t prn_command(const uint8_t cfb[4], size_t n)
{
	if (cfb[1] == 0x57) {	// 'W': a record
		uint64_t now = time_us_64();
		if (atr_prn_new_file(prn_printed, (uint32_t)(prn_last_us / 1000), (uint32_t)(now / 1000)))
			prn_new_file();
		prn_printed = true;
		prn_last_us = now;
		if (prn_state != PRN_OPEN)
			return SIO_DEVICE_ERROR;
	}
	// (prn_len is below PRN_PIECE here: there's room for the text)
	size_t len;
	uint8_t status = atr_prn_command(cfb, atr_buf, n, (char *)&prn_buf[prn_len], &len);
	prn_len += len;
	return status;
}

// core 1: the bus, forever. In RAM, like all it calls: core 0 writes flash.
static void __ram_deferred_func(atr400_core1)(void)
{
	// SysTick is per core; the 400/800 bus loop times bus cycles with it
	systick_hw->csr = 0;
	systick_hw->rvr = SYSTICK_MASK;
	systick_hw->cvr = 0;
	systick_hw->csr = 0x5;	// ENABLE | CLKSOURCE=processor
	if (bank3_next)
		emulate_atr400_b3();	// (400/800 only) with the RAM at $8000-$BFFF
	else
		CALL_ENGINE(emulate_atr400);
}

// core 0: start core 1 on the bus, then do the drives' and the printer's
// commands. Never returns. With num_drives = 0 (X=Boot) the trap takes no
// drive, only the printer; with a tape (cas_loaded) there is no trap, and each
// request gets the tape's next record.
#define TAPE_OVER_US	5000000		// the tape over and no request for so long: VVBLKI goes back to the OS
void atr400_run(void)
{
	// the mounted images (up to ten), and which is in each drive (four at
	// most; the disk swap key and auto-flip change D1:'s)
	atr_disk_t *disks = atr_run.disks;
	atr_drives_t drives;
	atr_drives_init(&drives, num_drives);
	for (int i = 0; i < drives.disks; i++) {
		MountedATR *m = &mountedATRs[i];
		disks[i] = (atr_disk_t){
			.sector_size = m->geom.sector_size,
			.num_sectors = m->geom.num_sectors,
			.read_only = m->readOnly,
			.read_page = atr400_read_page,
			.write_page = atr400_write_page,
			.format = atr400_format,
			.ctx = m,
		};
	}
	prn_len = 0;
	prn_unsynced = 0;
	prn_state = PRN_NO_FILE;
	prn_printed = false;
	const uint8_t *tpl = &boot_rom[ATR_TPL_ROM_OFFSET];	// (checked: atr400_rom_ok)
	memcpy(atr_win, &boot_rom[ATR_WIN_ROM_OFFSET], sizeof(atr_win));
	// the devices the trap takes: D1: to Dn: (n = 4 at most, however many
	// disks the list has), and P: (before the 6502 can
	// run the window: core 1 isn't serving it yet). With the printer
	// switched off, P: isn't ours: the trap compares with $FF, which no SIO
	// device is, and passes $40 on to the OS's SIO, the real bus. $FF and
	// not 0: the compare must leave the carry clear for the drive test
	// that follows it (AtrIrq: sbc #$30)
	atr_win[ATR_TPL_DRIVES_AT(tpl)] = num_drives > 0 ? drives.n : 0;
	atr_win[ATR_TPL_PRINTER_AT(tpl)] = printer_on ? SIO_DEVICE_PRINTER : 0xFF;
	if (cas_loaded) {	// (CasBoot reads INIT, LOAD + 6 and the C: handler's bytes here, before its first request)
		uint16_t run = tape.at + 6;
		memcpy(atr_win, &boot_rom[A8PicoCart_rom_TapeHeadAt], A8PicoCart_rom_TapeTailAt - A8PicoCart_rom_TapeHeadAt);
		memcpy(&atr_win[A8PicoCart_rom_TapeTail], &boot_rom[A8PicoCart_rom_TapeTailAt], A8PicoCart_rom_TapeEndAt - A8PicoCart_rom_TapeTailAt);
		memcpy(&atr_win[A8PicoCart_rom_TapeRunAt], &run, 2);
		memcpy(&atr_win[AW_DCB], tape.boot, sizeof(tape.boot));
		if (A8_LOG)
			*tape_log = (tape_log_t){ .magic = TAPE_MAGIC, .records = tape.records, .nrec = tape.boot[1] };
	}
	uint64_t over_us = 0;	// when it goes back (0: a record is to come)
	atr_win[AW_GO] = 0;
	atr_win[AW_SHOW] = basic_rom_show_bits(atr_basic_rom != NULL, basic_wanted);	// (writes don't change it)
	uint32_t done_seq = atr_go_seq;
	uint8_t *work = &atr_win[ATR_TPL_WORK_OFFSET(tpl)];
	// the command whose data for the drive the 6502 is sending (TplSend)
	bool sending = false;
	uint8_t send_cfb[4], send_dstats = 0;
	uint16_t send_dbuf = 0, send_dbyt = 0;
	int send_tries = 0;

	// core 1 wins RAM bank conflicts with core 0's file system work
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;
	multicore_launch_core1(atr400_core1);

	while (1) {
		uint32_t seq = atr_go_seq;
		// an ATX's answer isn't due before the drive would have given it
		// (hold_us: when the OS's SIO would have returned)
		uint64_t now_us = time_us_64(), hold_us = 0;
		bool err_data = false;	// a failed read whose data the Atari gets all the same
		if (seq == done_seq) {
			// nothing to do: sleep until core 1's SEV. With text waiting
			// for the print file, watch the clock instead (no interrupt
			// needed), for 2 s at most; so with a tape that is over
			if (over_us) {
				if (now_us >= over_us) {	// TapeEnd into the idle work area, then TapeVbi's last jmp there: one byte, any VBI may read it
					over_us = 0;
					memcpy(work + 3, &boot_rom[A8PicoCart_rom_TapeEndAt], A8PicoCart_rom_TapePiecesEnd - A8PicoCart_rom_TapeEndAt);
					__dmb();
					atr_win[A8PicoCart_rom_TapeChainHi] = 0xD5;
				}
			}
			else if (!prn_len && !prn_unsynced)
				__wfe();
			else if (time_us_64() - prn_last_us >= PRN_IDLE_US)
				prn_write(true);
			continue;
		}
		// (core 1 stores the byte before it counts: if this is a newer
		// command's byte, the count has changed by the end, and nothing of
		// this round is answered)
		uint8_t arg = atr_go_arg;
		uint8_t cfb[4], dstats, status;
		uint16_t dbuf, dbyt;
		bool run = false;	// do the command now
		int routine = ATR_TPL_NODATA;
		if (arg & 0x80) {
			// a new command: its DCB (the 6502 waits, so it's not changing),
			// and the command frame SIO made of it
			const uint8_t *dcb = &atr_win[AW_DCB];
			cfb[0] = dcb[DCB_DDEVIC] + dcb[DCB_DUNIT] - 1;
			cfb[1] = dcb[DCB_DCOMND];
			cfb[2] = dcb[DCB_DAUX1];
			cfb[3] = dcb[DCB_DAUX2];
			dstats = dcb[DCB_DSTATS];
			dbuf = dcb[DCB_DBUFLO] | dcb[DCB_DBUFHI] << 8;
			dbyt = dcb[DCB_DBYTLO] | dcb[DCB_DBYTHI] << 8;
			sending = false;
			// the disk swap key, before the command sees D1:'s disk
			atr_drives_command(&drives, cfb[0], arg);
			// auto-flip: a search or a probe that starts again gets the next disk (X=Boot: no drives, nothing to flip)
			if (num_drives > 0)
				atr_drives_search(&drives, cfb, disks, (uint32_t)(time_us_64() / 1000));
			if (cas_loaded)
				run = true;
			else if ((num_drives == 0 || atr_drives_unit(&drives, cfb[0]) < 0) && !(printer_on && cfb[0] == SIO_DEVICE_PRINTER))
				status = SIO_TIMEOUT;	// no such device (the trap doesn't pass these on)
			else if ((dstats & 0xC0) && (dbyt == 0 || dbyt > ATR_TPL_MAX_BYTES))
				status = SIO_TIMEOUT;	// a real drive would leave SIO waiting for bytes
			else if (dstats & 0x80) {
				// data for the device: first have the 6502 send it
				sending = true;
				memcpy(send_cfb, cfb, sizeof(cfb));
				send_dstats = dstats;
				send_dbuf = dbuf;
				send_dbyt = dbyt;
				send_tries = 0;
				routine = atr_tpl_send_for(dbyt);
				status = SIO_OK;
			}
			else
				run = true;
		}
		else if (arg == 0 && sending) {
			// the data is in: send_dbyt bytes, then the 6502's sum of them
			memcpy(cfb, send_cfb, sizeof(cfb));
			dstats = send_dstats;
			dbuf = send_dbuf;
			dbyt = send_dbyt;
			if (atr_sum6502(atr_buf, dbyt) == atr_buf[dbyt]) {
				sending = false;
				run = true;
			}
			else if (++send_tries < 3) {
				routine = atr_tpl_send_for(dbyt);	// again
				status = SIO_OK;
			}
			else {
				sending = false;
				status = ATR_TPL_SUM_ERROR;
			}
		}
		else {
			// "the data is in" with no command waiting for data
			sending = false;
			dbuf = dbyt = 0;
			dstats = 0;
			status = SIO_NAK;
		}
		uint8_t sum = 0;
		if (run) {
			int unit = num_drives > 0 ? atr_drives_unit(&drives, cfb[0]) : -1;
			if (cas_loaded) {
				atr_win[A8PicoCart_rom_TapeChainHi] = 0xE4;	// (before the work area changes under a VBI)
				status = cas_next(&tape, atr_buf, &dbuf, &dbyt, &err_data);
				dstats = 0x40;
				over_us = cas_over(&tape) ? now_us + TAPE_OVER_US : 0;
				if (A8_LOG) {
					tape_log->asked++, tape_log->served = tape.served, tape_log->status = status;
					memcpy(tape_log->dcb, &atr_win[AW_DCB], sizeof(tape_log->dcb));
				}
			}
			else if (unit >= 0) {
				atr_disk_t *disk = &disks[drives.image[unit]];
				MountedATR *m = &mountedATRs[drives.image[unit]];
				disk->unit = unit;	// (where the swap key has put it)
				if (m->is_atx)
					status = atx_command(mounted_atx(m), unit, cfb, atr_buf, now_us, &hold_us, &err_data);
				else
					status = atr_sio_command(disk, cfb, atr_buf);
			}
			else if (printer_on && cfb[0] == SIO_DEVICE_PRINTER)
				status = prn_command(cfb, (dstats & 0x80) ? dbyt : 0);
			else
				status = SIO_TIMEOUT;
			if ((status == SIO_OK || err_data) && (dstats & 0x40)) {
				// data from the drive: the 6502 fetches it, and checks its sum
				// (an ATX's bad sector too: a drive sends the data after its
				// 'E', and SIO stores it; the status stays the error)
				routine = atr_tpl_read_for(dbyt);
				sum = atr_sum6502(atr_buf, dbyt);
			}
		}
		// the routine before the status: the 6502 runs it once it has read
		// the status (twice), and never while it's being written
		atr_tpl_build(tpl, routine, dbuf, dbyt, sum, work);
		done_seq = seq;
		// the 6502 waits in the window meanwhile, as for any command; a
		// newer command (after a RESET) ends the wait
		while (time_us_64() < hold_us && atr_go_seq == seq)
			;
		__dmb();	// the buffer and the routine before the status
		if (atr_go_seq == seq) {	// (else a newer command, after a RESET: answer that)
			atr_win[AW_GO] = status;
			__dmb();
			// ... and one that came in just now: core 1 cleared AW_GO for
			// it before counting, perhaps before the status was stored
			if (atr_go_seq != seq)
				atr_win[AW_GO] = 0;
		}
		// the print file, after the status: the 6502 goes on meanwhile
		if (prn_len >= PRN_PIECE)
			prn_write(false);
	}
}

/* ---- Video player (video.h): core 0's side ---- */

#define vid_s			((vid_stream_t *)&cart_ram[AR_VID_STREAM])
#define vid_fil			((FIL *)&cart_ram[AR_VID_FIL])
#define vid_colbk		(&cart_ram[AR_VID_COLBK])	// the picture's COLBKs on the other standard's GTIA (vid_map_colbk, vid_fill_grey)
#define vid_last_sample	(cart_ram[AR_VID_LAST])		// the fade's start: the last field's last level
static uint32_t vid_pic_seq;	// the last field made with a new picture
int vid_cur;					// the picture (pair of windows) the last field made shows (a NES session's too)

static int vid_read(void *ctx, void *buf, uint32_t n)
{
	UINT br;
	return f_read((FIL *)ctx, buf, n, &br) == FR_OK ? (int)br : -1;
}

static int vid_seek(void *ctx, uint32_t off)
{
	return f_lseek((FIL *)ctx, off) == FR_OK ? 0 : -1;
}

// A session's transport, its open's tail (video_open, game_open): the four windows from cart_ram's start, zeros and
// the player's part at $BE10 (bin: vplayer's, nplayer's or cplayer's, VP_LEN bytes at VP_BASE, the others' the same), the 6502's
// RAM image img, the ring zeroed with slot 0 on window 0 (its links the session's), no field, no key, the trace
// empty and kept until the run's end (video_run's, game_run's). In flash, once an open
void __attribute__((noinline)) vid_session_open(const uint8_t *img, const uint8_t *bin)
{
	_Static_assert(VP_BASE == NP_BASE && VP_LEN == NP_LEN && VP_MARK == VID_MARK && NP_MARK == VID_MARK &&
		GP_BASE == NP_BASE && GP_LEN == NP_LEN && GP_MARK == VID_MARK && AP_BASE == NP_BASE && AP_LEN == NP_LEN && AP_MARK == VID_MARK,
		"vplayer.asm's, nplayer.asm's and both cplayer.asm's window part at one place, their MARK video.h's");
	for (int w = 0; w < 4; w++) {
		vid_win[w] = &cart_ram[w * VID_WIN_SIZE];
		memset(vid_win[w], 0, VID_WIN_SIZE);
		memcpy(vid_win[w] + (VP_BASE - 0xA000), bin, VP_LEN);
	}
	vid_img = &cart_ram[AR_VID_IMG];
	memcpy(vid_img, img, 2 * VID_BLOCK);
	vid_ring = (vid_field_t *)&cart_ram[AR_VID_RING];
	memset(vid_ring, 0, VID_RING * sizeof(vid_field_t));
	vid_ring[0].win = vid_win[0];	// (the 6502's start is in every window, and runs before the first field)
	vid_seq = 0;
	vid_ready = 0;		// no field until the 6502 says which machine it is (video_run, ns_frame)
	vid_mstd = 0;
	vid_underruns = 0;
	vid_stop_req = 0;
	vid_quit_req = 0;
	vid_cur = 0;
	if (A8_LOG) {
		memset(vt, 0, sizeof *vt);
		vt->magic = VT_MAGIC, vt->bus = (uint32_t)ras_mode << 31 | ras_sample_delay;
	}
}

// OPEN_ITEM on an .A8V: the file open, its first picture in window 0 and
// its first field made. 0, or -1 with a message in msg (31 characters)
static int video_open(const char *path, char *msg)
{
	doneFatFsInit = 0;	// the menu's directory reads unmount the volume
	if (f_mount(&FatFs, "", 1) != FR_OK) {
		strcpy(msg, "Can't read flash memory");
		return -1;
	}
	doneFatFsInit = 1;
	memset(vid_s, 0, sizeof(*vid_s));
	if (f_open(vid_fil, path, FA_READ) != FR_OK) {
		strcpy(msg, "Can't open file");
		return -1;
	}
	vid_s->read = vid_read;
	vid_s->seek = vid_seek;
	vid_s->ctx = vid_fil;
	uint8_t audio[VID_LINES];
	int r = vid_stream_open(vid_s);
	if (r == VID_OK)
		r = vid_stream_next(vid_s, audio, 1);		// the first picture decodes
	if (r == 1)
		r = vid_stream_open(vid_s);		// (and from the start again, for video_run)
	if (r != VID_OK) {
		f_close(vid_fil);
		strcpy(msg, r == VID_ERR_MAGIC ? "Not an A8V video" :
			r == VID_ERR_VERSION ? "A8V: a newer version" :
			r == VID_ERR_FORMAT ? "A8V: bad header or record" : "A8V: bad file");
		return -1;
	}
	vid_session_open(vplayer_img, vplayer_bin);
	for (int i = 0; i < VID_RING; i++)
		vid_ring[i].next = &vid_ring[(i + 1) % VID_RING];
	vid_pic_seq = 0;
	vid_last_sample = 0;	// (a fade before the first field: from silence, not the last video's sound)
	return 0;
}

// a fault while a video plays (hardfault_report): every line of every
// field in mode 9 with a red COLBK, so a frozen picture says which core
// stopped: red, core 0 (core 1 still serves the fields). (Game Boy, 2600:
// these two bytes are COLPF0 and COLPF1, two of the picture's four colours: both red, $41 the darker)
static void __not_in_flash_func(video_fault_paint)(void)
{
	for (int i = 0; i < VID_RING; i++)
		for (int k = 0; k < VID_LINES; k++) {
			vid_ring[i].code[k * VID_STRIDE] = VID_PRIOR_LUM;
			vid_ring[i].code[k * VID_STRIDE + 1] = 0x44;
		}
}

void __ram_deferred_func(video_core1)(void)	// (video_run's and game_run's)
{
	systick_hw->csr = 0;	// (as atr400_core1)
	systick_hw->rvr = SYSTICK_MASK;
	systick_hw->cvr = 0;
	systick_hw->csr = 0x5;
	if (A8_LOG) {		// the raw ring's slots (RAW): lane 0 counts in bytes, masked to bits 2-12 (RAW_N words), lane 1 adds 0
		interp_hw_t *ip = &sio_hw->interp[0];	// (this core's own)
		ip->accum[0] = ip->accum[1] = ip->base[1] = ip->ctrl[1] = 0;
		ip->base[0] = 4, ip->base[2] = (uintptr_t)vt->raw;
		ip->ctrl[0] = 2 << SIO_INTERP0_CTRL_LANE0_MASK_LSB_LSB | (__builtin_ctz(RAW_N) + 1) << SIO_INTERP0_CTRL_LANE0_MASK_MSB_LSB;
	}
	CALL_ENGINE(emulate_video);
	while (1)
		__wfe();			// (core 0 resets this core)
}

// ACTIVATE after video_open: core 1 serves the player; core 0 keeps the
// fields coming (the file over and over) until the 6502 quits, after a key
// and a fade. Then back to the command loop: the menu is served at once.
// (Its start and end are game_run's too, session.c: one function for both
// re-laid emulate_atr400's spill slots in every arrangement tried, Task D1)
static void video_run(void)
{
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;	// core 1 first
	vid_active = true;
	multicore_launch_core1(video_core1);
	if (A8_LOG) {		// the trace: core 1's pushes (after the launch's own use of the FIFO)
		irq_set_exclusive_handler(SIO_IRQ_PROC0, vt_irq);
		irq_set_enabled(SIO_IRQ_PROC0, true);
	}
	int stopping = 0;	// 1: the fade next (its last record has no marker: the 6502 leaves, QUIT), 2: made
	uint8_t audio[VID_LINES];
	while (!vid_quit_req) {
		if (!vid_mstd) {	// the 6502's first VID_REG_START says; core 1 ignores them until a field is ready
			__wfe();
			continue;
		}
		int lines = vid_mstd & VID_M_PAL_ANTIC ? VID_LINES_PAL : VID_LINES_NTSC;	// ANTIC's
		// a file of the other standard than the GTIA's: its colours through the tables, once a new picture (video.h)
		const uint8_t *map = vid_s->hdr.pal == !(vid_mstd & VID_M_NTSC_GTIA) ? NULL : vid_colortab[vid_s->hdr.pal];
		const uint8_t *colbk = map ? vid_colbk : vid_s->payload + VID_SCREEN_BYTES;
		if (stopping == 0 && vid_stop_req)
			stopping = 1;
		bool apac = vid_s->hdr.mode == VID_MODE_APAC, swap = apac & vid_ready;		// APAC: every other field swapped
		if (vid_ready >= vid_seq + VID_RING || stopping == 2) {
			__wfe();
			continue;
		}
		vid_field_t *f = &vid_ring[vid_ready % VID_RING];
		if (stopping == 1) {
			vid_fade_audio(audio, vid_last_sample, lines);
			vid_build_field(f, lines, colbk, audio, VID_PRIOR_LUM, apac, swap, true);
			f->win = vid_win[vid_cur * 2 + swap];
			stopping = 2;
		} else {
			// field N = vid_ready goes where field N - VID_RING was: f->t is when that one
			// started. Core 0 is here once vid_seq >= N - VID_RING + 1, so core 1 is at least
			// a field past it and (vid_seq <= N - 1) never in this slot: it won't stamp it
			// again. Field 0 starts with VID_REG_START, no stamp: from field 1's on
			if (vid_ready > VID_RING)
				vid_stream_clock(vid_s, f->t, lines);
			int r = vid_stream_next(vid_s, audio, lines);
			if (r < 0) {		// a bad read: fade out, back to the menu
				stopping = 1;
				continue;
			}
			if (r == 1) {
				// the other pair of windows is free once core 1 shows the last picture
				while (vid_seq < vid_pic_seq && !vid_quit_req)
					__wfe();
				vid_cur ^= 1;
				if (!apac)
					vid_fill_grey(vid_win[vid_cur * 2], vid_colbk, vid_s->payload, map);
				else {
					vid_fill_screen(vid_win[vid_cur * 2], vid_win[vid_cur * 2 + 1], vid_s->payload, map);
					if (map)
						vid_map_colbk(vid_colbk, vid_s->payload + VID_SCREEN_BYTES, map);
				}
				vid_pic_seq = vid_ready;
			}
			if (!vid_ready)		// the first field: the sound up from silence (never again: a file's ends meet at the middle)
				vid_fade_in(audio, lines);
			vid_build_field(f, lines, colbk, audio, VID_PRIOR_LUM, apac, swap, false);
			f->win = vid_win[vid_cur * 2 + swap];
			vid_last_sample = audio[lines - 1];
		}
		__dmb();
		vid_ready++;
		if (A8_LOG)
			vt->ready = vid_ready, vt->underruns = vid_underruns, vt->t = timer_hw->timerawl;
	}
	if (A8_LOG) {		// the normal end: no trace for the next start, the FIFO the SDK's again
		irq_set_enabled(SIO_IRQ_PROC0, false);
		irq_remove_handler(SIO_IRQ_PROC0, vt_irq);
		vt->magic = 0;
	}
	vid_active = false;
	multicore_reset_core1();
	bus_ctrl_hw->priority = 0;
	f_close(vid_fil);
	scan_keep = true;	// the menu that comes back: keep the sample point
}

/* ---- The text reader: core 0's side ---- */

static void cmd_done(void);
extern volatile bool diag_in_menu;

/*
 The file and its rows (reader.c: the wrap at 40 columns, ASCII and ATASCII
 to screen codes, the status row). What the reader keeps while a file is
 open is in the arena (arena.h), above the menu's list and a search's
 folders (the list is still there when the reader is left): the reader's
 state with its 512 bytes of the file, the open file, the row and the
 status row that a move brings in; then to the arena's end the line starts
 kept on the way down (one in RDR_INDEX_STEP: over 600,000 lines). Nothing
 of it is in the Pico's other RAM, and the file is only ever read (flash
 reads on core 0, while core 1 serves the bus from RAM).
*/
typedef struct {
	rdr_t rdr;
	FIL fil;
	uint8_t row[RDR_COLS], status[RDR_COLS];
	uint8_t next[RDR_PAGE_SIZE];	// a move of more than a line: the page worked out here, copied in the vertical blank
} reader_state_t;
#define RD_INDEX_MAX	((ARENA_SIZE - AR_RD_INDEX) / sizeof(uint32_t))
#define rd_state		((reader_state_t *)&cart_ram[AR_MENU_END])
_Static_assert(RDR_PAGE_SIZE == RD_PAGE_SIZE && RDR_COLS == RD_COLS, "reader.h's page is the page in the menu's ROM");
AR_ASSERTS;		// (arena.h's for the menu and the disks: their types are all here now)

static int rd_file_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t n)
{
	FIL *fil = ctx;
	UINT br;
	if (f_tell(fil) != off && f_lseek(fil, off) != FR_OK)
		return -1;
	return f_read(fil, buf, n, &br) == FR_OK ? (int)br : -1;
}

// OPEN_ITEM on a .TXT: the file open and its first page drawn, before core
// 1 serves it. 0, or -1 with a message in msg (31 characters). (Not
// inlined into atari_cart_main, as load_file)
static int __attribute__((noinline)) reader_open(const char *path, const char *name, char *msg)
{
	doneFatFsInit = 0;	// the menu's directory reads unmount the volume
	if (f_mount(&FatFs, "", 1) != FR_OK) {
		strcpy(msg, "Can't read flash memory");
		return -1;
	}
	doneFatFsInit = 1;
	if (f_open(&rd_state->fil, path, FA_READ) != FR_OK) {
		strcpy(msg, "Can't open file");
		return -1;
	}
	rdr_open(&rd_state->rdr, rd_file_read, &rd_state->fil, f_size(&rd_state->fil),
		(uint32_t *)&cart_ram[AR_RD_INDEX], RD_INDEX_MAX, name);
	rdr_draw(&rd_state->rdr, rd_page);
	return 0;
}

// `lines` down (or, negative, up), before the wait for the frame's last
// fetch. One line: the row that comes in and the new status row are worked
// out. More (a page: the 6502 sends RDR_TEXT_ROWS): as many as there are,
// and the whole new page is worked out, beside the one on show. False:
// there is no such line (the file's end, or its start)
static bool reader_move(int lines)
{
	if (lines == 1 || lines == -1)
		return rdr_move(&rd_state->rdr, lines, rd_state->row, rd_state->status);
	if (!rdr_jump(&rd_state->rdr, lines))
		return false;
	rdr_draw(&rd_state->rdr, rd_state->next);
	return true;
}

// ... and the page changed for it, in the vertical blank: about 1000 bytes
// moved, or copied
static void reader_draw(int lines)
{
	if (lines == 1 || lines == -1)
		rdr_scroll(rd_page, lines, rd_state->row, rd_state->status);
	else
		memcpy(rd_page, rd_state->next, RD_PAGE_SIZE);
}

static void __attribute__((noinline)) reader_close(void)
{
	f_close(&rd_state->fil);
	doneFatFsInit = 0;
}

// (not static: the bus simulation finds it in the map file)
void __ram_deferred_func(reader_core1)(void)
{
	systick_hw->csr = 0;	// (as atr400_core1)
	systick_hw->rvr = SYSTICK_MASK;
	systick_hw->cvr = 0;
	systick_hw->csr = 0x5;
	CALL_ENGINE(emulate_reader);
	// A menu command ended the serving: the 6502 is in the menu's wait code
	// in RAM from here on, so a reboot can no longer take the ROM from under
	// it. If core 0 doesn't take the command (stopped by a fault, or stuck in
	// a move), the watchdog reboots and the menu's re-sent command gets
	// "Pico stalled", as for any command. Core 0, when it does take it,
	// starts from a watchdog that is off (reader_run)
	cmd_watch(rd_cmd);
	while (1)
		__wfe();			// (core 0 resets this core)
}

// The menu's loop while a text file is open, in emulate_boot_rom's place:
// core 1 serves the menu's ROM with the page in it (emulate_reader), and
// core 0 does the 6502's moves, a line or a page a frame: it works out the new row,
// waits for ANTIC's last screen fetch of the frame (core 1 counts them) and
// changes the page in the vertical blank. Returns the menu command that
// ended it, with the window (cart_d5xx) as the 6502 left it, as
// emulate_boot_rom does: core 1 is stopped, and the caller serves the bus
// again once it has done the command.
// No reboot while it serves: the 6502 runs the reader's loop from the
// cart's ROM then (in a menu command it waits in RAM), and a reboot would
// drop RD5 under it: on a 400/800 it would run the RAM under the cart, and
// can jam, which only a power-off clears. So no command watchdog for the
// moves, and a fault on core 0 just stops core 0 (diag_in_menu): core 1
// goes on serving, the page stands still, and ESC or RESET, whose command
// puts the 6502 in RAM, brings the watchdog's reboot and its message
// (reader_core1).
static int __attribute__((noinline)) reader_run(void)
{
	cmd_done();				// (the watchdog off: OPEN_ITEM's is done)
	diag_in_menu = false;
	rd_frames = 0;
	rd_moves = 0;
	rd_closed = 0;
	bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;	// core 1 first
	multicore_launch_core1(reader_core1);
	int32_t done = 0;	// of rd_moves
	while (!rd_closed) {
		int32_t want = rd_moves - done;
		if (want == 0) {
			__wfe();
			continue;
		}
		// a line a frame; or, for a page (the 6502 sends RDR_TEXT_ROWS at
		// once), the page in one go
		int dir = want >= RDR_TEXT_ROWS ? RDR_TEXT_ROWS : want <= -RDR_TEXT_ROWS ? -RDR_TEXT_ROWS : want > 0 ? 1 : -1;
		if (!reader_move(dir))
			done += want;				// the end: these moves are dropped
		else {
			uint32_t frame = rd_frames;
			uint64_t t0 = time_us_64();
			while (rd_frames == frame && !rd_closed && time_us_64() - t0 < RD_FRAME_WAIT_US)
				;
			done += dir;
			if (!rd_closed)
				reader_draw(dir);
		}
	}
	multicore_reset_core1();
	cmd_done();				// (core 1's watch for this hand-over; the caller sets the command's own)
	diag_in_menu = true;
	bus_ctrl_hw->priority = 0;
	return rd_cmd;
}

/*
 Diagnostics for the 400/800 hang after the menu's title: a firmware crash or
 stall while it works on a command looks, from the Atari, like a lost command
 (the menu waits for $D500 = $11 for ever). So a HardFault, or a command that
 takes over CMD_WATCHDOG_MS, reboots the Pico through the watchdog, and the
 rebooted firmware hands the menu an error message instead: the menu shows it
 (READ_CUR_DIR) or lists it (GET_DIR_ENTRY). What happened survives the reboot
 in the watchdog's scratch registers 0-3 (the SDK uses 4-7).
*/
#define DIAG_MAGIC			0xA8D1A000u
#define DIAG_MAGIC_MASK		0xFFFFF000u
#define DIAG_FAULT			1	// HardFault; scratch 1 = the faulting PC
#define DIAG_HANG			2	// a command ran over CMD_WATCHDOG_MS
#define CMD_WATCHDOG_MS		4000

static void __no_inline_not_in_flash_func(diag_reboot)(uint32_t kind, uint32_t pc)
{
	watchdog_hw->scratch[0] = DIAG_MAGIC | kind;
	watchdog_hw->scratch[1] = pc;
	watchdog_hw->scratch[2] = cmd_count;
	watchdog_hw->scratch[3] = cmd_last4;
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	watchdog_hw->scratch[4] = 0;	// a normal boot, not the SDK's reboot to a PC
	psm_hw->wdsel = PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS);
	watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;
	while (1) ;
}

// false once a cartridge or the 400/800 ATR mode runs: a reboot would then
// take the cartridge away from a running program (in ATR mode core 1 keeps
// serving the bus even if core 0 faults)
volatile bool diag_in_menu = true;

static void video_fault_paint(void);

// A fault on either core lets go of D0-D7 first (isr_hardfault before it, RAM code too, only finds the frame and keeps r4-r7: 192 ns
// in all by rp2040js's count, 136 before v0.0.25's record of the fault, tests/sim fault1= and fault0, the Pico adds only SRAM bank waits). Every loop that
// serves the bus sets them to outputs before it loads the byte it serves: core 1's (emulate_video: SET_DATA_MODE_OUT,
// then lp[addr] or win[addr]) and core 0's own in the XEX feed and bank 3 (feed_XEX_loader, emulate_bank3:
// ramPtr[addr], page[addr]),
// so a fault on that load would leave the Pico driving the data bus against the Atari until the cart's button or
// power-off (this core loops below). Where core 1 serves (a video, a NES game, ATR mode) a core 0 fault
// costs at most one read's byte: core 1 sets OE again on its next read, and video_fault_paint still runs. In a
// cartridge core 1 owns only D0-D7's direction, set while the cart is selected: the release costs a byte there too,
// and the cart's bytes (core 0's GPIO_OUT) stop with core 0. The one
// place this firmware's pins do other than the cart's, and only to release them (the user, 2026-12-20)
// In a session the fault goes into the trace (vtrace_t's fault on), which the button's start writes to /VIDTRACE.TXT:
// the registers, and the firmware read through the cache with no line allocated (a hit shows the line as the core
// had it) against the flash itself: a word that differs is a bad flash read, not a bug. This code is in RAM, so it
// evicts nothing. ~50 ms, once
void __no_inline_not_in_flash_func(hardfault_report)(const uint32_t *frame, const uint32_t *r4)
{
	extern char __flash_binary_end;
	sio_hw->gpio_oe_clr = DATA_GPIO_MASK;
	if (diag_in_menu)
		diag_reboot(DIAG_FAULT, frame[6]);	// the stacked PC
	if (A8_LOG && vid_active) {
		for (int i = 0; i < 12; i++)
			vt->reg[i] = i < 4 ? r4[i] : frame[i - 4];
		vt->reg[12] = (uintptr_t)frame;
		vt->fault = sio_hw->cpuid + 1;
		for (uintptr_t a = XIP_BASE; a < (uintptr_t)&__flash_binary_end; a += 4) {
			uint32_t c = *(io_ro_32 *)(a - XIP_BASE + XIP_NOALLOC_BASE), f = *(io_ro_32 *)(a - XIP_BASE + XIP_NOCACHE_NOALLOC_BASE);
			if (c != f) {
				if (vt->nbad < 8)
					vt->bad[vt->nbad][0] = a, vt->bad[vt->nbad][1] = c, vt->bad[vt->nbad][2] = f;
				vt->nbad++;
			}
		}
	}
	if (vid_active)
		video_fault_paint();
	while (1) ;		// as the SDK's handler: this core stops
}

// replaces the SDK's (crt0.S, weak): find the exception frame, then report. In RAM, as the vector table
// (.ram_vector_table) and hardfault_report: core 1's release must not wait on XIP, which is down while core 0
// programs flash (ATR 400 mode serves on core 1 meanwhile) and busy with core 0's emulator in a NES session
void __attribute__((naked)) __not_in_flash_func(isr_hardfault)(void)
{
	__asm volatile (
		"movs r0, #4\n"
		"mov r1, lr\n"
		"tst r0, r1\n"
		"beq 1f\n"
		"mrs r0, psp\n"
		"b 2f\n"
		"1: mrs r0, msp\n"
		"2: push {r4-r7}\n"		// (hardfault_report's r4)
		"mov r1, sp\n"
		"ldr r2, =hardfault_report\n"
		"bx r2\n"
		".ltorg\n");
}

// a command starts: if it doesn't finish in time, the watchdog says so (game_run's way back to the menu's flash clock
// too: bc_leave's last resort waits for it)
void cmd_watch(int cmd)
{
	watchdog_hw->scratch[0] = DIAG_MAGIC | DIAG_HANG;
	watchdog_hw->scratch[1] = 0;
	watchdog_hw->scratch[2] = cmd_count;
	watchdog_hw->scratch[3] = cmd_last4;
	watchdog_enable(CMD_WATCHDOG_MS, true);
}

static void cmd_done(void)
{
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);	// (SDK 1.5.1 has no watchdog_disable)
	watchdog_hw->scratch[0] = 0;
}

/*
 Bus timing scan (400/800, CART_CMD_BUS_SCAN): the RAS-mode sample point,
 found on the machine itself rather than from the pin S measurement alone.
 The menu runs a loop in RAM (A8PicoCart.asm, ScanLoop) that reads a pattern
 from the CCTL window ($D5A0-$D5AF) and from the cartridge ROM ($BF00-$BF0F)
 and writes each byte straight back ($D5B0+i and $D5C0+i). The cartridge
 knows what the 6502 should have read, so each echo is a check of a read and
 a write cycle. Here the sample point steps through SCAN_STEPS delays after
 the pin S fall, SCAN_STEP_CYCLES bus cycles each, counting the right
 echoes (scan_ok) and the wrong ones (scan_bad); the two are the echoes
 seen. A step's quality is right/seen: its count alone follows ANTIC's
 screen DMA, not the reads (a step is ~0.55 of a frame, so it takes in more
 or less of the screen's stolen cycles: on the 800 the count went up and
 down every other step, 45 -+--+-*-#-#--- 71, and the old rule, the middle
 of the widest run within 1/256 of the best count, chose 51-57 by the
 frame's phase; 2026-12-06's /TIMING.TXT, 132 starts). A step is clean when
 every echo it saw was right and it saw at least half the echoes the
 busiest step saw (DMA alone moves the count by ~1.4x, by the screen's mode
 2 lines). The new sample point is the middle of the widest run of clean
 steps, pulled back to SCAN_LATEST_CLEAN if the run reaches back to it;
 with no clean step, the old rule. Then $D5D0 = $A5 ends the menu's loop,
 and $D560 holds a map of the scan for the menu to show:
     44 ####*########.. 72
 (the bus simulation: clean from 44 to 68, the middle 56 pulled back to
 52), one character per delay: '#' clean, '+' over 90% right, '-' over
 10%, '.' the rest (or under half the busiest step's echoes), '*' the
 chosen one.
 It starts with SCAN_WARMUP_CYCLES at the old sample point, for the menu to
 finish the command's handshake and start its loop. The delays scanned go
 from the starting sample point for the measurement (ras_first_delay, never
 earlier: see bus_scan; not from the point in use, which an earlier scan
 chose) to SCAN_LAST_BEFORE_END cycles before the cycle ends.
*/
#define SCAN_STEPS			32		// at most: from the old minimum to SCAN_LAST_BEFORE_END
#define SCAN_STEP			2		// core cycles between delays
#define SCAN_LAST_BEFORE_END	55	// the last delay: this many cycles before the cycle ends.
									// Later, a read can't be answered in time and the
									// cart misframes cycles and drives RAM cycles (rp2040js)
#define SCAN_STEP_CYCLES	16384	// bus cycles per delay (~9ms)
#define SCAN_WARMUP_CYCLES	16384
#define SCAN_PAT_CCTL		0xA0	// $D5A0-$D5AF: pattern; echoes to $D5B0+i
#define SCAN_ECHO_CCTL		0xB0
#define SCAN_PAT_ROM		0x1F00	// $BF00-$BF0F in the menu ROM: pattern; echoes to $D5C0+i
#define SCAN_ECHO_ROM		0xC0
#define SCAN_DONE			0xD0	// $D5D0 = $A5: the scan is over
#define SCAN_MAP			0x60	// $D560: the map, 40 characters
// the latest point a clean run gives: 4 under bank 3's limit (finding 23:
// 53 = 212ns at 250 MHz, the 800's point before 2026-12 and the one that
// limit was measured around), so bank 3's ATR loop keeps its margin
#define SCAN_LATEST_CLEAN	(BANK3_DELAY_MAX - 4)
uint32_t scan_ok[SCAN_STEPS];		// per step: the echoes that were right
uint16_t scan_bad[SCAN_STEPS];		// ... and wrong (seen: the two; at most ~1400)
uint32_t scan_first, scan_chosen;	// for the banner
int scan_steps;						// the steps the last scan ran (timing_log: an XL/XE's per step)
// WHEN THE ADDRESS IS IN (v0.3.30, a measurement: for the cartridge engine's sample, bigcart.h's BC_AT_RAS): in every cycle of a
// 400/800's scan a look at the bus some 23 cycles before the step's sample, and here the cart's reads whose A0-A12, S4, S5, CCTL or R/W
// still moved between the two: 0 from where the address is in (/TIMING.TXT's " settle" line). It drives nothing. The look of a step
// is timed in ns after PHI2's fall there (the bus simulation, address times of 120 to 200 ns: right to a step; none before 115 ns)
#define SCAN_BACK	42
uint16_t scan_moved[SCAN_STEPS + 1];	// [step + 1] (0: the warm-up)

static uint8_t scan_pattern(int i) { return (uint8_t)(0x5A ^ (i * 0x3B)); }

// a read answered: keep driving until pin S falls (as WAIT_PHI2_LOW)
#define SCAN_END_OF_READ() do { \
	if ((early ^ pins) & (ADDR_GPIO_MASK | BUS_SELECT_MASK | RW_GPIO_MASK)) scan_moved[step + 1]++; \
	while (gpio_get_all() & PHI2_GPIO_MASK) ; \
	t_fall = systick_hw->cvr; fell = true; \
	SET_DATA_MODE_IN; \
} while (0)

// returns the steps scanned: it stops SCAN_PAST_EDGE steps after the echoes
// fall below half the best so far (past the eye's late edge, where the cart
// can misframe cycles and drive RAM cycles: rp2040js, td=130, 12 steps past)
#define SCAN_PAST_EDGE	2
static int __no_inline_not_in_flash_func(bus_scan_loop)(uint32_t first, int steps, uint32_t base, uint32_t limit)
{
	uint32_t best_so_far = 0, past_edge = 0;
	for (int i = 0; i < 16; i++)
		cart_d5xx[SCAN_PAT_CCTL + i] = scan_pattern(i);
	for (int i = 0; i < SCAN_STEPS; i++)
		scan_ok[i] = scan_bad[i] = scan_moved[i + 1] = 0;
	uint32_t irq = save_and_disable_interrupts();
	uint32_t delay = base, late = base + BUS_SAMPLE_LATE_CYCLES;
	uint32_t left = SCAN_WARMUP_CYCLES, pins, early, t_fall = 0;
	int step = -1;
	bool fell = false;
	while (1) {
		if (!fell) { while (gpio_get_all() & PHI2_GPIO_MASK) ; t_fall = systick_hw->cvr; }
		fell = false;
		if (--left == 0) {
			if (step >= 0) {
				if (scan_ok[step] > best_so_far) best_so_far = scan_ok[step];
				else if (scan_ok[step] * 2 < best_so_far && ++past_edge >= SCAN_PAST_EDGE) { step++; break; }
			}
			if (++step == steps)
				break;
			delay = first + step * SCAN_STEP;
			late = delay + BUS_SAMPLE_LATE_CYCLES;
			if (late > limit) late = limit;
			left = SCAN_STEP_CYCLES;
		}
		uint32_t t = (t_fall - systick_hw->cvr) & SYSTICK_MASK;
		if (t < delay - SCAN_BACK) busy_wait_at_least_cycles(delay - SCAN_BACK - t);	// (to 3 cycles; a poll of SysTick's is 9)
		early = gpio_get_all();
		// as WAIT_PHI2_HIGH in RAS mode, with this step's delay
		while (((t_fall - systick_hw->cvr) & SYSTICK_MASK) < delay) ;
		pins = gpio_get_all();
		if ((pins & BUS_SELECT_MASK) == BUS_SELECT_MASK)
			while (((pins = gpio_get_all()) & BUS_SELECT_MASK) == BUS_SELECT_MASK &&
			       ((t_fall - systick_hw->cvr) & SYSTICK_MASK) < late) ;
		if (!(pins & CCTL_GPIO_MASK)) {
			uint8_t addr = pins & 0xFF;
			if (pins & RW_GPIO_MASK) {
				SET_DATA_MODE_OUT;
				gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)cart_d5xx[addr]) << 13);
				SCAN_END_OF_READ();
			}
			else {
				uint32_t p1 = pins, p2 = pins;
				while ((pins = gpio_get_all()) & PHI2_GPIO_MASK) { p2 = p1; p1 = pins; }
				t_fall = systick_hw->cvr; fell = true;
				// after the fall: an echo counted right or wrong. The
				// wrong one's count is 9 cycles where v0.2.6 went straight
				// back; the longest path is still a right echo's, as
				// v0.2.6's: 46 cycles from the fall's SysTick read to the
				// next delay loop's, the bus cycle ~140. The cycle after an
				// echo write is ScanLoop's next opcode fetch from RAM
				// (sampled a cycle or two late at delays 45/47: nothing to
				// answer), and the loop is back at the fall's wait long
				// before the next fall
				uint8_t data = (p2 & DATA_GPIO_MASK) >> 13;
				if (step >= 0) {
					if ((addr & 0xF0) == SCAN_ECHO_CCTL) {
						if (data == cart_d5xx[SCAN_PAT_CCTL + (addr & 15)]) scan_ok[step]++; else scan_bad[step]++;
					}
					else if ((addr & 0xF0) == SCAN_ECHO_ROM) {
						if (data == boot_rom[SCAN_PAT_ROM + (addr & 15)]) scan_ok[step]++; else scan_bad[step]++;
					}
				}
			}
		}
		else if (!(pins & S5_GPIO_MASK)) {
			SET_DATA_MODE_OUT;
			gpio_put_masked(DATA_GPIO_MASK, ((uint32_t)boot_rom[pins & ADDR_GPIO_MASK]) << 13);
			SCAN_END_OF_READ();
		}
	}
	restore_interrupts(irq);
	return step;
}

/*
 THE XL/XE'S SCAN (v0.2.26, a measurement: the engine keeps BC8_XL_SAMPLE,
 53; the user: "800xl timing testing like previous 800 tests"). Pin S is
 PHI2 there, low for the cycle's first half (~70 cycles), so a delay under
 it is in that half: a read answered there is driven to the fall after the
 rise, a write's byte is taken in the high half. One sample at the delay, as
 the bank side's (bc8_bankx: D0-D7 on if a select is low there, no late
 wait): S5 ($BF00-$BF0F) or CCTL low, R/W high: answered. So a step is clean
 from where the address and the selects are the cycle's in every read (the
 early edge) to where the byte comes too late, from XL_SCAN_FIRST, under
 anything the engine would use, to XL_SCAN_LAST. Safe early: in a step, a
 sample equal to what the cycle before had at XL_SCAN_SURE (address, R/W,
 CCTL, S5: the bus not yet moved, as in the 6502's opcode fetch after its
 read of the cart) isn't answered; one that is answered and differs from
 this cycle's at
 XL_SCAN_SURE (a half-moved address) lets go of D0-D7 there: no RAM cycle
 driven past 256 ns. The echoes (the writes) are taken from the sample at
 XL_SCAN_SURE, or the delay's if later: the same at every delay. scan_ok and
 scan_bad count both kinds as on a 400/800; the CCTL echoes alone in
 scan_cseen and scan_cbad as well (on the XL/XE CCTL may come later than
 S5: /TIMING.TXT's second line has both, per step)
*/
#define XL_SCAN_FIRST	25		// 100 ns after the fall
#define XL_SCAN_LAST	57		// the last: this loop's own limit is at ~59-61 (the bus simulation: from there its byte
								// comes late and it falls behind the bus, as the 400/800's past its late edge), so
								// its late side is the loop's, not the bus's: what it measures is the early edge
#define XL_SCAN_SURE	64		// 256 ns: the address and the selects are in (the engine samples at 53 and works)
#define XL_SCAN_KEY		(ADDR_GPIO_MASK | CCTL_GPIO_MASK | RW_GPIO_MASK | S5_GPIO_MASK)
uint16_t scan_cseen[SCAN_STEPS], scan_cbad[SCAN_STEPS];
// n bus cycles at delay; the echoes counted at step i (i < 0: the warm-up).
// Entered and left in a cycle's middle, past its sample at XL_SCAN_SURE
// (xl_fall: that cycle's fall, xl_last: its bus there), so that a step's
// change runs in the ~60 cycles before the next fall. Per cycle: the fall
// (by the time since the last: past 90 cycles PHI2 has risen, so a cycle
// that ran long takes the next fall, not the one after; past 135 it went by
// in the step's change: 140 after the last), D0-D7 let go, the
// cycle before's write (an echo) counted with its byte two polls before
// the fall; the sample at the delay: the byte on D0-D7 if it is a read of
// the cart (in a step only with another address than the cycle before's,
// which ScanLoop never reads twice in a row; the warm-up, at the engine's
// 53, answers the handshake's polls, which the bus simulation makes back to
// back); at XL_SCAN_SURE D0-D7 let go if the bus moved since
static uint32_t xl_fall, xl_last;
static void __no_inline_not_in_flash_func(scan_xl_cycles)(uint32_t delay, uint32_t n, int i)
{
	uint32_t last = xl_last, t_fall = xl_fall, p, s = last, p1, p2;
	do {
		p1 = p2 = s;
		uint32_t e = (t_fall - systick_hw->cvr) & SYSTICK_MASK;
		if (e >= 135) {			// the fall went by while the step changed: 140 on, the cycle's echo not taken
			t_fall = (t_fall - BC8_XL_PERIOD) & SYSTICK_MASK;
			s = XL_SCAN_KEY;
		}
		else {
			if (e < 90)
				while (!(sio_hw->gpio_in & PHI2_GPIO_MASK)) ;
			while ((p = sio_hw->gpio_in) & PHI2_GPIO_MASK) { p2 = p1; p1 = p; }
			t_fall = systick_hw->cvr;
		}
		sio_hw->gpio_oe_clr = DATA_GPIO_MASK;
		if (!(s & (CCTL_GPIO_MASK | RW_GPIO_MASK)) && i >= 0) {	// a write of $D5xx: an echo
			uint8_t a = s & 0xFF, d = (p2 & DATA_GPIO_MASK) >> 13;
			if ((a & 0xF0) == SCAN_ECHO_CCTL) {
				scan_cseen[i]++;
				if (d == cart_d5xx[SCAN_PAT_CCTL + (a & 15)]) scan_ok[i]++; else { scan_bad[i]++; scan_cbad[i]++; }
			}
			else if ((a & 0xF0) == SCAN_ECHO_ROM) {
				if (d == boot_rom[SCAN_PAT_ROM + (a & 15)]) scan_ok[i]++; else scan_bad[i]++;
			}
		}
		while (((t_fall - systick_hw->cvr) & SYSTICK_MASK) < delay) ;
		p = sio_hw->gpio_in;
		if ((p & RW_GPIO_MASK) && (~p & (CCTL_GPIO_MASK | S5_GPIO_MASK)) && (i < 0 || ((p ^ last) & XL_SCAN_KEY))) {
			uint32_t b = (uint32_t)(p & CCTL_GPIO_MASK ? boot_rom[p & ADDR_GPIO_MASK] : cart_d5xx[p & 0xFF]) << 13;
			sio_hw->gpio_togl = (sio_hw->gpio_out ^ b) & DATA_GPIO_MASK;
			sio_hw->gpio_oe_set = DATA_GPIO_MASK;
		}
		s = p;
		if (delay < XL_SCAN_SURE) {
			while (((t_fall - systick_hw->cvr) & SYSTICK_MASK) < XL_SCAN_SURE) ;
			s = sio_hw->gpio_in;
			if ((s ^ p) & XL_SCAN_KEY)
				sio_hw->gpio_oe_clr = DATA_GPIO_MASK;
		}
		last = s & XL_SCAN_KEY;
	} while (--n);
	xl_fall = t_fall;
	xl_last = last;
}
static int __no_inline_not_in_flash_func(bus_scan_loop_xl)(uint32_t first, int steps)	// (RAM: a step's change runs between two cycles)
{
	uint32_t best_so_far = 0, past_edge = 0;
	for (int i = 0; i < 16; i++)
		cart_d5xx[SCAN_PAT_CCTL + i] = scan_pattern(i);
	for (int i = 0; i < SCAN_STEPS; i++)
		scan_ok[i] = scan_bad[i] = scan_cseen[i] = scan_cbad[i] = 0;
	uint32_t irq = save_and_disable_interrupts();
	while (!(sio_hw->gpio_in & PHI2_GPIO_MASK)) ;	// PHI2 high: the first call's first poll is for its fall
	xl_fall = (systick_hw->cvr + 100) & SYSTICK_MASK;
	xl_last = XL_SCAN_KEY;						// (no write, no read)
	scan_xl_cycles(BC8_XL_SAMPLE, SCAN_WARMUP_CYCLES, -1);
	int step = 0;
	for (; step < steps; step++) {
		scan_xl_cycles(first + step * SCAN_STEP, SCAN_STEP_CYCLES, step);
		if (scan_ok[step] > best_so_far) best_so_far = scan_ok[step];
		else if (scan_ok[step] * 2 < best_so_far && ++past_edge >= SCAN_PAST_EDGE) { step++; break; }
	}
	uint32_t e = (xl_fall - systick_hw->cvr) & SYSTICK_MASK;	// (left in a cycle's middle: to its fall, by the time
	if (e < 135) {													// as in scan_xl_cycles, then D0-D7 let go)
		if (e < 90)
			while (!(sio_hw->gpio_in & PHI2_GPIO_MASK)) ;
		while (sio_hw->gpio_in & PHI2_GPIO_MASK) ;
	}
	sio_hw->gpio_oe_clr = DATA_GPIO_MASK;
	restore_interrupts(irq);
	return step;
}

// Returns the new sample delay (or the old one, if the menu didn't take part).
// An XL/XE: its scan (bus_scan_loop_xl), the map and the point it would
// choose; the caller doesn't use the point
static uint32_t bus_scan(void)
{
	uint32_t base = ras_sample_delay;
	// never earlier than the starting point for this measurement: earlier,
	// the address and selects may not have settled, and the cart would drive
	// RAM cycles (rp2040js, tads=200), which could crash the 6502 running
	// ScanLoop. From there every time, not from the point in use: that one
	// is an earlier scan's choice (RESET in the menu scans again), and a scan
	// starting from it would see only the later half of what works and
	// choose later each time, up to the late edge (finding 11)
	uint32_t first = ras_mode ? ras_first_delay : XL_SCAN_FIRST;
	uint32_t last = ras_mode ? measured_s_period - SCAN_LAST_BEFORE_END : XL_SCAN_LAST;
	if (last < first) last = first;
	int steps = (last - first) / SCAN_STEP + 1;
	if (steps > SCAN_STEPS) steps = SCAN_STEPS;
	steps = ras_mode ? bus_scan_loop(first, steps, base, ras_late_limit()) : bus_scan_loop_xl(first, steps);

	uint32_t best = 0, most = 0, clean = 0;	// clean: a bit per clean step
	for (int i = 0; i < steps; i++) {
		if (scan_ok[i] > best) best = scan_ok[i];
		uint32_t s = scan_ok[i] + scan_bad[i];
		if (s > most) most = s;
	}
	for (int i = 0; i < steps; i++)
		if (!scan_bad[i] && scan_ok[i] * 2 >= most) clean |= 1u << i;
	// the widest run of clean steps; with none, of steps within 1/256 of the
	// best count (v0.2.6's rule)
	int run_start = -1, best_start = -1, best_len = 0;
	for (int i = 0; i <= steps; i++) {
		bool good = i < steps && (clean ? clean >> i & 1 : best > 0 && scan_ok[i] + best / 256 >= best);
		if (good && run_start < 0) run_start = i;
		if (!good && run_start >= 0) {
			if (i - run_start > best_len) { best_len = i - run_start; best_start = run_start; }
			run_start = -1;
		}
	}
	uint32_t chosen = base;
	int chosen_step = -1;
	if (best >= 64 && best_len > 0) {	// (64: the menu's loop ran)
		chosen_step = best_start + best_len / 2;
		// a clean run's middle: SCAN_LATEST_CLEAN at the latest if the run
		// reaches back to it (a run all later keeps its middle: never a point
		// outside the run, and bank 3 refuses over BANK3_DELAY_MAX as before)
		int latest = first <= SCAN_LATEST_CLEAN ? (int)(SCAN_LATEST_CLEAN - first) / SCAN_STEP : -1;
		if (ras_mode && clean && chosen_step > latest && best_start <= latest) chosen_step = latest;	// (bank 3's: a 400/800's)
		chosen = first + chosen_step * SCAN_STEP;
	}
	char map[SCAN_STEPS + 1];
	for (int i = 0; i < steps; i++) {
		uint32_t r = scan_ok[i], s = r + scan_bad[i];
		map[i] = i == chosen_step ? '*' : most == 0 ? '?' : clean >> i & 1 ? '#' : s * 2 < most ? '.' :
			r * 10 > s * 9 ? '+' : r * 10 > s ? '-' : '.';
	}
	map[steps] = 0;
	memset(&cart_d5xx[SCAN_MAP], ' ', 40);
	char line[48];
	int n = snprintf(line, sizeof line, "%2lu %s %lu", (unsigned long)first, map,
		(unsigned long)(first + (steps - 1) * SCAN_STEP));
	memcpy(&cart_d5xx[SCAN_MAP], line, n < 40 ? n : 40);
	scan_first = first;
	scan_chosen = chosen;
	scan_steps = steps;
	return chosen;
}

// A 400/800 (ras_mode, measured) with a cartridge in its right slot
// (right_slot_seen): RD4 becomes an input again, the right slot's line, not
// this cart's: that cartridge holds it at +5V, and the cart would drive it
// low for an 8K cartridge and its menu. RD4_LOW and RD4_HIGH set the output
// latch only from here on, and change nothing on the pin. Never on an
// XL/XE: no right slot there, and RD4 maps 16K cartridges. (It doesn't make
// a right slot cartridge safe: the reviewer's finding, the rule is still
// "right slot empty". Until the measurement, up to 200ms after a power-on,
// the cart drives RD4 as before 0dc04b3)
static void right_slot_release(void)
{
	if (!ras_mode)
		right_slot_seen = false;	// (an XL/XE has no right slot, whatever RD4 read)
	if (right_slot_seen)
		gpio_set_dir_in_masked(1u << RD4_PIN);
}

// Flash code (RAM until v0.0.5: 6,224 bytes and 77 veneers; the RAM design §7). Nothing of it runs with the flash off
// its menu setup: the fast divider is set only in RAM functions that go on into their loops (bc8_enter,
// bc_xex_enter) or back through bc_leave (bc8_preflight; tests/ram_only.sh checks bc_ssi's callers); core 1 is in reset or in RAM between commands; flash writes
// are the SDK's RAM code. ACTIVATE's way to a loop is a few dozen instructions more from flash, a few us of cache
// misses at the menu's 62.5 MHz against the 0.18 ms a 400/800's OS gives bank 3 (bigcart_park)
void atari_cart_main()
{
	// RD4/RD5 are already outputs (atari_cart_power_on): re-initialising them
	// would make them inputs for a moment, and the 800's pull-downs would
	// drop RD5
    gpio_init_mask(ALL_GPIO_MASK & ~RD_GPIO_MASK);

    gpio_set_dir_in_masked(ADDR_GPIO_MASK|DATA_GPIO_MASK|CCTL_GPIO_MASK|PHI2_GPIO_MASK|RW_GPIO_MASK|S4_GPIO_MASK|S5_GPIO_MASK);

	// overclocking isn't necessary for most functions - but XEGS carts weren't working without it
	// I guess we might as well have it on all the time.
	atari_cart_clock();	// 250 MHz, the one clock from here on

	// What no Atari mode uses goes off: less current, less noise on the supply. Four clocks (the serial blocks', USB's, the
	// ADC's, the RTC's), USB's PLL, and by its gate every block but those named. An access to one hangs the bus (bus_sim.mjs
	// ends such a run). Nothing switches them on again but a reset, which does it by itself: power, the cart's button, and the
	// watchdog, whose reset takes all but the two oscillators: so the ring oscillator, which the chip starts from, stays on
	clocks_hw->clk[clk_peri].ctrl = clocks_hw->clk[clk_usb].ctrl = clocks_hw->clk[clk_adc].ctrl = clocks_hw->clk[clk_rtc].ctrl = 0;
	pll_usb_hw->pwr = PLL_PWR_BITS;
	clocks_hw->wake_en0 = 0xF09D4D19;	// SRAM0-3, SIO, ROSC, ROM, RESETS, PSM, PLL_SYS, PADS, VREG, IO, BUSFABRIC, BUSCTRL, CLOCKS
	clocks_hw->wake_en1 = 0x702F;		// XOSC, XIP, WATCHDOG, TIMER, SYSINFO, SYSCFG, SRAM5, SRAM4

	// RAM that crt0 left alone to get here sooner (see "Power-on" above)
	_Static_assert(sizeof(A8PicoCart_rom) == sizeof(boot_rom), "rom.h must be an 8K ROM");
	memcpy(boot_rom, A8PicoCart_rom, sizeof(boot_rom));

	// a watchdog reboot (diag_reboot, cmd_watch) with the Atari running: what
	// went wrong, and the command log, survive in the watchdog's scratch
	bool wd_reboot = watchdog_caused_reboot();
	uint32_t diag = watchdog_hw->scratch[0], diag_pc = watchdog_hw->scratch[1];
	watchdog_hw->scratch[0] = 0;
	if (wd_reboot && (diag & DIAG_MAGIC_MASK) == DIAG_MAGIC) {
		cmd_count = watchdog_hw->scratch[2];
		cmd_last4 = watchdog_hw->scratch[3];
	}
	else
		diag = 0;
	// wait for the Atari's supplies to settle only after a power-on (not
	// after the RUN pin, the cart's reset button, or a watchdog reboot)
	bool button = !wd_reboot && atari_cart_button_reset();
	bool power_on = !wd_reboot && !button;
	// XL/XE PHI2 or 400/800 RASTIME on cartridge pin S? (its set first in the menu's slot: nothing ran there yet)
	ov_load(setup);
	measure_bus_timing(power_on ? MEASURE_SETTLE_MS : 0);
	right_slot_release();

	// All of the cart's own set-up before the menu is served, so the menu's
	// first command finds nothing heavy left to do: with RD5 high from
	// power-on the OS needs the menu ROM only at its cartridge check (~329ms
	// after the 6502 starts), and this takes a few ms. The menu's loops over
	// setup's: never written again in this start (the sled is one of them)
	ov_load(menu);
	// a reset in mid-video (the cart's button, a watchdog reboot) left the video trace: to /VIDTRACE.TXT first
	// (up to ~45 KB, a second or two of flash writes, this start only; never after a power-on, whose RAM is noise)
	if (A8_LOG && !power_on && vt->magic == VT_MAGIC)
		vtrace_dump(vt);
	if (A8_LOG && !power_on && tape_log->magic == TAPE_MAGIC)	// (a tape's session, ended by the button)
		tape_dump(tape_log);
	// (cart_ram cleared before reset_sled_build below makes the sled at its start: whatever the run before
	// the button left there, a big file's sector list included (bigcart.c), is gone: this order is the proof)
	memset(cart_ram, 0, sizeof(cart_ram));
	if (!fatfs_is_mounted())
		mount_fatfs_disk();
	// Remember: the BASIC switch, the drive list and the last item's folder
	// as they were; after a power-on (only) the menu is told to start the
	// item again (CART_CMD_REMEMBER, CART_CMD_RESUME). After the cart's
	// button none of that: Remember is off (and goes off in flash at the
	// menu's CART_CMD_REMEMBER). Two CRCs either way: under 1ms
	char curPath[256] = "";
	bool autostart_pending = remember_restore(curPath, button, power_on) && power_on;
	bool resume_ok = false;		// CART_CMD_REMEMBER said "pending": RESUME may follow
	bool path_restored = curPath[0] != 0;	// curPath is a remembered folder, not yet read
	bool any_cmd = false;		// a command has come since this start

	measured_at_ms = to_ms_since_boot(get_absolute_time());	// (the banner's tN: menu served)
	if (SHOW_BUS_TIMING_IN_MENU)
		show_status_in_menu();

	// After the cart's reset button a 400/800 is still running its program,
	// and its RESET key is only an interrupt: first the reset sled, which
	// takes the 6502 to a cold start from wherever it meets the cart (its
	// ROM's place, the SIO trap's hooks in $D5xx, or the OS's call of the
	// cart's init after RESET), then the menu (reset_sled.h). An XL/XE's
	// RESET is a real reset, and its OS cold starts when it finds the cart
	// changed: the menu at once, as before.
	if (button && ras_mode && reset_sled_build(boot_rom, reset_sled))
		emulate_reset_sled_ras();

	int cartType = 0;
	char path[256];
	static char ARENA_WORK namePath[DRIVE_PATH_MAX + 16];	// an entry's path, for its name or the drive list

	/*
	 The menu's command handshake (A8PicoCart.asm, WaitCode): with each
	 command it writes a sequence number to $D5DE (never 0) and the re-send
	 count to $D5DC, and waits for $D500 = $11 with the number echoed in
	 $D5DD, re-sending after ~0.5s. A re-send of the command already run (its
	 answer was missed) is answered again, not run twice: UP_DIR or opening a
	 folder twice would change the path. Other clients (the XEX loader, the
	 boot ROM's own reboot code) never write $D5DE, and it's cleared after each command, so
	 for them it's 0: no sequence, as before.
	*/
	uint8_t last_seq = 0;
	// the menu's RAM probe runs (CART_CMD_RAM_PROBE): the menu loop that
	// also logs the cycles in bank 3, until the next command
	bool probe_next = false;
	// ... and its test of bank 3's RAM after key K (CART_CMD_BANK3)
	bool test_next = false;
	bool reader_on = false;		// a text file is open: core 1 serves until the next command (reader_run)
    while (1) {
		cmd_done();
		cart_d5xx[0xDD] = last_seq;
		if (SHOW_BUS_TIMING_IN_MENU && cmd_count)
			show_status_in_menu();
        int cmd = reader_on ? reader_run() : probe_next ? ram_probe_loop() : test_next ? bank3_selftest_loop() : CALL_ENGINE(emulate_boot_rom, boot_rom_atr_mode);
		if (cmd == BANK3_SELFTEST_GONE) {	// (no command: the self-test's menu didn't come back)
			test_next = false;
			continue;
		}

		uint8_t seq = cart_d5xx[0xDE];
		if (cart_d5xx[0xDC])
			cmd_resends++;
		cart_d5xx[0xDE] = cart_d5xx[0xDC] = 0;
		if (seq && seq == last_seq) {
			cmd_dups++;
			continue;	// (a re-sent OPEN_ITEM of a text file: the reader again)
		}
		last_seq = seq;
		// (a cartridge's core 1 waits for ACTIVATE alone: any other command may write flash, deep into core 1's bank,
		// or start core 1 itself: core 1 back to its reset; ACTIVATE then starts it, as before v0.2.18)
		if (cmd != CART_CMD_ACTIVATE_CART)
			bigcart_unpark();
		bool probed = probe_next;	// this command ended the probe's loop
		bool tested = test_next;	// ... or the self-test's
		probe_next = test_next = false;
		if (reader_on) {	// any new command ends the reader
			reader_close();
			reader_on = false;
		}

		if (diag) {
			// after a watchdog reboot: the menu's (re-sent) command gets what
			// went wrong as its error, read at $D502, instead of running.
			// $D501 = 1 says so, but to two commands it means "go on": to
			// RAM_PROBE (the menu would then run the probe, its writes at
			// $A000-$BFFF too, against the menu loop, which drives every S5
			// cycle) and to BANK3 (on). For those 0, with the same text
			cart_d5xx[0x01] = cmd == CART_CMD_RAM_PROBE || cmd == CART_CMD_BANK3 ? 0 : 1;
			if ((diag & ~DIAG_MAGIC_MASK) == DIAG_FAULT)
				snprintf((char*)&cart_d5xx[0x02], 31, "Pico fault PC %08lX cmd %02lX", (unsigned long)diag_pc, (unsigned long)(cmd_last4 & 0xFF));
			else
				snprintf((char*)&cart_d5xx[0x02], 31, "Pico stalled in cmd %02lX n%lu", (unsigned long)(cmd_last4 & 0xFF), (unsigned long)cmd_count);
			diag = 0;
			continue;
		}

		cmd_count++;
		cmd_last4 = cmd_last4 << 8 | (cmd & 0xFF);
		bool first_cmd = !any_cmd;
		any_cmd = true;
		// formatting the flash takes minutes, and ACTIVATE_CART never comes back
		if (cmd != CART_CMD_RESET_FLASH && cmd != CART_CMD_ACTIVATE_CART)
			cmd_watch(cmd);

        // OPEN ITEM n
        if (cmd == CART_CMD_OPEN_ITEM) 
        {
			int n = cart_d5xx[0x00];
			DIR_ENTRY *entry = (DIR_ENTRY *)&cart_ram[0];
			if (entry[n].isDir)
			{	// directory
				strcat(curPath, "/");
				strcat(curPath, entry[n].filename);
				cart_d5xx[0x01] = 0; // path changed
			}
			else
			{	// file/search result; with cart_pick a row of a type list: its type, the file in path (load_file)
				uint8_t type = cart_pick ? entry[n].filename[0] : 0;
				cart_pick = false;
				if (!type)
					entry_path(path, sizeof path, curPath, &entry[n]);	// (a search result's folder, or the current one)
				if (is_disk_file(entry[n].filename))	// (a type's one-byte name is none of these)
				{	// a disk image: ATR or XFD: the menu then sends CART_CMD_MOUNT_ATR_400 (the SIO
					// trap, on every machine), which mounts the drive list, or
					// with an empty list this file as D1:
					cart_d5xx[0x01] = 3;	// ATR
					cartType = CART_TYPE_ATR;
				}
				else if (is_text_file(entry[n].filename))
				{	// a text file: the reader. The file is opened and its
					// first page drawn here; core 1 then serves it and the
					// menu's ROM (reader_run, the loop's next round), and
					// that answers the menu. Not remembered, and what
					// ACTIVATE would start stays
					if (reader_open(path, entry[n].long_filename, (char *)&cart_d5xx[0x02]) == 0) {
						cart_d5xx[0x01] = 7;
						reader_on = true;
					}
					else
						cart_d5xx[0x01] = 4;	// error, its message at $D502
				}
				else if (is_video_file(entry[n].filename))
				{	// a video: the menu then sends ACTIVATE (from its ATR
					// mode's reboot stub, which waits for 'A8' at $D5FC).
					// Not remembered: Remember's record stays as it was
					bigcart_forget();	// (the player uses cart_ram)
					if (video_open(path, (char *)&cart_d5xx[0x02]) == 0) {
						ov_load(video);		// video_run's: video_core1, emulate_video(_ras), vt_irq
						cart_d5xx[0x01] = 6;
						cartType = CART_TYPE_VIDEO;
					} else {
						cart_d5xx[0x01] = 4;	// error, its message at $D502
						cartType = CART_TYPE_NONE;
					}
				}
				else if (is_game_file(entry[n].filename) || type == PICK_VCS ||
					(cartType = is_cas_file(entry[n].filename) ? tape_open(path) : load_file(path, type, true)) == CART_TYPE_GAME)
				{	// a console's game (session.c), by its name, its header, by a pick, or of a size no Atari cartridge has: launched as a video
					// is (the 6502 knows no file types: it acts on the answer). Not remembered: Remember's record stays as it was
					bigcart_forget();	// (the session uses cart_ram)
					if (game_open(path, (char *)&cart_d5xx[0x02]) == 0) {
						ov_load(video);		// game_run's, as video_run's (at the call, as the video's above)
						cart_d5xx[0x01] = 6;
						cartType = CART_TYPE_GAME;
					} else {
						cart_d5xx[0x01] = 4;	// error, its message at $D502
						cartType = CART_TYPE_NONE;
					}
				}
				else
				{	// a cartridge image (CAR, ROM, BIN), XEX or CAS: load_file's answer, or tape_open's
					if (cartType) {
						cart_d5xx[0x01] = cartType == CART_TYPE_BIG ? 1 : cartType == CART_TYPE_XEX ? 2 : 8;	// file was loaded
						remember_started(cartType == CART_TYPE_BIG ? REMEMBER_CART : REMEMBER_XEX, path, type);
						cartType == CART_TYPE_BIG ? ov_load(cart) : cartType == CART_TYPE_XEX ? ov_load(feed) : ov_load(disks);	// (core 1 parks in SCRATCH_X's copy)
						bank3_prepare();
						bigcart_park();		// (last: a cartridge: core 1 waits for ACTIVATE)
					}
					else if (!cart_pick)	// (cart_pick: several types fit, load_file made their list and answered 9)
					{
						cart_d5xx[0x01] = 4;	// error
						strcpy((char*)&cart_d5xx[0x02], errorBuf);
					}
				}
			}
		}
		// READ DIR
		else if (cmd == CART_CMD_READ_CUR_DIR)
        {
			// (the directory goes into cart_ram: a cartridge made ready
			// there, bigcart.h, is gone)
			if (cartType == CART_TYPE_BIG) cartType = CART_TYPE_NONE;
			bigcart_forget();
			// the remembered item's folder, if it's still there
			if (path_restored && !dir_exists(curPath))
				curPath[0] = 0;
			path_restored = false;
 			int ret = read_directory(curPath);
			if (ret) {
				cart_d5xx[0x01] = 0;	// ok
				cart_d5xx[0x02] = num_dir_entries;
				cart_d5xx[0x03] = curPath[0] != 0;	// a folder: the stick's left goes up, as B (the menu's back_ok)
			}
			else
			{
				cart_d5xx[0x01] = 1;	// error
				strcpy((char*)&cart_d5xx[0x02], errorBuf);
			}           
        }
		// GET DIR ENTRY n
		else if (cmd == CART_CMD_GET_DIR_ENTRY)
		{
			int n = cart_d5xx[0x00];
			DIR_ENTRY *entry = (DIR_ENTRY *)&cart_ram[0];
			// $D501: 1 = a type list's line of the line above's group (the menu's bar spans a group and steps by
			// groups: v0.3.10); 0 every other line (the menu never read isDir here)
			cart_d5xx[0x01] = cart_pick && n && entry[n].filename[0] == entry[n - 1].filename[0];
			strcpy((char*)&cart_d5xx[0x02], entry[n].long_filename);
			// left of the name: DIR, or for a file in the drive list D1:-D4:,
			// then 5: to 9: and 0: (menu_margin)
			int drive = 0;
			if (!entry[n].isDir && drive_list.count) {
				entry_path(namePath, sizeof(namePath), curPath, &entry[n]);
				drive = drive_list_find(&drive_list, namePath);
			}
			menu_margin(entry[n].isDir, drive, (char*)&cart_d5xx[MENU_MARGIN_OFFSET]);
		}
		// THE MENU'S BANNER: chunk n of it (banner.c)
		else if (cmd == CART_CMD_BANNER)
			banner_chunk(cart_d5xx);
		// WHOLE NAME OF ENTRY n: $D501 = its length, and if that's more than
		// the list shows (MENU_NAME_WIDTH), the name from $D502 (cut at
		// MENU_LONG_NAME_MAX), for the menu to scroll. The type list's: 0, no scroll
		else if (cmd == CART_CMD_GET_LONG_NAME)
		{
			int n = cart_d5xx[0x00];
			DIR_ENTRY *entry = (DIR_ENTRY *)&cart_ram[0];
			size_t len = 0;
			if (n < num_dir_entries && !cart_pick) {
				len = strlen(entry[n].long_filename);
				if (len == MENU_NAME_WIDTH)	// the list's name may be a shortened one
					len = read_long_name(entry_dir(&entry[n], curPath), entry[n].filename, (char*)&cart_d5xx[0x02]);
			}
			cart_d5xx[0x01] = len;
		}
		// DRIVE LIST: entry n is the next disk / the last disk goes.
		// $D501 = 1 if the list changed, $D502 = the number of disks
		else if (cmd == CART_CMD_ADD_DRIVE || cmd == CART_CMD_REMOVE_DRIVE)
		{
			int n = cart_d5xx[0x00];
			DIR_ENTRY *entry = (DIR_ENTRY *)&cart_ram[0];
			bool changed = false;
			if (cmd == CART_CMD_REMOVE_DRIVE)
				changed = drive_list_remove_last(&drive_list);
			else if (n < num_dir_entries && !entry[n].isDir) {	// (a type list's row: no image, nothing added)
				entry_path(namePath, sizeof(namePath), curPath, &entry[n]);
				changed = drive_list_add(&drive_list, namePath);
			}
			cart_d5xx[0x01] = changed;
			cart_d5xx[0x02] = drive_list.count;
			if (changed && remember_on)
				remember_store();
		}
		// BASIC FOR DISK IMAGES: $D500 = 1 switches it over (a tap of OPTION),
		// 0 leaves it (the menu asks when it starts). $D501 = 1 if it's on
		else if (cmd == CART_CMD_BASIC)
		{
			if (cart_d5xx[0x00] == 1) {
				basic_wanted = !basic_wanted;
				if (remember_on)
					remember_store();
			}
			cart_d5xx[0x01] = basic_wanted;
		}
		// THE CART'S PRINTER: $D500 = 1 switches it over (key P), 0 leaves it.
		// $D501 = 1 if it's on: P: prints to a file in /PRINTER; off, P: is the
		// real SIO bus's (atr400_run). Kept in RAM for the Pico's next start
		// (printer_kept), and in Remember's record
		else if (cmd == CART_CMD_PRINTER)
		{
			if (cart_d5xx[0x00] == 1) {
				printer_on = !printer_on;
				printer_keep_set(&printer_kept, printer_on);
				if (remember_on)
					remember_store();
			}
			cart_d5xx[0x01] = printer_on;
		}
		// REMEMBER: $D500 = 1 switches it over (key R), 0 leaves it (the menu
		// asks when it starts). $D501 = REMEMBER_ANSWER_*: Remember, the BASIC
		// switch, the printer switch, and "auto-start pending" with the item's name at $D502: the
		// first time it's asked after a power-on with something to start.
		// Switching it on keeps the BASIC switch and the drive list from now
		// on; off, the record is cleared. The first one after the cart's
		// button, which the menu sends when it starts, also switches the
		// record off if it was on (remember_forget: struck out, without an
		// erase). R's own write, with its erase, can take longer than the
		// menu waits before it sends the command again: the sequence number
		// tells that it's the same one
		else if (cmd == CART_CMD_REMEMBER)
		{
			if (remember_forget)
				remember_strike();
			remember_forget = false;
			if (cart_d5xx[0x00] == 1) {
				remember_on = !remember_on;
				if (!remember_on)
					remember_clear();
				autostart_pending = resume_ok = false;
				remember_store();
			}
			cart_d5xx[0x01] = (remember_on ? REMEMBER_ANSWER_ON : 0) | (basic_wanted ? REMEMBER_ANSWER_BASIC : 0) |
				(autostart_pending ? REMEMBER_ANSWER_PENDING : 0) | (printer_on ? REMEMBER_ANSWER_PRINTER : 0) |
				(bank3_offer && cart_d5xx[0x00] == 0 ? REMEMBER_ANSWER_BANK3 : 0);
			bank3_offer = false;
			cart_d5xx[0x02] = 0;
			if (autostart_pending)
				remember_title((char*)&cart_d5xx[0x02]);
			if (autostart_pending)
				resume_ok = true;
			autostart_pending = false;
		}
		// RESUME: start what was remembered, as RETURN on it would (OPEN_ITEM's
		// answers: 1 a cartridge, 2 an XEX, 3 a disk image: MOUNT_ATR_400
		// follows and mounts the drive list; 4 an error and its text), or
		// 5 for X=Boot (NO_CART follows). Only after CART_CMD_REMEMBER said
		// "pending": anything else is a misread command byte
		else if (cmd == CART_CMD_RESUME)
		{
			cart_d5xx[0x01] = 4;
			if (!resume_ok || remember_kind == REMEMBER_NOTHING)
				strcpy((char*)&cart_d5xx[0x02], "Nothing remembered to start");
			else if (remember_kind == REMEMBER_NO_CART)
				cart_d5xx[0x01] = RESUME_NO_CART;
			else {
				strcpy(path, remember_item);
				if (remember_kind == REMEMBER_DISKS && !is_cas_file(path)) {	// (a CAS remembered as a disk by an older build: as an XEX now)
					cart_d5xx[0x01] = 3;
					cartType = CART_TYPE_ATR;
				}
				else {	// (a file without a header: the type picked, or the guess; never the list)
					cartType = is_cas_file(path) ? tape_open(path) : load_file(path, remember_state.car_type, false);
					if (cartType) {
						cart_d5xx[0x01] = cartType == CART_TYPE_BIG ? 1 : cartType == CART_TYPE_XEX ? 2 : 8;
						cartType == CART_TYPE_BIG ? ov_load(cart) : cartType == CART_TYPE_XEX ? ov_load(feed) : ov_load(disks);
						bank3_prepare();
						bigcart_park();
					}
					else	// (Remember stays on: the file may be back after a USB session)
						strcpy((char*)&cart_d5xx[0x02], strcmp(errorBuf, "Can't open file") == 0 ?
							"Remembered file not found" : errorBuf);
				}
			}
			resume_ok = false;
		}
		// UP A DIRECTORY LEVEL
		else if (cmd == CART_CMD_UP_DIR)
		{
			cart_pick = false;
			int len = strlen(curPath);
			while (len && curPath[--len] != '/');
			curPath[len] = 0;
		}
		// ROOT DIR (when atari reset pressed). Not as the first command after
		// the Pico started with a remembered folder: that's RESET after a
		// watchdog reboot, and the menu opens where the item is (after the
		// cart's button there's no remembered folder: the root)
		else if (cmd == CART_CMD_ROOT_DIR)
		{
			cart_pick = false;
			if (!(first_cmd && path_restored))
				curPath[0] = 0;
		}
		// SEARCH str
		else if (cmd == CART_CMD_SEARCH)
		{
			char searchStr[32];
			if (cartType == CART_TYPE_BIG) cartType = CART_TYPE_NONE;	// (cart_ram, as READ_CUR_DIR)
			bigcart_forget();
			strcpy(searchStr, (char*)&cart_d5xx[0x00]);
			int	ret = search_directory(curPath, searchStr);
			if (ret) {
				cart_d5xx[0x01] = 0;	// ok
				cart_d5xx[0x02] = num_dir_entries;
			}
			else
			{
				cart_d5xx[0x01] = 1;	// error
				strcpy((char*)&cart_d5xx[0x02], errorBuf);
			}
		}
		// MOUNT ATR FOR THE 400/800 ATR MODE (activated by CART_CMD_ACTIVATE_CART)
		else if (cmd == CART_CMD_MOUNT_ATR_400)
		{
			// the drive list (D1: first), or with an empty list the file
			// OPEN_ITEM chose as D1:
			int ret = 4, failed = 0;
			if (cartType == CART_TYPE_ATR && atr400_rom_ok()) {
				doneFatFsInit = 0;	// the menu's directory reads unmount the volume
				ret = mount_drives(&drive_list, path, &failed);
			}
			if (ret == 0) {
				atr_basic_rom = load_basic_rom();
				cartType = CART_TYPE_ATR_400;
				cart_d5xx[0x01] = 0;
				remember_started(REMEMBER_DISKS, path, 0);
				ov_load(disks);
				bank3_prepare();
			}
			else {
				cart_d5xx[0x01] = 1;	// error
				const char *msg = ret == 3 ? "Bad ATR file" : ret == 4 ? "No 400/800 ATR code in ROM" : "Can't open ATR file";
				if (ret != 4 && drive_list.count) {	// the disk as the list shows it: "D2:", " 7:"
					char tag[4];
					menu_margin(false, failed + 1, tag);
					snprintf((char*)&cart_d5xx[0x02], 31, "%s %s", tag[0] == ' ' ? tag + 1 : tag, msg);
				}
				else
					strcpy((char*)&cart_d5xx[0x02], msg);
			}
		}
		// BUS TIMING SCAN: the menu runs its echo loop meanwhile. An XL/XE
		// (v0.2.26): its scan, a measurement: the map, nothing used
		else if (cmd == CART_CMD_BUS_SCAN)
		{
			memset(&cart_d5xx[SCAN_MAP], ' ', 40);
			if (ras_mode && scan_keep) {
				// back from a video, the Pico not restarted: the sample
				// point stays (scan_keep)
				memcpy(&cart_d5xx[SCAN_MAP], "kept after a video", 18);
				scan_keep = false;
			}
			else {
				// the scan serves cart_d5xx: it answers the handshake itself
				cart_d5xx[0x00] = 0x11;
				cart_d5xx[0xDD] = last_seq;
				cart_d5xx[SCAN_DONE] = 0;
				cmd_done();
				if (ras_mode)
					set_ras_delay(bus_scan());
				else
					bus_scan();
			}
			cart_d5xx[SCAN_DONE] = 0xA5;
		}
		// THE RAM PROBE (400/800; bank3.h): the menu is about to probe its RAM.
		// $D501 = 1: go on, the cart logs bank 3's cycles until the next
		// command, which is the report; 0: not a 400/800, no probe, the
		// diagnostics' line is at $D502
		else if (cmd == CART_CMD_RAM_PROBE) {
			probe_next = bank3_cmd_probe();
			if (!probe_next)
				timing_log((const char *)&cart_d5xx[SCAN_MAP], (const char *)&cart_d5xx[0x02]);	// (an XL/XE: no report follows)
		}
		// ... ITS REPORT: the compares passed at $4000, $6000 and $8000, the
		// OS's RAMSIZ, bank 3's open bus reads and its compares with RD4 high
		// at $D510-$D517. With the log, the verdict ($D501, bank3_verdict_t)
		// and the diagnostics' line ($D502, 40 characters). Without the
		// probe's loop just before it (a misread command byte): no verdict
		else if (cmd == CART_CMD_RAM_REPORT) {
			bank3_cmd_report(probed);
			timing_log((const char *)&cart_d5xx[SCAN_MAP], (const char *)&cart_d5xx[0x02]);	// this menu start's line in /TIMING.TXT
		}
		// RESET FLASH FS (when boot with joystick 0 fire pressed)
		// ... and nothing is remembered: the switches as a power-on with no
		// record has them (BASIC off, the printer on). The menu asks for
		// them again (CART_CMD_REMEMBER) to redraw its switch line
		else if (cmd == CART_CMD_RESET_FLASH)
		{
			create_fatfs_disk();
			cart_files_init();	// /BASIC-ROM, its README and /PRINTER on the fresh drive, as WELCOME.TXT
			flash_remember_erase();
			remember_clear();
			basic_wanted = false;
			printer_on = true;
			printer_keep_set(&printer_kept, printer_on);
			bank3_user_off = false;	// (bank 3 on by itself again: the default)
		}
		// NO CART (X=Boot): no cartridge image, but the printer and BASIC as
		// for a disk image: ATR mode with no drives (D1:-D4: are the real SIO
		// bus's). $D501 = 3: the menu reboots as for an ATR (ACTIVATE_CART
		// then starts ATR mode); 0: the cart goes off, as it always did (no
		// ATR code in the ROM, or no file system). Off as well on a 400/800
		// with the printer switched off and no BASIC to show (the switch
		// off, or no image in /BASIC-ROM): the trap would take nothing, and
		// every IRQ would still run through the $D5xx window. Not on an
		// XL/XE: there the cart going off brings the built-in BASIC in,
		// whatever the switch says
		else if (cmd == CART_CMD_NO_CART)
		{
			cartType = CART_TYPE_NONE;
			cart_d5xx[0x01] = 0;
			unmount_drives();
			doneFatFsInit = 0;	// the menu's directory reads unmount the volume
			if (atr400_rom_ok() && f_mount(&FatFs, "", 1) == FR_OK) {
				doneFatFsInit = 1;
				atr_basic_rom = load_basic_rom();
				if (!ras_mode || printer_on || (basic_wanted && atr_basic_rom)) {
					cartType = CART_TYPE_ATR_400;
					cart_d5xx[0x01] = 3;
				}
			}
			remember_started(REMEMBER_NO_CART, "", 0);
			cartType == CART_TYPE_ATR_400 ? ov_load(disks) : ov_load(feed);	// (the feed's set: bank 3's RAM alone)
			bank3_prepare();
			// with bank 3 RAM the menu must cold start and not look at the
			// cart again, whether the cart stays in ATR mode (3) or only its
			// RAM does (0): both as before
		}
		// BANK 3 RAM AT THE NEXT LAUNCH (key K; bank3.h): $D500 = 1 switches it
		// over, if the RAM probe's verdict lets it; 0 leaves it. $D501 the
		// menu's mark, $D502 the RAM line's tail (bank3_tail)
		else if (cmd == CART_CMD_BANK3)
			test_next = bank3_cmd_switch(tested);
		// REBOOT TO CART
		else if (cmd == CART_CMD_ACTIVATE_CART)
		{
			if ((cartType == CART_TYPE_NONE && (cmd_last4 >> 8 & 0xFF) != CART_CMD_NO_CART) || cartType == CART_TYPE_ATR) {
				// Not something the menu sends: with nothing chosen it sends
				// NO_CART first (X=Boot); a disk image (ATR: OPEN_ITEM's or
				// RESUME's 3, or a failed MOUNT) goes only through MOUNT_ATR_400,
				// which makes it ATR_400. Most likely a misread command byte,
				// and obeying it would drop RD5 and leave the menu waiting for
				// ever (ATR on a 400/800 with bank 3: emulate_bank3 from whatever
				// run set is loaded; no load here: bank 3 has 0.18 ms), so say so
				// instead (the menu lists or shows it)
				cart_d5xx[0x01] = 1;
				snprintf((char*)&cart_d5xx[0x02], 31, "Ignored cmd FF n%lu, prev %02lX", (unsigned long)cmd_count, (unsigned long)(cmd_last4 >> 8 & 0xFF));
			}
			else if (cartType == CART_TYPE_ATR_400) {
				diag_in_menu = false;
				atr400_run();
			}
			else if (cartType == CART_TYPE_VIDEO) {
				diag_in_menu = false;
				video_run();		// (comes back: the menu next)
				diag_in_menu = true;
				cartType = CART_TYPE_NONE;
			}
			else if (cartType == CART_TYPE_GAME) {
				diag_in_menu = false;
				game_run();			// (comes back: the menu next)
				diag_in_menu = true;
				cartType = CART_TYPE_NONE;
			}
			else {
				diag_in_menu = false;
				emulate_cartridge(cartType);
			}
		}
    }
}
