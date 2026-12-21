/**
 * The NES cartridge's pure C side, no SDK (nes_video.c), and the C interface
 * between the emulator's platform code (nes/nes_port.cpp, C++) and the
 * firmware (atari_cart.c) or the host test (tests/nes/nes_host.cpp).
 *
 * Design: docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md.
 */
#ifndef __NES_VIDEO_H__
#define __NES_VIDEO_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// called by nes_port.cpp; defined in atari_cart.c (firmware) and tests/nes/nes_host.cpp (host)
void *nes_alloc(unsigned n);				// the emulator's RAM, from cart_ram; never freed
void nes_line(int y, const uint16_t *px);	// a drawn NES line (y 4-235), 256 grey levels 0-15 (bit 15: backdrop mark)
void nes_sound(int raw);					// one sample a NES scan line: upstream's mix weights, no DC blocker
int  nes_frame(uint8_t pad[2], int drawn);	// once a NES frame: publishes a field, waits for room; 1 = quit
// called by the firmware; defined in nes_port.cpp
int  nes_start(const uint8_t hdr[16], const uintptr_t *sec, uint8_t *chr, uint8_t *piece);
											// hdr: the file's first 16 bytes; sec[k]: where file sector k (512 bytes) is in memory;
											// chr: 8,192 bytes of RAM for the graphics; piece: 512 bytes of RAM. 0 ok
void nes_main(void);						// InfoNES_Cycle(): returns when nes_frame returned 1
// the program ROM read in place; defined in nes_video.c, read by K6502_rw.h (which includes nes_video.h)
extern uintptr_t nes_prg[65];				// the byte at CPU address a ($8000-$FFFF): *(const uint8_t *)(nes_prg[(a - 0x7FF0) >> 9] + a)
void nes_map(const uintptr_t *sec, unsigned prg16k, uint8_t *piece);	// fills nes_prg from the file's sector addresses

#ifdef __cplusplus
}
#endif

#endif
