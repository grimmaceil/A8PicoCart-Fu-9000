/**
 * Carts over 128K on the 400/800: the engines' log (bc800.S), and its text
 * for the cart's drive. Part of bigcart.h (which includes it): no Pico
 * needed, tests/test_bigcart.c.
 *
 * What the engine notes of every read, after its byte is out, in RAM that
 * start-up leaves alone: after the cart's button the menu's start writes it
 * to /LOGS/BIGnnnn.TXT (biglog_text) and fills the menu's counters from it
 * (biglog_counters). All times are core cycles of 3.75 ns (266.4 MHz).
 *
 * The time: SysTick is cleared where the engine sees pin S fall and then
 * counts down from its reload value, whose low byte is rvr8; the engine
 * reads it 8 cycles after the byte is on D0-D7 and keeps the low byte, c.
 * t = (rvr8 + 1 - c) & 255 is the time from the clear to that read. The
 * clear is 6 cycles after the sample that saw the fall (8 or 9 from the idle
 * poll), which is itself 2 to 10 after the edge on the pin. So
 * biglog_from_fall(t) is the time from the fall as seen to the byte.
 * rvr8 is set so that c < 128 from BIGLOG_TAIL cycles before the next fall
 * on: such a read ("the tail") can't be logged before the fall. The engine
 * looks for the fall at once and counts the read in its table after it; it
 * isn't in the ring. If the fall is past at that first look, SysTick is set
 * to what it would read had the fall been seen in time (v.padj: the cycle's
 * length is a whole number there, so a run of such reads drifts by up to
 * 0.7 cycles a read, until a fall is seen in time again).
 */

#ifndef __BIGLOG_H__
#define __BIGLOG_H__

#define BIGLOG_DIR		"/LOGS"			// on the cart's drive: BIG0001.TXT and so on, one a run
#define BIGLOG_BUILD	"bc800b"		// the engine's revision, in the file's first line
#define BIGLOG_MAGIC	0x32474C42u		// "BLG2": the engine's log
#define BIGLOG_SAVED	0x53474C42u		// "BLGS": ... written to the drive at this start, as file `free` (0: it couldn't be); the menu is still to say so
#define BIGLOG_RING		64
#define BIGLOG_BINS		64				// of 4 cycles: c >> 2
#define BIGLOG_ROWS		4				// a read's class:
enum {
	BIGLOG_NEXT,	// the read after a read (D0-D7 driven all through), its samples 1 and 2 alike at once
	BIGLOG_IDLE,	// the first read after the cart wasn't selected (S4/S5 seen low by the idle poll), the same
	BIGLOG_RETRY,	// a read whose sample 2 differed once: 16 cycles later
	BIGLOG_RETRY2,	// ... more than once
};
#define BIGLOG_TAIL		35				// SysTick read this many cycles before the bus cycle's length, or later: the tail
#define BIGLOG_CLEAR	6				// SysTick's clear: cycles after the sample that saw the fall (the idle poll: ~3 more)
#define BIGLOG_BYTE		8				// SysTick's read: cycles after the byte

// t (the clear to the read) as the time from the fall, as seen, to the byte
static inline uint32_t biglog_from_fall(uint32_t t)
{
	return t + BIGLOG_CLEAR > BIGLOG_BYTE ? t + BIGLOG_CLEAR - BIGLOG_BYTE : 0;
}

typedef struct {
	uint32_t ring[BIGLOG_RING];			// the last reads, but the tail's: c << 24 | the byte's file offset << 2 | class
	uint16_t hist[BIGLOG_ROWS][BIGLOG_BINS];	// every read, by class and c >> 2: counted down from $FFFF, stops at 0
	uint32_t fault[8];					// (a HardFault's frame would land here: below the engine's stack pointer)
	struct {							// the engine's variables: its sp
		uint32_t ring_at;				// the ring's next slot (an address)
		uint32_t stale;					// bytes let go 8 cycles after they came: the address had left the cart during the load
		uint32_t switches;				// $D5xx accesses that set the bank or switched the cart off
		uint32_t cc_hi, cc_lo;			// $D5xx is taken while cc_lo < SysTick <= cc_hi
		uint32_t bank_mask, by_addr;
		uint32_t padj;					// the bus cycle's length - 9: a fall seen late (the tail)
		uint32_t rvr;					// SysTick's reload value
	} v;
	uint32_t magic;
	uint8_t car_type, rvr8;
	uint8_t xip_min, xip_max;			// one byte's load from flash at the engine's setup: the least and the most seen
	uint16_t period, delay;				// the bus cycle (pin S) and the scan's sample point
	uint16_t s_low, s_min, s_max;		// pin S low: the banner's numbers
	uint16_t free;						// (BIGLOG_SAVED: the file's number)
} biglog_t;

// SysTick's reload value's low byte for a bus cycle of `period` (139 on the
// user's 800: 230), 255 at most
static inline uint32_t biglog_rvr8(uint32_t period)
{
	uint32_t tail = period > BIGLOG_TAIL + 20 ? period - BIGLOG_TAIL : 20;
	return tail > 129 ? 255 : tail + 126;
}

// a read's t from the byte the engine kept
static inline uint32_t biglog_t_of(const biglog_t *log, uint32_t c)
{
	return (log->rvr8 + 1u - c) & 255u;
}

// one table bin's count
static inline uint32_t biglog_count(const biglog_t *log, uint32_t row, uint32_t bin)
{
	return 0xFFFFu - log->hist[row][bin];
}

// What a bin is to the next fall, by its last cycle: 3 missed (the byte
// after it), 2 late (in the 5 cycles before it), 1 tight (in the 23), 0
static inline int biglog_bin_kind(const biglog_t *log, uint32_t bin)
{
	uint32_t at = biglog_from_fall(biglog_t_of(log, bin * 4u));	// (the bin's least c: its last cycle)
	return at >= log->period ? 3 : at + 5 >= log->period ? 2 : at + 23 >= log->period ? 1 : 0;
}

// The counters as the XL/XE engines keep them, from the tables (a bin stops
// at 65535); retried: the two classes that were
static inline void biglog_counters(const biglog_t *log, bigcart_stats_t *st)
{
	if (log->magic != BIGLOG_MAGIC)
		return;
	st->magic = BIGCART_STATS_MAGIC;
	st->car_type = log->car_type;
	st->stale = log->v.stale;
	st->switches = log->v.switches;
	st->missed = st->late = st->tight = st->retry = 0;
	for (uint32_t row = 0; row < BIGLOG_ROWS; row++)
		for (uint32_t bin = 0; bin < BIGLOG_BINS; bin++) {
			uint32_t n = biglog_count(log, row, bin);
			int kind = biglog_bin_kind(log, bin);
			if (kind == 3) st->missed += n;
			else if (kind == 2) st->late += n;
			else if (kind == 1) st->tight += n;
			if (row == BIGLOG_RETRY || row == BIGLOG_RETRY2) st->retry += n;
		}
}

// ---- the log as text ----
static __attribute__((noinline, noclone, unused, optimize("Os"))) char *biglog_s(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

// v in decimal, right-aligned in `width` (0: as long as it is)
static __attribute__((noinline, noclone, unused, optimize("Os"))) char *biglog_u(char *p, uint32_t v, int width)
{
	char d[10];
	int k = 0;
	do { d[k++] = (char)('0' + v % 10); v /= 10; } while (v);
	for (int i = k; i < width; i++) *p++ = ' ';
	while (k) *p++ = d[--k];
	return p;
}

static __attribute__((noinline, noclone, unused, optimize("Os"))) char *biglog_x(char *p, uint32_t v, int digits)
{
	while (digits--) *p++ = "0123456789ABCDEF"[(v >> (digits * 4)) & 15];
	return p;
}

#define BIGLOG_TEXT_MAX		8192	// more than the longest: every bin in use and a full ring

// The file's text (CR LF lines) into out (BIGLOG_TEXT_MAX bytes); returns
// its length, 0 with no log. `build`: the firmware's name, for its first line
static inline size_t biglog_text(const biglog_t *log, const char *build, char *out)
{
	static const char cls[BIGLOG_ROWS][8] = { "next  ", "idle  ", "retry ", "retry2" };
	const bigcart_type_t *t = log->magic == BIGLOG_MAGIC ? bigcart_find(log->car_type) : NULL;
	bigcart_stats_t st = { 0 };
	char *p = out, line[41];
	if (!t)
		return 0;
	biglog_counters(log, &st);
	p = biglog_s(p, "A8PicoCart Fu 9000 big cart log, 400/800 engine, ");
	p = biglog_s(p, build);
	p = biglog_s(p, "\r\ncart: CAR type "); p = biglog_u(p, t->car_type, 0);
	p = biglog_s(p, ", "); p = biglog_u(p, t->size / 1024, 0);
	p = biglog_s(p, "K, banks of "); p = biglog_u(p, t->bank_size / 1024, 0);
	p = biglog_s(p, "K\r\nmachine: pin S low "); p = biglog_u(p, log->s_low, 0);
	p = biglog_s(p, " ("); p = biglog_u(p, log->s_min, 0);
	*p++ = '-'; p = biglog_u(p, log->s_max, 0);
	p = biglog_s(p, "), cycle "); p = biglog_u(p, log->period, 0);
	p = biglog_s(p, ", sample point "); p = biglog_u(p, log->delay, 0);
	p = biglog_s(p, " (core cycles of 3.75 ns, as all times here)\r\nflash: one byte's load "); p = biglog_u(p, log->xip_min, 0);
	*p++ = '-'; p = biglog_u(p, log->xip_max, 0);
	p = biglog_s(p, " cycles (uncached XIP, flash clock 133 MHz). A byte is out 20\r\n"
		"cycles after its address sample from RAM, 18 + the load from flash (idle: 2 more).\r\n");
	bigcart_stats_text(&st, line, sizeof line);
	p = biglog_s(p, "counters: "); p = biglog_s(p, line);
	p = biglog_s(p, "\r\n  m missed: the byte came after the next fall   l late: in the 5 cycles before it\r\n"
		"  t tight: in the 23 before it   r retried   s stale: let go, the address had left\r\n"
		"  b $D5xx accesses that set the bank\r\n\r\n"
		"Reads by time: cycles from the pin S fall as the engine saw it (2-10 after the\r\n"
		"edge) to the byte on D0-D7. The next fall is seen at about ");
	p = biglog_u(p, log->period, 0);
	p = biglog_s(p, ".\r\n  next    the read after a read of the cart: its address sample comes 7 cycles\r\n"
		"          after the poll that saw the address change\r\n"
		"  idle    the first read after the cart wasn't selected: from S4/S5 seen low\r\n"
		"          (add 3: the idle poll takes 3 cycles longer from the fall to SysTick)\r\n"
		"  retry   a read whose second sample differed once (16 cycles more), retry2: more\r\n"
		"65535 = that many or more.\r\n"
		" cycles      next     idle    retry   retry2\r\n");
	// the bins by time: c falls as t grows, and wraps at rvr8 + 1
	for (uint32_t i = 0; i < BIGLOG_BINS; i++) {
		uint32_t bin = ((log->rvr8 >> 2) + BIGLOG_BINS - i) % BIGLOG_BINS, any = 0;
		uint32_t t1 = biglog_t_of(log, bin * 4u), t0 = biglog_t_of(log, bin * 4u + 3);
		int kind = biglog_bin_kind(log, bin);
		for (uint32_t row = 0; row < BIGLOG_ROWS; row++) any |= biglog_count(log, row, bin);
		if (!any)
			continue;
		if (t0 > t1) t0 = 0;	// (the bin SysTick's reload value is in)
		p = biglog_u(p, biglog_from_fall(t0), 3); *p++ = '-';
		p = biglog_u(p, biglog_from_fall(t1), 3);
		for (uint32_t row = 0; row < BIGLOG_ROWS; row++) p = biglog_u(p, biglog_count(log, row, bin), 9);
		p = biglog_s(p, kind == 3 ? "  missed\r\n" : kind == 2 ? "  late\r\n" : kind == 1 ? "  tight\r\n" : "\r\n");
	}
	p = biglog_s(p, "\r\nThe last reads, oldest first (not those from ");
	p = biglog_u(p, biglog_from_fall(log->period > BIGLOG_TAIL ? log->period - BIGLOG_TAIL : 0), 0);
	p = biglog_s(p, " cycles on: the table has them).\r\n cycles class  bank addr  from\r\n");
	{
		uint32_t at = (log->v.ring_at - (uint32_t)(uintptr_t)log->ring) / 4u;
		if (at >= BIGLOG_RING) at = 0;		// (not an address in the ring: the log isn't whole)
		for (uint32_t i = 0; i < BIGLOG_RING; i++) {
			uint32_t w = log->ring[(at + i) % BIGLOG_RING];
			uint32_t q = (w >> 2) & 0x3FFFFFu, tt = biglog_t_of(log, w >> 24);
			if (!w || q < BIGCART_CAR_HEADER || q >= t->size + BIGCART_CAR_HEADER)
				continue;
			p = biglog_u(p, biglog_from_fall(tt), 7); *p++ = ' ';
			p = biglog_s(p, cls[w & 3]);
			p = biglog_u(p, (q - BIGCART_CAR_HEADER) / t->bank_size, 5); p = biglog_s(p, " $");
			p = biglog_x(p, (t->bank_size == 8192 ? 0xA000u : 0x8000u) + (q - BIGCART_CAR_HEADER) % t->bank_size, 4);
			p = biglog_s(p, bigcart_hot_slot(t, BIGCART_CAR_HEADER, bigcart_hot_room(t), q / BIGCART_SECTOR) >= 0 ? " RAM\r\n" : " flash\r\n");
		}
	}
	return (size_t)(p - out);
}

#endif
