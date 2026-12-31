/* The NES's core (FW/nes) on a simulated Cortex-M0+, and the same frames on the PC: run_arm.sh. arm.mjs's contract: BKPT 1 a frame's time starts, 2 it ends, 3 done,
   5 refused; all of it in RAM as in the cart, the game in flash behind a scattered list (SLOT). The pads: Start at 310, 610 ... for 10 frames as nes_host, from 400 on
   right and A, half of each second. The sums: every picture's bytes (both fields'), every line's level */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nes/nes.h"
#define SLOT(k)	(((k) * 2657 + 11) & 8191)
#ifdef __arm__
struct cfg { uint32_t size, frames, mach; char script[1]; };
#define CFG		((const struct cfg *)0x13000000)
#define BASE	0x10400000
#define TELL(c, a) do { register uint32_t r0 __asm("r0") = (uint32_t)(a); __asm volatile("bkpt " #c : : "r"(r0) : "memory"); } while (0)
int puts(const char *s) { (void)s; return 0; }
__attribute__((section(".start"), naked)) void entry(void) { __asm volatile("ldr r0, =0x20042000\n mov sp, r0\n ldr r0, =main\n bx r0\n .ltorg"); }
#else
static struct { uint32_t size, frames; } cfg;
static uint8_t flash[8192 * 512];
#define CFG		(&cfg)
#define BASE	((uintptr_t)flash)
#define TELL(c, a) do { if (c == 5) { printf("refused: %s\n", (const char *)(uintptr_t)(a)); exit(3); } } while (0)
#endif
static uint8_t A[240][40], B[240][40];
static uint32_t hash[4] = {0x811C9DC5, 0x811C9DC5}, frames;
static int32_t mean;
set_t set;
void nes_line(int y, const uint16_t *px) { nes_pack(px, A[y], B[y]); }
void nes_line2(int y, const uint16_t *px) { nes_pack2(px, A[y], B[y]); }
void nes_sound(int raw) { hash[1] = (hash[1] ^ nes_level(&mean, raw)) * 16777619u; }
int nes_frame(uint8_t pad[2], int drawn)
{
	TELL(2, 0);
	pad[0] = frames >= 310 && (frames - 310) % 300 < 10 ? 8 : frames >= 400 && frames % 60 < 30 ? 0x81 : 0;
	pad[1] = 0;
	if (drawn) for (const uint8_t *a = A[0], *b = B[0], *z = a + sizeof A; a < z; a += 7, b += 7) hash[0] = (hash[0] ^ *a ^ *b << 8) * 16777619u;
	hash[2] = frames; TELL(1, hash);
	return ++frames == CFG->frames;
}
int main(int argc, char **argv)
{
	static uint16_t list[NES_SECTORS]; static uint8_t hdr[16], d[NES_DL_MAX];
#ifndef __arm__
	static uint8_t rom[NES_FILE_MAX + 1]; FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL; if (!f) return 2;
	cfg.size = fread(rom, 1, sizeof rom, f), cfg.frames = atoi(argv[2]);
	for (unsigned k = 0; k * 512 < cfg.size; k++) memcpy(flash + 512 * SLOT(k), rom + 512 * k, 512);
#else
	(void)argc, (void)argv;
#endif
	for (unsigned k = 0; k * 512 < CFG->size; k++) list[k] = SLOT(k);
	memcpy(hdr, (const void *)(BASE + SLOT(0) * 512), 16);
	const char *e = nes_check(hdr, CFG->size); if (e) TELL(5, e);
	nes_dlist(d, 0);
	nes_start(hdr, list, BASE);
	TELL(1, hash); nes_main(); TELL(3, hash);
#ifndef __arm__
	printf("%u frames, pictures %08x, sound %08x\n", (unsigned)frames, hash[0], hash[1]); return 0;
#endif
	for (;;);
}
