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

// The session is over, or paused (the menu's Save prefs: core 1 goes on beside the flash write, all it runs and reads is in RAM): the RAM into the file, if it isn't as save_open or
// the last save_close left it. 0, or the menu's message (30
// characters at most): not saved, all as it was
const char *save_close(void);

// What the user has set, for every game and tune: one block, /SETTINGS.SAV (its bytes and their CRC, for this layout alone), read as a session opens, written after its end
// if it differs. A 2600's switches and what is in a port aren't here: a game's own
typedef struct {				// the music player's, for every tune
	int8_t eq[7];		// the equalizer's: 62 Hz to 4 kHz, an octave each, -6 to 6, 2 dB a step
	uint8_t on, high, low, loop, saver;	// the equalizer; the two filters' corners, 0 off (music.c's lists); a tune again and again; the phosphor saver: music.c's saver_min[]
} mus_set_t;
typedef struct {
	mus_set_t mus;
	uint8_t aspect, sharp;		// NES, Master System: the aspect view (Z); the normal view's other blend (X)
	uint8_t gb_size, gb_light;	// Game Boy: 1: 1:1 (Z); the brightness, 0-4 (- =)
	uint8_t grey;				// 7800: a black and white TV's picture (G)
	uint8_t nocard;				// 2600, 7800: the memory card is out (savekey.h)
} set_t;
#define SET_FIRST	{.gb_light = 3}
extern set_t set;				// (cvideo.c)
#define mus_set		set.mus
void set_load(void);
const char *set_save(void);		// as save_close

#endif
