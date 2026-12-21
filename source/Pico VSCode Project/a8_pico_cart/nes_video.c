/**
 * The NES cartridge's pure C side, no SDK: see nes_video.h.
 */
#include <string.h>
#include "nes_video.h"

/*
 The program ROM is read in place from the cart's flash file system, 512
 bytes at a time, the way the cartridge engine reads a cartridge (bigcart.h,
 "the engine": a word a 512-byte piece, the piece's address less its offset).
 A read is one table load and one add, as the upstream bank lookup it
 replaces. File sector k holds the file's bytes 512k on; the program starts
 16 bytes in (the iNES header), so CPU address a is file byte a - $8000 + 16,
 in sector (a - $7FF0) >> 9, and entry k = sec[k] - 512k + 16 - $8000. A 32K
 program: entries 0-64 (64: $FFF0-$FFFF, the vectors, the last 16 bytes; the
 graphics follow them in that sector). A 16K program is at $8000 and again at
 $C000: entries 33-64 read sectors 1-32 again, $4000 higher, and entry 32
 ($BFF0-$C1EF) is where the two copies meet, the program's last 16 bytes
 (sector 32's first) then its first 496 (sector 0's from byte 16): a piece
 put together in RAM.
*/
uintptr_t nes_prg[65];

void nes_map(const uintptr_t *sec, unsigned prg16k, uint8_t *piece)
{
	unsigned m = prg16k == 1 ? 33 : 65;	// the first entry of the $C000 copy
	for (unsigned k = 0; k < 65; k++) {
		unsigned s = k < m ? k : k - 32;	// the file sector
		nes_prg[k] = sec[s] - 512 * s + 16 - (k < m ? 0x8000 : 0xC000);
	}
	if (m == 33) {
		memcpy(piece, (const uint8_t *)sec[32], 16);
		memcpy(piece + 16, (const uint8_t *)sec[0] + 16, 496);
		nes_prg[32] = (uintptr_t)piece - 0xBFF0;
	}
}
