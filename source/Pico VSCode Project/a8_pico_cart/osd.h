/**
 * The menu in a console game's pause: a band of text across the middle of the picture (osd.c; docs/superpowers/specs/2026-12-29-console-menu-design.md).
 * NES, Master System, Game Boy, 2600: session.h's pause loop draws it into a picture of its own, mode E's codes 0 and 3 (COLBK, COLPF2);
 * 5200, 7800: a5200/session52.h's, a field of its own too (fields52.c, fields_menu)
 */
#ifndef __OSD_H__
#define __OSD_H__

#include "cvideo.h"

#define OSD_LINE		9		// scan lines a line of text, 20 letters: all of a console's lines show, the NES's 20 in 180, the Game Boy's 16 in its 1:1 picture's 144
typedef struct { uint8_t y, n, sel, held; const char *said; } osd_t;		// (the pause loop's own, no .bss: all 0 is "none open") the band's first row and its rows; the item in
									// hand; what is down of stick and keys; Save prefs's answer

void osd_open(osd_t *o, int m);		// m: CV_NES (the Master System's too), CV_GB, CV_VCS, CV_A52, CV_A78: o->y, o->n
// a field of the pause: in (vpad.h's RAW_*) moves and changes, then the band into cv's picture. 0: stay, 1: the game goes on, 2: it ends
int  osd_field(osd_t *o, int m, vpad_t p[2], const uint8_t *in);
bool osd_key(uint8_t k);			// one of the menu's keys (KBCODE & 0x3F): the arrows, RETURN, SPACE

#endif
