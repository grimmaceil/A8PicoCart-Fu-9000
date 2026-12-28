/**
 * The menu's file names and its drive list (up to 10 disks: D1:-D4:, then
 * disks 5-9 and 0, which only D1: gets in turn), the parts that need no
 * Pico: kept free of Pico SDK and FatFs headers so they can be unit tested
 * on a PC (tests/test_menu_names.c).
 *
 * The menu (A8PicoCart.asm) shows 34 characters of a name. Longer names are
 * shortened in the middle so the extension stays on the line; the menu asks
 * for the whole name of the highlighted entry and scrolls it.
 */

#ifndef __MENU_NAMES_H__
#define __MENU_NAMES_H__

#include <stdbool.h>
#include <stddef.h>

#define MENU_NAME_WIDTH		36	// characters of a name in the menu's list (columns 4-39)
#define MENU_TITLE_WIDTH	31	// ... and after "Starting " (Remember, a power-on): the rest of that row
#define MENU_LONG_NAME_MAX	217	// the whole name in the $D5xx window: $D502-$D5DA, a NUL after it
#define MENU_MARGIN_OFFSET	0x28	// GET_DIR_ENTRY: the 3 characters left of the name, after its 38 bytes ($D528)

// name in at most MENU_NAME_WIDTH characters. A longer one becomes
// head + '~' + tail, MENU_NAME_WIDTH characters in all: the tail is the
// extension (the last dot, not the name's first character, and 1-4
// characters after it) with the 3 characters before it, or the name's last
// 7 characters if it has no such extension.
// out: MENU_NAME_WIDTH + 1 bytes.
// The same in at most width characters (15 to MENU_NAME_WIDTH): menu_shorten.
// out: width + 1 bytes.
void menu_shorten(const char *name, size_t width, char *out);
static inline void menu_short_name(const char *name, char *out) { menu_shorten(name, MENU_NAME_WIDTH, out); }	// (one body: a call, not a second copy)

// name for the window: its first MENU_LONG_NAME_MAX characters.
// out: MENU_LONG_NAME_MAX + 1 bytes. Returns the length in out.
size_t menu_long_name(const char *name, char *out);

// The search's compare (scan_files): where strSearch first is in str, A-Z in
// any case; str for an empty strSearch, NULL if none. In place, no copies:
// the firmware links no malloc (strdup's heap was its one user).
char *stristr(const char *str, const char *strSearch);

// The drive list: the disk images (full paths) that MOUNT_ATR_400 mounts.
// The first four are drives D1: (path[0]) to D4:; the others (disks 5-9 and
// 0, the tenth) are no drives: D1: gets every disk of the list in turn (the
// SELECT key and auto-flip, atr_dev.h). The menu's '>' adds one, '<' removes
// the last.
#define DRIVE_LIST_MAX	10	// disks
#define DRIVE_LIST_DRIVES	4	// of them drives, D1:-D4:
#define DRIVE_PATH_MAX	256

typedef struct {
	int count;
	char path[DRIVE_LIST_MAX][DRIVE_PATH_MAX];
} drive_list_t;

// True for a disk image by its name: .ATR, .XFD or .ATX, any case.
bool drive_list_is_image(const char *path);

// The disk number (1-10) of path in the list, 0 if it isn't there. Paths
// compare without case (they are FAT paths).
int drive_list_find(const drive_list_t *list, const char *path);

// Adds path as the next disk. False, and no change, if it isn't a disk
// image, is in the list already, is too long, or the list is full.
bool drive_list_add(drive_list_t *list, const char *path);

// Removes the last disk. False if the list was empty.
bool drive_list_remove_last(drive_list_t *list);

// The 3 characters the menu shows left of a name: "DIR" for a folder,
// for a file in the drive list (drive = drive_list_find's) "D1:"-"D4:",
// then " 5:"-" 9:" and " 0:" for the tenth (no D: these aren't drives);
// "" for any other. out: 4 bytes.
void menu_margin(bool is_dir, int drive, char *out);

#endif
