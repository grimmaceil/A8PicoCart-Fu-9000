/**
 * Cartridges served from flash a byte at a time, on both machines.
 * docs/400-800-PORT.md, "Carts over 128K" ("One engine for every cartridge").
 *
 * This header is the part that needs no Pico (tests/test_bigcart.c): every
 * cartridge type's description (what it shows, what switches it), from which
 * the one engine (bc800.S) is fed: the views and the switch table
 * (bc8_build), the power-on view in the buffer (bc8_preload); the
 * preflight's sums. bigcart.c has the Pico side.
 *
 * The method follows ziggystar12's flash-served carts in ascrnet's
 * A8PicoCart fork (GPL-3.0), from its description only: no code of it is
 * here. Banking: atari800's DOC/cart.txt and Altirra's Hardware Reference
 * Manual, behaviour only.
 */

#ifndef __BIGCART_H__
#define __BIGCART_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define BIGCART_SECTOR			512u
#define BIGCART_CAR_HEADER		16u
#define BIGCART_MAX_IMAGE		(4096u * 1024u)	// Flash MegaCart 4 MB (63)
// file sectors of the largest image with its CAR header: 8193
#define BIGCART_MAX_SECTORS		((BIGCART_MAX_IMAGE + BIGCART_CAR_HEADER + BIGCART_SECTOR - 1) / BIGCART_SECTOR)

// The menu's messages (30 characters at most: display_error_msg_from_cart)
#define BIGCART_MSG_SLOT		"Cart needs right slot empty"	// a type that shows $8000-$9FFF, with a cartridge in the 800's right slot
#define BIGCART_MSG_CHECK		"Flash check failed"	// (a cartridge's or an XEX's preflight, v0.3.14)
#define BIGCART_MSG_LAYOUT		"Big cart: file not in flash"
#define BIGCART_MSG_NO_ENGINE	"Big cart OK: no engine yet"
#define BIGCART_MSG_RIGHT		"Right slot cart: 400/800 only"	// CAR 21 and 59 on an XL/XE (bigcart_refused)

// ---- a type's description: what it shows at $8000-$BFFF and what switches it. One engine reads it
// (bc800.S, through the views bc8_build makes of it); nothing in it is a machine's ----
enum {				// the layout: what a bank is at $8000-$9FFF ("lo") and $A000-$BFFF ("hi")
	BC_L8,			// hi: an 8K bank
	BC_L16,			// lo and hi: a 16K bank
	BC_LXEGS,		// lo: an 8K bank; hi: the image's last 8K, always
	BC_LOSS,		// hi: a 4K bank at $A000, the 4K bank `fixed` at $B000
	BC_LBB,			// Bounty Bob: lo: a 4K bank of the image's first four at $8000, one of the next four at $9000; hi: its last 8K
	BC_L4,			// hi: $FF, and the 4K image at $B000
	BC_L2,			// hi: $FF, and the 2K image at $B800
	BC_LM4,			// hi: the 4K image twice
	BC_LLO,			// lo: the image (8K, or 4K with $FF before it) ending at $9FFF; hi: never the cartridge's
};
enum {				// the trigger: what switches
	BC_T_NONE,		// nothing
	BC_T_ADDR,		// any access to $D5xx whose A0-A7 & amask = aval: v = A0-A7
	BC_T_DATA,		// a write to such a $D5xx: v = the byte written
	BC_T_COUNT,		// any access to $D5xx: v = the accesses so far, modulo map_mask + 1 (Microcalc, aDawliah)
	BC_T_S4,		// Bounty Bob: an access to $8FF6-$8FF9 or $9FF6-$9FF9: that 4K's bank = A0-A3 - 6
};
#define BC_OFF		0xFF	// in a map: the cart off
#define BC_KEEP		0xFE	// ... nothing changes
// A state: the bank in bits 0-7 (Bounty Bob: $8000's 4K in bits 0-1, $9000's in 2-3), and
#define BC_ST_LO_OFF	0x100	// $8000-$9FFF not shown
#define BC_ST_HI_OFF	0x200	// $A000-$BFFF not shown

typedef struct {
	uint8_t car_type;		// the CAR header's type
	uint8_t start_bank;		// the bank at power-on
	uint8_t bank_mask;		// banks - 1: the bank number's bits
	uint32_t bank_size;
	uint32_t size;			// the image without its header
	uint8_t layout, trig;	// BC_L*, BC_T*
	uint8_t amask, aval;	// the $D5xx accesses that count
	// the new state from v: with a map, map[v & map_mask] (a bank, BC_OFF, BC_KEEP); else v ^= inv, the bank v &
	// bank_mask, lo off with v & off_lo, hi off with v & off_hi (the same bit in both: the cart off; SIC: each 8K by its own bit)
	uint8_t inv, off_lo, off_hi;
	uint8_t start_off;		// at power-on: 1: lo not shown (SIC)
	uint8_t fixed;			// BC_LOSS: the 4K bank at $B000
	uint8_t ff_off;			// 1: v = $FF is the cart off, both 8Ks, whatever the bits say (Flash MegaCart 4 MB)
	uint8_t map_mask;
	// the row a pick list serves in this one's place (0: itself), the group's: one whose engine settings serve this
	// one's every state (test_bigcart.c's oracle); the user picks a group, its lines highlighted together (v0.3.9,
	// v0.3.10). A CAR header's type is served as itself
	uint8_t as;
	const uint8_t *map;
	const char *name;		// the type list's line (bigcart_lines): 36 characters at most (MENU_NAME_WIDTH), its CAR number last
} bigcart_type_t;

static const uint8_t bc_map_off[1] = { BC_OFF };												// Phoenix, Blizzard: any access
static const uint8_t bc_map_ossb[16] = { 1, 3, 1, 3, 1, 3, 1, 3, BC_OFF, 2, BC_OFF, 2, BC_OFF, 2, BC_OFF, 2 };	// OSS type B: A3, A0
static const uint8_t bc_map_oss8[16] = { 1, 1, 1, 1, 1, 1, 1, 1, BC_OFF, 0, BC_OFF, 0, BC_OFF, 0, BC_OFF, 0 };	// OSS 8K: two banks
#define BC_K	BC_KEEP
#define BC_O8	BC_OFF, BC_OFF, BC_OFF, BC_OFF, BC_OFF, BC_OFF, BC_OFF, BC_OFF
static const uint8_t bc_map_oss034[16] = { 0, BC_K, BC_K, 1, 2, BC_K, BC_K, 1, BC_O8 };			// OSS type A, 034M: A0-A3
static const uint8_t bc_map_oss043[16] = { 0, BC_K, BC_K, 2, 1, BC_K, BC_K, 2, BC_O8 };			// ... 043M
static const uint8_t bc_map_sdx128[32] = { 15, 14, 13, 12, 11, 10, 9, 8, BC_O8, 7, 6, 5, 4, 3, 2, 1, 0, BC_O8 };	// $D5E0-$D5EF: the upper 64K; $D5F0-: the lower; inverted; A3: off
static const uint8_t bc_map_mcalc[8] = { 0, 1, 2, 3, BC_OFF, 0, 0, 0 };							// Microcalc: 5 states (map_mask 4: the count's top)
#undef BC_K
#undef BC_O8

// The types (docs: "Banking"; atari800's DOC/cart.txt; the rules of upstream's loops, cart_engines.h). The OLD
// Atarimax 1 MB starts in bank $7F, the new one in bank 0. The groups (as; the user, 2026-12-19: "merge based on
// cart engine settings"): Standard 16K is MegaCart 16K less its D7 off switch, XEGS is Switchable XEGS less its,
// 67 is 13's twin, J(atari)Cart 1 MB is new Atarimax 1 MB's, Right slot 8K is Low bank 8K's. A group's rows in the
// order of their CAR numbers. Of a size the most common first (v0.3.25; the user: "sort the list by most popular or common first"): the type list's
// order (bigcart_lines), its first row the guess (bigcart_guess). Counted: MAME's Atari 800 and XEGS cartridges by size and board, then the user's CAR
// files; the homebrew's (MegaCart, SIC!Cart, J(atari)Cart, aDawliah 64K, Switchable XEGS alone), which neither counts, last, INFERRED
#define BC_K8(n)	8192, (n) * 1024u, BC_L8
#define BC_K16(n)	16384, (n) * 1024u, BC_L16
#define BC_XEGS(n)	8192, (n) * 1024u, BC_LXEGS, BC_T_DATA
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"	// (what a type doesn't name is 0)
static const bigcart_type_t bigcart_types[] = {
//	 CAR  start mask  bank, size, layout  trigger    amask aval inv   off_lo off_hi
	{ 57, 0, 0x00, 2048, 2048,  BC_L2, BC_T_NONE, .name = "2K (57)" },
	{ 58, 0, 0x00, 4096, 4096,  BC_L4, BC_T_NONE, .name = "4K (58)" },
	{ 46, 0, 0x00, 4096, 4096,  BC_LM4, BC_T_ADDR, .map = bc_map_off, .name = "Blizzard 4K (46)" },
	{ 59, 0, 0x00, 4096, 4096,  BC_LLO, BC_T_NONE, .name = "Right slot 4K (59)" },
	{  1, 0, 0x00, BC_K8(8),    BC_T_NONE, .name = "Standard 8K (1)" },
	// An image at $8000-$9FFF only, $A000-$BFFF never the cartridge's (RD5 low; with bank 3 on a 400/800 its RAM
	// there). atari800 (set_map): Right slot 8K (21): the image at $8000-$9FFF, on an 800 only; Low bank 8K (53):
	// the same on every machine; Right slot 4K (59): $FF at $8000-$8FFF, the image at $9000-$9FFF. $9FFC is never
	// patched: its 0 is how the 400/800's OS finds a right slot cartridge (rev B: LDA $9FFC at $F1A2, JMP ($9FFE)
	// at $F23C). The XL OS has neither: 21 and 59 are refused there (BIGCART_MSG_RIGHT), 53 is served
	{ 21, 0, 0x00, 8192, 8192,  BC_LLO, BC_T_NONE, .as = 53, .name = "Right slot 8K (21)" },
	{ 53, 0, 0x00, 8192, 8192,  BC_LLO, BC_T_NONE, .name = "Low bank 8K (53)" },
	{ 39, 0, 0x00, BC_K8(8),    BC_T_ADDR, .map = bc_map_off, .name = "Phoenix 8K (39)" },
	{ 44, 1, 0x01, 4096, 8192,  BC_LOSS, BC_T_ADDR, .fixed = 0, .map_mask = 9, .map = bc_map_oss8, .name = "OSS 8K (44)" },
	// J(atari)Cart 8K to 1 MB (104-111). atari800 (access_D5, reads and writes alike, all of $D500-$D5FF): state =
	// the address's low byte; $A000-$BFFF = bank state & (banks - 1), off while state & $80; $8000 never; power-on
	// 0. Atarimax 1 MB's (75) rule with fewer bank bits
	{ 104, 0, 0x00, BC_K8(8),    BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 8K (104)" },
	{  2, 0, 0x00, BC_K16(16),  BC_T_NONE, .as = 26, .name = "Standard 16K (2)" },
	{ 26, 0, 0x00, BC_K16(16),  BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 16K (26)" },
	{ 40, 0, 0x00, BC_K16(16),  BC_T_ADDR, .map = bc_map_off, .name = "Blizzard 16K (40)" },
	{ 15, 1, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 0, .map_mask = 9, .map = bc_map_ossb, .name = "OSS 16K type B (15)" },
	{  3, 0, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 3, .map_mask = 15, .map = bc_map_oss034, .name = "OSS 16K 034M (3)" },
	{ 45, 0, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 3, .map_mask = 15, .map = bc_map_oss043, .name = "OSS 16K 043M (45)" },
	{ 105, 0, 0x01, BC_K8(16),   BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 16K (105)" },
	{ 12, 0, 0x03, BC_XEGS(32), .as = 33, .name = "XEGS 32K (12)" },
	{ 33, 0, 0x03, BC_XEGS(32),   0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 32K (33)" },	// Switchable XEGS: D7: off
	// aDawliah 32K, 64K (69, 70). atari800 (access_D5, reads and writes alike): state = (state + 1) & 3 / & 7, the
	// bank at $A000-$BFFF; never off; power-on 0. The engine's count wraps at map_mask + 1, and with no map the
	// count is the bank (bc_rule: v & bank_mask, no off bit)
	{ 69, 0, 0x03, BC_K8(32),   BC_T_COUNT, .map_mask = 3, .name = "aDawliah 32K (69)" },
	{ 52, 0, 0x03, BC_K8(32),   BC_T_COUNT, .map_mask = 4, .map = bc_map_mcalc, .name = "MicroCalc/Ultracart 32K (52)" },
	{ 22, 0, 0x03, BC_K8(32),   BC_T_ADDR, 0xF0, 0x00, 0x00, 0x08, 0x08, .name = "Williams 32K (22)" },
	{ 27, 0, 0x01, BC_K16(32),  BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 32K (27)" },
	{ 106, 0, 0x03, BC_K8(32),   BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 32K (106)" },
	{ 18, 0, 0x0F, 4096, 40960, BC_LBB, BC_T_S4, .name = "Bounty Bob 40K (18)" },
	{  8, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0x00, 0x00, 0x08, 0x08, .name = "Williams 64K (8)" },
	{ 13, 0, 0x07, BC_XEGS(64), .as = 34, .name = "XEGS 64K (13)" },
	{ 34, 0, 0x07, BC_XEGS(64),   0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 64K (34)" },
	// XEGS 64K, banks 8-15 (67). atari800 (set_map/access_D5 of CARTRIDGE_XEGS_8F_64): a write to $D5xx, state =
	// byte & $0F; $8000 = bank state & 7 while bit 3 is set, else $FF (power-on too); $A000 = the image's last 8K.
	// Here it is 13's row: $8000 shows bank byte & 7 always. Its software writes 8-15, which pick the same banks
	{ 67, 0, 0x07, BC_XEGS(64), .as = 34, .name = "XEGS 64K banks 8-15 (67)" },
	{ 11, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0xE0, 0x07, 0x08, 0x08, .name = "SpartaDOS X 64K (11)" },
	{ 10, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0xD0, 0x07, 0x08, 0x08, .name = "Diamond 64K (10)" },
	{ 50, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0, 0, 0, 0x10, 0x10, .name = "Turbosoft 64K (50)" },
	{  9, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0x70, 0x07, 0x08, 0x08, .name = "Express 64K (9)" },
	{ 28, 0, 0x03, BC_K16(64),  BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 64K (28)" },
	{ 70, 0, 0x07, BC_K8(64),   BC_T_COUNT, .map_mask = 7, .name = "aDawliah 64K (70)" },
	{ 107, 0, 0x07, BC_K8(64),   BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 64K (107)" },
	{ 14, 0, 0x0F, BC_XEGS(128), .as = 35, .name = "XEGS 128K (14)" },
	{ 35, 0, 0x0F, BC_XEGS(128),  0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 128K (35)" },
	{ 17, 0, 0x0F, BC_K8(128),  BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "ATRAX 128K (17)" },
	{ 51, 0, 0x0F, BC_K8(128),  BC_T_ADDR, 0, 0, 0, 0x10, 0x10, .name = "Turbosoft 128K (51)" },
	{ 43, 0, 0x0F, BC_K8(128),  BC_T_ADDR, 0xE0, 0xE0, .map_mask = 31, .map = bc_map_sdx128, .name = "SpartaDOS X 128K (43)" },
	{ 41, 0, 0x0F, BC_K8(128),  BC_T_ADDR, 0xE0, 0x00, 0x00, 0x10, 0x10, .name = "AtariMax 1 Mbit 128K (41)" },
	{ 29, 0, 0x07, BC_K16(128), BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 128K (29)" },
	{ 54, 0, 0x07, BC_K16(128), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1, .name = "SIC!Cart 128K (54)" },	// SIC!Cart: D5: lo on, D6: hi off
	{ 108, 0, 0x0F, BC_K8(128),  BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 128K (108)" },
	{ 23, 0, 0x1F, BC_XEGS(256), .as = 36, .name = "XEGS 256K (23)" },
	{ 36, 0, 0x1F, BC_XEGS(256),  0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 256K (36)" },
	{ 30, 0, 0x0F, BC_K16(256), BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 256K (30)" },
	{ 55, 0, 0x0F, BC_K16(256), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1, .name = "SIC!Cart 256K (55)" },
	{ 109, 0, 0x1F, BC_K8(256),  BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 256K (109)" },
	{ 24, 0, 0x3F, BC_XEGS(512), .as = 37, .name = "XEGS 512K (24)" },
	{ 37, 0, 0x3F, BC_XEGS(512),  0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 512K (37)" },
	{ 31, 0, 0x1F, BC_K16(512), BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 512K (31)" },
	{ 56, 0, 0x1F, BC_K16(512), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1, .name = "SIC!Cart 512K (56)" },
	{ 110, 0, 0x3F, BC_K8(512),  BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "J(atari)Cart 512K (110)" },	// (Flicky)
	{ 42, 0x7F, 0x7F, BC_K8(1024), BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "AtariMax 8 Mbit 1 MB old (42)" },
	{ 75, 0, 0x7F, BC_K8(1024), BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "AtariMax 8 Mbit 1 MB new (75)" },
	{ 111, 0, 0x7F, BC_K8(1024), BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .as = 75, .name = "J(atari)Cart 1 MB (111)" },
	{ 32, 0, 0x3F, BC_K16(1024), BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 1 MB (32)" },
	{ 25, 0, 0x7F, BC_XEGS(1024), .as = 38, .name = "XEGS 1 MB (25)" },
	{ 38, 0, 0x7F, BC_XEGS(1024), 0, 0, 0, 0x80, 0x80, .name = "Switchable XEGS 1 MB (38)" },
	{ 64, 0, 0x7F, BC_K16(2048), BC_T_DATA, 0, 0, 0, 0x80, 0x80, .name = "MegaCart 2 MB (64)" },
	{ 61, 0, 0x7F, BC_K16(2048), BC_T_ADDR, 0, 0, 0, 0x80, 0x80, .name = "MegaMax 2 MB (61)" },
	// Flash MegaCart 4 MB (63). atari800 (access_D5 / set_map of CARTRIDGE_MEGA_4096): 256 16K banks at
	// $8000-$BFFF; a WRITE to $D500-$D51F ((addr & $E0) == 0): state = the byte, the bank; state $FF: the cart
	// off, both 8Ks (the image's bank 255 is never shown); power-on state 254. atari800 answers a read of
	// $D500-$D51F with the state: not here (the engine drives nothing in a $D5xx read)
	{ 63, 254, 0xFF, BC_K16(4096), BC_T_DATA, 0xE0, 0x00, 0, 0, 0, .ff_off = 1, .name = "Flash MegaCart 4 MB (63)" },	// (sf2)
};
#pragma GCC diagnostic pop
#define BIGCART_TYPES	(sizeof(bigcart_types) / sizeof(bigcart_types[0]))

static inline const bigcart_type_t *bigcart_find(int car_type)
{
	for (size_t i = 0; i < BIGCART_TYPES; i++)
		if (bigcart_types[i].car_type == car_type)
			return &bigcart_types[i];
	return NULL;
}

static inline uint32_t bc_start(const bigcart_type_t *t) { return t->start_bank | (uint32_t)t->start_off << 8; }
static inline bool bc_lo(const bigcart_type_t *t) { return t->layout == BC_L16 || t->layout == BC_LXEGS || t->layout == BC_LBB || t->layout == BC_LLO; }	// it shows $8000-$9FFF
static inline bool bc_halves(const bigcart_type_t *t) { return t->off_lo != t->off_hi; }	// each 8K is switched off by itself

// ---- what a file is (docs/superpowers/specs/2026-12-18-cart-type-pick-design.md): its name says nothing; a .CAR,
// .ROM or .BIN is what its bytes say ----
// The CAR header in a file's first 16 bytes h, the file size bytes long: "CART", 0, 0, 0, a type of the table, and
// the file 16 + that type's size: the type; else NULL, no header. The checksum (8-11) isn't looked at (not trusted
// since bigcart1's design; the test images' ALPHA.CAR has 0 there)
static inline const bigcart_type_t *bigcart_header(const uint8_t *h, uint32_t size)
{
	const bigcart_type_t *t = memcmp(h, "CART\0\0", 7) ? NULL : bigcart_find(h[7]);
	return t && size == BIGCART_CAR_HEADER + t->size ? t : NULL;
}

// A file without a header: the type the cart guesses by its size alone, the table's first, the most common (v0.3.25), as its group's row; 0: no
// type that size
static inline int bigcart_guess(uint32_t size)
{
	for (size_t i = 0; i < BIGCART_TYPES; i++)
		if (bigcart_types[i].size == size)
			return bigcart_types[i].as ? bigcart_types[i].as : bigcart_types[i].car_type;
	return 0;
}

// What this machine can't serve: the menu's message, or NULL. right: an 800 with a cartridge in its right slot
// (right_slot_seen), which answers at $8000-$9FFF itself: nothing that shows ROM there. xl: an XL/XE (!ras_mode):
// Right slot 8K and 4K (CAR 21, 59): nothing would start them, the 800XL's OS (rev 2) only looks for a left
// cartridge ($BFFC, $BFFA, $BFFE): no $9FFC, no JMP ($9FFE) in it. (Low bank 8K, 53, is served there, as atari800 does)
static inline const char *bigcart_refused(const bigcart_type_t *t, bool right, bool xl)
{
	return right && bc_lo(t) ? BIGCART_MSG_SLOT : xl && (t->car_type == 21 || t->car_type == 59) ? BIGCART_MSG_RIGHT : NULL;
}

// The types a file without a header, size bytes long, may be on this machine (bigcart_refused's right, xl), for the
// user to pick: in the table's order, the guess first (unless refused here), each row as its group's (as), each once, the refusal the group's row's, as CAR numbers in out. Returns how
// many: BIGCART_PICK_MAX at most (64K's nine); 0: no type that size, or every one refused here
#define BIGCART_PICK_MAX	9
static inline int bigcart_candidates(uint32_t size, bool right, bool xl, uint8_t *out)
{
	int n = 0;
	for (size_t i = 0; i < BIGCART_TYPES; i++) {
		const bigcart_type_t *t = bigcart_types[i].as ? bigcart_find(bigcart_types[i].as) : &bigcart_types[i];
		if (bigcart_types[i].size == size && !memchr(out, t->car_type, n) && !bigcart_refused(t, right, xl))
			out[n++] = t->car_type;
	}
	return n;
}

// The type list's lines (v0.3.10; the user: "no indent but select the lines together ... and also make that the tab
// (as a group)"): for each of the n choices in c (bigcart_candidates: groups' rows), every member of its group on a
// line of its own by its own name, in the table's order (a group's in its CAR numbers'), as CAR numbers in out (each
// line's own; its choice, as or itself). Returns how many lines: BIGCART_LINES_MAX at most (64K's eleven; the menu's
// rows 6-21 hold sixteen, no page turns)
#define BIGCART_LINES_MAX	11
static inline int bigcart_lines(const uint8_t *c, int n, uint8_t *out)
{
	int k = 0;
	for (int i = 0; i < n; i++)
		for (size_t j = 0; j < BIGCART_TYPES; j++)
			if ((bigcart_types[j].as ? bigcart_types[j].as : bigcart_types[j].car_type) == c[i])
				out[k++] = bigcart_types[j].car_type;
	return k;
}

// ---- the Atari 2600's cartridges in the same list (the user, 2026-12-23: "just make the computer list say Atari 2600"): a line past the CAR types'
// numbers, for every size a 2600 cartridge has. No dump has a header: its board is what the core finds in its bytes (vcs_core.cpp, board: of the 2,116
// files here of a size it takes every one has a board), and nothing is asked (the user, of v0.3.23's list of boards: "before the carts were auto selected") ----
#define PICK_VCS	200
#define PICK_VCS_NAME	"Atari 2600"
static inline bool vcs_size(uint32_t n) { return n - 10240 <= 256 || (n && n <= 524288 && !(n % 2048)); }	// 2K banks, or the DPC's: 8K, its 2K, sometimes its random numbers

// What an access does (v: the trigger's; BC_T_ADDR: only if its address counts): the new state, or -1: nothing
static inline int32_t bc_rule(const bigcart_type_t *t, uint32_t v)
{
	if (t->trig == BC_T_ADDR && (v & t->amask) != t->aval)
		return -1;
	if (t->map) {
		uint32_t m = t->map[t->trig == BC_T_COUNT ? v : v & t->map_mask];
		return m == BC_KEEP ? -1 : m == BC_OFF ? (int32_t)(BC_ST_LO_OFF | BC_ST_HI_OFF) : (int32_t)m;
	}
	if (t->ff_off && v == 0xFF)
		return (int32_t)(BC_ST_LO_OFF | BC_ST_HI_OFF);
	v ^= t->inv;
	return (int32_t)((v & t->bank_mask) | (v & t->off_lo ? BC_ST_LO_OFF : 0) | (v & t->off_hi ? BC_ST_HI_OFF : 0));
}

// The views: every state's two 8Ks. A type whose 8Ks switch off by themselves has one for each bank and
// each of the four; Bounty Bob one for each pair of 4K banks; the rest one a bank and one for "off"
static inline uint32_t bc_views(const bigcart_type_t *t)
{
	return t->layout == BC_LBB ? 16 : bc_halves(t) ? (t->bank_mask + 1u) * 4 : t->bank_mask + 2u;
}

static inline uint32_t bc_view(const bigcart_type_t *t, uint32_t st)
{
	uint32_t banks = t->bank_mask + 1u, bank = st & t->bank_mask, off = st >> 8;
	return t->layout == BC_LBB ? st & 15 : bc_halves(t) ? bank + banks * off : off ? banks : bank;
}

// A view's 8K (half 0: lo) shows the cartridge
static inline bool bc_shown(const bigcart_type_t *t, uint32_t view, uint32_t half)
{
	uint32_t banks = t->bank_mask + 1u;
	if (half ? t->layout == BC_LLO : !bc_lo(t))
		return false;
	return t->layout == BC_LBB || (bc_halves(t) ? !(view / banks >> half & 1) : view < banks);
}

// ... and its byte at a (0-8191): the image's offset; BC_SRC_FILL: $FF; BC_SRC_NONE: not the cartridge's
#define BC_SRC_FILL	(-1)
#define BC_SRC_NONE	(-2)
static inline int32_t bc_src(const bigcart_type_t *t, uint32_t view, uint32_t half, uint32_t a)
{
	uint32_t bank = bc_halves(t) ? view % (t->bank_mask + 1u) : view;
	if (!bc_shown(t, view, half))
		return BC_SRC_NONE;
	switch (t->layout) {
	case BC_L16:	return (int32_t)(bank * 16384 + half * 8192 + a);
	case BC_LXEGS:	return (int32_t)(half ? t->size - 8192 + a : bank * 8192 + a);
	case BC_LBB:	return (int32_t)(half ? 32768 + a : a < 4096 ? (view & 3) * 4096 + a : 16384 + (view >> 2) * 4096 + a - 4096);
	case BC_LOSS:	return (int32_t)((a < 4096 ? bank : t->fixed) * 4096 + (a & 4095));
	case BC_L4:		return a < 4096 ? BC_SRC_FILL : (int32_t)(a - 4096);
	case BC_L2:		return a < 6144 ? BC_SRC_FILL : (int32_t)(a - 6144);
	case BC_LM4:	return (int32_t)(a & 4095);
	case BC_LLO:	return a < 8192 - t->size ? BC_SRC_FILL : (int32_t)(a - (8192 - t->size));
	default:		return (int32_t)(bank * 8192 + a);
	}
}

// The start block the Atari's OS reads at power-on: $BFFA-$BFFF (a right slot's at $9FFA-$9FFF): the run address, 0, the options, the init
// address. Where type t's is in its image, and whether the six bytes b there are one: 0 at $BFFC, the init address and, with the options' D2,
// the run address in what t shows. A dump without a header can only be a type that has one there: load_file's guess
static inline uint32_t bigcart_start_at(const bigcart_type_t *t) { return (uint32_t)bc_src(t, bc_view(t, bc_start(t)), t->layout != BC_LLO, 8186); }
static inline bool bigcart_starts(const bigcart_type_t *t, const uint8_t *b)
{
	uint32_t lo = bc_lo(t) ? 0x8000 : 0xA000, n = (t->layout == BC_LLO ? 0xA000 : 0xC000) - lo;
	return !b[2] && (b[4] | b[5] << 8) - lo < n && (!(b[3] & 4) || (b[0] | b[1] << 8) - lo < n);
}

static inline uint32_t bigcart_sectors(const bigcart_type_t *t, uint32_t header)
{
	return (t->size + header + BIGCART_SECTOR - 1) / BIGCART_SECTOR;
}

// The preflight's sums over the image's bytes in order: any one wrong byte
// changes s1, bytes that changed places change s2
typedef struct { uint32_t s1, s2; } bigcart_sum_t;

static inline void bigcart_sum_add(bigcart_sum_t *sum, const uint8_t *p, uint32_t n)
{
	uint32_t s1 = sum->s1, s2 = sum->s2;
	while (n--) {
		s1 += *p++;
		s2 += s1;
	}
	sum->s1 = s1;
	sum->s2 = s2;
}

// ---- the engine (bc800.S): every cartridge, every byte from flash, through views in cart order ----
// A view: what one state shows: 40 words (160 bytes). Word 0: bit 0: $8000-$9FFF is the cart's (its ROM or its RAM: S4 counts, RD4
// high), bit 1: $A000-$BFFF. Words 2, 3: where $A000's and $8000's 8K is RAM (bank 3), its address: the read loop stores the 6502's
// writes there; 0: a ROM. Words 4-37: the two 8Ks' rows, a word of $A000's, one of $8000's in turn. A row's word i, 0-16: where the
// 512 bytes that have the 8K's offsets i * 512 - hdr on are, less that offset: the byte at offset o is row[(o + hdr) >> 9] + o. (hdr:
// the file's header, 16 for a CAR, 0 without: a CAR's 8K starts 16 bytes into its first file sector and ends 16 bytes into a 17th.)
// The 512 bytes are a file sector in flash, the block of $FF, a piece put together in RAM (two 4K banks meet inside it, or a byte of
// it is patched), or the RAM itself. EVERY ADDRESS OF $8000's 8K IS 0x02000000 LESS (BC8_LESS; its RAM's too): the read loop leaves S5
// (high there, bit 25 of its sample) in the offset it adds. A type that shows nothing there has $FF there, not driven
#define BC8_VIEW_WORDS	40u
#define BC8_FLAGS		0u
#define BC8_RAM(half)	(2u + !(half))
#define BC8_ROW(half, i)	(4u + 2u * (i) + !(half))
#define BC8_LESS(half)	((half) ? 0u : 0x02000000u)
#define BC8_ROW_LAST	16u
#define BC8_VIEWS_MAX	257u	// 256 banks and "off" (Flash MegaCart 4 MB)

// A cartridge is checked and runs at the cart's one clock
// (atari_cart.h: 250 MHz at 1.10 V) with the Boya flash at clk_sys / 2 =
// 125 MHz (BIGCART_FLASH_DIV); the menu's is clk_sys / 4
#define BC8_MSG_RUN		"  Cartridge: 214.3 MHz, flash 107.1 MHz "	// the menu's line before the start (40 characters)
#define BC8_BUF_BYTES	16384u	// the buffer for the bank in sight
#define BC8_LIVE_WORDS	BC8_VIEW_WORDS	// core 1's own view
// cart_ram while a cartridge is ready or runs: the buffer, core 1's view, the switch table (what a
// $D5xx access's v makes the shared pointer: a view, or 0: nothing), the views (257: 41,120 bytes, was
// 65,792), the flash setup's work area, the $FF block, the pieces: 68,928 bytes (BC8_END), bank 3's RAM right after
// them (arena.h's AR_BANK3, 16K). While the image is made ready, where the file's sectors are (BC8_SEC_AT: 2 bytes a
// sector, the flash FS map's entry: 16,386 bytes for 4 MB) lies over the buffer and core 1's view, read by
// bc8_build and the preflight; bc8_preload writes them after both (bigcart_load's order)
#define BC8_LUT_AT		(BC8_BUF_BYTES + BC8_LIVE_WORDS * 4u)
#define BC8_TAB_AT		(BC8_LUT_AT + 256u * 4u)
#define BC8_TAB_BYTES	(BC8_VIEWS_MAX * BC8_VIEW_WORDS * 4u)
#define BC8_ENV_AT		(BC8_TAB_AT + BC8_TAB_BYTES)
#define BC8_FILL_AT		(BC8_ENV_AT + 512u)
#define BC8_PIECE_AT	(BC8_FILL_AT + 512u)
#define BC8_PIECES		18u		// Bounty Bob: 16, and the patched one
#define BC8_END			(BC8_PIECE_AT + BC8_PIECES * 512u)
#define BC8_SEC_AT		0u
// The menu's line: the firmware writes it to the $D5xx window here when a
// cartridge is ready (0: none); the menu shows it before the start
#define BC8_LINE_AT		0xA0
// The bus timing is the engine's parameter (bigcart.c, bigcart_park): on a 400/800 the scan's sample point and
// the measured cycle. On an XL/XE, where pin S is PHI2 and nothing is scanned: the sample point this many core
// cycles (4 ns) after core 1 has PHI2's fall, the same place in the cycle as the user's 800's 53: the address
// and the MMU's S4/S5 are in (6502 address 140 ns after the fall at the latest, the sample 220 ns or later),
// PHI2 is still low (it rises 279 ns after its fall), and what core 1 does from there fits the cycle as on the
// 800 (Bounty Bob's copy: 72 cycles). The cycle there, if none was measured: 140 (NTSC 139.7, PAL 141.0)
#define BC8_XL_SAMPLE	53u
#define BC8_XL_PERIOD	140u

// The memory the views are made in and of: 32-bit addresses (the tests have their own)
#ifndef BC8_PEEK
#define BC8_PEEK(a)		(*(const volatile uint8_t *)(uintptr_t)(a))
#define BC8_POKE(a, v)	(*(volatile uint8_t *)(uintptr_t)(a) = (v))
#endif

typedef struct {
	const bigcart_type_t *t;
	uint32_t hdr;			// the file's header: 16 or 0
	bool b3;				// bank 3's RAM where the cartridge shows nothing
	bool patch;				// $9FFC (docs/DEVELOPMENT.md, "Compatibility patches"): a 400/800 only
	uint32_t ram;			// bank 3's 16K
	const uint16_t *sec;	// where each sector of the file is: its flash FS map entry (the 512-byte slot from base)
	uint32_t base;			// the XIP window's address of the flash FS's slot 0
	uint32_t *tab, tab_at;	// the views, and their address
	uint32_t *lut;			// the switch table
	uint32_t fill;			// 512 bytes for $FF
	uint32_t piece, piece_end;	// room for the pieces: 512 bytes each
} bc8_build_t;

// Where state st's view is, the table at tab_at: every type's views packed alike, and every switch takes a whole
// address made by this one rule (the switch table's words, Bounty Bob's 16 states', the power-on view)
// (out of line: a load's, never a bus loop's; inlined, Bounty Bob's 16 in bigcart_park were unrolled: 1.4K more)
static __attribute__((noinline, unused)) uint32_t bc8_view_at(const bigcart_type_t *t, uint32_t tab_at, uint32_t st) { return tab_at + bc_view(t, st) * BC8_VIEW_WORDS * 4u; }
static inline uint32_t bc8_flags(const bigcart_type_t *t, bool b3, uint32_t view)
{
	return (b3 || bc_shown(t, view, 0) ? 1u : 0) | (b3 || bc_shown(t, view, 1) ? 2u : 0);
}
static inline uint32_t bc8_img(const bc8_build_t *b, uint32_t o) { o += b->hdr; return b->base + ((uint32_t)b->sec[o >> 9] << 9) + (o & 511); }	// where the image's byte o is

// The 512 bytes of a row's word i, at w (first: the offset of the first) in RAM, in a new piece: from: as that word has
// them now; else as the view's 8K has them. False: no room
static inline bool bc8_piece(bc8_build_t *b, uint32_t *w, int32_t first, bool from, uint32_t view, uint32_t half)
{
	uint32_t p = b->piece, was = *w + BC8_LESS(half);
	if (p + 512 > b->piece_end)
		return false;
	for (int32_t j = 0; j < 512; j++) {
		int32_t a = first + j, s = a < 0 || a > 8191 ? BC_SRC_FILL : bc_src(b->t, view, half, (uint32_t)a);
		BC8_POKE(p + (uint32_t)j, from ? BC8_PEEK(was + (uint32_t)a) : s < 0 ? 0xFF : BC8_PEEK(bc8_img(b, (uint32_t)s)));
	}
	*w = p - (uint32_t)first - BC8_LESS(half);
	b->piece = p + 512;
	return true;
}

// The views and the switch table of a type. False: the pieces don't fit (no type does that)
static inline bool bc8_build(bc8_build_t *b)
{
	const bigcart_type_t *t = b->t;
	uint32_t piece0 = b->piece;
	for (uint32_t i = 0; i < 512; i++)
		BC8_POKE(b->fill + i, 0xFF);
	for (uint32_t view = 0; view < bc_views(t); view++) {
		uint32_t *v = b->tab + view * BC8_VIEW_WORDS;
		for (uint32_t i = 0; i < BC8_VIEW_WORDS; i++)
			v[i] = 0;
		v[BC8_FLAGS] = bc8_flags(t, b->b3, view);
		for (uint32_t half = 0; half < 2; half++) {
			uint32_t ram = b->b3 && !bc_shown(t, view, half) ? b->ram + half * 8192 - BC8_LESS(half) : 0;
			v[BC8_RAM(half)] = ram;
			for (uint32_t i = 0; i <= BC8_ROW_LAST; i++) {
				uint32_t *w = &v[BC8_ROW(half, i)];
				int32_t first = (int32_t)(i * 512) - (int32_t)b->hdr, a0 = first < 0 ? 0 : first, a1 = first + 511 > 8191 ? 8191 : first + 511;
				int32_t s0 = a0 > 8191 ? BC_SRC_FILL : bc_src(t, view, half, (uint32_t)a0), s1 = a0 > 8191 ? BC_SRC_FILL : bc_src(t, view, half, (uint32_t)a1);
				if (ram)
					*w = ram;
				else if (s0 < 0 && s1 < 0)
					*w = b->fill - (uint32_t)first - BC8_LESS(half);
				else if (s0 >= 0 && s1 - s0 == a1 - a0)
					*w = bc8_img(b, (uint32_t)s0) - (uint32_t)a0 - BC8_LESS(half);
				else if (!bc8_piece(b, w, first, false, view, half))
					return false;
			}
		}
	}
	// $9FFC of the view at power-on, if it is the cartridge's and 0: $FF, in a piece in RAM. Not for an image at
	// $8000 only (BC_LLO): its 0 there is the right slot cartridge's own, how the OS finds it
	if (b->patch && t->layout != BC_LLO && bc_shown(t, bc_view(t, bc_start(t)), 0)) {
		uint32_t i = (0x1FFC + b->hdr) >> 9, *w = b->tab + bc_view(t, bc_start(t)) * BC8_VIEW_WORDS + BC8_ROW(0, i);
		int32_t first = (int32_t)(i * 512) - (int32_t)b->hdr;
		uint32_t at = *w + BC8_LESS(0) + (uint32_t)first;
		if (!BC8_PEEK(at + 0x1FFC - (uint32_t)first)) {
			if ((at < piece0 || at >= b->piece) && !bc8_piece(b, w, first, true, 0, 0))
				return false;
			BC8_POKE(*w + BC8_LESS(0) + 0x1FFC, 0xFF);
			if (t->layout == BC_LBB)		// (the byte is $9000's 4K bank 0's: the same in the views of every $8000 bank with it)
				for (uint32_t v = 1; v < 4; v++)
					b->tab[v * BC8_VIEW_WORDS + BC8_ROW(0, i)] = *w;
		}
	}
	for (uint32_t v = 0; v < 256; v++) {
		int32_t st = t->trig == BC_T_NONE || t->trig == BC_T_S4 || (t->trig == BC_T_COUNT && v > t->map_mask) ? -1 : bc_rule(t, v);
		b->lut[v] = st < 0 ? 0 : bc8_view_at(t, b->tab_at, (uint32_t)st);
	}
	return true;
}

// The view at power-on, ready before the start (the user, v0.2.17: "the whole 8 to 16kb should be preloaded before
// cartridge launch"): its 8K or 16K copied into the buffer, and core 1's own view (live, at live_at) made of it
// with every word of a ROM's row naming the buffer: the read loop serves it from RAM from its first cycle, as
// core 1's fill would leave it (the buffer's first 8K: $A000-$BFFF's row; the second: $8000-$9FFF's). A RAM's row
// stays the RAM's
static inline void bc8_preload(const bc8_build_t *b, uint32_t *live, uint32_t buf)
{
	const bigcart_type_t *t = b->t;
	const uint32_t *view = b->tab + bc_view(t, bc_start(t)) * BC8_VIEW_WORDS;
	for (uint32_t i = 0; i < BC8_VIEW_WORDS; i++)
		live[i] = view[i];
	for (uint32_t half = 0; half < 2; half++) {
		uint32_t at = buf + (half ? 0 : 8192);
		if (live[BC8_RAM(half)])
			continue;
		for (uint32_t a = 0; a < 8192; a++)
			BC8_POKE(at + a, BC8_PEEK(live[BC8_ROW(half, (a + b->hdr) >> 9)] + BC8_LESS(half) + a));
		for (uint32_t i = 0; i <= BC8_ROW_LAST; i++)
			live[BC8_ROW(half, i)] = at - BC8_LESS(half);
	}
}

// Where a view's byte is read: the engines' lookup (half: 0: $8000-$9FFF)
static inline uint32_t bc8_addr(const uint32_t *view, uint32_t hdr, uint32_t half, uint32_t o)
{
	return view[BC8_ROW(half, (o + hdr) >> 9)] + BC8_LESS(half) + o;
}

// ---- the Pico side (bigcart.c) ----
#define BIGCART_FLASH_DIV	2	// the flash clock divider while a big cart runs: clk_sys 214.3 MHz / 2 = 107.1 MHz (the feed's check too; its run is at the menu's 62.5)
#define BIGCART_CLK_DIV1	7	// ... and clk_sys then: the 1500 MHz VCO / 7 (bc_clk); the feed and everything else: / CART_CLK_DIV1
#define BC_CYC(c)	((c) * CART_CLK_DIV1 / BIGCART_CLK_DIV1)	// cycles of 250 MHz in the cartridges' own
// Times the whole image is read at that setup before a launch: ~0.25 s each for 1 MB, so 2 s for 2 MB's four;
// the command's watchdog is 4 s and the menu waits. An image over 2 MB (Flash MegaCart 4 MB) is read once: ~1 s,
// 4 M byte reads, as many as a 1 MB image gets
#define BIGCART_PREFLIGHT_PASSES	4
#define BIGCART_PREFLIGHT_PASSES_BIG	1
// THE READ LOOP'S SAMPLE (bc800.S, bc_read): so many of those cycles after the poll that sees pin S low. Its byte is on D0-D7 62 later at
// the latest (64 with the poll). A 400/800: 173 ns, and RASTIME falls 10 ns after PHI2: the 6502's address is in 180 ns after PHI2's fall
// by its specification; the byte some 490 ns after it, where the user's 800 still takes it (its scan's late edge). An XL/XE: 149 ns: a
// 6502C's 140, the 800XL's scan clean from 100 on
#define BC_AT_RAS			37u
#define BC_AT_XL			32u
// CORE 1'S SAMPLE of the cycle: so many later than \at, on its own clock, which starts 3-12 cycles after the fall: 7 or more behind core
// 0's sample. Its steps must be done 24 cycles before a cycle of 120 ends (v0.2.x's scan point, 45-56 of these cycles, left some of them
// past the fall, and each late one made the next late: bank writes in cycles on end were lost, in the simulation at 214 MHz)
#define BC_AT1				2u
#define BIGCART_RAS_END		8	// a $D5xx access is looked for until this many cycles before the bus cycle's end
#define BIGCART_RX_DELAY	2	// ... and the SSI's RX sample delay then (boot2's is 1; phase 0 at 125 MHz on this board: 1 and 2 clean, D0-D7 switching too; 2 by fm_pick_delay's rule)

// The flash at another clock divider and RX sample delay, and back (RAM code,
// bigcart.c: resident, memmap_custom.ld; USB's 'F' and 'T' use them too)
#define BC_SYNC_WORDS	16
typedef struct {					// what the RAM code needs to get back to the normal setup
	uint32_t div0, dly0;			// the normal flash clock divider and RX sample delay
	const volatile uint32_t *sync;	// BC_SYNC_WORDS words in the uncached XIP window ...
	uint32_t ref[BC_SYNC_WORDS];	// ... as they read at the normal setup
	uint32_t boot2[64];				// boot2, to run from RAM
	void (*connect)(void), (*exit_xip)(void), (*flush)(void);	// boot ROM
	uint32_t resync;				// times the flash had to be set up again
} bc_env_t;
void bc_env_init(bc_env_t *e);			// (flash code, at the normal setup)
void bc_ssi(uint32_t div, uint32_t dly);	// the SSI's divider and delay; nothing may read flash but RAM code until bc_leave
void bc_leave(bc_env_t *e);				// the normal setup again; the flash set up again if it no longer reads (e->resync)

#ifdef FF_DEFINED	// (ff.h)
// The open file fil of type t made ready in cart_ram (hdr: its header's bytes; b3: a 400/800, with bank 3's
// RAM, ram). False: errorBuf says why
bool bigcart_first(FIL *fil, uint8_t *c, int n);	// the types c of a file without a header: the one whose start block it has first
bool bigcart_load(FIL *fil, const bigcart_type_t *t, uint32_t hdr, bool b3, uint8_t *ram);
// An XEX made ready for the loader's feed, from flash (the RAM design's step 3, v0.3.14): its sector list (as a
// cartridge's: 2 bytes a sector, over the buffer) and the preflight; up to 4 MB. False: errorBuf says why
bool bigcart_feed(FIL *fil);
int game_magic(FIL *f);		// session.c: a NES, Game Boy or Master System game by its header: its CV_* + 1, or 0 (load_file, game_open)
#endif
// THE FEED (an XEX's, or a CAS's boot file's): page n, what the loader reads at $D500-$D5FF after writing n to
// $D500 (low) and $D501 (high), is xex_base + (xex_list[n >> 1] << 9) + ((n & 1) << 8): an XEX's in flash, through
// the CACHED window, every byte the 6502 reads a cache hit (core 1 reads the next page ahead: bc800.S, xex_ahead);
// a CAS's boot file in RAM (bigcart_feed_ram: its own list, k = k). The feed's loops (atari_cart.c) take them
extern const uint16_t *xex_list;
extern const uint8_t *xex_base;
#define XEX_CAS_LIST	32768u	// a CAS's boot file (32K at most: 256 records of 128) at cart_ram's start, its list here
void bigcart_feed_ram(uint32_t size);			// a CAS's boot file, size bytes at cart_ram's start, for the feed
void bigcart_feed_run(bool bank3);				// ACTIVATE: the feed (with bank 3's RAM on a 400/800); never returns
void bigcart_run(void);							// starts the cart bigcart_load made ready; never returns
void bigcart_park(void);						// core 1 started and waiting, so that ACTIVATE starts nothing (bigcart.c)
void bigcart_unpark(void);						// ... and stopped again
void bigcart_forget(void);						// cart_ram is used for something else: nothing is ready

#endif
