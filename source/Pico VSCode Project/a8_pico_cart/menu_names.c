/**
 * The menu's file names and its drive list: see menu_names.h.
 */

#include <string.h>
#include "menu_names.h"

#define TAIL_STEM	3	// characters kept before the extension
#define TAIL_PLAIN	7	// characters kept at the end of a name without one
#define EXT_MAX		4	// an extension: a dot and 1 to EXT_MAX characters

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool same_nocase(const char *a, const char *b)
{
	while (*a && lower((unsigned char)*a) == lower((unsigned char)*b))
		a++, b++;
	return *a == 0 && *b == 0;
}

void menu_short_name(const char *name, char *out)
{
	menu_shorten(name, MENU_NAME_WIDTH, out);
}

void menu_shorten(const char *name, size_t width, char *out)
{
	size_t len = strlen(name);
	if (len <= width) {
		memcpy(out, name, len + 1);
		return;
	}
	const char *dot = strrchr(name, '.');
	size_t ext = dot && dot != name ? len - (size_t)(dot - name) : 0;	// with the dot
	size_t tail = ext >= 2 && ext <= EXT_MAX + 1 ? TAIL_STEM + ext : TAIL_PLAIN;
	size_t head = width - 1 - tail;
	memcpy(out, name, head);
	out[head] = '~';
	memcpy(out + head + 1, name + len - tail, tail);
	out[width] = 0;
}

size_t menu_long_name(const char *name, char *out)
{
	size_t len = strlen(name);
	if (len > MENU_LONG_NAME_MAX)
		len = MENU_LONG_NAME_MAX;
	memcpy(out, name, len);
	out[len] = 0;
	return len;
}

char *stristr(const char *str, const char *strSearch)
{
	for (;; str++) {	// (a file's name, 255 characters at most: the plain n x m compare)
		size_t i = 0;
		while (strSearch[i] && lower((unsigned char)str[i]) == lower((unsigned char)strSearch[i]))
			i++;	// (str's NUL differs from any of strSearch's characters: it ends there)
		if (!strSearch[i])
			return (char *)str;
		if (!*str)
			return NULL;
	}
}

bool drive_list_is_image(const char *path)
{
	size_t len = strlen(path);
	if (len < 5 || path[len - 4] != '.')	// a name before the dot
		return false;
	char c = path[len - 5];
	if (c == '/' || c == '\\')
		return false;
	return same_nocase(path + len - 3, "ATR") || same_nocase(path + len - 3, "XFD")
		|| same_nocase(path + len - 3, "ATX");	// (as atari_cart.c's is_disk_file; a tape, .CAS, is no drive)
}

int drive_list_find(const drive_list_t *list, const char *path)
{
	for (int i = 0; i < list->count; i++)
		if (same_nocase(list->path[i], path))
			return i + 1;
	return 0;
}

bool drive_list_add(drive_list_t *list, const char *path)
{
	if (list->count >= DRIVE_LIST_MAX || strlen(path) >= DRIVE_PATH_MAX ||
			!drive_list_is_image(path) || drive_list_find(list, path))
		return false;
	strcpy(list->path[list->count++], path);
	return true;
}

bool drive_list_remove_last(drive_list_t *list)
{
	if (list->count <= 0)
		return false;
	list->path[--list->count][0] = 0;
	return true;
}

void menu_margin(bool is_dir, int drive, char *out)
{
	if (is_dir)
		strcpy(out, "DIR");
	else if (drive >= 1 && drive <= DRIVE_LIST_MAX) {
		out[0] = drive <= DRIVE_LIST_DRIVES ? 'D' : ' ';
		out[1] = (char)('0' + drive % 10);
		out[2] = ':';
		out[3] = 0;
	}
	else
		out[0] = 0;
}
