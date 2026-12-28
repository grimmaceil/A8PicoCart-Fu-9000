/**
 * A console game's battery RAM as a file (save.h). In flash, core 0's, at the session's two ends: no loop of core 1 and no core's hot path is touched
 */
#include <stdbool.h>
#include <string.h>
#include "ff.h"
#include "remember.h"
#include "save.h"

uint32_t save_n;
static uint32_t crc;		// the RAM's as the session began with it
static uint8_t *ram;
static char *file;

void save_open(char *path, const char *name, uint8_t *r, uint32_t n)
{
	FIL f;
	UINT br;
	char *to = strrchr(path, '/') + 1;
	// (a name with a ~ is the short one: f_readdir gives it where the long one has a character that code page 437 hasn't. It keeps its extension,
	// POKEMO~1.GBC.SAV: POKEMO~1.SAV can be the short name of another game's save, and f_open takes either)
	const char *dot = strchr(name, '~') ? 0 : strrchr(name, '.');
	size_t k = dot ? (size_t)(dot - name) : strlen(name);
	if (!n || to - path + k > 255 - 4)		// (a folder and a name of over 251 characters: no save)
		return;
	memcpy(to, name, k);
	strcpy(to + k, ".SAV");
	if (f_open(&f, path, FA_READ) == FR_OK) {
		f_read(&f, r, n, &br);			// (a shorter file: the core's fill stays behind it)
		f_close(&f);
	}
	file = path, ram = r, save_n = n;
	crc = remember_crc32(r, n);
}

// The room first (the seek past the end takes the clusters), then the bytes, over the file's own from 0 on: a full drive leaves the old save whole, and
// a longer file (a PC emulator's, a clock's 48 bytes at its end) keeps its tail. The map in flash changes at f_close alone: a power cut leaves the old
const char *save_close(void)
{
	FIL f;
	UINT bw;
	if (!save_n || remember_crc32(ram, save_n) == crc)
		return 0;
	if (f_open(&f, file, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK)	// (no: a file a PC made read-only, or no room for a new one's name)
		return f_stat(file, 0) == FR_OK ? "Not saved: .SAV is read-only" : "Drive full: game not saved";
	uint32_t old = f_size(&f);
	bool ok = f_lseek(&f, save_n) == FR_OK && f_tell(&f) == save_n && f_lseek(&f, 0) == FR_OK && f_write(&f, ram, save_n, &bw) == FR_OK && bw == save_n;
	if (!ok) {
		f_lseek(&f, old);
		f_truncate(&f);
	}
	ok = f_close(&f) == FR_OK && ok;
	if (!ok && !old)
		f_unlink(file);
	return ok ? 0 : "Drive full: game not saved";
}
