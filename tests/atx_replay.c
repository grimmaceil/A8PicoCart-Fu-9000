/*
 * Gives the firmware's atx.c the reads an Altirra run made of an ATX image
 * through the model of the cart (tests/altirra/formats.py writes them: a
 * line each, the time in us, the sector, and the model's answer: the slot
 * of the track's sector list it read last, 99 for none, and the FDC
 * status). The firmware must read the same copy of each sector with the
 * same status, and must not answer later than the model did: the next
 * read can't come before the answer to the one before it.
 *
 *   atx_replay image.atx reads.trace
 */
#include <stdio.h>
#include <string.h>
#include "atx.h"

static unsigned char data[400000];
static unsigned bytes;

static int file_read(void *ctx, uint32_t off, void *buf, uint32_t n)
{
	(void)ctx;
	if (off > bytes || n > bytes - off)
		return 1;
	memcpy(buf, data + off, n);
	return 0;
}

int main(int argc, char **argv)
{
	static atx_cache_t cache;
	static unsigned char buf[512];
	atx_t a;
	FILE *f;
	if (argc < 3 || !(f = fopen(argv[1], "rb"))) {
		printf("usage: atx_replay image.atx reads.trace\n");
		return 2;
	}
	bytes = (unsigned)fread(data, 1, sizeof(data), f);
	fclose(f);
	if (!atx_mount(&a, &cache, file_read, NULL, bytes) || !(f = fopen(argv[2], "r"))) {
		printf("atx_replay: can't use %s or %s\n", argv[1], argv[2]);
		return 2;
	}
	unsigned long long t, prev_done = 0;
	int sector, slot, fdc, n = 0, bad = 0;
	while (fscanf(f, "%llu %d %d %d", &t, &sector, &slot, &fdc) == 4) {
		uint8_t cfb[4] = { 0x31, 0x52, (uint8_t)sector, (uint8_t)(sector >> 8) };
		uint64_t done;
		bool has_data;
		atx_command(&a, 0, cfb, buf, t, &done, &has_data);
		int got = cache.last_index < 0 ? 99 : cache.last_index;
		n++;
		// (200 us: the trace's times are rounded from machine cycles)
		if (n > 1 && t + 200 < prev_done) {
			printf("FAIL read %d: it came at %llu, before the firmware's answer to the last one, %llu\n", n, t, prev_done);
			bad++;
		}
		if (got != slot || a.fdc != fdc) {
			printf("FAIL read %d, sector %d: the firmware read slot %d with status $%02X, the model slot %d with $%02X\n",
				n, sector, got, a.fdc, slot, fdc);
			bad++;
		}
		prev_done = done;
	}
	fclose(f);
	if (bad || !n) {
		printf("atx_replay: %d reads, %d FAILED\n", n, bad);
		return 1;
	}
	printf("atx_replay: PASS (%d reads as the Altirra model answered them)\n", n);
	return 0;
}
