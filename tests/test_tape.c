/*
 * Tapes against the real OS: the boot ROM's tape code (rom.h: CasBoot, and
 * the window's pieces laid as atr400_run lays them), cas.c and atr_tpl.c, run
 * by a 6502 with the user's own OS ROMs under it (tests/altirra/roms, never
 * in git). A cold start with the cart in, the menu's cas_loaded, part 1; then
 * the program reads part 2 through the OS's own SIO and C:, a VBI a frame.
 *
 *   test_tape ROMDIR                the made-up tape below on each OS there
 *   test_tape ROMDIR -secs N A.cas  a tape of yours, until N seconds after
 *                                   its last read (RAM_OUT=1: RAM to A.cas-osb.ram)
 *
 * The machine: 48K (an XL/XE: 64K), documented opcodes, instruction cycles
 * without ANTIC's; a VBI, WSYNC and VCOUNT, POKEY's serial output for SIO's
 * command frames, PIA. No drive and no recorder answers: what isn't the
 * cart's runs into SIO's time-out, as on an empty bus. No DLI, no timer IRQ.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cas.h"
#include "atr_sio.h"
#include "atr_tpl.h"
#include "rom.h"

static int fails = 0;
static bool quiet;		// (a control: it must fail)
#define CHECK(cond, ...) do { if (!(cond)) { fails++; if (!quiet) printf("FAIL %s: ", os_name), printf(__VA_ARGS__), printf("\n"); } } while (0)

// ---- the machine ----
#define FRAME		(262 * 114)
#define START		(0xA000 + A8PicoCart_rom_cas_loaded + 3)	// the cartridge's start vector here: cas_loaded, past its
			// jsr disable_pmg (the banner's code in RAM, which the menu hasn't put there)
#define TAPE_VBI	0xD500		// TapeVbi: the window's start
static const char *os_name;
static uint8_t ram[65536], os[16384];
static bool xl;
static uint8_t A, X, Y, S, P;
static uint16_t PC;
static uint64_t cyc, vbi_at, ser_load, ser_end;
static uint8_t portb, orb, ddrb, pactl, pbctl, nmien, nmist, irqen, irqst, consol;
static bool nmi, jam, key;	// key: one is pressed in SIO's wait for the last record
static uint32_t rnd;

// ---- the cart: atr400_run's part for a tape ----
#define AW_DCB	0xEC
#define AW_DATA	0xF8
#define AW_GO	0xF9
#define AW_SHOW	0xFA
#define AW_REW	0xFB
#define TPL		(&A8PicoCart_rom[0x1D00])
static cas_t tape;
static uint8_t win[256], buf[CAS_MAX_RECORD + 1], go_status;
static uint16_t idx;
static bool rd5;
#define OVER	(5ull * 60 * FRAME)		// atr400_run's TAPE_OVER_US
static uint64_t up_at, go_at, last_read, over_at;	// the window comes up; the answer to a request; the last one; VVBLKI goes back
static uint64_t open_at, first_at;	// the program opens C: to read; its first request
static uint8_t timer3;	// ... CDTMV3 and CDTMF3 at that

static int file_read(void *ctx, uint32_t off, void *b, uint32_t n)
{
	memcpy(b, (const uint8_t *)ctx + off, n);
	return 0;
}

// The controls: TapeVbi without a line, its first two bytes and its length made NOPs. The first is without all of it
static const struct { const char *what; uint8_t b[2], n; } cuts[] = {
	{ "TapeVbi", { 0xBA, 0xBD }, 0 }, { "its I test", { 0x29, 0x04 }, 4 }, { "its sty CASFLG", { 0x8C, 0x0F }, 3 }, { "its sty Critic", { 0x84, 0x42 }, 2 },
	{ "its end of the leader's wait", { 0x8D, 0x1D }, 3 } };
#define CUTS	(int)(sizeof cuts / sizeof cuts[0])
static int cut = CUTS;	// (CUTS: none)

static void window_up(void)
{
	memcpy(win, &A8PicoCart_rom[0x1E00], sizeof(win));
	memcpy(win, &A8PicoCart_rom[A8PicoCart_rom_TapeHeadAt], A8PicoCart_rom_TapeTailAt - A8PicoCart_rom_TapeHeadAt);
	memcpy(&win[A8PicoCart_rom_TapeTail], &A8PicoCart_rom[A8PicoCart_rom_TapeTailAt], A8PicoCart_rom_TapeEndAt - A8PicoCart_rom_TapeTailAt);
	memcpy(&win[AW_DCB], tape.boot, sizeof(tape.boot));
	win[A8PicoCart_rom_TapeRunAt] = (uint8_t)(tape.at + 6);
	win[A8PicoCart_rom_TapeRunAt + 1] = (uint8_t)((tape.at + 6) >> 8);
	win[AW_GO] = 0;
	if (cut < CUTS) {
		uint8_t *p = win;
		while (p < &win[AW_DCB] && memcmp(p, cuts[cut].b, 2))
			p++;
		memset(p, 0xEA, cuts[cut].n);
		if (!cut)
			memcpy(win, (const uint8_t[]){ 0x4C, 0x5F, 0xE4 }, 3);	// JMP SYSVBV
	}
}

static void answer(void)
{
	if (!tape.left && !first_at)
		first_at = cyc, timer3 = ram[0x21C] | ram[0x21D] | ram[0x22A];
	uint16_t dbuf = win[AW_DCB + 4] | win[AW_DCB + 5] << 8, n = win[AW_DCB + 8] | win[AW_DCB + 9] << 8;
	bool data;
	uint8_t *work = &win[ATR_TPL_WORK_OFFSET(TPL)];
	go_status = cas_next(&tape, buf, &dbuf, &n, &data);
	bool copy = go_status == SIO_OK || data;
	win[A8PicoCart_rom_TapeChainHi] = 0xE4;
	over_at = cas_over(&tape) ? cyc + OVER : 0;
	atr_tpl_build(TPL, copy ? atr_tpl_read_for(n) : ATR_TPL_NODATA, dbuf, n, copy ? atr_sum6502(buf, n) : 0, work);
}

static uint8_t rd(uint16_t a)
{
	if ((a & 0xFF00) == 0xD500) {
		uint8_t r = a & 255;
		if (cyc < up_at || !up_at)
			return up_at ? 0xFF : 0;	// (the menu's page: 0)
		if (go_at && cyc >= go_at)
			win[AW_GO] = go_status, go_at = 0;
		if (over_at && cyc >= over_at) {
			memcpy(&win[ATR_TPL_WORK_OFFSET(TPL) + 3], &A8PicoCart_rom[A8PicoCart_rom_TapeEndAt], A8PicoCart_rom_TapePiecesEnd - A8PicoCart_rom_TapeEndAt);
			win[A8PicoCart_rom_TapeChainHi] = TAPE_VBI >> 8, over_at = 0;
		}
		return r == AW_DATA ? buf[idx++ % sizeof(buf)] : win[r];
	}
	if (a >= 0xD000 && a < 0xD800)
		switch (a & 0xFF00) {
		case 0xD000:
			switch (a & 31) {
			case 0x10: case 0x11: case 0x12: return 1;
			case 0x13: return xl ? rd5 : 1;
			case 0x14: return 0x0F;		// NTSC
			case 0x1F: return consol;
			}
			return 0;
		case 0xD200:
			switch (a & 15) {
			case 10: rnd = rnd * 1103515245 + 12345 + (uint32_t)cyc; return (uint8_t)(rnd >> 16);
			case 14:
				if (ser_load && cyc >= ser_load)
					irqst &= (uint8_t)(irqen & 0x10 ? ~0x10 : 0xFF), ser_load = 0;
				return (uint8_t)((irqst | 0x08) & (cyc >= ser_end ? ~0x08 : 0xFF));
			}
			return 0xFF;
		case 0xD300:
			return (a & 3) == 1 ? portb : (a & 3) == 2 ? pactl : (a & 3) == 3 ? pbctl : 0xFF;
		case 0xD400:
			return (a & 15) == 11 ? (uint8_t)(cyc / 114 % 262 / 2) : (a & 15) == 15 ? nmist | 0x1F : 0xFF;	// (NMIST: OS A's SETVBV runs a VBI it kept out)
		default:
			return 0xFF;
		}
	if (a >= 0xA000 && a < 0xC000 && rd5)
		return a == 0xBFFA ? START & 0xFF : a == 0xBFFB ? START >> 8 : A8PicoCart_rom[a - 0xA000];
	if (xl && (portb & 1)) {
		if (a >= 0xC000)
			return os[a - 0xC000];
		if (!(portb & 0x80) && a >= 0x5000 && a < 0x5800)
			return os[a - 0x4000];
	}
	if (!xl && a >= 0xC000)
		return a >= 0xD800 ? os[a - 0xD800] : 0xFF;
	return ram[a];
}

static void wr(uint16_t a, uint8_t v)
{
	if (a == 0xD5DF && !up_at)
		up_at = cyc + 60000, rd5 = true, window_up();		// ACTIVATE: core 1 started on the window
	else if ((a & 0xFF00) == 0xD500) {
		uint8_t r = a & 255;
		if (r == AW_GO)
			win[AW_GO] = 0, idx = 0, answer(), go_at = last_read = cyc + 2000;	// (the flash's time: some 1 ms)
		else if (r == AW_REW)
			idx = 0;
		else if (r == AW_SHOW)
			rd5 = v & 1;
		else if (r >= 0xE8 && r < AW_DATA)
			win[r] = v;
	} else if (a >= 0xD000 && a < 0xD800)
		switch ((a & 0xFF00) == 0xD300 ? a & 0xFF03 : a & 0xFF0F) {
		case 0xD20D: ser_load = (ser_end > cyc ? ser_end : cyc) + 20, ser_end = ser_load + 932; break;
		case 0xD20E: irqen = v; irqst |= (uint8_t)~v; break;
		case 0xD301: *(pbctl & 4 ? &orb : &ddrb) = v; portb = orb | (uint8_t)~ddrb; break;	// (an input reads 1: the XL OS clears the PIA first)
		case 0xD303: pbctl = v; break;
		case 0xD302: pactl = v; break;
		case 0xD40A: cyc += 114 - cyc % 114; break;
		case 0xD40E: nmien = v; break;
		case 0xD40F: nmist = 0; break;
		}
	else if (a < 0xC000 ? !(rd5 && a >= 0xA000) : xl)
		ram[a] = v;
}

// ---- the 6502 ----
enum { C_ = 1, Z_ = 2, I_ = 4, D_ = 8, B_ = 16, V_ = 64, N_ = 128 };
static const uint8_t cycles[] =		// a digit an opcode, 0 = undocumented (a page crossed: not counted)
	"7600035032200460" "2500046024000470" "6600335042204460" "2500046024000470"
	"6600035032203460" "2500046024000470" "6600035042205460" "2500046024000470"
	"0600333020204440" "2600444025200500" "2620333022204440" "2500444024204440"
	"2600335022204460" "2500046024000470" "2600335022204460" "2500046024000470";
static uint8_t nz(uint8_t v) { P = (uint8_t)((P & ~(N_ | Z_)) | (v & N_) | (v ? 0 : Z_)); return v; }
static void flag(uint8_t f, bool on) { P = (uint8_t)(on ? P | f : P & ~f); }
static void push(uint8_t v) { ram[0x100 | S--] = v; }
static uint8_t pull(void) { return ram[0x100 | ++S]; }
static uint16_t rd16(uint16_t a) { return (uint16_t)(rd(a) | rd((uint16_t)(a + 1)) << 8); }

static void interrupt(uint16_t vector, uint8_t b)
{
	push((uint8_t)(PC >> 8)), push((uint8_t)PC), push((uint8_t)((P & ~B_) | 0x20 | b));
	P |= I_;
	PC = rd16(vector);
	cyc += 7;
}

static void adc(uint8_t v, bool sub)
{
	int c = P & C_, r = sub ? A - v - !c : A + v + c, d = r;
	if (P & D_) {
		if (sub) {
			int l = (A & 15) - (v & 15) - !c;
			d = l < 0 ? ((l - 6) & 15) | ((A & 0xF0) - (v & 0xF0) - 16) : (l & 15) | ((A & 0xF0) - (v & 0xF0));
			if (r < 0)
				d -= 0x60;
		} else {
			int l = (A & 15) + (v & 15) + c;
			d = (A & 0xF0) + (v & 0xF0) + (l > 9 ? ((l + 6) & 15) + 16 : l);
			if (d > 0x9F)
				d += 0x60;
		}
	}
	flag(V_, (sub ? (A ^ v) & (A ^ r) : ~(A ^ v) & (A ^ r)) & 0x80);
	flag(C_, sub ? r >= 0 : d > 255);
	nz((uint8_t)r);
	A = (uint8_t)d;
}

static void cmp(uint8_t r, uint8_t v) { flag(C_, r >= v); nz((uint8_t)(r - v)); }

static void step(void)
{
	if (key && tape.served == 12 && ram[0x30F] == 0xFF)
		key = false, irqst &= (uint8_t)~0x40;
	if (PC == 0xE456 && ram[0x342 + X] == 3 && ram[0x34A + X] == 4 && !open_at)
		open_at = cyc;
	if (cyc >= vbi_at)
		vbi_at += FRAME, nmist = 0x40, nmi = nmien & 0x40;
	if (nmi)
		nmi = false, interrupt(0xFFFA, 0);
	else if (!(P & I_) && (uint8_t)~rd(0xD20E) & irqen)
		interrupt(0xFFFE, 0);
	uint8_t op = rd(PC++), v = op & 0x1F, g = op >> 5, t;
	uint16_t a = 0;
	uint8_t c = cycles[op];
	cyc += (unsigned)(c - '0');
	if (c == '0') {
		jam = true, PC--;
		return;
	}
	if (v == 0x10) {	// the branches
		static const uint8_t f[] = { N_, V_, C_, Z_ };
		t = rd(PC++);
		if (!(P & f[g >> 1]) == !(g & 1))
			PC = (uint16_t)(PC + (int8_t)t), cyc++;
		return;
	}
	switch (op) {
	case 0x00: PC++; interrupt(0xFFFE, B_); return;
	case 0x20: a = rd16(PC); PC++; push((uint8_t)(PC >> 8)), push((uint8_t)PC); PC = a; return;
	case 0x40: P = pull(); PC = pull(); PC |= (uint16_t)(pull() << 8); return;
	case 0x60: PC = pull(); PC |= (uint16_t)(pull() << 8); PC++; return;
	case 0x4C: PC = rd16(PC); return;
	case 0x6C: a = rd16(PC); PC = (uint16_t)(rd(a) | rd((uint16_t)((a & 0xFF00) | ((a + 1) & 0xFF))) << 8); return;
	case 0x08: push(P | B_ | 0x20); return;
	case 0x28: P = pull(); return;
	case 0x48: push(A); return;
	case 0x68: A = nz(pull()); return;
	case 0x18: flag(C_, 0); return;
	case 0x38: flag(C_, 1); return;
	case 0x58: flag(I_, 0); return;
	case 0x78: flag(I_, 1); return;
	case 0xB8: flag(V_, 0); return;
	case 0xD8: flag(D_, 0); return;
	case 0xF8: flag(D_, 1); return;
	case 0x88: nz(--Y); return;
	case 0xC8: nz(++Y); return;
	case 0xCA: nz(--X); return;
	case 0xE8: nz(++X); return;
	case 0x8A: A = nz(X); return;
	case 0x98: A = nz(Y); return;
	case 0xA8: Y = nz(A); return;
	case 0xAA: X = nz(A); return;
	case 0xBA: X = nz(S); return;
	case 0x9A: S = X; return;
	case 0xEA: return;
	}
	bool acc = v == 0x0A;
	uint8_t ix = (op & 0xC0) == 0x80 && (op & 3) == 2 ? Y : X;	// (STX, LDX)
	switch (v) {
	case 0x01: t = (uint8_t)(rd(PC++) + X); a = ram[t] | ram[(uint8_t)(t + 1)] << 8; break;
	case 0x11: t = rd(PC++); a = (uint16_t)((ram[t] | ram[(uint8_t)(t + 1)] << 8) + Y); break;
	case 0x00: case 0x02: case 0x09: a = PC++; break;
	case 0x04: case 0x05: case 0x06: a = rd(PC++); break;
	case 0x14: case 0x15: case 0x16: a = (uint8_t)(rd(PC++) + ix); break;
	case 0x0C: case 0x0D: case 0x0E: a = rd16(PC); PC += 2; break;
	case 0x19: a = (uint16_t)(rd16(PC) + Y); PC += 2; break;
	case 0x1C: case 0x1D: case 0x1E: a = (uint16_t)(rd16(PC) + ix); PC += 2; break;
	}
	if ((op & 3) == 1)
		switch (g) {
		case 0: A = nz(A | rd(a)); return;
		case 1: A = nz(A & rd(a)); return;
		case 2: A = nz(A ^ rd(a)); return;
		case 3: adc(rd(a), false); return;
		case 4: wr(a, A); return;
		case 5: A = nz(rd(a)); return;
		case 6: cmp(A, rd(a)); return;
		case 7: adc(rd(a), true); return;
		}
	if ((op & 3) == 0)
		switch (g) {
		case 1: t = rd(a); flag(Z_, !(A & t)); P = (uint8_t)((P & 0x3F) | (t & 0xC0)); return;
		case 4: wr(a, Y); return;
		case 5: Y = nz(rd(a)); return;
		case 6: cmp(Y, rd(a)); return;
		case 7: cmp(X, rd(a)); return;
		}
	if (g == 4) { wr(a, X); return; }
	if (g == 5) { X = nz(rd(a)); return; }
	t = acc ? A : rd(a);
	uint8_t c0 = P & C_;
	switch (g) {
	case 0: flag(C_, t & 0x80); t = (uint8_t)(t << 1); break;
	case 1: flag(C_, t & 0x80); t = (uint8_t)(t << 1 | c0); break;
	case 2: flag(C_, t & 1); t >>= 1; break;
	case 3: flag(C_, t & 1); t = (uint8_t)(t >> 1 | c0 << 7); break;
	case 6: t--; break;
	case 7: t++; break;
	}
	nz(t);
	if (acc)
		A = t;
	else
		wr(a, t);
}

// ---- the runs ----
static void run(uint64_t until)
{
	while (cyc < until && !jam)
		step();
}

// A cold start with the cart in; its start vector is the menu's cas_loaded (rd)
static bool cold(const char *dir, const char *name, const uint8_t *file, uint32_t bytes)
{
	char path[512];
	int bad;
	snprintf(path, sizeof path, "%s/%s", dir, name);
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	os_name = name;
	xl = fread(os, 1, sizeof os, f) == sizeof os;
	fclose(f);
	memset(ram, 0, sizeof ram);
	CHECK(cas_mount(&tape, file_read, (void *)(uintptr_t)file, bytes) == CAS_OK && cas_boot(&tape, buf, &bad), "no boot tape");
	open_at = first_at = up_at = go_at = last_read = over_at = ser_load = ser_end = cyc = 0;
	vbi_at = 248 * 114;
	nmi = jam = false;
	nmien = nmist = irqen = orb = ddrb = pbctl = 0, irqst = portb = 0xFF, consol = 7, pactl = 0;
	rd5 = true;
	P = I_, S = 0xFF;
	PC = rd16(0xFFFC);
	return true;
}

// The made-up tape's program: LOAD $0480 (its end over the page CasBoot ran in), LOAD + 6 comes back to the boot with
// DOSVEC set, INIT is an RTS; then main reads C: (400 bytes asked for at $3000) and three records by SIOV itself
// (rec: Y the length, A the page), then one more. What came of each at R: Y as SIO or CIO left it. Around the first of the
// three, the frames it took and what CDTMV3 counted of them (the VBI's second stage: not with CRITIC on); after it, CRITIC on
// for two frames with DDEVIC still $60; CDTMF3 $FF over the one, 1 over the other; in the wait for the last, a key, whose IRQ (key) lasts until a VBI has come over it
#define R	0x5000
static const uint8_t prog[] = {
	0x00, 0x05, 0x80, 0x04, 0x98, 0x04, 0x08, 0x68, 0x8D, 0x00, 0x50, 0xA9, 0x9C,	// .byte 0,5; .word $0480,init; php ; $0486, LOAD + 6; pla; sta r; lda #<main
	0x85, 0x0A, 0xA9, 0x04, 0x85, 0x0B, 0xEE, 0x01, 0x50, 0x18, 0x60,	// sta $0A; lda #>main; sta $0B; inc r+1; clc; rts
	0xEE, 0x02, 0x50, 0x60,	// init inc r+2; rts
	0xA9, 0x0C, 0x8D, 0xFC, 0x02, 0xA2, 0x10, 0xA9, 0xB6, 0x8D, 0x54, 0x03,	// main lda #12; sta $02FC; ldx #$10; lda #<name; sta $0354
	0xA9, 0x05, 0x8D, 0x55, 0x03, 0xA9, 0x04, 0x8D, 0x5A, 0x03, 0xA9, 0x80,	// lda #>name; sta $0355; lda #4; sta $035A; lda #$80
	0x8D, 0x5B, 0x03, 0xA9, 0x03, 0x8D, 0x52, 0x03, 0x20, 0x56, 0xE4, 0x8C, 0x03, 0x50,	// sta $035B; lda #3; sta $0352; jsr $E456; sty r+3
	0xA9, 0x00, 0x8D, 0x54, 0x03, 0xA9, 0x30, 0x8D, 0x55, 0x03, 0xA9, 0x90,	// lda #0; sta $0354; lda #$30; sta $0355; lda #<400
	0x8D, 0x58, 0x03, 0xA9, 0x01, 0x8D, 0x59, 0x03, 0xA9, 0x07, 0x8D, 0x52, 0x03,	// sta $0358; lda #>400; sta $0359; lda #7; sta $0352
	0x20, 0x56, 0xE4, 0x8C, 0x04, 0x50, 0xAD, 0x58, 0x03, 0x8D, 0x05, 0x50,	// jsr $E456; sty r+4; lda $0358; sta r+5
	0xAD, 0x59, 0x03, 0x8D, 0x06, 0x50, 0xA9, 0x0C, 0x8D, 0x52, 0x03, 0x20, 0x56, 0xE4,	// lda $0359; sta r+6; lda #12; sta $0352; jsr $E456
	0xA9, 0xAB, 0x8D, 0x08, 0x02, 0xA9, 0x05, 0x8D, 0x09, 0x02, 0x20, 0xA4, 0x05,	// lda #<key; sta $0208; lda #>key; sta $0209; jsr frame
	0xA9, 0xC8, 0x8D, 0x1C, 0x02, 0xA9, 0xFF, 0x8D, 0x2A, 0x02, 0xA5, 0x14,	// lda #200; sta $021C; lda #$FF; sta $022A; lda $14
	0x8D, 0x11, 0x50, 0xA0, 0x28, 0xA9, 0x40, 0x20, 0x82, 0x05, 0x8C, 0x07, 0x50,	// sta r+17; ldy #40; lda #$40; jsr rec; sty r+7
	0x8E, 0x08, 0x50, 0xA5, 0x14, 0x38, 0xED, 0x11, 0x50, 0x8D, 0x11, 0x50,	// stx r+8; lda $14; sec; sbc r+17; sta r+17
	0xA9, 0xC8, 0xED, 0x1C, 0x02, 0x8D, 0x12, 0x50, 0xAD, 0x02, 0xD3, 0x8D, 0x09, 0x50,	// lda #200; sbc $021C; sta r+18; lda $D302; sta r+9
	0xAD, 0x2A, 0x02, 0x8D, 0x15, 0x50, 0xE6, 0x42, 0xA5, 0x42, 0x8D, 0x2A, 0x02,	// lda $022A; sta r+21; inc $42; lda $42; sta $022A
	0x20, 0xA4, 0x05, 0x20, 0xA4, 0x05, 0xC6, 0x42, 0xAD, 0x2A, 0x02, 0x8D, 0x16, 0x50,	// jsr frame; jsr frame; dec $42; lda $022A; sta r+22
	0xA0, 0x83, 0xA9, 0x41, 0x20, 0x82, 0x05, 0x8C, 0x0A, 0x50, 0xA0, 0x83,	// ldy #131; lda #$41; jsr rec; sty r+10; ldy #131
	0xA9, 0x42, 0x20, 0x82, 0x05, 0x8C, 0x0B, 0x50, 0xAD, 0x22, 0x02, 0x8D, 0x0C, 0x50,	// lda #$42; jsr rec; sty r+11; lda $0222; sta r+12
	0xAD, 0x23, 0x02, 0x8D, 0x0D, 0x50, 0xA0, 0x83, 0xA9, 0x43, 0x20, 0x82, 0x05,	// lda $0223; sta r+13; ldy #131; lda #$43; jsr rec
	0x8C, 0x0E, 0x50, 0xA9, 0xA5, 0x8D, 0x0F, 0x50, 0x4C, 0x7F, 0x05,	// sty r+14; lda #$A5; sta r+15; jmp *
	0x8C, 0xC1, 0x05, 0x8D, 0xBE, 0x05, 0xA2, 0x0B, 0xBD, 0xB9, 0x05, 0x9D, 0x00, 0x03,	// rec sty dcb+8; sta dcb+5; ldx #11; @ lda dcb,x; sta $0300,x
	0xCA, 0x10, 0xF7, 0xBA, 0x8E, 0x10, 0x50, 0x20, 0x59, 0xE4, 0x8A, 0xBA,	// dex; bpl @-; tsx; stx r+16; jsr $E459; txa; tsx
	0xEC, 0x10, 0x50, 0xF0, 0x02, 0xA2, 0x00, 0x60,	// cpx r+16; beq @+; ldx #0; @ rts
	0xA5, 0x14, 0xC5, 0x14, 0xF0, 0xFC, 0x60,	// frame lda $14; @ cmp $14; beq @-; rts
	0xEE, 0x13, 0x50, 0x20, 0xA4, 0x05, 0xEE, 0x14, 0x50, 0x68, 0x40,	// key inc r+19; jsr frame; inc r+20; pla; rti
	0x43, 0x3A, 0x9B, 0x60, 0x00, 0x52, 0x40, 0x00, 0x40, 0x03, 0x00, 0x83, 0x00,	// name .byte 'C:',$9B; dcb .byte $60,0,'R',$40; .word $4000; .byte 3,0; .word 131
	0x00, 0x00,	// .byte 0,0
};

static uint8_t file[1 << 20];
static uint32_t file_bytes;

static void chunk(const char *type, const uint8_t *data, uint16_t n)
{
	memcpy(&file[file_bytes], type, 4);
	file[file_bytes + 4] = (uint8_t)n, file[file_bytes + 5] = (uint8_t)(n >> 8);
	if (n)
		memcpy(&file[file_bytes + 8], data, n);
	file_bytes += 8u + n;
}

// a record: n bytes of 7i + seed (or the program's), for 128 with the OS's $55 $55 and control byte in front
static void record(uint8_t control, uint8_t seed, unsigned n, const uint8_t *data, bool spoil)
{
	uint8_t r[132] = { 0x55, 0x55, control }, *d = n == 128 ? r + 3 : r;
	for (unsigned i = 0; i < n; i++)
		d[i] = data ? data[i] : (uint8_t)(7 * i + seed);
	if (control == 0xFA)
		d[127] = 50;	// a part record: 50 bytes
	n += (unsigned)(d - r);
	r[n] = cas_checksum(r, n) ^ spoil;
	chunk("data", r, (uint16_t)(n + 1));
}

static bool is_data(uint16_t at, uint8_t seed, int n)
{
	for (int i = 0; i < n; i++)
		if (ram[at + i] != (uint8_t)(7 * i + seed))
			return false;
	return true;
}

static void made_up(const char *dir, const char *name)
{
	uint8_t boot[5 * 128] = { 0 };
	memcpy(boot, prog, sizeof prog);
	file_bytes = 0;
	chunk("FUJI", NULL, 0);
	for (int i = 0; i < 5; i++)
		record(0xFC, 0, 128, boot + 128 * i, false);
	record(0xFE, 0, 128, NULL, false);		// ... of part 1
	record(0xFC, 1, 128, NULL, false);
	record(0xFC, 2, 128, NULL, false);
	record(0xFA, 3, 128, NULL, false);
	record(0xFE, 0, 128, NULL, false);		// ... of the C: file
	record(0, 4, 40, NULL, false);
	record(0xFC, 5, 128, NULL, true);
	record(0xFC, 6, 128, NULL, false);
	for (cut = 0; cut <= CUTS && cold(dir, name, file, file_bytes); cut++) {
		int before = fails;
		quiet = cut < CUTS;
		key = true;
		run(60ull * 60 * FRAME);
		const uint8_t *r = &ram[R];
		CHECK(!jam && r[1] == 1 && r[2] == 1 && !(r[0] & C_), "part 1: LOAD + 6 %d times, INIT %d times, P $%02X, PC $%04X", r[1], r[2], r[0], PC);
		CHECK(r[15] == 0xA5, "the program isn't through: PC $%04X, %u records", PC, tape.served);
		CHECK(r[3] == 1 && r[4] == 0x88 && (r[5] | r[6] << 8) == 306, "C: open %d, get %d, %d bytes", r[3], r[4], r[5] | r[6] << 8);
		CHECK(is_data(0x3000, 1, 128) && is_data(0x3080, 2, 128) && is_data(0x3100, 3, 50), "C:'s data");
		CHECK(r[7] == 1 && r[8] && is_data(0x4000, 4, 40), "SIOV, 40 bytes: %d, S kept %d", r[7], r[8]);
		CHECK(r[9] == 0x3C, "the motor after it: $%02X", r[9]);
		CHECK(r[10] == SIO_CHECKSUM_ERROR && is_data(0x4103, 5, 128), "a wrong sum: %d", r[10]);
		CHECK(r[11] == 1 && is_data(0x4203, 6, 128), "the last record: %d", r[11]);
		CHECK(r[13] == TAPE_VBI >> 8 && ram[0x223] == 0xE4 && ram[0x222] == 0x5F, "VVBLKI after it $%02X%02X, in the end $%02X%02X", r[13], r[12], ram[0x223], ram[0x222]);
		CHECK(r[14] == SIO_TIMEOUT, "past the tape's end: %d", r[14]);
		CHECK(!ram[0x42] && ram[9] == 2 && ram[2] == 0x98 && ram[3] == 4, "CRITIC %d, BOOT? %d, CASINI $%02X%02X", ram[0x42], ram[9], ram[3], ram[2]);
		CHECK(first_at > open_at && first_at - open_at < 180 * FRAME && !timer3, "from C:'s open to its first request %d frames, timer 3 %s", (int)((first_at - open_at) / FRAME), timer3 ? "runs" : "out");
		CHECK(r[21] == 0xFF && r[22] == 1, "the program's own CDTMF3, $FF and 1: $%02X, $%02X", r[21], r[22]);
		CHECK(r[17] && r[17] == r[18], "the VBI's second stage in %d of a record's %d frames", r[18], r[17]);
		CHECK(r[19] == 1 && r[20] == 1, "the key's IRQ: %d begun, %d ended", r[19], r[20]);
		if (quiet) {
			bool failed = fails > before;
			quiet = false, fails = before;
			CHECK(failed, "all is well without %s", cuts[cut].what);
		}
	}
	cut = CUTS;
}

// What the OS's C: handler has when LOAD + 6 is called: BPTR, FTYPE, FEOF, WMODE, BLIM, its buffer
static void handler(uint8_t *h)
{
	memcpy(h, &ram[0x3D], 3), memcpy(h + 3, &ram[0x289], 2), memcpy(h + 5, &ram[0x3FD], CAS_BOOT_RECORD);
}

// The record after part 1, against what the OS's cassette boot makes of it: its own RBLOKV ($E47A), run on the same tape
static void after_part1(const char *dir, const char *name)
{
	static const struct { uint8_t control, spoil; } after[] = { { 0xFC, 0 }, { 0xFA, 0 }, { CAS_EOF, 0 }, { CAS_EOF, 1 }, { 0, 0 } };	// (0: none)
	static const uint8_t boot[128] = { 0, 1, 0x00, 0x30, 0x09, 0x30, 0x4C, 0x06, 0x30 };	// LOAD $3000; $3006 jmp *
	for (unsigned i = 0; i < sizeof after / sizeof after[0]; i++) {
		uint8_t got[5 + CAS_BOOT_RECORD], want[sizeof got];
		bool data;
		file_bytes = 0;
		chunk("FUJI", NULL, 0);
		record(0xFC, 0, 128, boot, false);
		if (after[i].control)
			record(after[i].control, 9, 128, NULL, after[i].spoil);
		if (!cold(dir, name, file, file_bytes))
			return;
		while (PC != 0x3006 && !jam && cyc < 60ull * 60 * FRAME)
			step();
		handler(got);
		cas_mount(&tape, file_read, file, file_bytes);
		cas_read_record(&tape, CAS_BOOT_RECORD, &ram[0x3FD], &data);
		ram[0x3D] = 1, ram[0x3E] = 0x80, ram[0x3F] = 0, ram[0x289] = 0, ram[0x28A] = 0x80;	// (as after part 1's last)
		memcpy(&ram[0x600], (const uint8_t[]){ 0x20, 0x7A, 0xE4, 0x4C, 0x03, 0x06 }, 6);	// jsr $E47A; jmp *
		over_at = 0, PC = 0x600;
		while (PC != 0x603 && !jam && cyc < 120ull * 60 * FRAME)
			step();
		handler(want);
		CHECK(PC == 0x603 && !memcmp(got, want, after[i].control ? sizeof got : 5), "a $%02X record after part 1%s: BPTR, FTYPE, FEOF, WMODE, BLIM %02X %02X %02X %02X %02X, the OS's %02X %02X %02X %02X %02X",
			after[i].control, after[i].spoil ? ", its sum wrong" : "", got[0], got[1], got[2], got[3], got[4], want[0], want[1], want[2], want[3], want[4]);
	}
}

int main(int argc, char **argv)
{
	static const char *roms[] = { "osa_ntsc.rom", "osb_ntsc.rom", "xl_rev2.rom" };
	int secs = 10, tapes = 0;
	for (int i = 2; i < argc; i++) {
		if (!strcmp(argv[i], "-secs")) {
			secs = atoi(argv[++i]);
			continue;
		}
		FILE *f = fopen(argv[i], "rb");
		file_bytes = f ? (uint32_t)fread(file, 1, sizeof file, f) : 0;
		if (f)
			fclose(f);
		tapes++;
		for (int k = 0; k < 3; k++) {
			if (!cold(argv[1], roms[k], file, file_bytes))
				continue;
			while (!jam && cyc < last_read + (uint64_t)secs * 60 * FRAME)	// (START tapped every 4 s, for a program that waits for it)
				consol = cyc / FRAME % 240 < 12 ? 6 : 7, run(cyc + FRAME);
			printf("%s: %u of %u records, from C:'s open to its first request %d frames, the last read at %.1f s; %s at $%04X, VVBLKI $%02X%02X, SDMCTL $%02X, SDLSTL $%02X%02X\n", os_name, tape.served,
				tape.records, open_at ? (int)((first_at - open_at) / FRAME) : 0, last_read / 1789773.0, jam ? "JAM" : "running", PC, ram[0x223], ram[0x222], ram[0x22F], ram[0x231], ram[0x230]);
			char out[600];
			snprintf(out, sizeof out, "%s-%.3s.ram", argv[i], os_name);
			if ((f = getenv("RAM_OUT") ? fopen(out, "wb") : NULL))
				fwrite(ram, 1, sizeof ram, f), fclose(f);
		}
	}
	for (int k = 0; !tapes && k < 3; k++) {
		int before = fails;
		os_name = NULL;
		made_up(argv[1], roms[k]);
		after_part1(argv[1], roms[k]);
		if (os_name)
			printf("test_tape: %s: %s\n", os_name, fails > before ? "FAIL" : "both parts, and not without each of TapeVbi's lines; the record after part 1 as the OS has it");
	}
	if (!cyc)
		printf("test_tape: no OS ROM in %s: not run\n", argv[1]);
	if (fails)
		printf("test_tape: %d FAILED\n", fails);
	return fails != 0;
}
