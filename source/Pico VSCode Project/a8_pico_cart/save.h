/**
 * A console game's battery RAM as a file: NAME.SAV beside the game, the RAM's plain bytes (a PC emulator's form), read at the session's start,
 * written at its end (save.c; docs/superpowers/specs/2026-12-28-game-saves-design.md)
 */
#ifndef __SAVE_H__
#define __SAVE_H__

#include <stdint.h>

extern uint32_t save_n;		// the RAM's bytes, 0: this session keeps none (set to 0 at every open, save_open's only setter: a game opened and never started leaves its own)

// The core has filled its RAM (ram, n bytes; 0: no battery): the save over it. path: the game's as the menu has it (8.3 names), 256 bytes that live till
// save_close: the save's own from here on. name: the game's long name
void save_open(char *path, const char *name, uint8_t *ram, uint32_t n);

// The session is over, core 1 in reset (a flash write): the RAM into the file, if it isn't as save_open left it. 0, or the menu's message (30
// characters at most): not saved, all as it was
const char *save_close(void);

#endif
