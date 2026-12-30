/* a78_open.c - an Atari 7800 game's session, core 0's side: the file's header, the board, the controllers. The fields, their two buffers and the loop are the 5200's
   (a5200/session52.h, fields52.c). The game stays in the flash. All variables of a7800/ lie in the arena behind the fields (memmap_custom.ld's .a78_ram), dead outside
   a session. Licence: GPL-3, as a78.c. */
#include <string.h>
#include "remember.h"
#include "vpad.h"
#include "a78.h"
#include "save.h"
#define S S7
static void late(void);
#define PORTS	(void)0
#define LATE late()
#define GOON S.newcol = 1	/* (grey or not) */
#include "../a5200/session52.h"
extern u8 __a52_start[], __a78_end[];	/* the arena as this session has it; there is room for the list behind it */
static u16 list[(0x80000 + 128 + 511) / 512];

/* size: the file's. The header (.a78, 128 bytes: atarimuseum's; bytes 53-54 the board, 57 bit 0 PAL) may be missing or say nothing of the banks: then by size */
const char *a78_open(uint8_t *ram, const uint16_t *l, uintptr_t b, uint32_t size)
{
	memcpy(__a78_end, l, sizeof list); memset(__a52_start, 0, __a78_end - __a52_start); memcpy(list, __a78_end, sizeof list);	/* (l lies where the fields will) */
	const u8 *h = (const u8 *)(b + (list[0] << 9)); int t = 0; u32 e;
	S.nl = 262; S.card.m = ram; S.card.out = 0xFF; S.card.pin = 12; S.stick = 255;
	if (!memcmp(h + 1, "ATARI7800", 9)) S.hdr = 128, size -= 128, t = h[53] << 8 | h[54], S.nl = h[57] & 1 ? 312 : 262;
	if (!size || size & 0xFFF || size > 0x80000) return "7800: wrong file size";
	if (t & 0x7020) return "7800: board not supported";		/* RAM in banks, Souper, bank sets */
	e = size + S.hdr - 128;
	switch (remember_crc32((const u8 *)(b + (list[e >> 9] << 9) + (e & 511)), 128)) {		/* by the last 128 bytes, headers that are wrong or missing in some copies */
	case 0xA01F5A94: case 0x8981BB0B: case 0x0D5BD67C: case 0x0BD23DA3: t = B_SG | B_RAM; break;		/* Summer Games, Winter Games, Impossible Mission, Tower Toppler */
	case 0xB5AFCA0B: case 0x652D544C: t = B_ACT; }		/* Double Dragon, Rampage */
	if (size <= 0xC000) t &= ~(B_SG | B_ACT | B_ABS | B_ROM4);
	else if (!(t & (B_SG | B_ACT | B_ABS))) t |= size == 0x24000 ? B_SG | B_ROM4 : B_SG;
	S.type = t; a78_init(list, b, size);
	fields_open(); vid_quit_req = 0;
	return 0;
}

/* SWCHA's pins: the sticks', the game's own outputs, the memory card's data. Port A is seldom written but for the card: from flash */
static void pins(void) { u8 v = S.oa | ~S.da; skey_pins(&S.card, v); S.swcha = S.stick & v & S.card.out; }
void a78_port(u32 a, u32 v) { if (a < 0x200) { if (S.dump) S.tp = NOW(); S.dump = v & 0x80; return; } if (a & 1) S.da = v; else S.oa = v; pins(); }

/* once a field; 1: ESC. Two buttons a stick, as the 7800's own has: fire is the left one, the second (SHIFT, SPACE for port 2, a Joy2B+'s) the right one. INPT0-3 are 1 when
   down, right before left; INPT4-5, either of a stick's, 0. START is RESET, SELECT SELECT, OPTION PAUSE; the difficulty switches stay at B */
static int inputs(void)
{
	u8 r[RAW_REGS];
	for (int i = 0; i < RAW_REGS; i++) r[i] = a52_raw[i];
	int k = key(); if (k == 0x1C) return 1;
	if (k == 0x3D) set.grey ^= 1, S.newcol = 1;		/* G: a black and white TV's picture. Fewer colours a line, so fewer pixels go without theirs */
	if (pad[0].sw) vpad_ports(r);
	vpad_scan(r, pad);
	int c = r[RAW_CONSOL]; S.stick = ~((pad[0].b & 0xF0) | pad[1].b >> 4); pins(); S.swchb = 0xF4 | (c & 3) | (c & 4) << 1;
	S.own |= vpad_paddles(&S.knob, r + RAW_POT0); for (int i = 0; i < 4; i++) S.pot[i] = S.own >> (i >> 1) & 1 ? r[RAW_POT0 + (i ^ 1)] : 0;		/* (INPT0 is pin 5's, POT1; the buttons are SWCHA's) */
	for (int i = 0; i < 2; i++) { int f = S.own >> i & 1 ? 0 : pad[i].b & 3; S.in[8 + 2 * i] = f >> 1 << 7; S.in[9 + 2 * i] = f << 7; S.in[12 + i] = f ? 0 : 0x80; }
	return 0;
}
/* a field that takes core 0 longer than the Atari shows one: the old one stays for another. When a whole field's time is lost, a frame of the game's goes by unseen: it keeps its speed and
   its music, and has fewer pictures */
static void late(void)
{
	static u32 due; u32 now = time_us_32(), len = S.nl > 262 ? 20000 : 16688; int d = now - (due += len);
	if (d < 0 || d > (int)len * 5) due = now;		/* (early: it waits for the Atari; far off: the start, a pause) */
	for (; now - due >= len; due += len) a78_skip();
}
void a78_main(void) { session(a78_field, CV_A78); }
