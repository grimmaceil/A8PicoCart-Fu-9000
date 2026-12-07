/**
 * Cartridges served from flash a byte at a time.
 * docs/superpowers/specs/2026-11-29-bigcart1-design.md; docs/400-800-PORT.md,
 * "Carts over 128K".
 *
 * This header is the part that needs no Pico (tests/test_bigcart.c): every
 * cartridge type's description (what it shows, what switches it), from which
 * the 400/800's one engine is fed: the views and the switch table
 * (bc8_build); and for the XL/XE's engines (the types over 128K) the bank
 * arithmetic, the table with one entry per 512-byte file sector and which
 * sectors are kept in RAM; the preflight's sums. bigcart.c has the Pico side.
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

#define BIGCART_SECTOR			512u
#define BIGCART_CAR_HEADER		16u
#define BIGCART_MAX_IMAGE		(2048u * 1024u)
// file sectors of the largest image with its CAR header: 4097
#define BIGCART_MAX_SECTORS		((BIGCART_MAX_IMAGE + BIGCART_CAR_HEADER + BIGCART_SECTOR - 1) / BIGCART_SECTOR)

// cart_ram while a big cart is loaded: the table, then the hot sectors.
// Images up to 1 MB: a table of 2049 entries, 239 hot sectors (as it was
// when 1 MB was the largest: the Atarimax's and the MegaCart 256K's layout
// is unchanged). Over 1 MB: 4097 entries, 223 hot sectors
#define BIGCART_RAM				(128u * 1024u)
#define BIGCART_TAB_BYTES		(((1024u * 1024u + BIGCART_CAR_HEADER + BIGCART_SECTOR - 1) / BIGCART_SECTOR) * 4u)
#define BIGCART_HOT_AT			((BIGCART_TAB_BYTES + BIGCART_SECTOR - 1) & ~(BIGCART_SECTOR - 1))
#define BIGCART_HOT_SECTORS		((BIGCART_RAM - BIGCART_HOT_AT) / BIGCART_SECTOR)	// 239
#define BIGCART_HOT_AT_2M		((BIGCART_MAX_SECTORS * 4u + BIGCART_SECTOR - 1) & ~(BIGCART_SECTOR - 1))
#define BIGCART_HOT_SECTORS_2M	((BIGCART_RAM - BIGCART_HOT_AT_2M) / BIGCART_SECTOR)	// 223

// The menu's messages (30 characters at most: display_error_msg_from_cart)
#define BIGCART_MSG_SLOT		"Big carts: right slot empty"
#define BIGCART_MSG_CHECK		"Big cart: flash check failed"
#define BIGCART_MSG_LAYOUT		"Big cart: file not in flash"
#define BIGCART_MSG_NO_ENGINE	"Big cart OK: no engine yet"

enum {				// the XL/XE's engine for a type (bigcart.c)
	BIGCART_S5,		// 8K banks at $A000-$BFFF, switched by an access to $D5xx (Atarimax)
	BIGCART_S4S5,	// 16K banks at $8000-$BFFF, switched by a byte written to $D5xx (MegaCart 256K: its own engine)
	BIGCART_16K_DATA,	// the same, the bank's bits from the type (MegaCart 512K, 1 MB, 2 MB)
	BIGCART_16K_ADDR,	// 16K banks at $8000-$BFFF, switched by an access to $D5xx (MegaMax 2 MB)
	BIGCART_NONE,	// none: on an XL/XE the type is loaded whole and runs on upstream's loop (if it has one)
};

// ---- a type's description: what it shows at $8000-$BFFF and what switches it. One engine reads it
// (the 400/800's, bc800.S, through the views bc8_build makes of it); nothing in it is a machine's ----
enum {				// the layout: what a bank is at $8000-$9FFF ("lo") and $A000-$BFFF ("hi")
	BC_L8,			// hi: an 8K bank
	BC_L16,			// lo and hi: a 16K bank
	BC_LXEGS,		// lo: an 8K bank; hi: the image's last 8K, always
	BC_LOSS,		// hi: a 4K bank at $A000, the 4K bank `fixed` at $B000
	BC_LBB,			// Bounty Bob: lo: a 4K bank of the image's first four at $8000, one of the next four at $9000; hi: its last 8K
	BC_L4,			// hi: $FF, and the 4K image at $B000
	BC_L2,			// hi: $FF, and the 2K image at $B800
	BC_LM4,			// hi: the 4K image twice
};
enum {				// the trigger: what switches
	BC_T_NONE,		// nothing
	BC_T_ADDR,		// any access to $D5xx whose A0-A7 & amask = aval: v = A0-A7
	BC_T_DATA,		// a write to such a $D5xx: v = the byte written
	BC_T_COUNT,		// any access to $D5xx: v = the accesses so far, modulo map_mask + 1 (Microcalc)
	BC_T_S4,		// Bounty Bob: an access to $8FF6-$8FF9 or $9FF6-$9FF9: that 4K's bank = A0-A3 - 6
};
#define BC_OFF		0xFF	// in a map: the cart off
#define BC_KEEP		0xFE	// ... nothing changes
// A state: the bank in bits 0-7 (Bounty Bob: $8000's 4K in bits 0-1, $9000's in 2-3), and
#define BC_ST_LO_OFF	0x100	// $8000-$9FFF not shown
#define BC_ST_HI_OFF	0x200	// $A000-$BFFF not shown

typedef struct {
	uint8_t car_type;		// the CAR header's type
	uint8_t family;			// the XL/XE's engine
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
	uint8_t map_mask;
	const uint8_t *map;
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
// Atarimax 1 MB starts in bank $7F, the new one in bank 0.
#define BC_K8(n)	8192, (n) * 1024u, BC_L8
#define BC_K16(n)	16384, (n) * 1024u, BC_L16
#define BC_XEGS(n)	8192, (n) * 1024u, BC_LXEGS, BC_T_DATA
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"	// (what a type doesn't name is 0)
static const bigcart_type_t bigcart_types[] = {
//	 CAR  XL/XE's engine    start mask  bank, size, layout  trigger    amask aval inv   off_lo off_hi
	{  1, BIGCART_NONE,     0, 0x00, BC_K8(8),    BC_T_NONE },													// Standard 8K
	{  2, BIGCART_NONE,     0, 0x00, BC_K16(16),  BC_T_NONE },													// Standard 16K
	{  3, BIGCART_NONE,     0, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 3, .map_mask = 15, .map = bc_map_oss034 },	// OSS 034M
	{ 45, BIGCART_NONE,     0, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 3, .map_mask = 15, .map = bc_map_oss043 },	// OSS 043M
	{ 15, BIGCART_NONE,     1, 0x03, 4096, 16384, BC_LOSS, BC_T_ADDR, .fixed = 0, .map_mask = 9, .map = bc_map_ossb },		// OSS type B
	{ 44, BIGCART_NONE,     1, 0x01, 4096, 8192,  BC_LOSS, BC_T_ADDR, .fixed = 0, .map_mask = 9, .map = bc_map_oss8 },		// OSS 8K
	{  8, BIGCART_NONE,     0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0x00, 0x00, 0x08, 0x08 },					// Williams 64K
	{ 22, BIGCART_NONE,     0, 0x03, BC_K8(32),   BC_T_ADDR, 0xF0, 0x00, 0x00, 0x08, 0x08 },					// Williams 32K
	{  9, BIGCART_NONE,     0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0x70, 0x07, 0x08, 0x08 },					// Express 64K
	{ 10, BIGCART_NONE,     0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0xD0, 0x07, 0x08, 0x08 },					// Diamond 64K
	{ 11, BIGCART_NONE,     0, 0x07, BC_K8(64),   BC_T_ADDR, 0xF0, 0xE0, 0x07, 0x08, 0x08 },					// SpartaDOS X 64K
	{ 43, BIGCART_NONE,     0, 0x0F, BC_K8(128),  BC_T_ADDR, 0xE0, 0xE0, .map_mask = 31, .map = bc_map_sdx128 },	// SpartaDOS X 128K
	{ 12, BIGCART_NONE,     0, 0x03, BC_XEGS(32) },																// XEGS 32K
	{ 13, BIGCART_NONE,     0, 0x07, BC_XEGS(64) },
	{ 14, BIGCART_NONE,     0, 0x0F, BC_XEGS(128) },
	{ 23, BIGCART_NONE,     0, 0x1F, BC_XEGS(256) },
	{ 24, BIGCART_NONE,     0, 0x3F, BC_XEGS(512) },
	{ 25, BIGCART_NONE,     0, 0x7F, BC_XEGS(1024) },
	{ 33, BIGCART_NONE,     0, 0x03, BC_XEGS(32),   0, 0, 0, 0x80, 0x80 },										// Switchable XEGS 32K: D7: off
	{ 34, BIGCART_NONE,     0, 0x07, BC_XEGS(64),   0, 0, 0, 0x80, 0x80 },
	{ 35, BIGCART_NONE,     0, 0x0F, BC_XEGS(128),  0, 0, 0, 0x80, 0x80 },
	{ 36, BIGCART_NONE,     0, 0x1F, BC_XEGS(256),  0, 0, 0, 0x80, 0x80 },
	{ 37, BIGCART_NONE,     0, 0x3F, BC_XEGS(512),  0, 0, 0, 0x80, 0x80 },
	{ 38, BIGCART_NONE,     0, 0x7F, BC_XEGS(1024), 0, 0, 0, 0x80, 0x80 },
	{ 17, BIGCART_NONE,     0, 0x0F, BC_K8(128),  BC_T_DATA, 0, 0, 0, 0x80, 0x80 },								// Atrax 128K
	{ 18, BIGCART_NONE,     0, 0x0F, 4096, 40960, BC_LBB, BC_T_S4 },											// Bounty Bob 40K
	{ 26, BIGCART_NONE,     0, 0x00, BC_K16(16),  BC_T_DATA, 0, 0, 0, 0x80, 0x80 },								// MegaCart 16K
	{ 27, BIGCART_NONE,     0, 0x01, BC_K16(32),  BC_T_DATA, 0, 0, 0, 0x80, 0x80 },
	{ 28, BIGCART_NONE,     0, 0x03, BC_K16(64),  BC_T_DATA, 0, 0, 0, 0x80, 0x80 },
	{ 29, BIGCART_NONE,     0, 0x07, BC_K16(128), BC_T_DATA, 0, 0, 0, 0x80, 0x80 },
	{ 30, BIGCART_S4S5,     0, 0x0F, BC_K16(256), BC_T_DATA, 0, 0, 0, 0x80, 0x80 },								// MegaCart 256K
	{ 31, BIGCART_16K_DATA, 0, 0x1F, BC_K16(512), BC_T_DATA, 0, 0, 0, 0x80, 0x80 },
	{ 32, BIGCART_16K_DATA, 0, 0x3F, BC_K16(1024), BC_T_DATA, 0, 0, 0, 0x80, 0x80 },
	{ 64, BIGCART_16K_DATA, 0, 0x7F, BC_K16(2048), BC_T_DATA, 0, 0, 0, 0x80, 0x80 },							// MegaCart 2 MB
	{ 61, BIGCART_16K_ADDR, 0, 0x7F, BC_K16(2048), BC_T_ADDR, 0, 0, 0, 0x80, 0x80 },							// MegaMax 2 MB
	{ 39, BIGCART_NONE,     0, 0x00, BC_K8(8),    BC_T_ADDR, .map = bc_map_off },								// Phoenix 8K
	{ 40, BIGCART_NONE,     0, 0x00, BC_K16(16),  BC_T_ADDR, .map = bc_map_off },								// Blizzard 16K
	{ 46, BIGCART_NONE,     0, 0x00, 4096, 4096,  BC_LM4, BC_T_ADDR, .map = bc_map_off },						// Blizzard 4K
	{ 41, BIGCART_NONE,     0, 0x0F, BC_K8(128),  BC_T_ADDR, 0xE0, 0x00, 0x00, 0x10, 0x10 },					// Atarimax 128K
	{ 42, BIGCART_S5,    0x7F, 0x7F, BC_K8(1024), BC_T_ADDR, 0, 0, 0, 0x80, 0x80 },								// Atarimax 1 MB Flash (old)
	{ 75, BIGCART_S5,       0, 0x7F, BC_K8(1024), BC_T_ADDR, 0, 0, 0, 0x80, 0x80 },								// Atarimax 1 MB Flash (new)
	{ 50, BIGCART_NONE,     0, 0x07, BC_K8(64),   BC_T_ADDR, 0, 0, 0, 0x10, 0x10 },								// Turbosoft 64K
	{ 51, BIGCART_NONE,     0, 0x0F, BC_K8(128),  BC_T_ADDR, 0, 0, 0, 0x10, 0x10 },
	{ 52, BIGCART_NONE,     0, 0x03, BC_K8(32),   BC_T_COUNT, .map_mask = 4, .map = bc_map_mcalc },				// Microcalc 32K
	{ 54, BIGCART_NONE,     0, 0x07, BC_K16(128), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1 },	// SIC 128K: D5: lo on, D6: hi off
	{ 55, BIGCART_NONE,     0, 0x0F, BC_K16(256), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1 },
	{ 56, BIGCART_NONE,     0, 0x1F, BC_K16(512), BC_T_DATA, 0xE0, 0x00, 0x20, 0x20, 0x40, .start_off = 1 },
	{ 57, BIGCART_NONE,     0, 0x00, 2048, 2048,  BC_L2, BC_T_NONE },											// 2K
	{ 58, BIGCART_NONE,     0, 0x00, 4096, 4096,  BC_L4, BC_T_NONE },											// 4K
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

// A file without a header, by its size: the CAR type it is served as (0: none)
static inline int bigcart_raw_type(uint32_t size)
{
	return size == 8192 ? 1 : size == 16384 ? 2 : size == 32768 ? 12 : size == 65536 ? 13 : size == 131072 ? 14 : 0;
}

static inline uint32_t bc_start(const bigcart_type_t *t) { return t->start_bank | (uint32_t)t->start_off << 8; }
static inline bool bc_lo(const bigcart_type_t *t) { return t->layout == BC_L16 || t->layout == BC_LXEGS || t->layout == BC_LBB; }	// it shows $8000-$9FFF
static inline bool bc_halves(const bigcart_type_t *t) { return t->off_lo != t->off_hi; }	// each 8K is switched off by itself

// What an access does (v: the trigger's; BC_T_ADDR: only if its address counts): the new state, or -1: nothing
static inline int32_t bc_rule(const bigcart_type_t *t, uint32_t v)
{
	if (t->trig == BC_T_ADDR && (v & t->amask) != t->aval)
		return -1;
	if (t->map) {
		uint32_t m = t->map[t->trig == BC_T_COUNT ? v : v & t->map_mask];
		return m == BC_KEEP ? -1 : m == BC_OFF ? (int32_t)(BC_ST_LO_OFF | BC_ST_HI_OFF) : (int32_t)m;
	}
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
	if (!half && !bc_lo(t))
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
	default:		return (int32_t)(bank * 8192 + a);
	}
}

// The file offset of a bank's first byte: what the engine adds A0-A12 to
// (and, for the MegaCart's second 8K at $A000, 8192 more)
static inline uint32_t bigcart_base(const bigcart_type_t *t, uint32_t header, uint32_t bank)
{
	return (bank & t->bank_mask) * t->bank_size + header;
}

// What an access to $D5xx does. Atarimax and MegaMax: any access, by its
// address (A7 set: the cart goes off). MegaCart: a write only, by its data
// (D7 set: off). False: nothing changes. *on = the cart is mapped, *bank = its bank
// (kept as it was while off: the bank bits of the byte that switched it off
// don't matter, the next byte that switches it on has its own).
static inline bool bigcart_cctl(const bigcart_type_t *t, uint32_t addr, bool write, uint32_t data, bool *on, uint32_t *bank)
{
	uint32_t v;
	if (t->family == BIGCART_S5 || t->family == BIGCART_16K_ADDR)
		v = addr & 0xFF;
	else if (write)
		v = data & 0xFF;
	else
		return false;
	if (v & 0x80)
		*on = false;
	else {
		*on = true;
		*bank = v & t->bank_mask;
	}
	return true;
}

// Where the hot sectors start in cart_ram for this type, and how many fit
static inline uint32_t bigcart_hot_at(const bigcart_type_t *t)
{
	return t->size > 1024u * 1024u ? BIGCART_HOT_AT_2M : BIGCART_HOT_AT;
}

static inline uint32_t bigcart_hot_room(const bigcart_type_t *t)
{
	return t->size > 1024u * 1024u ? BIGCART_HOT_SECTORS_2M : BIGCART_HOT_SECTORS;
}

static inline uint32_t bigcart_sectors(const bigcart_type_t *t, uint32_t header)
{
	return (t->size + header + BIGCART_SECTOR - 1) / BIGCART_SECTOR;
}

// The table: for file sector s, where its 512 bytes can be read (a pointer
// into the uncached XIP window, or into the hot sectors in RAM) less
// s * 512, so that the byte at file offset q is at tab[q >> 9] + q
static inline uint32_t bigcart_tab_entry(uint32_t where, uint32_t s)
{
	return where - s * BIGCART_SECTOR;
}

static inline uint32_t bigcart_addr(const uint32_t *tab, uint32_t q)
{
	return tab[q / BIGCART_SECTOR] + q;
}

// The hot sectors, in order of choice: the start bank's, then the image's
// from its first sector up. The k-th one's file sector, or -1 after the
// last. (A bank's last sector is the next bank's first when there is a
// header: each sector comes once.)
static inline int32_t bigcart_hot_sector(const bigcart_type_t *t, uint32_t header, uint32_t k)
{
	uint32_t n = bigcart_sectors(t, header);
	uint32_t a = bigcart_base(t, header, t->start_bank) / BIGCART_SECTOR;
	uint32_t b = (bigcart_base(t, header, t->start_bank) + t->bank_size - 1) / BIGCART_SECTOR;
	uint32_t len = b - a + 1, s;
	if (k < len)
		return (int32_t)(a + k);
	k -= len;
	s = k < a ? k : k + len;
	return s < n ? (int32_t)s : -1;
}

// ... and the other way: which of `room` hot slots file sector s has, or -1
// if it is read from flash
static inline int32_t bigcart_hot_slot(const bigcart_type_t *t, uint32_t header, uint32_t room, uint32_t s)
{
	uint32_t a = bigcart_base(t, header, t->start_bank) / BIGCART_SECTOR;
	uint32_t b = (bigcart_base(t, header, t->start_bank) + t->bank_size - 1) / BIGCART_SECTOR;
	uint32_t len = b - a + 1, slot;
	if (s >= bigcart_sectors(t, header))
		return -1;
	if (s >= a && s <= b)
		slot = s - a;
	else
		slot = len + (s < a ? s : s - len);
	return slot < room ? (int32_t)slot : -1;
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

// The XL/XE engines' counters (bigcart.c), kept in RAM that start-up leaves
// alone so the menu can show them after the cart's button. Each stops at its
// top. (The 400/800 engines count nothing.)
#define BIGCART_STATS_MAGIC		0x42435331u		// "1SCB"
typedef struct {
	uint32_t magic;
	uint32_t car_type;
	uint32_t stale;		// bytes read and dropped: the address or a select changed during the read
	uint32_t retry;		// bytes driven after their read was started again (its first sample wasn't settled): each came up to ~90ns later
	uint32_t late;		// bytes driven with PHI2 high that found it low 5 cycles later: on the bus ~20ns or less before PHI2 fell
	uint32_t tight;		// ... at one of the two polls after that: ~55 or ~90ns or less
	uint32_t switches;	// $D5xx accesses that set the bank or switched the cart off
	uint32_t missed;	// bytes that came after PHI2 had fallen (high before the load, low after it): the 6502 got something else
} bigcart_stats_t;

// The counters as the menu's row 6 shows them (40 characters at most):
// "Big42 m0 s0 l0 t3 r12 b5021": missed, stale, late, tight, retries, $D5xx
// accesses. Returns the length; nothing if the magic is wrong
static inline size_t bigcart_stats_text(const bigcart_stats_t *st, char *out, size_t size)
{
	static const char tag[] = "msltrb";
	uint32_t v[6];
	size_t n = 0;
	if (st->magic != BIGCART_STATS_MAGIC || size < 41)
		return 0;
	v[0] = st->missed; v[1] = st->stale; v[2] = st->late; v[3] = st->tight; v[4] = st->retry; v[5] = st->switches;
	out[n++] = 'B'; out[n++] = 'i'; out[n++] = 'g';
	out[n++] = (char)('0' + st->car_type / 10 % 10); out[n++] = (char)('0' + st->car_type % 10);
	for (int i = 0; i < 6; i++) {
		char d[10];
		int k = 0;
		uint32_t x = v[i] > 99999u ? 99999u : v[i];	// five digits each: 5 + 6 * 7 = 47 at most, so cut below
		do { d[k++] = (char)('0' + x % 10); x /= 10; } while (x);
		if (n + 2 + (size_t)k > 40)
			break;
		out[n++] = ' '; out[n++] = tag[i];
		while (k) out[n++] = d[--k];
	}
	out[n] = 0;
	return n;
}

// ---- the 400/800 (bc800.S): every cartridge, every byte from flash, through views in cart order ----
// A view: what one state shows: a row for $A000-$BFFF, or two (BC8 "two": the type shows $8000-$9FFF, or bank 3's
// RAM is there): $8000-$9FFF's, then $A000-$BFFF's. A row: 32 words. Word i, 0-16: where the 512 bytes that have
// the 8K's offsets i * 512 - hdr on are, less that offset: the byte at offset o is row[(o + hdr) >> 9] + o. (hdr:
// the file's header, 16 for a CAR, 0 without: a CAR's 8K starts 16 bytes into its first file sector and ends 16
// bytes into a 17th.) The 512 bytes are a file sector in flash, the block of $FF, a piece put together in RAM (two
// 4K banks meet inside it, or a byte of it is patched), or the RAM itself.
#define BC8_ROW_WORDS	32u
// A row's word 17: 0: its 8K is a ROM. Not 0: RAM (bank 3), it and the row's 17 words = the RAM's address: the
// read loop reads it through the same lookup, and stores the 6502's writes there
#define BC8_ROW_RAM		17u
// A view's word 18: bit 0: $8000-$9FFF is the cart's (its ROM or its RAM: S4 counts, RD4 high), bit 1: $A000-$BFFF
#define BC8_ROW_FLAGS	18u
#define BC8_VIEWS_MAX	129u	// 128 banks and "off"

// A big cart on a 400/800 is checked and runs at the cart's one clock
// (atari_cart.h: 250 MHz at 1.10 V) with the Boya flash at clk_sys / 2 =
// 125 MHz (BIGCART_FLASH_DIV); the menu's is clk_sys / 4
#define BC8_MSG_RUN		"   Cartridge: 250 MHz, flash 125 MHz    "	// the menu's line before the start (40 characters)
#define BC8_BUF_BYTES	16384u	// the buffer for the bank in sight
#define BC8_LIVE_WORDS	64u		// core 1's own view
// cart_ram while a cartridge is ready or runs on a 400/800: the buffer, core 1's view, the switch table (what a
// $D5xx access's v makes the shared pointer: a view, or 0: nothing), the views, the flash setup's work area, the
// $FF block, the pieces; and until the start, where the file's sectors are
#define BC8_LUT_AT		(BC8_BUF_BYTES + BC8_LIVE_WORDS * 4u)
#define BC8_TAB_AT		(BC8_LUT_AT + 256u * 4u)
#define BC8_TAB_BYTES	(BC8_VIEWS_MAX * 2u * BC8_ROW_WORDS * 4u)
#define BC8_ENV_AT		(BC8_TAB_AT + BC8_TAB_BYTES)
#define BC8_FILL_AT		(BC8_ENV_AT + 512u)
#define BC8_PIECE_AT	(BC8_FILL_AT + 512u)
#define BC8_PIECES		18u		// Bounty Bob: 16, and the patched one
#define BC8_SEC_AT		(BC8_PIECE_AT + BC8_PIECES * 512u)
#define BC8_END			(BC8_SEC_AT + BIGCART_MAX_SECTORS * 4u)
// The menu's line: the firmware writes it to the $D5xx window here when a
// cartridge is ready on a 400/800 (0: none); the menu shows it before the start
#define BC8_LINE_AT		0xA0

// The memory the views are made in and of: 32-bit addresses (the tests have their own)
#ifndef BC8_PEEK
#define BC8_PEEK(a)		(*(const volatile uint8_t *)(uintptr_t)(a))
#define BC8_POKE(a, v)	(*(volatile uint8_t *)(uintptr_t)(a) = (v))
#endif

typedef struct {
	const bigcart_type_t *t;
	uint32_t hdr;			// the file's header: 16 or 0
	bool b3;				// bank 3's RAM where the cartridge shows nothing
	bool patch;				// $9FFC (docs/DEVELOPMENT.md, "Compatibility patches")
	uint32_t ram;			// bank 3's 16K
	const uint32_t *sec;	// where each sector of the file is
	uint32_t *tab, tab_at;	// the views, and their address
	uint32_t *lut;			// the switch table
	uint32_t fill;			// 512 bytes for $FF
	uint32_t piece, piece_end;	// room for the pieces: 512 bytes each
} bc8_build_t;

static inline bool bc8_two(const bigcart_type_t *t, bool b3) { return b3 || bc_lo(t); }
static inline uint32_t bc8_view_words(const bigcart_type_t *t, bool b3) { return bc8_two(t, b3) ? 2 * BC8_ROW_WORDS : BC8_ROW_WORDS; }
static inline uint32_t bc8_flags(const bigcart_type_t *t, bool b3, uint32_t view)
{
	return (bc8_two(t, b3) && (b3 || bc_shown(t, view, 0)) ? 1u : 0) | (b3 || bc_shown(t, view, 1) ? 2u : 0);
}
static inline uint32_t bc8_img(const bc8_build_t *b, uint32_t o) { o += b->hdr; return b->sec[o >> 9] + (o & 511); }	// where the image's byte o is

// The 512 bytes of row's word i (first: the offset of the first) in RAM, in a new piece: from: as that word has
// them now; else as the view's 8K has them. False: no room
static inline bool bc8_piece(bc8_build_t *b, uint32_t *row, uint32_t i, int32_t first, bool from, uint32_t view, uint32_t half)
{
	uint32_t p = b->piece, was = row[i];
	if (p + 512 > b->piece_end)
		return false;
	for (int32_t j = 0; j < 512; j++) {
		int32_t a = first + j, s = a < 0 || a > 8191 ? BC_SRC_FILL : bc_src(b->t, view, half, (uint32_t)a);
		BC8_POKE(p + (uint32_t)j, from ? BC8_PEEK(was + (uint32_t)a) : s < 0 ? 0xFF : BC8_PEEK(bc8_img(b, (uint32_t)s)));
	}
	row[i] = p - (uint32_t)first;
	b->piece = p + 512;
	return true;
}

// The views and the switch table of a type. False: the pieces don't fit (no type does that)
static inline bool bc8_build(bc8_build_t *b)
{
	const bigcart_type_t *t = b->t;
	uint32_t two = bc8_two(t, b->b3), vw = bc8_view_words(t, b->b3), piece0 = b->piece;
	for (uint32_t i = 0; i < 512; i++)
		BC8_POKE(b->fill + i, 0xFF);
	for (uint32_t view = 0; view < bc_views(t); view++)
		for (uint32_t r = 0; r <= two; r++) {
			uint32_t *row = b->tab + view * vw + r * BC8_ROW_WORDS, half = two ? r : 1;
			bool ram = b->b3 && !bc_shown(t, view, half);
			for (uint32_t i = 0; i < BC8_ROW_WORDS; i++)
				row[i] = 0;
			for (uint32_t i = 0; i <= 16; i++) {
				int32_t first = (int32_t)(i * 512) - (int32_t)b->hdr, a0 = first < 0 ? 0 : first, a1 = first + 511 > 8191 ? 8191 : first + 511;
				int32_t s0 = a0 > 8191 ? BC_SRC_FILL : bc_src(t, view, half, (uint32_t)a0), s1 = a0 > 8191 ? BC_SRC_FILL : bc_src(t, view, half, (uint32_t)a1);
				if (ram)
					row[i] = b->ram + half * 8192;
				else if (s0 < 0 && s1 < 0)
					row[i] = b->fill - (uint32_t)first;
				else if (s0 >= 0 && s1 - s0 == a1 - a0)
					row[i] = bc8_img(b, (uint32_t)s0) - (uint32_t)a0;
				else if (!bc8_piece(b, row, i, first, false, view, half))
					return false;
			}
			if (ram)
				row[BC8_ROW_RAM] = b->ram + half * 8192;
			if (!r)
				row[BC8_ROW_FLAGS] = bc8_flags(t, b->b3, view);
		}
	// $9FFC of the view at power-on, if it is the cartridge's and 0: $FF, in a piece in RAM
	if (b->patch && bc_shown(t, bc_view(t, bc_start(t)), 0)) {
		uint32_t *row = b->tab + bc_view(t, bc_start(t)) * vw, i = (0x1FFC + b->hdr) >> 9;
		int32_t first = (int32_t)(i * 512) - (int32_t)b->hdr;
		if (!BC8_PEEK(row[i] + 0x1FFC)) {
			if ((row[i] + (uint32_t)first < piece0 || row[i] + (uint32_t)first >= b->piece) && !bc8_piece(b, row, i, first, true, 0, 0))
				return false;
			BC8_POKE(row[i] + 0x1FFC, 0xFF);
			if (t->layout == BC_LBB)		// (the byte is $9000's 4K bank 0's: the same in the views of every $8000 bank with it)
				for (uint32_t v = 1; v < 4; v++)
					b->tab[v * vw + i] = row[i];
		}
	}
	for (uint32_t v = 0; v < 256; v++) {
		int32_t st = t->trig == BC_T_NONE || t->trig == BC_T_S4 || (t->trig == BC_T_COUNT && v > t->map_mask) ? -1 : bc_rule(t, v);
		b->lut[v] = st < 0 ? 0 : b->tab_at + bc_view(t, (uint32_t)st) * vw * 4;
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
	uint32_t two = bc8_two(t, b->b3), vw = bc8_view_words(t, b->b3);
	const uint32_t *view = b->tab + bc_view(t, bc_start(t)) * vw;
	for (uint32_t i = 0; i < vw; i++)
		live[i] = view[i];
	for (uint32_t r = 0; r <= two; r++) {
		uint32_t *row = live + r * BC8_ROW_WORDS, at = buf + (two && !r ? 8192 : 0);
		if (row[BC8_ROW_RAM])
			continue;
		for (uint32_t a = 0; a < 8192; a++)
			BC8_POKE(at + a, BC8_PEEK(row[(a + b->hdr) >> 9] + a));
		for (uint32_t i = 0; i <= 16; i++)
			row[i] = at;
	}
}

// Where a view's byte is read: the engines' lookup (half: 0: $8000-$9FFF)
static inline uint32_t bc8_addr(const uint32_t *view, uint32_t two, uint32_t hdr, uint32_t half, uint32_t o)
{
	return view[(two ? half : 0) * BC8_ROW_WORDS + ((o + hdr) >> 9)] + o;
}

// ---- the Pico side (bigcart.c) ----
#define BIGCART_FLASH_DIV	2	// the flash clock divider while a big cart runs: clk_sys 250 MHz / 2 = 125 MHz
#define BIGCART_PREFLIGHT_PASSES	4	// times the whole image is read at that setup before a launch (~0.25 s each for 1 MB; the command's watchdog is 4 s)
#define BIGCART_RAS_END		8	// 400/800: a $D5xx access is looked for until this many cycles before the bus cycle's end
#define BIGCART_RX_DELAY	2	// ... and the SSI's RX sample delay then (boot2's is 1; phase 0 at 125 MHz on this board: 1 and 2 clean, D0-D7 switching too; 2 by fm_pick_delay's rule)

// The flash at another clock divider and RX sample delay, and back (RAM code,
// .ram_deferred: bigcart.c; USB 'F' copies that section itself and uses them)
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
// The open file fil of type t made ready in cart_ram (hdr: its header's bytes; a 400/800: b3: with bank 3's
// RAM, ram). False: errorBuf says why
bool bigcart_load(FIL *fil, const bigcart_type_t *t, uint32_t hdr, bool b3, uint8_t *ram);
#endif
bool bigcart_engine(const bigcart_type_t *t);	// this build can run that type
void bigcart_run(void);							// starts the cart bigcart_load made ready; never returns
void bigcart_park(void);						// a 400/800: core 1 started and waiting, so that ACTIVATE starts nothing (bigcart.c)
void bigcart_unpark(void);						// ... and stopped again
void bigcart_forget(void);						// cart_ram is used for something else: nothing is ready
extern bigcart_stats_t bigcart_stats;

#endif
