/* types52.h - what the 5200's core and the 7800's (a7800/) share: the names of types, a line's cycles, a register write, the tables of a52_tab.c */
#ifndef TYPES52_H
#define TYPES52_H
#include "a5200.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16;

#define NCHORE	14
extern const u16 chores[NCHORE][2];		/* fields52.c: once a field: what is read (or a value, under $100), where it goes */

typedef struct {			/* a line's cycles: the CPU's n-th free cycle <-> ANTIC's cycle */
	u8 c[128];				/* free cycle -> cycle */
	u8 a4, a6, a12, a106, a107, a114;	/* cycle -> free cycle */
} lmap_t;

typedef struct { s16 x; u8 r, v; } ev_t;	/* a register write, done with the free cycle x of its line: r 0-31 GTIA, 32-47 ANTIC, 48-63 POKEY */
#define NEV 64

extern const u8 poly17[], poly9[]; extern const lmap_t lmaps[];	/* a52_tab.c */
#endif
