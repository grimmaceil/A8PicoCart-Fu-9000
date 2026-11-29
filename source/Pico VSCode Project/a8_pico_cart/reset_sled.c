/**
 * The reset sled (see reset_sled.h).
 */

#include <string.h>
#include "reset_sled.h"

#define OP_NOP	0xEA
#define OP_JMP	0x4C
#define OP_STA	0x8D

static void put_jmp(uint8_t *at)
{
	at[0] = OP_JMP;
	at[1] = (RESET_SLED_BASE + RESET_SLED_CODE) & 0xFF;
	at[2] = (RESET_SLED_BASE + RESET_SLED_CODE) >> 8;
}

bool reset_sled_build(const uint8_t *rom, uint8_t *sled)
{
	const uint8_t *h = &rom[RESET_SLED_HEADER];
	unsigned len = h[2];
	if (h[0] != 'S' || h[1] != RESET_SLED_VERSION || len < RESET_SLED_TAIL || RESET_SLED_CODE + len > RESET_SLED_CODE_END)
		return false;
	// the code ends by telling the firmware, at the address it listens on
	const uint8_t *tail = &rom[RESET_SLED_CODE + len - RESET_SLED_TAIL];
	if (tail[0] != OP_STA || tail[1] != RESET_SLED_SIGNAL || tail[2] != 0xD5 || tail[3] != OP_JMP)
		return false;
	// the OS must find a cartridge to start ($BFFC = 0, $BFFD bit 2, not
	// bit 7: a diagnostic cartridge), with its init address in the sled
	const uint8_t *v = &rom[RESET_SLED_VECTORS];
	if (v[2] != 0 || (v[3] & 0x84) != 0x04 || v[5] < (RESET_SLED_BASE >> 8) || v[5] >= ((RESET_SLED_BASE + RESET_SLED_SIZE) >> 8))
		return false;
	memset(sled, OP_NOP, RESET_SLED_SIZE);
	for (unsigned page = 0; page + 256 < RESET_SLED_SIZE; page += 256)
		put_jmp(&sled[page + 256 - 3]);
	memcpy(&sled[RESET_SLED_CODE], &rom[RESET_SLED_CODE], len);
	put_jmp(&sled[RESET_SLED_CODE_END]);
	// the ROM's flags; init and start straight at the code (the ROM's own
	// init address is a page's worth of NOPs away from it)
	uint8_t *sv = &sled[RESET_SLED_VECTORS];
	sv[0] = sv[4] = (RESET_SLED_BASE + RESET_SLED_CODE) & 0xFF;
	sv[1] = sv[5] = (RESET_SLED_BASE + RESET_SLED_CODE) >> 8;
	sv[2] = v[2];
	sv[3] = v[3];
	return true;
}
