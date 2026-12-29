#ifndef __LIST_H__
#define __LIST_H__
/**
 * The folder's list and the text reader with a tune going on (list.c), and what music.c gives them. (Not in music.h: ff.h's DIR is a register in spc.h.)
 */
#include "ff.h"
#include "menu_names.h"
#include "music.h"

// music.c, for the list
typedef struct { uint8_t file; char show[MENU_NAME_WIDTH + 1], alt[13]; } mus_name_t;		// an entry: 0 a folder; its name as the menu shows it; its 8.3 name
bool mus_next(DIR *d, FILINFO *f, mus_name_t *e);
int mus_before(const mus_name_t *a, const mus_name_t *b);
void mu_put(int y, int c, int w, const char *s, bool on);
const char *mu_walk(const char *s);
char *mus_time(char *p, unsigned s);
static inline const char *mus_from(void) { return mu.list[0] ? mu.list : mu.path; }		// the entry that was picked: the playlist, or the tune

// The list (list.c)
#define lst_at		((char *)cv.snd[1])		// the path of the entry in hand (of cv.snd the second half is the 2600's alone: it stays while a picture has mu.vis)
#define lst_base	(strrchr(lst_at, '/') + 1)
void lst_open(void), lst_new(void);	// the page with lst_at's entry; all of it drawn again
void lst_field(void);
int lst_key(uint8_t down, uint8_t k);

#endif
