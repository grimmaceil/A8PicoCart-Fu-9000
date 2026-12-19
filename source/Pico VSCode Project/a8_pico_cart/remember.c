/**
 * Remember's record: see remember.h.
 */

#include <string.h>
#include "remember.h"

// the record's fields (offsets)
enum {
	R_MAGIC = 0,
	R_VERSION = 4,
	R_LENGTH = 6,
	R_SEQ = 8,
	R_FLAGS = 12,
	R_KIND = 13,
	R_DRIVE_COUNT = 14,
	R_CAR_TYPE = 15,	// (0 and never looked at before v0.3.5: an old record reads as no type picked)
	R_ITEM = 16,
	R_DRIVES = R_ITEM + REMEMBER_PATH_MAX,
	R_CRC = R_DRIVES + DRIVE_LIST_MAX * DRIVE_PATH_MAX,
	R_V1_CRC = R_DRIVES + REMEMBER_V1_DRIVES * DRIVE_PATH_MAX	// version 1: 4 paths
};
#define FLAG_REMEMBER	1
#define FLAG_BASIC		2
#define FLAG_NO_PRINTER	4	// the cart's printer is OFF: the only place where the switch is kept as "off"
							// (0 must be the default: older records; everywhere else it's "on")
// bit 3 (8) is not used: "bank 3 RAM on" in the bank3 builds up to 1c9f8aa, ignored
#define FLAG_BANK3_OFF	16	// bank 3 RAM switched off with key K (0 in older records: the default, on)

_Static_assert(R_CRC + 4 == REMEMBER_RECORD_SIZE, "the record's size");
_Static_assert(R_V1_CRC + 4 == REMEMBER_V1_RECORD_SIZE && REMEMBER_V1_DRIVES <= DRIVE_LIST_MAX, "version 1's size");
_Static_assert(REMEMBER_PROGRAM_SIZE >= REMEMBER_RECORD_SIZE && REMEMBER_PROGRAM_SIZE % 256 == 0 &&
	REMEMBER_PROGRAM_SIZE <= REMEMBER_SECTOR_SIZE, "whole flash pages, in one sector");

static const char magic[4] = { 'A', '8', 'R', 'M' };

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static uint32_t get16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | get16(p + 2) << 16; }

uint32_t remember_crc32(const uint8_t *data, size_t n)
{
	// four bits at a time: a record is 2.8K now, and a store sums five
	static const uint32_t nibble[16] = {
		0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
		0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu };
	uint32_t crc = 0xFFFFFFFFu;
	while (n--) {
		crc ^= *data++;
		crc = crc >> 4 ^ nibble[crc & 15];
		crc = crc >> 4 ^ nibble[crc & 15];
	}
	return ~crc;
}

// a path that has its NUL in the field
static bool path_ok(const char *path)
{
	return memchr(path, 0, REMEMBER_PATH_MAX) != NULL;
}

// The record in a version's layout (1: only to compare with one that's
// there; false if the list has more disks than it holds)
static bool encode(const remember_state_t *state, uint32_t seq, uint8_t *out, int version)
{
	bool on = state->remember;
	int max_drives = version == 1 ? REMEMBER_V1_DRIVES : DRIVE_LIST_MAX;
	size_t crc_at = version == 1 ? R_V1_CRC : R_CRC;
	if (on) {
		if (state->kind > REMEMBER_DISKS || state->drives.count < 0 || state->drives.count > max_drives ||
				!path_ok(state->item))
			return false;
		for (int i = 0; i < state->drives.count; i++)
			if (!path_ok(state->drives.path[i]))
				return false;
	}
	memset(out, 0, crc_at + 4);
	memset(out + crc_at + 4, 0xFF, REMEMBER_PROGRAM_SIZE - (crc_at + 4));
	memcpy(out + R_MAGIC, magic, sizeof(magic));
	put16(out + R_VERSION, (uint32_t)version);
	put16(out + R_LENGTH, crc_at + 4);
	put32(out + R_SEQ, seq);
	if (on) {	// (off: nothing else is kept)
		out[R_FLAGS] = FLAG_REMEMBER | (state->basic ? FLAG_BASIC : 0) | (state->printer ? 0 : FLAG_NO_PRINTER)
			| (state->bank3_off ? FLAG_BANK3_OFF : 0);
		out[R_KIND] = state->kind;
		out[R_DRIVE_COUNT] = (uint8_t)state->drives.count;
		out[R_CAR_TYPE] = state->kind == REMEMBER_CART ? state->car_type : 0;	// (a type is a cartridge's alone)
		strcpy((char *)out + R_ITEM, state->item);
		for (int i = 0; i < state->drives.count; i++)
			strcpy((char *)out + R_DRIVES + i * DRIVE_PATH_MAX, state->drives.path[i]);
	}
	put32(out + crc_at, remember_crc32(out, crc_at));
	return true;
}

bool remember_encode(const remember_state_t *state, uint32_t seq, uint8_t *out)
{
	return encode(state, seq, out, REMEMBER_VERSION);
}

// a whole record of this version or of version 1, with the right CRC and
// contents we know
static bool record_ok(const uint8_t *s)
{
	if (memcmp(s + R_MAGIC, magic, sizeof(magic)) != 0)
		return false;
	uint32_t version = get16(s + R_VERSION);
	if (version != REMEMBER_VERSION && version != 1)
		return false;
	int max_drives = version == 1 ? REMEMBER_V1_DRIVES : DRIVE_LIST_MAX;
	size_t crc_at = version == 1 ? R_V1_CRC : R_CRC;
	if (get16(s + R_LENGTH) != crc_at + 4 || get32(s + crc_at) != remember_crc32(s, crc_at))
		return false;
	if (s[R_KIND] > REMEMBER_DISKS || s[R_DRIVE_COUNT] > max_drives || !path_ok((const char *)s + R_ITEM))
		return false;
	for (int i = 0; i < s[R_DRIVE_COUNT]; i++)
		if (!path_ok((const char *)s + R_DRIVES + i * DRIVE_PATH_MAX))
			return false;
	return true;
}

bool remember_decode(const uint8_t *sector, remember_state_t *state, uint32_t *seq)
{
	if (!record_ok(sector))
		return false;
	int count = sector[R_DRIVE_COUNT];
	memset(state, 0, sizeof(*state));
	state->remember = sector[R_FLAGS] & FLAG_REMEMBER;
	state->basic = sector[R_FLAGS] & FLAG_BASIC;
	state->printer = !(sector[R_FLAGS] & FLAG_NO_PRINTER);
	state->bank3_off = sector[R_FLAGS] & FLAG_BANK3_OFF;
	state->kind = sector[R_KIND];
	state->car_type = sector[R_CAR_TYPE];
	strcpy(state->item, (const char *)sector + R_ITEM);
	state->drives.count = count;
	for (int i = 0; i < count; i++)
		strcpy(state->drives.path[i], (const char *)sector + R_DRIVES + i * DRIVE_PATH_MAX);
	if (seq)
		*seq = get32(sector + R_SEQ);
	return true;
}

// The newest valid record's sector and sequence number, without its state
static int newest_sector(const uint8_t *s0, const uint8_t *s1, uint32_t *seq)
{
	const uint8_t *s[REMEMBER_SECTORS] = { s0, s1 };
	int newest = -1;
	*seq = 0;
	for (int n = 0; n < REMEMBER_SECTORS; n++) {
		if (!record_ok(s[n]))
			continue;
		uint32_t q = get32(s[n] + R_SEQ);
		// (the number wraps: newer means up to 2^31 ahead)
		if (newest < 0 || (int32_t)(q - *seq) > 0) {
			newest = n;
			*seq = q;
		}
	}
	return newest;
}

int remember_newest(const uint8_t *s0, const uint8_t *s1, remember_state_t *state, uint32_t *seq)
{
	uint32_t q;
	int newest = newest_sector(s0, s1, &q);
	if (seq)
		*seq = q;
	if (state) {
		if (newest < 0) {
			memset(state, 0, sizeof(*state));	// Remember off, BASIC off, nothing
			state->printer = true;
		}
		else
			remember_decode(newest ? s1 : s0, state, NULL);
	}
	return newest;
}

bool remember_start(const uint8_t *s0, const uint8_t *s1, bool button, remember_state_t *state)
{
	remember_newest(s0, s1, state, NULL);
	if (!button)
		return false;
	bool forget = state->remember;
	bool printer = state->printer;
	memset(state, 0, sizeof(*state));	// Remember off, BASIC off, nothing
	state->printer = printer;			// (the one switch the button keeps)
	return forget;
}

int remember_plan(const uint8_t *s0, const uint8_t *s1, const remember_state_t *want, uint8_t *out)
{
	uint32_t seq;
	int newest = newest_sector(s0, s1, &seq);
	if (!remember_encode(want, seq, out))
		return -1;
	if (newest < 0) {
		if (!want->remember)
			return -1;	// nothing there means off
		remember_encode(want, 1, out);
		return 0;
	}
	// the record it would be with the number, and in the version, of the one
	// that's there: the same bytes, then, if it's the same state
	const uint8_t *there = newest ? s1 : s0;
	int version = (int)get16(there + R_VERSION);
	if (encode(want, seq, out, version) && memcmp(out, there, get16(there + R_LENGTH)) == 0)
		return -1;
	remember_encode(want, seq + 1, out);
	return 1 - newest;
}

int remember_strike_plan(const uint8_t *s0, const uint8_t *s1, int sectors[REMEMBER_SECTORS])
{
	uint32_t seq;
	int newest = newest_sector(s0, s1, &seq);
	if (newest < 0)
		return 0;
	int n = 0;
	if (record_ok(newest ? s0 : s1))
		sectors[n++] = 1 - newest;
	sectors[n++] = newest;
	return n;
}

void remember_strike_page(uint8_t *page)
{
	memset(page, 0xFF, REMEMBER_STRIKE_SIZE);
	page[R_MAGIC] = 0;
}

const char *remember_base(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

void remember_folder(const char *path, char *out)
{
	size_t n = (size_t)(remember_base(path) - path);
	if (n)
		n--;	// (without the '/')
	if (n >= REMEMBER_PATH_MAX)
		n = REMEMBER_PATH_MAX - 1;
	memcpy(out, path, n);
	out[n] = 0;
}
