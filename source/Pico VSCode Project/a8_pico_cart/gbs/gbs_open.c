/**
 * The core gbs's files (gbs.h): a GBS's header read into gbs and mu. In flash: it runs once a file. A header may say anything: only a load address
 * outside the ROM is refused, whatever else it says gbs_mem.h's machine can bear.
 */
#include <string.h>
#include "gbs.h"

static void text(char *to, const char *s)		// 32 bytes, or to their NUL; "<?>": not known
{
	if (strncmp(s, "<?>", 3))
		strncat(to, s, 32);
}
const char *gbs_open(uint8_t *ram, uint32_t n)
{
	struct { char id[4]; uint8_t songs, first; uint16_t load, init, play, sp; uint8_t tma, tac; char title[32], author[32], rights[32]; } h;
	(void)n;					// (64K at least: memmap_custom.ld)
	if (mu.size <= sizeof h)
		return "GBS: cut short";
	mu_read(&h, 0, sizeof h);
	if (memcmp(h.id, "GBS\1", 4))
		return "GBS: not a GBS file";
	if (h.load < GBS_LOAD || h.load > 0x7FFF)
		return "GBS: bad load address";
	gbs = (gbs_t){ram, h.load, h.init, h.play, h.sp, h.tma, h.tac, (mu.size - sizeof h + h.load - 1) >> 14, 0};
	while (gbs.mask < gbs.last)
		gbs.mask = gbs.mask << 1 | 1;
	mu.songs = h.songs ? h.songs : 1, mu.song = h.first && h.first <= mu.songs ? h.first - 1 : 0, mu.voices = 4;
	text(mu.title, h.title), text(mu.author, h.author), strcpy(mu.kind, "Game Boy");
	return 0;
}
