/**
 * Carts over 128K, phase 1: cartridges served from flash a byte at
 * a time, with the banks used most kept in cart_ram.
 * docs/superpowers/specs/2026-11-29-bigcart1-design.md; docs/400-800-PORT.md,
 * "Carts over 128K".
 *
 * This header is the part that needs no Pico (tests/test_bigcart.c): the
 * cart types, the bank arithmetic, the table with one entry per 512-byte
 * file sector, which sectors are kept in RAM, and the preflight's sums.
 * bigcart.c has the Pico side.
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

enum {
	BIGCART_S5,		// 8K banks at $A000-$BFFF, switched by an access to $D5xx (Atarimax)
	BIGCART_S4S5,	// 16K banks at $8000-$BFFF, switched by a byte written to $D5xx (MegaCart 256K: its own engine)
	BIGCART_16K_DATA,	// the same, the bank's bits from the type (MegaCart 512K, 1 MB, 2 MB)
	BIGCART_16K_ADDR,	// 16K banks at $8000-$BFFF, switched by an access to $D5xx (MegaMax 2 MB)
};

typedef struct {
	uint8_t car_type;		// the CAR header's type
	uint8_t family;			// BIGCART_S5 or BIGCART_S4S5
	uint8_t start_bank;		// the bank at power-on
	uint8_t bank_mask;		// banks - 1: the bank number's bits
	uint32_t bank_size;
	uint32_t size;			// the image without its header
} bigcart_type_t;

// The types (docs: "Banking"). The OLD Atarimax 1 MB starts in bank $7F,
// the new one in bank 0 (atari800 DOC/cart.txt, types 42 and 75).
static const bigcart_type_t bigcart_types[] = {
	{ 42, BIGCART_S5,   0x7F, 0x7F, 8192,  1024u * 1024u },	// Atarimax 1 MB Flash (old)
	{ 75, BIGCART_S5,   0x00, 0x7F, 8192,  1024u * 1024u },	// Atarimax 1 MB Flash (new)
	{ 30, BIGCART_S4S5, 0x00, 0x0F, 16384, 256u * 1024u },	// MegaCart 256K
	{ 31, BIGCART_16K_DATA, 0x00, 0x1F, 16384, 512u * 1024u },	// MegaCart 512K
	{ 32, BIGCART_16K_DATA, 0x00, 0x3F, 16384, 1024u * 1024u },	// MegaCart 1 MB
	{ 64, BIGCART_16K_DATA, 0x00, 0x7F, 16384, 2048u * 1024u },	// MegaCart 2 MB
	{ 61, BIGCART_16K_ADDR, 0x00, 0x7F, 16384, 2048u * 1024u },	// MegaMax 2 MB
};
#define BIGCART_TYPES	(sizeof(bigcart_types) / sizeof(bigcart_types[0]))

static inline const bigcart_type_t *bigcart_find(int car_type)
{
	for (size_t i = 0; i < BIGCART_TYPES; i++)
		if (bigcart_types[i].car_type == car_type)
			return &bigcart_types[i];
	return NULL;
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

// ---- the 400/800 (bc800.S): every byte straight from flash, through a table in cart order ----
// The table: a row for each 8K of the image, in cart order; a bank's row is
// table + bank * 128 bytes (16K banks: * 256: the row of $8000-$9FFF, then
// that of $A000-$BFFF). Word i of a row: where the file's 512-byte piece
// that has the 8K's offsets i * 512 - 16 on is in flash, less i * 512 - 16.
// The byte at offset o of the 8K: row[(o + 16) >> 9] + o. (16: the CAR
// header. An 8K starts 16 bytes into its first piece and ends 16 bytes into
// a 17th; 32 words a row make a bank's row one shift.)
#define BC8_ROW_WORDS	32u
#define BC8_ROWS_MAX	(BIGCART_MAX_IMAGE / 8192u)
// A row's word 17: 0: its 8K is a ROM. Not 0: RAM (bank 3), it and the
// row's 17 words = the RAM's address: the read loop reads it through the
// same lookup, and stores the 6502's writes there. No cart over 128K has bank 3 in this
// build: every row the table gets is a ROM's
#define BC8_ROW_RAM		17u

// File sector s's place in flash, to the one or two words that are its: of
// its own 8K, and as the 17th piece of the 8K before
static inline void bc8_tab_put(uint32_t *tab, uint32_t rows, uint32_t s, uint32_t where)
{
	if (s / 16 < rows) {
		tab[s / 16 * BC8_ROW_WORDS + s % 16] = where - s % 16 * BIGCART_SECTOR + BIGCART_CAR_HEADER;
		if (s % 16 == 0)
			tab[s / 16 * BC8_ROW_WORDS + BC8_ROW_RAM] = 0;
	}
	if (s % 16 == 0 && s)
		tab[(s / 16 - 1) * BC8_ROW_WORDS + 16] = where - 16 * BIGCART_SECTOR + BIGCART_CAR_HEADER;
}

// Where the image's byte p is read: the engines' lookup
static inline uint32_t bc8_addr(const uint32_t *tab, uint32_t p)
{
	uint32_t o = p & 8191u;
	return tab[(p >> 13) * BC8_ROW_WORDS + ((o + BIGCART_CAR_HEADER) >> 9)] + o;
}

// A big cart on a 400/800 is checked and runs at the cart's one clock
// (atari_cart.h: 295.2 MHz at 1.20 V) with the Boya flash at clk_sys / 2 =
// 147.6 MHz (BIGCART_FLASH_DIV); the menu's is clk_sys / 4
#define BC8_MSG_RUN		"   Big cart: 295 MHz, flash 148 MHz     "	// the menu's line before the start (40 characters)
// BC8_BUF (the build "buf16"): one buffer in RAM for the bank in sight, and
// a row of core 1's own whose words go to it (bc800.S)
#define BC8_BUF_BYTES	16384u	// the buffer for the bank in sight
#define BC8_LIVE_WORDS	64u		// core 1's own row
#ifndef BC8_BUF
#define BC8_BUF			0
#endif
// cart_ram on a 400/800: (the buffer, core 1's row,) the table, the preflight's work area
#define BC8_TAB_AT		(BC8_BUF ? BC8_BUF_BYTES + BC8_LIVE_WORDS * 4u : 0u)
#define BC8_TAB_BYTES	(BC8_ROWS_MAX * BC8_ROW_WORDS * 4u)
#define BC8_ENV_AT		(BC8_TAB_AT + BC8_TAB_BYTES)
// The menu's line: the firmware writes it to the $D5xx window here when a
// big cart is ready on a 400/800 (0: none); the menu shows it before the start
#define BC8_LINE_AT		0xA0

// ---- the Pico side (bigcart.c) ----
#define BIGCART_FLASH_DIV	2	// the flash clock divider while a big cart runs: clk_sys 295.2 MHz / 2 = 147.6 MHz
#define BIGCART_PREFLIGHT_PASSES	4	// times the whole image is read at that setup before a launch (~0.25 s each for 1 MB; the command's watchdog is 4 s)
#define BIGCART_RAS_END		10	// (8 at 250 MHz, 9 at 266.4) 400/800: a $D5xx access is looked for until this many cycles before the bus cycle's end
#define BIGCART_RX_DELAY	2	// ... and the SSI's RX sample delay then (boot2's is 1). The sample is 1 + delay cycles after the flash clock's fall. Phase 0 on this board, divider 2, 200-250 MHz: delays 1 and 2 clean, 0 and 3 not: at 200 MHz 5 ns fails and 10 reads, at 250 MHz 8 and 12 read and 16 fails, so the data starts 5-8 ns after the fall and lasts a flash clock. At 147.6 MHz (6.8 ns): delay 1 samples at 6.8 ns (clean only if the data starts before that), 2 at 10.2 ns (inside for every start phase 0 allows: 2.2 ns after the latest start, 1.6 before the earliest end), 3 at 13.6 ns (past the end if it starts before 6.8). So 2; USB 'F' measures it on the board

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
// The table, the hot sectors and the preflight for the open CAR file fil of
// type t, in cart_ram. False: errorBuf says why
bool bigcart_load(FIL *fil, const bigcart_type_t *t);
#endif
bool bigcart_engine(const bigcart_type_t *t);	// this build can run that type
void bigcart_run(void);							// starts the cart bigcart_load made ready; never returns
void bigcart_forget(void);						// cart_ram is used for something else: nothing is ready
extern bigcart_stats_t bigcart_stats;

#endif
