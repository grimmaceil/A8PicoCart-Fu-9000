// Host test for remember.c: the record Remember keeps in two flash sectors
// (its bytes, its CRC, the newer of two, a write cut short, other versions,
// paths that are too long), and what is written when (the other sector, the
// next sequence number, nothing for a state that's already there).
// And what the Pico starts with: the record's state, or after the cart's
// button nothing, with the record still to be switched off. The printer
// switch: the record's flags bit 2 means off (so older records read as on),
// and the switch is kept in RAM through every reset but a power-on.
#include <stdio.h>
#include <string.h>
#include "remember.h"

static int fails;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); fails++; } } while (0)

// the two flash sectors, erased
static uint8_t flash[REMEMBER_SECTORS][REMEMBER_SECTOR_SIZE];
static int erases[REMEMBER_SECTORS];

static void flash_erase_all(void)
{
	memset(flash, 0xFF, sizeof(flash));
	erases[0] = erases[1] = 0;
}

// as the firmware's strike: program a page over the sector's start, no
// erase (bits only go from 1 to 0)
static void flash_strike(int sector, const uint8_t *page)
{
	for (int i = 0; i < REMEMBER_STRIKE_SIZE; i++)
		flash[sector][i] &= page[i];
}

// the firmware's forgetting after the cart's button: the records struck out,
// the older first; stop_after: power lost after that many (-1: none).
// Returns the sectors struck, in order, as a number: 0 none, 1 "0", 2 "1",
// 12 "0 then 1", 21 "1 then 0"
static int strike(int stop_after)
{
	int sectors[REMEMBER_SECTORS], order = 0;
	uint8_t page[REMEMBER_STRIKE_SIZE];
	int n = remember_strike_plan(flash[0], flash[1], sectors);
	remember_strike_page(page);
	for (int i = 0; i < n && i != stop_after; i++) {
		flash_strike(sectors[i], page);
		order = order * 10 + sectors[i] + 1;
	}
	return order;
}

// as the firmware's write: erase the sector, program the record's pages;
// cut: only the first cut bytes get programmed (power lost), -1 = all
static void flash_write(int sector, const uint8_t *record, int cut)
{
	memset(flash[sector], 0xFF, REMEMBER_SECTOR_SIZE);
	erases[sector]++;
	memcpy(flash[sector], record, cut < 0 ? REMEMBER_PROGRAM_SIZE : (size_t)cut);
}

// the firmware's "remember this": plan, and write if there's something to
static int store(const remember_state_t *want)
{
	uint8_t record[REMEMBER_PROGRAM_SIZE];
	int sector = remember_plan(flash[0], flash[1], want, record);
	if (sector >= 0)
		flash_write(sector, record, -1);
	return sector;
}

static remember_state_t state_of(bool remember, bool basic, int kind, const char *item, int drives, ...)
{
	remember_state_t s;
	memset(&s, 0, sizeof(s));
	s.remember = remember;
	s.basic = basic;
	s.printer = true;	// (as it is unless P was pressed)
	s.kind = (uint8_t)kind;
	strcpy(s.item, item);
	const char *names[DRIVE_LIST_MAX] = { "/GAMES/DISK1.ATR", "/GAMES/DISK2.ATR", "/D3.XFD", "/A/B/C/DISK4.ATR",
		"/GAMES/DISK5.ATR", "/GAMES/DISK6.ATR", "/D7.XFD", "/A/B/C/DISK8.ATR", "/GAMES/DISK9.ATR", "/GAMES/DISK10.ATR" };
	for (int i = 0; i < drives; i++)
		strcpy(s.drives.path[i], names[i]);
	s.drives.count = drives;
	return s;
}

static bool same_state(const remember_state_t *a, const remember_state_t *b)
{
	if (a->remember != b->remember || a->basic != b->basic || a->printer != b->printer || a->bank3_off != b->bank3_off || a->kind != b->kind ||
			a->car_type != b->car_type || strcmp(a->item, b->item) || a->drives.count != b->drives.count)
		return false;
	for (int i = 0; i < a->drives.count; i++)
		if (strcmp(a->drives.path[i], b->drives.path[i]))
			return false;
	return true;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void put_crc(uint8_t *rec)
{
	uint32_t c = remember_crc32(rec, REMEMBER_RECORD_SIZE - 4);
	for (int i = 0; i < 4; i++)
		rec[REMEMBER_RECORD_SIZE - 4 + i] = (uint8_t)(c >> (8 * i));
}

// A version 1 record, as the firmware before the ten-disk list wrote it
// (remember.h: 1300 bytes, 4 paths, the CRC at 1296), made here by hand:
// REMEMBER_V1_PROGRAM bytes, $FF after the record
#define REMEMBER_V1_PROGRAM	1536
static void make_v1(uint8_t *rec, uint32_t seq, uint8_t flags, uint8_t kind, const char *item, int drives, const char *const *paths)
{
	memset(rec, 0xFF, REMEMBER_V1_PROGRAM);
	memset(rec, 0, 1300);
	memcpy(rec, "A8RM", 4);
	rec[4] = 1;
	rec[6] = 1300 & 0xFF;
	rec[7] = 1300 >> 8;
	for (int i = 0; i < 4; i++)
		rec[8 + i] = (uint8_t)(seq >> (8 * i));
	rec[12] = flags;
	rec[13] = kind;
	rec[14] = (uint8_t)drives;
	strcpy((char *)rec + 16, item);
	for (int i = 0; i < drives && i < 4; i++)
		strcpy((char *)rec + 272 + 256 * i, paths[i]);
	uint32_t c = remember_crc32(rec, 1296);
	for (int i = 0; i < 4; i++)
		rec[1296 + i] = (uint8_t)(c >> (8 * i));
}

static void put_v1_crc(uint8_t *rec)
{
	uint32_t c = remember_crc32(rec, 1296);
	for (int i = 0; i < 4; i++)
		rec[1296 + i] = (uint8_t)(c >> (8 * i));
}

// records of version 1 must still read, and stay until the state changes
static void test_v1(void)
{
	static const char *const paths[4] = { "/GAMES/DISK1.ATR", "/GAMES/DISK2.ATR", "/D3.XFD", "/A/B/C/DISK4.ATR" };
	uint8_t v1[REMEMBER_V1_PROGRAM], rec[REMEMBER_PROGRAM_SIZE];
	static uint8_t sector[REMEMBER_SECTOR_SIZE];
	remember_state_t got, s;
	uint32_t seq;
	CHECK(REMEMBER_V1_RECORD_SIZE == 1300 && REMEMBER_V1_DRIVES == 4);
	// every drive count it could have, every kind, the switches
	for (int drives = 0; drives <= 4; drives++)
		for (int kind = REMEMBER_NOTHING; kind <= REMEMBER_DISKS; kind++)
			for (int flags = 1; flags < 8; flags += 2) {
				make_v1(v1, 100 + (uint32_t)drives, (uint8_t)flags, (uint8_t)kind, "/GAMES/DISK2.ATR", drives, paths);
				memset(sector, 0xFF, sizeof(sector));
				memcpy(sector, v1, sizeof(v1));
				memset(&got, 0xEE, sizeof(got));
				seq = 0;
				CHECK(remember_decode(sector, &got, &seq) && seq == 100u + (uint32_t)drives && got.car_type == 0);	// (no type picked)
				s = state_of(true, flags & 2, kind, "/GAMES/DISK2.ATR", drives);
				s.printer = !(flags & 4);
				CHECK(same_state(&got, &s));
				// (the list as it was: the same disks, D1: first)
				for (int i = 0; i < drives; i++)
					CHECK(strcmp(got.drives.path[i], paths[i]) == 0);
				for (int i = drives; i < DRIVE_LIST_MAX; i++)
					CHECK(got.drives.path[i][0] == 0);
			}
	// Remember off
	make_v1(v1, 3, 0, REMEMBER_NOTHING, "", 0, paths);
	memset(sector, 0xFF, sizeof(sector));
	memcpy(sector, v1, sizeof(v1));
	s = state_of(false, false, REMEMBER_NOTHING, "", 0);
	CHECK(remember_decode(sector, &got, &seq) && seq == 3 && same_state(&got, &s));
	// what isn't one: more drives than it holds, the new length or the new
	// version with the old one's, any bit wrong, a write cut short
	make_v1(v1, 5, 3, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 4, paths);
	memcpy(sector, v1, sizeof(v1));
	CHECK(remember_decode(sector, &got, &seq));
	sector[14] = 5;
	put_v1_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, v1, sizeof(v1));
	sector[4] = REMEMBER_VERSION;	// version 2 with length 1300
	put_v1_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, v1, sizeof(v1));
	sector[6] = REMEMBER_RECORD_SIZE & 0xFF;	// version 1 with length 2836
	sector[7] = REMEMBER_RECORD_SIZE >> 8;
	put_v1_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	s = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 4);
	CHECK(remember_encode(&s, 5, rec));
	memcpy(sector, rec, sizeof(rec));
	sector[4] = 1;				// version 1 with length 2836, the CRC right
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	int accepted = 0;
	for (int i = 0; i < 1300; i++)
		for (int bit = 0; bit < 8; bit++) {
			memcpy(sector, v1, sizeof(v1));
			sector[i] ^= (uint8_t)(1 << bit);
			accepted += remember_decode(sector, &got, &seq);
		}
	CHECK(accepted == 0);
	for (int n = 0; n < 1300; n++) {
		memset(sector, 0xFF, sizeof(sector));
		memcpy(sector, v1, (size_t)n);
		accepted += remember_decode(sector, &got, &seq);
	}
	CHECK(accepted == 0);

	// in flash: the newest record may be the old kind, and what the Pico starts with is its state
	s = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 4);
	flash_erase_all();
	memcpy(flash[1], v1, sizeof(v1));
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 5 && same_state(&got, &s));
	CHECK(!remember_start(flash[0], flash[1], false, &got) && same_state(&got, &s));
	// the same state: nothing is written (no erase just for the new layout)
	CHECK(store(&s) == -1 && erases[0] == 0 && erases[1] == 0);
	// a change: the new record, in the other sector, the next number; the old one stays as the fallback
	remember_state_t five = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 5);
	CHECK(store(&five) == 0 && flash[0][4] == REMEMBER_VERSION && memcmp(flash[1], v1, sizeof(v1)) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 6 && same_state(&got, &five));
	CHECK(store(&five) == -1);
	// ... and back to four disks: a new record again (the newest is the new kind), over the old one
	CHECK(store(&s) == 1 && flash[1][4] == REMEMBER_VERSION);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 7 && same_state(&got, &s));
	// an old record and a newer new one, an old one newer than a new one, two old ones
	flash_erase_all();
	make_v1(v1, 9, 1, REMEMBER_CART, "/OLD.CAR", 0, paths);
	memcpy(flash[0], v1, sizeof(v1));
	CHECK(remember_encode(&five, 10, rec));
	flash_write(1, rec, -1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 10 && same_state(&got, &five));
	CHECK(remember_encode(&five, 8, rec));
	flash_write(1, rec, -1);
	remember_state_t old = state_of(true, false, REMEMBER_CART, "/OLD.CAR", 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 9 && same_state(&got, &old));
	CHECK(store(&old) == -1);
	make_v1(v1, 12, 1, REMEMBER_XEX, "/NEWER.XEX", 1, paths);
	flash_erase_all();
	memcpy(flash[0], v1, sizeof(v1));
	make_v1(v1, 11, 1, REMEMBER_CART, "/OLD.CAR", 0, paths);
	memcpy(flash[1], v1, sizeof(v1));
	remember_state_t newer = state_of(true, false, REMEMBER_XEX, "/NEWER.XEX", 1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 12 && same_state(&got, &newer));
	// Remember off over an old record: written, as a change
	remember_state_t off = state_of(false, false, REMEMBER_NOTHING, "", 0);
	CHECK(store(&off) == 1 && remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 13 && same_state(&got, &off));
	// the cart's button: old records are struck out like any, the older first
	flash_erase_all();
	make_v1(v1, 20, 3, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 4, paths);
	memcpy(flash[0], v1, sizeof(v1));
	make_v1(v1, 21, 3, REMEMBER_DISKS, "/GAMES/DISK1.ATR", 2, paths);
	memcpy(flash[1], v1, sizeof(v1));
	int sectors[REMEMBER_SECTORS] = { -1, -1 };
	CHECK(remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off));
	CHECK(remember_strike_plan(flash[0], flash[1], sectors) == 2 && sectors[0] == 0 && sectors[1] == 1);
	uint8_t page[REMEMBER_STRIKE_SIZE];
	remember_strike_page(page);
	flash_strike(0, page);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 21);
	flash_strike(1, page);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == -1 && same_state(&got, &off));
}

int main(void)
{
	uint8_t rec[REMEMBER_PROGRAM_SIZE], rec2[REMEMBER_PROGRAM_SIZE];
	remember_state_t s, got;
	uint32_t seq;

	// the CRC is the usual CRC-32
	CHECK(remember_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
	CHECK(remember_crc32((const uint8_t *)"", 0) == 0);

	// ---- the record's bytes ----
	s = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 2);
	memset(rec, 0x55, sizeof(rec));
	CHECK(remember_encode(&s, 0x01020304, rec));
	CHECK(memcmp(rec, "A8RM", 4) == 0);
	CHECK(rec[4] == REMEMBER_VERSION && rec[5] == 0);
	CHECK(rec[6] == (REMEMBER_RECORD_SIZE & 0xFF) && rec[7] == REMEMBER_RECORD_SIZE >> 8);
	CHECK(le32(rec + 8) == 0x01020304);
	CHECK(rec[12] == 3);	// Remember, BASIC
	CHECK(rec[13] == REMEMBER_DISKS);
	CHECK(rec[14] == 2 && rec[15] == 0);	// (15: the type picked: a cartridge's alone, below)
	CHECK(strcmp((char *)rec + 16, "/GAMES/DISK2.ATR") == 0);
	CHECK(strcmp((char *)rec + 272, "/GAMES/DISK1.ATR") == 0);
	CHECK(strcmp((char *)rec + 272 + 256, "/GAMES/DISK2.ATR") == 0);
	CHECK(REMEMBER_RECORD_SIZE == 16 + 256 + DRIVE_LIST_MAX * 256 + 4 && REMEMBER_RECORD_SIZE == 2836 && REMEMBER_VERSION == 2);
	CHECK(le32(rec + 2832) == remember_crc32(rec, 2832));
	// paths are padded with NULs, the drives not in the list are empty, and
	// the rest of the last page is $FF (flash left as erased)
	for (int i = 16 + 16; i < 272; i++)
		if (rec[i]) { CHECK(!"item not NUL-padded"); break; }
	for (int i = 272 + 2 * 256; i < 2832; i++)
		if (rec[i]) { CHECK(!"unused drives not empty"); break; }
	for (int i = REMEMBER_RECORD_SIZE; i < REMEMBER_PROGRAM_SIZE; i++)
		if (rec[i] != 0xFF) { CHECK(!"not $FF after the record"); break; }
	CHECK(REMEMBER_PROGRAM_SIZE % 256 == 0 && REMEMBER_PROGRAM_SIZE >= REMEMBER_RECORD_SIZE &&
		REMEMBER_PROGRAM_SIZE <= REMEMBER_SECTOR_SIZE);
	// and back
	memset(&got, 0xEE, sizeof(got));
	seq = 0;
	CHECK(remember_decode(rec, &got, &seq));
	CHECK(seq == 0x01020304 && same_state(&got, &s));
	// what's left in the state's unused bytes doesn't change the record
	remember_state_t dirty = s;
	strcpy(dirty.item + 100, "old text");
	strcpy(dirty.drives.path[1] + 200, "old");
	strcpy(dirty.drives.path[3], "/GONE.ATR");	// (not in the list: count is 2)
	CHECK(remember_encode(&dirty, 0x01020304, rec2) && memcmp(rec, rec2, sizeof(rec)) == 0);

	// the whole list: ten disks, each path in its place, and back
	s = state_of(true, false, REMEMBER_DISKS, "/GAMES/DISK5.ATR", 10);
	CHECK(remember_encode(&s, 77, rec) && rec[14] == 10);
	CHECK(strcmp((char *)rec + 272, "/GAMES/DISK1.ATR") == 0 && strcmp((char *)rec + 272 + 3 * 256, "/A/B/C/DISK4.ATR") == 0);
	CHECK(strcmp((char *)rec + 272 + 4 * 256, "/GAMES/DISK5.ATR") == 0 && strcmp((char *)rec + 272 + 9 * 256, "/GAMES/DISK10.ATR") == 0);
	CHECK(le32(rec + 2832) == remember_crc32(rec, 2832));
	memset(&got, 0xEE, sizeof(got));
	CHECK(remember_decode(rec, &got, &seq) && seq == 77 && same_state(&got, &s) && got.drives.count == 10);
	// ... with every path as long as a path can be: it still fits a sector
	for (int i = 0; i < DRIVE_LIST_MAX; i++) {
		memset(s.drives.path[i], 'a' + i, DRIVE_PATH_MAX - 1);
		s.drives.path[i][DRIVE_PATH_MAX - 1] = 0;
	}
	memset(s.item, 'z', REMEMBER_PATH_MAX - 1);
	s.item[REMEMBER_PATH_MAX - 1] = 0;
	CHECK(remember_encode(&s, 78, rec));
	memset(&got, 0xEE, sizeof(got));
	CHECK(remember_decode(rec, &got, &seq) && seq == 78 && same_state(&got, &s));
	CHECK(strlen(got.drives.path[9]) == DRIVE_PATH_MAX - 1 && got.drives.path[9][0] == 'j');

	// every kind, with and without BASIC and drives
	for (int kind = REMEMBER_NOTHING; kind <= REMEMBER_DISKS; kind++)
		for (int drives = 0; drives <= DRIVE_LIST_MAX; drives++)
			for (int basic = 0; basic < 2; basic++) {
				s = state_of(true, basic, kind, kind >= REMEMBER_CART ? "/A/GAME.XEX" : "", drives);
				CHECK(remember_encode(&s, 7 + kind, rec));
				memset(&got, 0xEE, sizeof(got));
				CHECK(remember_decode(rec, &got, &seq) && seq == 7u + kind && same_state(&got, &s));
			}

	// the printer switch: off is flags bit 2, on is no bit (a record from
	// before the switch, flags 1 or 3, reads as on), in every combination
	// with the other switches
	for (int basic = 0; basic < 2; basic++)
		for (int printer = 0; printer < 2; printer++) {
			s = state_of(true, basic, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 2);
			s.printer = printer;
			CHECK(remember_encode(&s, 21, rec));
			CHECK(rec[12] == (1 | (basic ? 2 : 0) | (printer ? 0 : 4)));
			memset(&got, 0xEE, sizeof(got));
			CHECK(remember_decode(rec, &got, &seq) && got.printer == (bool)printer && same_state(&got, &s));
			// ... and flag bits we don't know (or no longer use: bit 3)
			// don't change that
			rec[12] |= 0xE8;
			put_crc(rec);
			memset(&got, 0xEE, sizeof(got));
			CHECK(remember_decode(rec, &got, &seq) && got.printer == (bool)printer && same_state(&got, &s));
		}

	// bank 3 RAM switched off with key K: flags bit 4, kept with the rest
	for (int off = 0; off < 2; off++) {
		s = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 1);
		s.bank3_off = off;
		CHECK(remember_encode(&s, 22, rec));
		CHECK(rec[12] == (1 | 2 | (off ? 16 : 0)));
		memset(&got, 0xEE, sizeof(got));
		CHECK(remember_decode(rec, &got, &seq) && got.bank3_off == (bool)off && same_state(&got, &s));
	}
	// ... a record from before it reads as the default, not switched off:
	// bit 3 clear, or set (bank 3 "on" in the bank3 builds up to 1c9f8aa:
	// ignored), bit 4 clear
	for (int old_on = 0; old_on < 2; old_on++) {
		s = state_of(true, false, REMEMBER_XEX, "/GAMES/BIG.XEX", 0);
		CHECK(remember_encode(&s, 23, rec) && rec[12] == 1);
		rec[12] |= old_on ? 8 : 0;
		put_crc(rec);
		memset(&got, 0xEE, sizeof(got));
		CHECK(remember_decode(rec, &got, &seq) && !got.bank3_off && same_state(&got, &s));
	}
	// ... a new state when it changes, none when it doesn't; and the cart's
	// button forgets it, as the rest but the printer (the flash as it was
	// afterwards)
	{
		static uint8_t saved[REMEMBER_SECTORS][REMEMBER_SECTOR_SIZE];
		int saved_erases[REMEMBER_SECTORS];
		memcpy(saved, flash, sizeof(flash));
		memcpy(saved_erases, erases, sizeof(erases));
		flash_erase_all();
		s = state_of(true, false, REMEMBER_XEX, "/GAMES/BIG.XEX", 0);
		CHECK(store(&s) >= 0);
		s.bank3_off = true;
		CHECK(store(&s) >= 0);
		CHECK(remember_newest(flash[0], flash[1], &got, &seq) >= 0 && got.bank3_off && same_state(&got, &s));
		CHECK(store(&s) < 0);
		CHECK(remember_start(flash[0], flash[1], true, &got) && !got.bank3_off && !got.remember);
		memcpy(flash, saved, sizeof(flash));
		memcpy(erases, saved_erases, sizeof(erases));
	}

	// byte 15 (v0.3.5): the CAR type the user picked for a cartridge image
	// without a header, kept and back; 0 for any other kind, whatever the
	// state holds (a type is a cartridge's alone)
	for (int kind = REMEMBER_NOTHING; kind <= REMEMBER_DISKS; kind++)
		for (int type = 0; type < 256; type += 15) {
			s = state_of(true, false, kind, kind >= REMEMBER_CART ? "/DIAG/8MBIT.BIN" : "", 0);
			s.car_type = (uint8_t)type;
			uint8_t want = kind == REMEMBER_CART ? (uint8_t)type : 0;
			CHECK(remember_encode(&s, 24, rec) && rec[15] == want);
			CHECK(le32(rec + 2832) == remember_crc32(rec, 2832));
			memset(&got, 0xEE, sizeof(got));
			CHECK(remember_decode(rec, &got, &seq) && got.car_type == want);
			s.car_type = want;
			CHECK(same_state(&got, &s));
		}
	// ... a record from before it (0 there, as every older firmware wrote it:
	// test_v1 has version 1's) reads as no type picked
	s = state_of(true, false, REMEMBER_CART, "/DIAG/8MBIT.BIN", 0);
	CHECK(remember_encode(&s, 25, rec) && rec[15] == 0);
	memset(&got, 0xEE, sizeof(got));
	CHECK(remember_decode(rec, &got, &seq) && got.car_type == 0 && same_state(&got, &s));
	// ... Remember off: nothing there either
	s.remember = false;
	s.car_type = 75;
	CHECK(remember_encode(&s, 26, rec) && rec[15] == 0);
	// ... another type for the same file is a new state; the same, none
	{
		static uint8_t saved[REMEMBER_SECTORS][REMEMBER_SECTOR_SIZE];
		int saved_erases[REMEMBER_SECTORS];
		memcpy(saved, flash, sizeof(flash));
		memcpy(saved_erases, erases, sizeof(erases));
		flash_erase_all();
		s = state_of(true, false, REMEMBER_CART, "/DIAG/8MBIT.BIN", 0);
		s.car_type = 75;
		CHECK(store(&s) == 0 && store(&s) == -1);
		s.car_type = 42;
		CHECK(store(&s) == 1 && store(&s) == -1);
		CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && got.car_type == 42 && same_state(&got, &s));
		memcpy(flash, saved, sizeof(flash));
		memcpy(erases, saved_erases, sizeof(erases));
	}

	// Remember off: the record holds nothing else, whatever the state has
	// (the printer off too: it reads back as on; K's bank 3 off: back to
	// the default)
	s = state_of(false, true, REMEMBER_CART, "/GAMES/PACMAN.CAR", 3);
	s.printer = false;
	s.bank3_off = true;
	CHECK(remember_encode(&s, 9, rec));
	CHECK(rec[12] == 0 && rec[13] == REMEMBER_NOTHING && rec[14] == 0 && rec[16] == 0 && rec[272] == 0);
	CHECK(remember_decode(rec, &got, &seq));
	remember_state_t off = state_of(false, false, REMEMBER_NOTHING, "", 0);
	CHECK(same_state(&got, &off));

	// ---- what can't be a record ----
	// the longest path fits; one without its NUL doesn't
	s = state_of(true, false, REMEMBER_CART, "", 1);
	memset(s.item, 'x', REMEMBER_PATH_MAX - 1);
	s.item[0] = '/';
	memset(s.drives.path[0], 'y', DRIVE_PATH_MAX - 1);
	CHECK(remember_encode(&s, 1, rec) && remember_decode(rec, &got, &seq) && same_state(&got, &s));
	CHECK(strlen(got.item) == REMEMBER_PATH_MAX - 1);
	memset(rec2, 0x11, sizeof(rec2));
	s.item[REMEMBER_PATH_MAX - 1] = 'x';
	CHECK(!remember_encode(&s, 1, rec2) && rec2[0] == 0x11 && rec2[REMEMBER_PROGRAM_SIZE - 1] == 0x11);
	s.item[REMEMBER_PATH_MAX - 1] = 0;
	s.drives.path[0][DRIVE_PATH_MAX - 1] = 'y';
	CHECK(!remember_encode(&s, 1, rec2));
	s = state_of(true, false, REMEMBER_CART, "/A.CAR", 0);
	s.drives.count = DRIVE_LIST_MAX + 1;
	CHECK(!remember_encode(&s, 1, rec2));
	s.drives.count = -1;
	CHECK(!remember_encode(&s, 1, rec2));
	s.drives.count = 0;
	s.kind = REMEMBER_DISKS + 1;
	CHECK(!remember_encode(&s, 1, rec2));
	flash_erase_all();
	CHECK(remember_plan(flash[0], flash[1], &s, rec2) == -1);

	// ---- what isn't a record ----
	s = state_of(true, true, REMEMBER_XEX, "/GAMES/SCRAMBLE.XEX", 2);
	CHECK(remember_encode(&s, 5, rec));
	uint8_t sector[REMEMBER_SECTOR_SIZE];
	memset(&got, 0xEE, sizeof(got));
	remember_state_t untouched = got;
	// erased flash, zeros
	memset(sector, 0xFF, sizeof(sector));
	CHECK(!remember_decode(sector, &got, &seq));
	memset(sector, 0, sizeof(sector));
	CHECK(!remember_decode(sector, &got, &seq));
	CHECK(memcmp(&got, &untouched, sizeof(got)) == 0);	// (left alone)
	// any one bit wrong
	int accepted = 0;
	for (int i = 0; i < REMEMBER_RECORD_SIZE; i++)
		for (int bit = 0; bit < 8; bit++) {
			memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
			sector[i] ^= (uint8_t)(1 << bit);
			accepted += remember_decode(sector, &got, &seq);
		}
	CHECK(accepted == 0);
	// a write cut short: the first n bytes programmed over erased flash
	accepted = 0;
	for (int n = 0; n < REMEMBER_RECORD_SIZE; n++) {
		memset(sector, 0xFF, sizeof(sector));
		memcpy(sector, rec, (size_t)n);
		accepted += remember_decode(sector, &got, &seq);
	}
	CHECK(accepted == 0);
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	CHECK(remember_decode(sector, &got, &seq));
	// an erase cut short: some bytes already $FF
	accepted = 0;
	for (int n = 1; n <= REMEMBER_RECORD_SIZE; n++) {
		memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
		memset(sector + REMEMBER_RECORD_SIZE - n, 0xFF, (size_t)n);
		accepted += remember_decode(sector, &got, &seq);
	}
	CHECK(accepted == 0);
	// another version, another length, another magic: not ours even with a
	// CRC that's right
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[4] = REMEMBER_VERSION + 1;
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	sector[4] = 0;
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[6]++;
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[0] = 'B';
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	// ... nor with contents that make no sense: a kind or a drive count we
	// don't have, a path that fills its field
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[13] = REMEMBER_DISKS + 1;
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[14] = DRIVE_LIST_MAX + 1;
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	memset(sector + 16, 'x', 256);
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	memset(sector + 272 + 256, 'x', 256);	// D2:'s
	put_crc(sector);
	CHECK(!remember_decode(sector, &got, &seq));
	// (flag bits we don't know are ignored: a later firmware may add one)
	memcpy(sector, rec, REMEMBER_PROGRAM_SIZE);
	sector[12] |= 0x80;
	put_crc(sector);
	CHECK(remember_decode(sector, &got, &seq) && same_state(&got, &s));

	// ---- the newer of two ----
	remember_state_t a = state_of(true, false, REMEMBER_CART, "/OLD.CAR", 0);
	remember_state_t b = state_of(true, true, REMEMBER_XEX, "/NEW.XEX", 1);
	flash_erase_all();
	memset(&got, 0xEE, sizeof(got));
	seq = 99;
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == -1);
	CHECK(seq == 0 && same_state(&got, &off) && got.printer);	// nothing there: Remember off, BASIC off, the printer on
	CHECK(remember_newest(flash[0], flash[1], NULL, NULL) == -1);
	CHECK(remember_encode(&a, 10, rec) && remember_encode(&b, 11, rec2));
	flash_write(0, rec, -1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 10 && same_state(&got, &a));
	flash_write(1, rec2, -1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 11 && same_state(&got, &b));
	CHECK(remember_newest(flash[1], flash[0], &got, &seq) == 0 && seq == 11 && same_state(&got, &b));
	CHECK(remember_newest(flash[0], flash[1], NULL, NULL) == 1);
	// only the second sector valid
	memset(flash[0], 0xFF, REMEMBER_SECTOR_SIZE);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 11);
	// the newer one damaged: the older one counts
	flash_write(0, rec, -1);
	flash[1][700] ^= 1;
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 10 && same_state(&got, &a));
	// the sequence number wraps: 0 comes after $FFFFFFFF
	CHECK(remember_encode(&a, 0xFFFFFFFFu, rec) && remember_encode(&b, 0, rec2));
	flash_write(0, rec, -1);
	flash_write(1, rec2, -1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 0 && same_state(&got, &b));
	CHECK(remember_encode(&a, 1, rec));
	flash_write(0, rec, -1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 1 && same_state(&got, &a));

	// ---- what is written when ----
	flash_erase_all();
	// nothing remembered, and nothing to remember: no write
	CHECK(store(&off) == -1);
	s = state_of(false, true, REMEMBER_CART, "/A.CAR", 2);	// (off: the rest doesn't count)
	CHECK(store(&s) == -1);
	CHECK(erases[0] == 0 && erases[1] == 0);
	// R: on, nothing started yet. The first record goes to the first sector
	remember_state_t on = state_of(true, false, REMEMBER_NOTHING, "", 0);
	CHECK(store(&on) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 1 && same_state(&got, &on));
	// the same again: nothing
	CHECK(store(&on) == -1);
	// each new state goes to the other sector with the next number
	remember_state_t cart = state_of(true, false, REMEMBER_CART, "/GAMES/PACMAN.CAR", 0);
	CHECK(store(&cart) == 1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 2 && same_state(&got, &cart));
	CHECK(store(&cart) == -1);	// the same game every day: no erase
	CHECK(store(&cart) == -1);
	remember_state_t basic = cart;
	basic.basic = true;	// OPTION tapped
	CHECK(store(&basic) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 3 && same_state(&got, &basic));
	// P pressed: the printer off is a new state, and the same again is none
	remember_state_t noprn = basic;
	noprn.printer = false;
	CHECK(store(&noprn) == 1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 4 && same_state(&got, &noprn) && !got.printer);
	CHECK(store(&noprn) == -1);
	CHECK(store(&basic) == 0);	// P again
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 5 && same_state(&got, &basic) && got.printer);
	flash_erase_all();
	CHECK(store(&on) == 0 && store(&cart) == 1 && store(&basic) == 0);
	remember_state_t drv = basic;	// '>' pressed
	strcpy(drv.drives.path[0], "/GAMES/ALICE1.ATR");
	drv.drives.count = 1;
	CHECK(store(&drv) == 1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 4 && same_state(&got, &drv));
	remember_state_t drv2 = drv;	// the same list with another image in it
	strcpy(drv2.drives.path[0], "/GAMES/ALICE2.ATR");
	CHECK(store(&drv2) == 0);
	// a path that differs only in case is another state (the file system
	// doesn't care, but what's stored is what the menu had)
	remember_state_t lower = drv2;
	strcpy(lower.drives.path[0], "/GAMES/alice2.ATR");
	CHECK(store(&lower) == 1);
	CHECK(store(&lower) == -1);
	CHECK(erases[0] == 3 && erases[1] == 3);
	// R again: off. One more write, then none
	CHECK(store(&off) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 7 && same_state(&got, &off));
	CHECK(store(&off) == -1);
	CHECK(store(&s) == -1);

	// a damaged newest record is written over, not the good one
	flash_erase_all();
	CHECK(store(&cart) == 0 && store(&basic) == 1);
	flash[1][20] ^= 4;
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && same_state(&got, &cart));
	CHECK(store(&cart) == -1);	// (what's there is what's wanted)
	CHECK(store(&drv) == 1);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 1 && seq == 2 && same_state(&got, &drv));
	// only the second sector valid: the next record goes to the first
	flash_erase_all();
	CHECK(remember_encode(&cart, 40, rec));
	flash_write(1, rec, -1);
	CHECK(store(&basic) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 41 && same_state(&got, &basic));
	// a record of a version we don't know in both sectors: Remember is off,
	// and switching it on writes over the first
	for (int n = 0; n < 2; n++) {
		CHECK(remember_encode(&cart, 50 + (uint32_t)n, rec));
		rec[4] = REMEMBER_VERSION + 1;
		put_crc(rec);
		flash_write(n, rec, -1);
	}
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == -1 && same_state(&got, &off));
	CHECK(store(&off) == -1);
	CHECK(store(&on) == 0);
	CHECK(remember_newest(flash[0], flash[1], &got, &seq) == 0 && seq == 1 && same_state(&got, &on));

	// power lost at any point of a write: the state afterwards is the old
	// one or the new one, never anything else, and the next write works
	for (int cut = 0; cut <= REMEMBER_RECORD_SIZE; cut += 1) {
		flash_erase_all();
		CHECK(store(&cart) == 0 && store(&basic) == 1);	// old state: basic, in sector 1
		int sector_n = remember_plan(flash[0], flash[1], &drv, rec);
		if (sector_n != 0) { CHECK(!"plan: the other sector"); break; }
		flash_write(0, rec, cut);
		int newest = remember_newest(flash[0], flash[1], &got, &seq);
		bool ok = cut < REMEMBER_RECORD_SIZE ? (newest == 1 && seq == 2 && same_state(&got, &basic))
			: (newest == 0 && seq == 3 && same_state(&got, &drv));
		if (!ok) { printf("FAIL: write cut at %d bytes: newest %d seq %u\n", cut, newest, (unsigned)seq); fails++; break; }
		if (store(&drv) != (cut < REMEMBER_RECORD_SIZE ? 0 : -1) ||
				remember_newest(flash[0], flash[1], &got, &seq) != 0 || seq != 3 || !same_state(&got, &drv)) {
			printf("FAIL: the write after one cut at %d bytes\n", cut);
			fails++;
			break;
		}
	}

	// ---- paths ----
	char folder[REMEMBER_PATH_MAX];
	CHECK(strcmp(remember_base("/GAMES/PACMAN.CAR"), "PACMAN.CAR") == 0);
	CHECK(strcmp(remember_base("/PACMAN.CAR"), "PACMAN.CAR") == 0);
	CHECK(strcmp(remember_base("PACMAN.CAR"), "PACMAN.CAR") == 0);
	CHECK(strcmp(remember_base(""), "") == 0);
	CHECK(strcmp(remember_base("/A/B/"), "") == 0);
	remember_folder("/GAMES/PACMAN.CAR", folder);
	CHECK(strcmp(folder, "/GAMES") == 0);
	remember_folder("/A/B/C/DISK4.ATR", folder);
	CHECK(strcmp(folder, "/A/B/C") == 0);
	remember_folder("/PACMAN.CAR", folder);	// the root is "" (the menu's curPath)
	CHECK(strcmp(folder, "") == 0);
	remember_folder("PACMAN.CAR", folder);
	CHECK(strcmp(folder, "") == 0);
	remember_folder("", folder);
	CHECK(strcmp(folder, "") == 0);
	char longp[REMEMBER_PATH_MAX];
	memset(longp, 'd', sizeof(longp));
	longp[0] = '/';
	longp[240] = '/';
	longp[REMEMBER_PATH_MAX - 1] = 0;
	memset(folder, '#', sizeof(folder));
	remember_folder(longp, folder);
	CHECK(strlen(folder) == 240 && folder[0] == '/' && folder[239] == 'd');

	// ---- what the Pico starts with (the cart's button forgets) ----
	// a power-on or a watchdog reboot: the newest record's state, nothing to write
	flash_erase_all();
	remember_state_t full = state_of(true, true, REMEMBER_DISKS, "/GAMES/DISK2.ATR", 2);
	CHECK(store(&cart) == 0 && store(&full) == 1);
	memset(&got, 0xEE, sizeof(got));
	CHECK(!remember_start(flash[0], flash[1], false, &got) && same_state(&got, &full));
	// the cart's button: Remember off, no BASIC, no item, no drives, and
	// flash doesn't know yet
	memset(&got, 0xEE, sizeof(got));
	CHECK(remember_start(flash[0], flash[1], true, &got));
	CHECK(same_state(&got, &off) && got.item[0] == 0 && got.drives.count == 0);
	// (nothing was written by that: a power-on now would still start it)
	CHECK(erases[0] == 1 && erases[1] == 1);
	CHECK(!remember_start(flash[0], flash[1], false, &s) && same_state(&s, &full));
	// stored (at the menu's next REMEMBER command): the off record, in the
	// other sector, with the next number
	CHECK(store(&got) == 0);
	CHECK(remember_newest(flash[0], flash[1], &s, &seq) == 0 && seq == 3 && same_state(&s, &off));
	CHECK(flash[0][12] == 0 && flash[0][13] == REMEMBER_NOTHING && flash[0][14] == 0 && flash[0][16] == 0);
	// the next power-on: the plain menu
	memset(&got, 0xEE, sizeof(got));
	CHECK(!remember_start(flash[0], flash[1], false, &got) && same_state(&got, &off));
	// the button again, with Remember off in flash: nothing to write
	memset(&got, 0xEE, sizeof(got));
	CHECK(!remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off));
	CHECK(store(&got) == -1);
	CHECK(erases[0] == 2 && erases[1] == 1);
	// the button with nothing in flash at all: off, nothing to write
	flash_erase_all();
	memset(&got, 0xEE, sizeof(got));
	CHECK(!remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off));
	CHECK(store(&got) == -1 && erases[0] == 0 && erases[1] == 0);
	// Remember on with nothing started yet (R, then the button): forgotten too
	CHECK(store(&on) == 0);
	CHECK(remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off));
	CHECK(store(&got) == 1);
	CHECK(remember_newest(flash[0], flash[1], &s, &seq) == 1 && seq == 2 && same_state(&s, &off));

	// ---- the printer switch through a reset ----
	// the button keeps it: remember_start gives the record's (the fallback
	// when RAM kept nothing), with everything else forgotten
	flash_erase_all();
	remember_state_t fullnp = full;
	fullnp.printer = false;
	remember_state_t offnp = off;
	offnp.printer = false;
	CHECK(store(&fullnp) == 0);
	memset(&got, 0xEE, sizeof(got));
	CHECK(remember_start(flash[0], flash[1], true, &got) && same_state(&got, &offnp) && !got.printer);
	CHECK(!remember_start(flash[0], flash[1], false, &s) && same_state(&s, &fullnp));
	// (stored like that it's the plain "off" record: Remember off keeps nothing)
	CHECK(store(&got) == 1 && flash[1][12] == 0);
	CHECK(!remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off) && got.printer);
	// what the Pico starts with: after a power-on the record's, whatever
	// RAM holds; after another reset what RAM kept, if that's whole
	printer_keep_t keep;
	for (int rec_on = 0; rec_on < 2; rec_on++)
		for (int kept_on = 0; kept_on < 2; kept_on++) {
			s = rec_on ? full : fullnp;
			printer_keep_set(&keep, kept_on);
			CHECK(keep.magic == PRINTER_KEEP_MAGIC && keep.value == (kept_on ? PRINTER_KEEP_ON : PRINTER_KEEP_OFF));
			CHECK(printer_start(&keep, true, &s) == (bool)rec_on);		// power-on
			CHECK(printer_start(&keep, false, &s) == (bool)kept_on);	// the button, a watchdog reboot
			// RAM that didn't survive: zeros, ones, a wrong magic, a value that is neither
			printer_keep_t bad = { 0, 0 };
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
			bad = (printer_keep_t){ 0xFFFFFFFFu, 0xFFFFFFFFu };
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
			bad = keep;
			bad.magic ^= 1;
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
			bad = keep;
			bad.value ^= 0x100;
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
			bad = (printer_keep_t){ PRINTER_KEEP_MAGIC, 0 };
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
			bad = (printer_keep_t){ PRINTER_KEEP_MAGIC, 1 };
			CHECK(printer_start(&bad, false, &s) == (bool)rec_on);
		}
	CHECK(PRINTER_KEEP_ON != PRINTER_KEEP_OFF && PRINTER_KEEP_ON != 0 && PRINTER_KEEP_OFF != 0);
	// no record at all: on after a power-on, and after the button with nothing kept
	flash_erase_all();
	remember_start(flash[0], flash[1], false, &s);
	CHECK(printer_start(&keep, true, &s));
	remember_start(flash[0], flash[1], true, &s);
	printer_keep_t none = { 0, 0 };
	CHECK(printer_start(&none, false, &s));
	printer_keep_set(&keep, false);
	CHECK(!printer_start(&keep, false, &s));	// the button, the switch off, Remember off

	// ---- the forgetting itself: the records struck out, no erase ----
	uint8_t page[REMEMBER_STRIKE_SIZE];
	remember_strike_page(page);
	int zeros = 0;
	for (int i = 0; i < REMEMBER_STRIKE_SIZE; i++)
		zeros += page[i] != 0xFF;
	CHECK(zeros == 1 && page[0] == 0);	// one byte programmed, the rest left as it is
	// two records, the newer in sector 1: the older struck first, then no
	// record at all, which is "off"; nothing erased
	flash_erase_all();
	CHECK(store(&cart) == 0 && store(&full) == 1);
	CHECK(strike(-1) == 12);
	CHECK(remember_newest(flash[0], flash[1], &s, &seq) == -1 && same_state(&s, &off));
	CHECK(erases[0] == 1 && erases[1] == 1);
	CHECK(!remember_start(flash[0], flash[1], false, &got) && same_state(&got, &off));
	CHECK(!remember_start(flash[0], flash[1], true, &got) && same_state(&got, &off));
	CHECK(strike(-1) == 0);		// nothing left to strike
	// the rest of each sector is as it was (only the first byte changed)
	uint8_t record[REMEMBER_PROGRAM_SIZE];
	CHECK(remember_encode(&full, 2, record));
	CHECK(flash[1][0] == 0 && memcmp(flash[1] + 1, record + 1, REMEMBER_PROGRAM_SIZE - 1) == 0);
	// R after that: a first record again, in sector 0 (erased for it)
	CHECK(store(&on) == 0 && erases[0] == 2);
	CHECK(remember_newest(flash[0], flash[1], &s, &seq) == 0 && seq == 1 && same_state(&s, &on));
	// the newer in sector 0: sector 1's first
	CHECK(store(&full) == 1 && store(&cart) == 0);
	CHECK(strike(-1) == 21);
	CHECK(remember_newest(flash[0], flash[1], NULL, NULL) == -1);
	// power lost after the first strike: the newest record is still there
	flash_erase_all();
	CHECK(store(&cart) == 0 && store(&full) == 1);
	CHECK(strike(1) == 1);
	CHECK(remember_newest(flash[0], flash[1], &s, &seq) == 1 && seq == 2 && same_state(&s, &full));
	// ... and the button again finishes it
	CHECK(strike(-1) == 2);
	CHECK(remember_newest(flash[0], flash[1], NULL, NULL) == -1);
	// one record only; one record and a sector cut short
	flash_erase_all();
	CHECK(store(&on) == 0);
	CHECK(strike(-1) == 1 && remember_newest(flash[0], flash[1], NULL, NULL) == -1);
	flash_erase_all();
	CHECK(store(&cart) == 0);
	CHECK(remember_encode(&full, 2, record));
	flash_write(1, record, 700);
	CHECK(strike(-1) == 1 && remember_newest(flash[0], flash[1], NULL, NULL) == -1);
	// nothing in flash: nothing to strike
	flash_erase_all();
	CHECK(strike(-1) == 0);

	test_v1();

	printf("test_remember: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
