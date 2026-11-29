/*
 * Host unit tests for reset_sled.c, what the cartridge shows a 400/800 after
 * its reset button: the sled is built from the real boot ROM (rom.h) and run
 * in a small 6502 from every address a 6502 can come to it at, at $A000-$BFFF
 * and through the $D5xx window. Each run must end at the OS's cold start with
 * interrupts off, having told the cartridge to show the menu's ROM (a write
 * to $D5DB) from RAM, and not read the cartridge after that: the test swaps
 * the menu's ROM in at that write, as the firmware does. And with one byte
 * of the six it copies to RAM misread on the way, at each read of them in
 * turn, it must still get there, with the right six bytes in RAM.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "reset_sled.h"
#include "rom.h"

static int fails = 0, cases = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; if (fails < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

#define COLDSV	0xE477
#define NMIEN	0xD40E
#define SIGNAL	(0xD500 | RESET_SLED_SIGNAL)

// ---- the machine: 64K of RAM, the cartridge at $A000-$BFFF and $D500-$D5FF ----
static uint8_t mem[65536], sled[RESET_SLED_SIZE];
static bool menu;		// the cartridge shows the menu's ROM (after the write to $D5DF)
static int signals, nmien_writes, late_reads, stray_writes;
static uint8_t nmien;
// one misread: the fault_at-th read (from 1) of the address range
// fault_from..fault_to gets a wrong byte (0: none); tail_reads counts them
static uint16_t fault_from, fault_to;
static int fault_at, tail_reads;

static bool in_cart(uint16_t a) { return (a >= 0xA000 && a < 0xC000) || (a & 0xFF00) == 0xD500; }

static uint8_t rd(uint16_t a)
{
	if (in_cart(a)) {
		if (menu) {
			late_reads++;
			return a >= 0xA000 && a < 0xC000 ? A8PicoCart_rom[a - 0xA000] : 0;
		}
		uint8_t v = a >= 0xA000 && a < 0xC000 ? sled[a - 0xA000] : sled[a & 0xFF];
		if (a >= fault_from && a <= fault_to && ++tail_reads == fault_at)
			v ^= 0x41;
		return v;
	}
	return mem[a];
}

static void wr(uint16_t a, uint8_t v)
{
	if (a == SIGNAL) {
		signals++;
		menu = true;
	}
	else if (a == NMIEN) {
		nmien = v;
		nmien_writes++;
	}
	else if (a >= 0x0100 && a < 0x0200)
		mem[a] = v;
	else
		stray_writes++;
}

// ---- a 6502 for the opcodes the sled has; runs from pc until COLDSV.
// Returns the steps taken, or 0 (lost) ----
static uint8_t A, X, Y, S;
static int Z, N, I;
static void nz(uint8_t v) { Z = v == 0; N = v >> 7; }

static int run6502(uint16_t pc)
{
	A = 0x5A; X = 0xA5; Y = 0x77; S = 0x42; I = 0; Z = N = 0;
	for (int steps = 1; steps < 100000; steps++) {
		if (pc == COLDSV)
			return steps;
		uint8_t op = rd(pc);
		uint8_t lo = 0, hi = 0;
		// (operands are fetched only by the instructions that have them: a
		// fetch from the cartridge after the write to $D5DF is an error)
		#define OPERAND1	lo = rd((uint16_t)(pc + 1))
		#define OPERAND2	OPERAND1; hi = rd((uint16_t)(pc + 2))
		#define ABS			((uint16_t)(lo | hi << 8))
		switch (op) {
		case 0xEA: pc += 1; break;									// NOP
		case 0x78: I = 1; pc += 1; break;							// SEI
		case 0x9A: S = X; pc += 1; break;							// TXS
		case 0xCA: X--; nz(X); pc += 1; break;						// DEX
		case 0xA2: OPERAND1; X = lo; nz(X); pc += 2; break;			// LDX #
		case 0xA9: OPERAND1; A = lo; nz(A); pc += 2; break;			// LDA #
		case 0xC0: OPERAND1; nz((uint8_t)(Y - lo)); pc += 2; break;	// CPY # (a JMP's second byte)
		case 0x10: OPERAND1; pc += 2; if (!N) pc = (uint16_t)(pc + (int8_t)lo); break;	// BPL
		case 0x4C: OPERAND2; pc = ABS; break;						// JMP
		case 0x8D: OPERAND2; wr(ABS, A); pc += 3; break;			// STA abs
		case 0xD0: OPERAND1; pc += 2; if (!Z) pc = (uint16_t)(pc + (int8_t)lo); break;	// BNE
		case 0xDD: OPERAND2; nz((uint8_t)(A - rd((uint16_t)(ABS + X)))); pc += 3; break;	// CMP abs,X
		case 0x9D: OPERAND2; wr((uint16_t)(ABS + X), A); pc += 3; break;	// STA abs,X
		case 0xBD: OPERAND2; A = rd((uint16_t)(ABS + X)); nz(A); pc += 3; break;	// LDA abs,X
		case 0xBF: OPERAND2; A = X = rd((uint16_t)(ABS + Y)); nz(A); pc += 3; break;	// LAX abs,Y (a JMP's third byte)
		default:
			return 0;
		}
	}
	return 0;	// never ended
}

static uint32_t rnd_state = 4711;
static uint8_t rnd8(void)
{
	rnd_state = rnd_state * 1664525u + 1013904223u;
	return (uint8_t)(rnd_state >> 24);
}

// one run from pc: the Atari's RAM is whatever a program left
static void run_from(uint16_t pc)
{
	for (unsigned i = 0; i < 65536; i++)
		mem[i] = rnd8();
	menu = false;
	signals = nmien_writes = late_reads = stray_writes = tail_reads = 0;
	nmien = 0xC0;
	cases++;
	int steps = run6502(pc);
	CHECK(steps > 0, "from $%04X: lost", pc);
	if (!steps)
		return;
	CHECK(signals == 1, "from $%04X: %d writes to $D5DB", pc, signals);
	CHECK(late_reads == 0, "from $%04X: %d reads of the cartridge after the write to $D5DB", pc, late_reads);
	CHECK(nmien_writes >= 1 && nmien == 0, "from $%04X: NMIEN = $%02X", pc, nmien);
	CHECK(I == 1, "from $%04X: interrupts on", pc);
	CHECK(S == 0xFF, "from $%04X: S = $%02X", pc, S);
	CHECK(stray_writes == 0, "from $%04X: %d writes outside the stack page", pc, stray_writes);
	// a page of NOPs and its JMP, the code's loop: well under a frame
	CHECK(steps < 400, "from $%04X: %d instructions", pc, steps);
}

int main(void)
{
	const uint8_t *rom = A8PicoCart_rom;
	_Static_assert(sizeof(A8PicoCart_rom) == RESET_SLED_SIZE, "rom.h must be an 8K ROM");

	// the real boot ROM has the sled's code, and the sled keeps its vectors
	memset(sled, 0x55, sizeof(sled));
	CHECK(reset_sled_build(rom, sled), "the boot ROM has no reset sled code");
	if (fails) {
		printf("test_reset_sled: FAILED\n");
		return 1;
	}
	unsigned len = rom[RESET_SLED_HEADER + 2];
	CHECK(memcmp(&sled[RESET_SLED_CODE], &rom[RESET_SLED_CODE], len) == 0, "code");
	// the ROM's flags: a cartridge the OS starts; init and start are the code
	CHECK(sled[0x1FFC] == rom[0x1FFC] && sled[0x1FFD] == rom[0x1FFD], "flags");
	CHECK(sled[0x1FFC] == 0 && (sled[0x1FFD] & 0x84) == 4, "not a cartridge the OS starts");
	uint16_t init = (uint16_t)(sled[0x1FFE] | sled[0x1FFF] << 8), start = (uint16_t)(sled[0x1FFA] | sled[0x1FFB] << 8);
	CHECK(init == RESET_SLED_BASE + RESET_SLED_CODE && start == init, "init $%04X, start $%04X", init, start);
	// the menu's own (what the OS calls with the menu's ROM in, and where
	// reset_routine and the rest are): in the sled too, further up
	uint16_t rom_init = (uint16_t)(rom[0x1FFE] | rom[0x1FFF] << 8), rom_start = (uint16_t)(rom[0x1FFA] | rom[0x1FFB] << 8);
	CHECK(rom_init >= 0xA000 && rom_init < 0xBFC0 && rom_start >= 0xA000 && rom_start < 0xBFC0, "the ROM's init $%04X, start $%04X", rom_init, rom_start);
	// the six bytes for the stack page: STA $D5DB, JMP COLDSV
	const uint8_t *tail = &rom[RESET_SLED_CODE + len - RESET_SLED_TAIL];
	CHECK(tail[0] == 0x8D && tail[1] == RESET_SLED_SIGNAL && tail[2] == 0xD5 && tail[3] == 0x4C &&
		tail[4] == (COLDSV & 0xFF) && tail[5] == COLDSV >> 8, "the code's last six bytes");
	// neither the window's signature (init looks for 'A8' at $D5FC) nor the
	// menu's "the cartridge is back" ($11 at $D500)
	CHECK(!(sled[0xFC] == 'A' && sled[0xFD] == '8') && sled[0] != 0x11, "the window looks like another mode's");

	// every address below the code: the NOPs, the JMPs and the two bytes
	// inside each JMP; and the window, up to its JMP (the two bytes inside
	// that one run on into $D600, not the cartridge's: nothing points there)
	for (unsigned a = 0xA000; a < RESET_SLED_BASE + RESET_SLED_CODE; a++)
		run_from((uint16_t)a);
	for (unsigned a = 0xD500; a <= 0xD5FD; a++)
		run_from((uint16_t)a);
	// the code from its start, the NOPs after it and the last JMP (not the
	// inside of the code's instructions or of that JMP, which runs on into
	// the vectors: nothing points there)
	run_from(RESET_SLED_BASE + RESET_SLED_CODE);
	for (unsigned a = RESET_SLED_BASE + RESET_SLED_CODE + len; a <= RESET_SLED_BASE + RESET_SLED_CODE_END; a++)
		run_from((uint16_t)a);
	// where the OS and programs come in: the cartridge's init and start
	// addresses, the SIO trap's IRQ and RESET hooks (AtrIrq $D500, AtrReset
	// $D5C0); the menu's RESET routine is somewhere in the ROM, covered above
	run_from(init);
	run_from(start);
	run_from(rom_init);
	run_from(rom_start);
	run_from(0xD500);
	run_from(0xD5C0);
	// after RESET the OS's call of init reads little of the cartridge: no
	// page of NOPs first
	menu = false;
	int direct = run6502(init);
	CHECK(direct > 0 && direct < 80, "from init: %d instructions", direct);

	// one of the six bytes misread, at each read of them in turn (the copy's
	// and the compare's): copied again, and the right bytes run
	fault_from = (uint16_t)(RESET_SLED_BASE + RESET_SLED_CODE + len - RESET_SLED_TAIL);
	fault_to = (uint16_t)(fault_from + RESET_SLED_TAIL - 1);
	fault_at = 0;
	run_from(init);
	int clean_reads = tail_reads;
	CHECK(clean_reads == 2 * RESET_SLED_TAIL, "%d reads of the six bytes, want %d", clean_reads, 2 * RESET_SLED_TAIL);
	for (fault_at = 1; fault_at <= clean_reads; fault_at++) {
		int before = fails;
		run_from(init);
		CHECK(memcmp(&mem[0x0100], tail, RESET_SLED_TAIL) == 0, "misread %d: the stack page's six bytes are wrong", fault_at);
		CHECK(tail_reads > clean_reads, "misread %d: not copied again (%d reads)", fault_at, tail_reads);
		if (fails != before)
			printf("  (with read %d of the six bytes misread)\n", fault_at);
	}
	fault_at = 0;

	// ROMs the firmware must not make a sled from
	static uint8_t bad[RESET_SLED_SIZE], out[RESET_SLED_SIZE];
	static const struct { int at; uint8_t v; const char *what; } spoil[] = {
		{ RESET_SLED_HEADER, 'T', "no 'S'" },
		{ RESET_SLED_HEADER + 1, RESET_SLED_VERSION + 1, "another version" },
		{ RESET_SLED_HEADER + 2, 0, "no code" },
		{ RESET_SLED_HEADER + 2, RESET_SLED_TAIL - 1, "code too short for its last six bytes" },
		{ RESET_SLED_HEADER + 1, 1, "the version that wrote $D5DF" },
		{ RESET_SLED_HEADER + 2, RESET_SLED_CODE_END - RESET_SLED_CODE + 1, "code too long" },
		{ 0x1FFC, 0xFF, "no cartridge ($BFFC)" },
		{ 0x1FFD, 0x00, "a cartridge the OS doesn't start" },
		{ 0x1FFD, 0x84, "a diagnostic cartridge" },
		{ 0x1FFF, 0x40, "init outside the cartridge" },
	};
	for (unsigned i = 0; i < sizeof(spoil) / sizeof(spoil[0]); i++) {
		memcpy(bad, rom, sizeof(bad));
		bad[spoil[i].at] = spoil[i].v;
		memset(out, 0x55, sizeof(out));
		cases++;
		CHECK(!reset_sled_build(bad, out), "%s: a sled was built", spoil[i].what);
		unsigned touched = 0;
		for (unsigned j = 0; j < sizeof(out); j++)
			touched += out[j] != 0x55;
		CHECK(touched == 0, "%s: %u bytes written", spoil[i].what, touched);
	}
	memset(bad, 0, sizeof(bad));
	cases++;
	CHECK(!reset_sled_build(bad, out), "an empty ROM: a sled was built");
	// code that tells the firmware somewhere else ($D5DF, as version 1 did)
	memcpy(bad, rom, sizeof(bad));
	bad[RESET_SLED_CODE + len - RESET_SLED_TAIL + 1] = 0xDF;
	cases++;
	CHECK(!reset_sled_build(bad, out), "code that writes $D5DF: a sled was built");
	// the longest code that fits is taken
	memcpy(bad, rom, sizeof(bad));
	bad[RESET_SLED_HEADER + 2] = RESET_SLED_CODE_END - RESET_SLED_CODE;
	memcpy(&bad[RESET_SLED_CODE_END - RESET_SLED_TAIL], tail, RESET_SLED_TAIL);
	cases++;
	CHECK(reset_sled_build(bad, out), "code up to the last JMP: refused");

	printf("test_reset_sled: %s (%d cases, %d failures)\n", fails ? "FAIL" : "PASS", cases, fails);
	return fails ? 1 : 0;
}
