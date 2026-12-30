/* The memory card (savekey.c), a 24LC256 on two lines, by a console's side of them as the 2600's games drive it (AtariAge's i2c.inc): every bit a change of
   SWCHA or SWACNT. What the chip's data sheet says it does, no more. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "savekey.h"
set_t set;
static uint8_t mem[32768];
static skey_t k;
static int bad;
#define CHECK(x)	(void)((x) || (printf("FAIL line %d: %s\n", __LINE__, #x), bad++))
enum { SDA = 4, SCL = 8 };
static uint32_t v = 0xFF;			/* what the console drives: an input is 1 */
static void put(uint32_t to) { v = to, skey_pins(&k, v); }
static void sda(int b) { put(b ? v | SDA : v & ~SDA); }
static void scl(int b) { put(b ? v | SCL : v & ~SCL); }
static int line(void) { return v & k.out & SDA ? 1 : 0; }
static void start(void) { sda(1), scl(1), sda(0), scl(0); }
static void stop(void) { sda(0), scl(1), sda(1); }
static int out(int b)				/* a byte to the card: 1: it says it has it */
{
	for (int i = 7; i >= 0; i--)
		sda(b >> i & 1), scl(1), CHECK(line() == (b >> i & 1)), scl(0);
	sda(1), scl(1);
	int ack = !line();
	scl(0);
	return ack;
}
static int in(int more)
{
	int b = 0;
	sda(1);
	for (int i = 0; i < 8; i++)
		scl(1), b = b * 2 + line(), scl(0);
	sda(!more), scl(1), scl(0), sda(1);
	return b;
}
static int at(int a) { start(); return out(0xA0) && out(a >> 8) && out(a & 255); }

int main(void)
{
	memset(mem, 0xFF, sizeof mem);
	k = (skey_t){.m = mem, .out = 0xFF, .pin = 12};
	/* the usual test for one: the address, does it answer */
	start(), CHECK(out(0xA0)), stop();
	start(), CHECK(!out(0xA2)), CHECK(!out(0)), stop();			/* (another chip's address: not a word till the next start) */
	start(), CHECK(!out(0x50)), stop();
	/* a few bytes, back in one go, then from the next on without an address */
	CHECK(at(0x1234)), CHECK(out(0x5A) && out(0xA5) && out(0x00)), stop();
	CHECK(mem[0x1234] == 0x5A && mem[0x1235] == 0xA5 && !mem[0x1236] && mem[0x1237] == 0xFF && mem[0x1233] == 0xFF);
	CHECK(at(0x1234)), start(), CHECK(out(0xA1)), CHECK(in(1) == 0x5A), CHECK(in(1) == 0xA5), CHECK(in(0) == 0), stop();
	start(), CHECK(out(0xA1)), CHECK(in(0) == 0xFF), stop();
	/* a page is 64 bytes: a write goes round in it, a read goes on, over the end to 0; the address's top bit isn't one */
	CHECK(at(0x7FFE)), CHECK(out(1) && out(2) && out(3)), stop();
	CHECK(mem[0x7FFE] == 1 && mem[0x7FFF] == 2 && mem[0x7FC0] == 3 && mem[0] == 0xFF);
	mem[0] = 0x77;
	CHECK(at(0xFFFF)), start(), CHECK(out(0xA1)), CHECK(in(1) == 2), CHECK(in(0) == 0x77), stop();
	/* the master's "no more" lets go of the line at once: a start gets through while the next bit would be a 0 */
	mem[1] = 0, CHECK(at(0)), start(), CHECK(out(0xA1)), CHECK(in(0) == 0x77), CHECK(line()), stop(), CHECK(line());
	/* a start in the middle of a byte begins again */
	start(), sda(1), scl(1), scl(0), start(), CHECK(out(0xA0)), stop();
	/* every byte, everywhere */
	srand(1);
	static uint8_t want[32768];
	for (int i = 0; i < 32768; i++) want[i] = rand() >> 5;
	for (int p = 0; p < 32768; p += 64) { CHECK(at(p)); for (int i = 0; i < 64; i++) CHECK(out(want[p + i])); stop(); }
	CHECK(!memcmp(mem, want, sizeof mem));
	CHECK(at(0)), start(), CHECK(out(0xA1));
	for (int i = 0; i < 32768; i++) if (in(1) != want[i]) { CHECK(0); break; }
	in(0), stop();
	/* the other lines are none of its business; two sticks' worth of noise without a start leave it alone */
	for (int i = 0; i < 256; i++) put((i & 0xF3) | 12), CHECK(k.out == 0xFF);
	/* pulled out: nobody there, nothing kept; in again: as before */
	set.nocard = 1, start(), CHECK(!out(0xA0)), stop(), CHECK(!at(5)), CHECK(line());
	set.nocard = 0, stop(), CHECK(at(5)), stop(), CHECK(!memcmp(mem, want, sizeof mem));
	k.m = 0, start(), CHECK(!out(0xA0)), stop();					/* (no session with one) */
	printf("test_savekey (a 24LC256: its answers, pages, addresses, every byte, pulled out): %s\n", bad ? "FAIL" : "PASS");
	return bad != 0;
}
