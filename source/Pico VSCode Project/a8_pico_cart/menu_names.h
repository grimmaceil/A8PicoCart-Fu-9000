/**
 * The menu's file names and its drive list (D1:-D4:), the parts that need no
 * Pico: kept free of Pico SDK and FatFs headers so they can be unit tested
 * on a PC (tests/test_menu_names.c).
 *
 * The menu (A8PicoCart.asm) shows 31 characters of a name. Longer names are
 * shortened in the middle so the extension stays on the line; the menu asks
 * for the whole name of the highlighted entry and scrolls it.
 */

#ifndef __MENU_NAMES_H__
#define __MENU_NAMES_H__

#include <stdbool.h>
#include <stddef.h>

#define MENU_NAME_WIDTH		31	// characters of a name in the menu's list
#define MENU_LONG_NAME_MAX	217	// the whole name in the $D5xx window: $D502-$D5DA, a NUL after it
#define MENU_MARGIN_OFFSET	0x22	// GET_DIR_ENTRY: the 3 characters left of the name, after its 32 bytes

// name in at most MENU_NAME_WIDTH characters. A longer one becomes
// head + '~' + tail, MENU_NAME_WIDTH characters in all: the tail is the
// extension (the last dot, not the name's first character, and 1-4
// characters after it) with the 3 characters before it, or the name's last
// 7 characters if it has no such extension.
// out: MENU_NAME_WIDTH + 1 bytes.
void menu_short_name(const char *name, char *out);

// name for the window: its first MENU_LONG_NAME_MAX characters.
// out: MENU_LONG_NAME_MAX + 1 bytes. Returns the length in out.
size_t menu_long_name(const char *name, char *out);

// The drive list: the disk images (full paths) that MOUNT_ATR_400 mounts as
// D1: (path[0]) to D4:. The menu's '+' adds one, '-' removes the last.
#define DRIVE_LIST_MAX	4
#define DRIVE_PATH_MAX	256

typedef struct {
	int count;
	char path[DRIVE_LIST_MAX][DRIVE_PATH_MAX];
} drive_list_t;

// True for a disk image by its name: .ATR, .XFD or .ATX, any case.
bool drive_list_is_image(const char *path);

// The drive number (1-4) of path in the list, 0 if it isn't there. Paths
// compare without case (they are FAT paths).
int drive_list_find(const drive_list_t *list, const char *path);

// Adds path as the next drive. False, and no change, if it isn't a disk
// image, is in the list already, is too long, or the list is full.
bool drive_list_add(drive_list_t *list, const char *path);

// Removes the last drive. False if the list was empty.
bool drive_list_remove_last(drive_list_t *list);

// The 3 characters the menu shows left of a name: "DIR" for a folder,
// "D1:"-"D4:" for a file in the drive list (drive = drive_list_find's),
// "" for any other. out: 4 bytes.
void menu_margin(bool is_dir, int drive, char *out);

#endif
