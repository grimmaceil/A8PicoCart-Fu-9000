// Host test for menu_names.c: the menu's short names (the extension stays on
// the line), the whole name for the window, the search's compare, and the
// drive list (ten disks: D1:-D4:, then 5-9 and 0).
#include <stdio.h>
#include <string.h>
#include "menu_names.h"

static int fails;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } } while (0)

static const char *shortn(const char *name)
{
	static char out[MENU_NAME_WIDTH + 1 + 8];
	memset(out, '#', sizeof(out));	// (guard: nothing past the NUL)
	menu_short_name(name, out);
	for (size_t i = MENU_NAME_WIDTH + 1; i < sizeof(out); i++)
		if (out[i] != '#') { printf("FAIL: \"%s\" wrote past out[%d]\n", name, MENU_NAME_WIDTH); fails++; }
	return out;
}

int main(void)
{
	// the list's width: 36 characters (columns 4-39 of the menu's 40; 34 until v0.2.11)
	CHECK(MENU_NAME_WIDTH == 36 && 4 + MENU_NAME_WIDTH <= 40);
	// names that fit stay as they are
	CHECK(strcmp(shortn("DISK.ATR"), "DISK.ATR") == 0);
	CHECK(strcmp(shortn(""), "") == 0);
	CHECK(strcmp(shortn("1234567890123456789012345678901"), "1234567890123456789012345678901") == 0);
	CHECK(strcmp(shortn("123456789012345678901234567.atr"), "123456789012345678901234567.atr") == 0);
	CHECK(strcmp(shortn("Alice in Wonderland - Disk 1.atr"), "Alice in Wonderland - Disk 1.atr") == 0);	// (32: too long for the old 31)
	CHECK(strcmp(shortn("1234567890123456789012345678901234"), "1234567890123456789012345678901234") == 0);
	CHECK(strcmp(shortn("123456789012345678901234567890.atr"), "123456789012345678901234567890.atr") == 0);
	CHECK(strcmp(shortn("1234567890123456789012345678901.atr"), "1234567890123456789012345678901.atr") == 0);	// (35: too long for the old 34)
	CHECK(strcmp(shortn("12345678901234567890123456789012.atr"), "12345678901234567890123456789012.atr") == 0);
	// one too long: head ~ tail, 36 characters, the extension and the 3
	// characters before it kept
	CHECK(strcmp(shortn("123456789012345678901234567890123.atr"), "1234567890123456789012345678~123.atr") == 0);
	CHECK(strcmp(shortn("Alice in Wonderland (1985) - Disk 1.atr"), "Alice in Wonderland (1985) -~k 1.atr") == 0);
	CHECK(strcmp(shortn("Alice in Wonderland (1985) - Disk 2.atr"), "Alice in Wonderland (1985) -~k 2.atr") == 0);
	CHECK(strlen(shortn("Alice in Wonderland (1985) - Disk 1.atr")) == 36);
	CHECK(strcmp(shortn("A very long name that goes on and on and on (Side B).XEX"), "A very long name that goes o~ B).XEX") == 0);
	// extensions of 1 to 4 characters
	CHECK(strcmp(shortn("12345678901234567890123456789012345.c"), "123456789012345678901234567890~345.c") == 0);
	CHECK(strcmp(shortn("12345678901234567890123456789012345.atrx"), "123456789012345678901234567~345.atrx") == 0);
	// no extension, a dot at the end or the start, or more than 4 characters
	// after the last dot: the last 7 characters
	CHECK(strcmp(shortn("A folder with a long name and no extension"), "A folder with a long name an~tension") == 0);
	CHECK(strcmp(shortn("A folder with a long name and a dot at the end."), "A folder with a long name an~he end.") == 0);
	CHECK(strcmp(shortn(".a hidden sort of name with only that dot"), ".a hidden sort of name with ~hat dot") == 0);
	CHECK(strcmp(shortn("Version 1.2 of something long enough here"), "Version 1.2 of something lon~gh here") == 0);
	CHECK(strcmp(shortn("Name with.a long extension of all sorts"), "Name with.a long extension o~l sorts") == 0);
	// another width: "Starting " and the name on one row (Remember)
	{
		char t[MENU_TITLE_WIDTH + 1 + 4];
		memset(t, '#', sizeof(t));
		CHECK(MENU_TITLE_WIDTH == 31 && 9 + MENU_TITLE_WIDTH <= 40);
		menu_shorten("Alice in Wonderland (1985) - Disk 1.atr", MENU_TITLE_WIDTH, t);
		CHECK(strcmp(t, "Alice in Wonderland (19~k 1.atr") == 0 && t[MENU_TITLE_WIDTH + 1] == '#');
		menu_shorten("1234567890123456789012345678901", MENU_TITLE_WIDTH, t);
		CHECK(strcmp(t, "1234567890123456789012345678901") == 0);
		menu_shorten("A folder with a long name and no extension", MENU_TITLE_WIDTH, t);
		CHECK(strcmp(t, "A folder with a long na~tension") == 0);
	}
	// 255 characters (FatFs's longest)
	{
		char name[256];
		memset(name, 'x', 255);
		memcpy(name + 251, ".atr", 5);
		const char *s = shortn(name);
		CHECK(strlen(s) == 36 && s[28] == '~' && strcmp(s + 29, "xxx.atr") == 0);
		// the whole name: cut at the window's room
		char whole[MENU_LONG_NAME_MAX + 1 + 4];
		memset(whole, '#', sizeof(whole));
		CHECK(menu_long_name(name, whole) == MENU_LONG_NAME_MAX);
		CHECK(strlen(whole) == MENU_LONG_NAME_MAX && whole[MENU_LONG_NAME_MAX + 1] == '#');
		CHECK(memcmp(whole, name, MENU_LONG_NAME_MAX) == 0);
		CHECK(menu_long_name("Alice in Wonderland - Disk 1.atr", whole) == 32);
		CHECK(strcmp(whole, "Alice in Wonderland - Disk 1.atr") == 0);
		CHECK(menu_long_name("", whole) == 0 && whole[0] == 0);
	}
	// the window: the name and its NUL end before the handshake's bytes
	// ($D5DC-$D5DF), and the margin comes after a short name and its NUL
	// ($D502-$D526), its 4 bytes before the scan's map ($D560)
	CHECK(0x02 + MENU_LONG_NAME_MAX + 1 <= 0xDC);
	CHECK(0x02 + MENU_NAME_WIDTH + 1 <= MENU_MARGIN_OFFSET);
	CHECK(MENU_MARGIN_OFFSET == 0x28 && MENU_MARGIN_OFFSET + 4 <= 0x60);

	// disk images by name
	CHECK(drive_list_is_image("/GAMES/DISK.ATR"));
	CHECK(drive_list_is_image("/a.xfd"));
	CHECK(drive_list_is_image("b.Atr"));
	CHECK(drive_list_is_image("/GAMES/Necromancer.atx"));	// an ATX (VAPI) image is a disk
	CHECK(drive_list_is_image("c.ATX"));
	CHECK(!drive_list_is_image("/GAMES/Necromancer.cas"));	// a tape isn't
	{
		drive_list_t dl = { 0 };
		CHECK(drive_list_add(&dl, "/GAMES/A.ATR") && drive_list_add(&dl, "/GAMES/B.ATX") && dl.count == 2);
		CHECK(drive_list_find(&dl, "/games/b.atx") == 2);
		CHECK(!drive_list_add(&dl, "/GAMES/C.CAS") && dl.count == 2);
	}
	CHECK(!drive_list_is_image("/GAMES/GAME.XEX"));
	CHECK(!drive_list_is_image("/GAMES/ATR"));
	CHECK(!drive_list_is_image("/GAMES/.ATR"));
	CHECK(!drive_list_is_image(".ATR"));
	CHECK(!drive_list_is_image("/GAMES/DISK.ATR.TXT"));
	CHECK(!drive_list_is_image(""));

	// the drive list
	static drive_list_t list;
	CHECK(!drive_list_remove_last(&list) && list.count == 0);
	CHECK(drive_list_find(&list, "/A.ATR") == 0);
	CHECK(drive_list_add(&list, "/A.ATR") && list.count == 1);
	CHECK(!drive_list_add(&list, "/A.ATR") && list.count == 1);	// no duplicates
	CHECK(!drive_list_add(&list, "/a.atr") && list.count == 1);	// ... in any case
	CHECK(!drive_list_add(&list, "/GAME.XEX") && list.count == 1);	// disk images only
	CHECK(!drive_list_add(&list, "/FOLDER") && list.count == 1);
	CHECK(drive_list_add(&list, "/SUB/A.ATR") && list.count == 2);	// the same name elsewhere
	CHECK(drive_list_add(&list, "/B.XFD") && list.count == 3);
	CHECK(drive_list_add(&list, "/SUB/DEEPER/C.ATR") && list.count == 4);
	CHECK(DRIVE_LIST_MAX == 10 && DRIVE_LIST_DRIVES == 4);
	// on past the four drives: disks 5 to 10, and no more
	{
		static const char *more[] = { "/E.ATR", "/F.ATR", "/G.XFD", "/SUB/H.ATR", "/I.ATR", "/J.ATR" };
		for (int i = 0; i < 6; i++)
			CHECK(drive_list_add(&list, more[i]) && list.count == 5 + i && drive_list_find(&list, more[i]) == 5 + i);
		CHECK(!drive_list_add(&list, "/K.ATR") && list.count == 10);	// ten disks
		CHECK(!drive_list_add(&list, "/E.ATR") && list.count == 10);
		CHECK(drive_list_find(&list, "/j.atr") == 10 && drive_list_find(&list, "/K.ATR") == 0);
		CHECK(strcmp(list.path[9], "/J.ATR") == 0 && strcmp(list.path[4], "/E.ATR") == 0);
		// '<' takes the last one, back to the four
		for (int i = 9; i >= 4; i--)
			CHECK(drive_list_remove_last(&list) && list.count == i && drive_list_find(&list, more[i - 4]) == 0);
	}
	CHECK(drive_list_find(&list, "/A.ATR") == 1);
	CHECK(drive_list_find(&list, "/sub/a.atr") == 2);
	CHECK(drive_list_find(&list, "/B.XFD") == 3);
	CHECK(drive_list_find(&list, "/SUB/DEEPER/C.ATR") == 4);
	CHECK(drive_list_find(&list, "/E.ATR") == 0);
	CHECK(drive_list_find(&list, "/A.AT") == 0 && drive_list_find(&list, "/A.ATRX") == 0);
	CHECK(strcmp(list.path[0], "/A.ATR") == 0 && strcmp(list.path[3], "/SUB/DEEPER/C.ATR") == 0);
	CHECK(drive_list_remove_last(&list) && list.count == 3);
	CHECK(drive_list_find(&list, "/SUB/DEEPER/C.ATR") == 0);
	CHECK(drive_list_add(&list, "/E.ATR") && drive_list_find(&list, "/E.ATR") == 4);
	while (drive_list_remove_last(&list))
		;
	CHECK(list.count == 0 && drive_list_find(&list, "/A.ATR") == 0);
	{	// a path with no room
		char path[DRIVE_PATH_MAX + 8];
		memset(path, 'p', sizeof(path));
		path[0] = '/';
		strcpy(path + DRIVE_PATH_MAX - 4, ".ATR");	// DRIVE_PATH_MAX characters
		CHECK(!drive_list_add(&list, path) && list.count == 0);
		strcpy(path + DRIVE_PATH_MAX - 5, ".ATR");	// one fewer: fits with its NUL
		CHECK(drive_list_add(&list, path) && list.count == 1 && drive_list_find(&list, path) == 1);
	}

	// the search's compare (scan_files): a pointer into the name where the text first is, A-Z in any case, as the
	// strdup/strlwr/strstr it replaced; the result's place is the search's score (at the name's start: first)
	{
		const char *n = "Alice in Wonderland - Disk 1.ATR";
		CHECK(stristr(n, "aLICE") == n);	// mixed case, at the start
		CHECK(stristr(n, "WONDERland") == n + 9);
		CHECK(stristr(n, "disk 1.atr") == n + 22);	// at the end
		CHECK(stristr(n, "") == n);	// an empty text: the name's start (strstr's)
		CHECK(stristr("", "") != NULL && stristr("", "a") == NULL);
		CHECK(stristr("DISK", "disk1") == NULL && stristr("Disk 1.ATR", "Disk 1.ATRX") == NULL);	// longer than the name
		const char *r = "ddddiskk";
		CHECK(stristr(r, "DISK") == r + 3 && stristr(r + 4, "disk") == NULL);	// partial matches, then the real one
		CHECK(stristr("x[y]", "{Y}") == NULL && stristr("x@", "`") == NULL);	// letters only: '[' is not '{'
	}

	// the margin
	char m[4];
	menu_margin(true, 0, m);  CHECK(strcmp(m, "DIR") == 0);
	menu_margin(false, 0, m); CHECK(strcmp(m, "") == 0);
	menu_margin(false, 1, m); CHECK(strcmp(m, "D1:") == 0);
	menu_margin(false, 2, m); CHECK(strcmp(m, "D2:") == 0);
	menu_margin(false, 3, m); CHECK(strcmp(m, "D3:") == 0);
	menu_margin(false, 4, m); CHECK(strcmp(m, "D4:") == 0);
	// disks 5 to 10 aren't drives: no D, and the tenth is 0
	menu_margin(false, 5, m); CHECK(strcmp(m, " 5:") == 0);
	menu_margin(false, 6, m); CHECK(strcmp(m, " 6:") == 0);
	menu_margin(false, 7, m); CHECK(strcmp(m, " 7:") == 0);
	menu_margin(false, 8, m); CHECK(strcmp(m, " 8:") == 0);
	menu_margin(false, 9, m); CHECK(strcmp(m, " 9:") == 0);
	menu_margin(false, 10, m); CHECK(strcmp(m, " 0:") == 0);
	menu_margin(false, 11, m); CHECK(strcmp(m, "") == 0);
	menu_margin(false, -1, m); CHECK(strcmp(m, "") == 0);
	menu_margin(true, 5, m);  CHECK(strcmp(m, "DIR") == 0);

	printf("menu_names: %s\n", fails ? "FAILED" : "all tests passed");
	return fails != 0;
}
