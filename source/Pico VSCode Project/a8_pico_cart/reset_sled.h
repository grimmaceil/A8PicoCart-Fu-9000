/**
 * The reset sled: what the cartridge shows a 400/800 after its reset button
 * (docs/400-800-PORT.md, "The reset button"; A8PicoCart.asm, "THE RESET
 * SLED").
 *
 * The button resets only the Pico (its RUN pin). The Atari keeps running
 * the program it ran, with the cartridge gone from under it, and a
 * 400/800's RESET key is only an interrupt to the OS's warm start: the OS
 * then calls what the program left in CASINI and DOSINI (the menu's RESET
 * routine, which needs the menu's code in page 6; the SIO trap's hook in
 * the $D5xx window), and a 6502 stopped by a jam opcode ignores the key. So
 * the rebooted Pico doesn't show the menu's ROM at once. It shows the sled:
 * an 8K image, also read at $D500-$D5FF (its first page), that takes the
 * 6502 from any address in it to the sled's code, which tells the firmware
 * to show the menu's ROM (a write to $D5DF) and cold starts the Atari:
 *
 *   every page   NOP ... NOP, then at $xxFD: JMP $BFC0
 *   $BFC0        the sled's code, from the boot ROM (it's 6502 code, so it
 *                lives in A8PicoCart.asm: ResetSled)
 *   up to $BFF6  NOPs; $BFF7: JMP $BFC0
 *   $BFFA-$BFFF  the boot ROM's cartridge vectors: after RESET the OS finds
 *                a cartridge and calls its init address, which is in the
 *                sled like any other
 *
 * (A JMP entered at its second or third byte is CPY #$BF, or LAX $EAEA,Y on
 * a 6502: both go on into the next page's NOPs.)
 *
 * Kept free of Pico SDK headers so it can be unit tested on a PC
 * (tests/test_reset_sled.c, which runs the sled in a small 6502).
 */

#ifndef __RESET_SLED_H__
#define __RESET_SLED_H__

#include <stdbool.h>
#include <stdint.h>

#define RESET_SLED_SIZE		8192	// an 8K cartridge at $A000
#define RESET_SLED_BASE		0xA000

// in the boot ROM (keep in step with A8PicoCart.asm): 'S', the version, the
// code's length, then the code
#define RESET_SLED_HEADER	0x1FBD
#define RESET_SLED_VERSION	1
#define RESET_SLED_CODE		0x1FC0	// $BFC0
#define RESET_SLED_CODE_END	0x1FF7	// the code ends before this
#define RESET_SLED_VECTORS	0x1FFA	// $BFFA: CARTCS, CART, CARTFG, CARTAD

// The sled for the 8K boot ROM rom, into sled (RESET_SLED_SIZE bytes).
// False, and sled untouched: the ROM has no sled code this file knows, or
// isn't a cartridge the OS would call.
bool reset_sled_build(const uint8_t *rom, uint8_t *sled);

#endif
