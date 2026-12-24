/**
 * The same harness on a Cortex-M0+ (run.sh arm): arm.mjs runs it in rp2040js, all code in RAM as the cart's overlay has it, the ROM
 * in flash through the cache. BKPTs tell arm.mjs where a frame's time starts (1) and ends (2); 3: the core is back after its quit
 * (1 and 3: r0 the hashes, host.c's); 4: FAIL, 5: the file is refused (r0 the message).
 */
#include "host.c"

#ifndef TELL	// (tests/margin/play.h has its own, for the real Pico)
#define BASE	0x10400000
#define CFG		((const struct { uint32_t size, frames, mach; char script[]; } *)0x13000000)	// arm.mjs's, read past the cache
#define TELL(n, a) do { register uint32_t r0 __asm("r0") = (uint32_t)(a); __asm volatile("bkpt " #n : : "r"(r0) : "memory"); } while (0)
#endif

static vid_field_t field;

// a frame's time ends after what session.c makes of it, the lists of its two views and the records (0.16 ms; the 2600's 0.10): a field
// is late on them too. The NES's busy times behind the gate's x 1.10 leave them out (session.h, ns_frame), as /GBTIME.TXT and
// /A26TIME.TXT will
int cv_frame(void)
{
	cv_dlist(cv.top + NES_DL_AT, cv.y0, cv.ny), cv_dlist(cv.bot + NES_DL_AT, cv.y0, cv.ny);
	cv_build_field(&field, VID_LINES_NTSC, VCS, false);
	TELL(2, 0);
	const char *e = drawn();
	if (e)
		TELL(4, e);
	int quit = next();
	TELL(1, hash);
	return quit;
}

int main(void)
{
	frames = CFG->frames, mach = CFG->mach, script = CFG->script;
	const char *e = start(BASE, CFG->size);
	if (e)
		TELL(5, e);
	TELL(1, hash);
#if VCS
	vcs_main();
#else
	gb_main();
#endif
	if (!over)
		TELL(4, "the core came back before a quit");
	TELL(3, hash);
	for (;;);
}

__attribute__((section(".start"), naked)) void entry(void)
{
	__asm volatile("ldr r0, =0x20042000\n mov sp, r0\n ldr r0, =main\n bx r0\n .ltorg");
}
