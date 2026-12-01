/**
 * The print files on the cart's file system (prn_files.h).
 */

#include <string.h>
#include "prn_files.h"

void prn_dir_make(void)
{
	FILINFO fno;
	if (f_stat(ATR_PRN_DIR, &fno) == FR_NO_FILE)
		f_mkdir(ATR_PRN_DIR);
}

unsigned prn_file_create(FIL *fil, atr_prn_scan_t *scan, FILINFO *fno)
{
	DIR dir;
	char path[ATR_PRN_PATH_SIZE];
	atr_prn_scan_init(scan);
	FRESULT r = f_opendir(&dir, ATR_PRN_DIR);
	if (r == FR_NO_PATH)	// no such folder (or a file of its name: f_mkdir then fails)
		r = f_mkdir(ATR_PRN_DIR);
	else if (r == FR_OK) {
		while ((r = f_readdir(&dir, fno)) == FR_OK && fno->fname[0])
			if (!(fno->fattrib & AM_DIR))
				atr_prn_scan_name(scan, fno->fname);
		f_closedir(&dir);
	}
	unsigned n = atr_prn_scan_next(scan);
	if (r != FR_OK || n == 0)
		return 0;
	atr_prn_file_path(n, path);
	return f_open(fil, path, FA_WRITE | FA_CREATE_NEW) == FR_OK ? n : 0;
}

bool prn_text_write(FIL *fil, uint8_t *buf, prn_text_t *t, bool all, bool sync)
{
	UINT n = all ? t->len : t->len - t->len % PRN_PIECE, bw;
	bool ok = true;
	if (fil && n) {
		ok = f_write(fil, buf, n, &bw) == FR_OK && bw == n;
		t->unsynced += n;
	}
	if (sync || t->unsynced >= PRN_SYNC_AT || !fil || !ok) {
		if (fil && ok && t->unsynced)
			ok = f_sync(fil) == FR_OK;
		t->unsynced = 0;
	}
	memmove(buf, buf + n, t->len - n);
	t->len -= n;
	return ok;
}
