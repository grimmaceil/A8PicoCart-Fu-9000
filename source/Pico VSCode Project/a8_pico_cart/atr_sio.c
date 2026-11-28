/**
 * Disk drive commands on an ATR image, for the 400/800 ATR mode (atr_sio.h).
 * Behaves like an 810/1050 (and a PERCOM-aware drive for MyDOS and others)
 * as far as the OS's SIO routine can tell; there's no sector timing and no
 * copy protection.
 */

#include <string.h>
#include "atr_sio.h"

bool atr_padded_boot(uint16_t sector_size, uint32_t image_bytes)
{
	return sector_size == 256 && image_bytes >= 3 * 256 && image_bytes % 256 == 0;
}

uint32_t atr_num_sectors(uint16_t sector_size, uint32_t image_bytes)
{
	if (sector_size <= 128)
		return image_bytes / 128;
	if (atr_padded_boot(sector_size, image_bytes))
		return image_bytes / 256;
	// sectors 1-3 are 128 bytes
	if (image_bytes < 3 * 128)
		return image_bytes / 128;
	return 3 + (image_bytes - 3 * 128) / sector_size;
}

static void set_geometry(atr_geometry_t *g, uint32_t data_offset, uint16_t sector_size, uint32_t image_bytes)
{
	g->data_offset = data_offset;
	g->sector_size = sector_size;
	g->num_sectors = atr_num_sectors(sector_size, image_bytes);
	// physical until atr_set_boot_layout says otherwise
	g->boot_layout = atr_padded_boot(sector_size, image_bytes) ? ATR_BOOT_PHYSICAL : ATR_BOOT_LOGICAL;
	g->write_protected = false;
}

bool atr_header_geometry(const uint8_t hdr[ATR_HEADER_SIZE], uint32_t file_bytes, atr_geometry_t *g)
{
	uint16_t sector_size = hdr[4] | (hdr[5] << 8);
	if (hdr[0] != 0x96 || hdr[1] != 0x02 || file_bytes < ATR_HEADER_SIZE)
		return false;
	if (sector_size != 128 && sector_size != 256 && sector_size != 512)
		return false;
	set_geometry(g, ATR_HEADER_SIZE, sector_size, file_bytes - ATR_HEADER_SIZE);
	// Write protect: bit 0 of the header's last byte, APE's convention
	// (https://x868k.com/retro/a8/atr.html; atari800's SIO_Mount takes the
	// whole byte). SIO2PC's own flag, bit 5 of byte 8, isn't used: APE keeps
	// a CRC in bytes 8-11, which would write protect images at random.
	g->write_protected = hdr[15] & 1;
	return true;
}

// As atari800 does (SIO_Mount): up to 1040 x 128 bytes is single (or
// enhanced) density; anything larger is double density, with 256-byte boot
// sector slots ("physical") if the size is a whole number of 256-byte
// sectors, else with 128-byte ones.
bool atr_xfd_geometry(uint32_t file_bytes, atr_geometry_t *g)
{
	if (file_bytes < 3 * 128 || file_bytes % 128)
		return false;
	set_geometry(g, 0, file_bytes > 1040 * 128 ? 256 : 128, file_bytes);
	return true;
}

void atr_set_boot_layout(atr_geometry_t *g, const uint8_t *pad)
{
	if (g->boot_layout == ATR_BOOT_LOGICAL)
		return;
	g->boot_layout = ATR_BOOT_SIO2PC;
	for (uint32_t i = 0; i < ATR_PAD_SIZE; i++)
		if (pad[i])
			g->boot_layout = ATR_BOOT_PHYSICAL;
}

uint32_t atr_sector_offset(const atr_geometry_t *g, uint32_t sector, uint8_t page)
{
	if (sector <= 3)	// 128 bytes each: one page
		return g->data_offset + (sector - 1) * (g->boot_layout == ATR_BOOT_PHYSICAL ? 256 : 128);
	return g->data_offset + (g->boot_layout == ATR_BOOT_LOGICAL ? 3 * 128 : 3 * 256)
		+ (sector - 4) * g->sector_size + page * 128;
}

uint16_t atr_sector_bytes(const atr_disk_t *d, uint32_t sector)
{
	return sector <= 3 ? 128 : d->sector_size;
}

static void percom(const atr_disk_t *d, uint8_t *p)
{
	uint32_t n = d->num_sectors;
	bool mfm = d->sector_size != 128 || n == 1040;	// double or enhanced density
	memset(p, 0, 12);
	if (n == 720 || n == 1040) {	// 40 tracks, 18 (or 26) sectors a track, one side
		p[0] = 40;
		p[3] = n == 720 ? 18 : 26;
	} else if (d->sector_size == 256 && (n == 1440 || n == 2880 || n == 5760)) {
		// two sides, as AtariSIO (AtrImage.cpp, SetFormat) and atari800
		// (SIO_ReadStatusBlock) report them: 40 tracks of 18 (the XF551's
		// 360K), 80 of 18 (720K), 80 of 36 (1.44M)
		p[0] = n == 1440 ? 40 : 80;
		p[3] = n == 5760 ? 36 : 18;
		p[4] = 1;				// sides, less one
	} else {						// anything else: one track of every sector
		p[0] = 1;
		p[2] = n >> 8;
		p[3] = n;
	}
	p[1] = 1;					// step rate
	p[5] = mfm ? 4 : 0;
	p[6] = d->sector_size >> 8;
	p[7] = d->sector_size;
	p[8] = 0xFF;				// drive present
}

uint8_t atr_sio_command(const atr_disk_t *d, const uint8_t cfb[4], uint8_t *buf)
{
	uint8_t cmd = cfb[1];
	uint32_t sector = cfb[2] | (cfb[3] << 8);

	if (cfb[0] != SIO_DEVICE_D1 + d->unit)
		return SIO_TIMEOUT;

	switch (cmd) {
	case 0x52:	// 'R' read sector
		if (sector < 1 || sector > d->num_sectors)
			return SIO_NAK;
		for (uint8_t page = 0; page * 128 < atr_sector_bytes(d, sector); page++)
			if (d->read_page(d->ctx, sector, page, buf + page * 128))
				return SIO_DEVICE_ERROR;
		return SIO_OK;

	case 0x50:	// 'P' put sector
	case 0x57:	// 'W' write sector (with verify)
		if (sector < 1 || sector > d->num_sectors)
			return SIO_NAK;
		if (d->read_only)
			return SIO_DEVICE_ERROR;
		for (uint8_t page = 0; page * 128 < atr_sector_bytes(d, sector); page++)
			if (d->write_page(d->ctx, sector, page, buf + page * 128))
				return SIO_DEVICE_ERROR;
		return SIO_OK;

	case 0x53:	// 'S' status: drive, controller (inverted), format timeout, unused
		buf[0] = (d->read_only ? 0x08 : 0)
			| (d->sector_size == 256 ? 0x20 : 0)
			| (d->sector_size == 128 && d->num_sectors == 1040 ? 0x80 : 0);
		buf[1] = 0xFF;
		buf[2] = 0xE0;
		buf[3] = 0x00;
		return SIO_OK;

	case 0x4E:	// 'N' read PERCOM block
		percom(d, buf);
		return SIO_OK;

	case 0x4F:	// 'O' write PERCOM block: the image's geometry stays
		return SIO_OK;

	case 0x21:	// '!' format
	case 0x22:	// '"' format enhanced density
		if (d->read_only)
			return SIO_DEVICE_ERROR;
		if (d->format(d->ctx))
			return SIO_DEVICE_ERROR;
		memset(buf, 0xFF, 512);	// no bad sectors
		return SIO_OK;

	default:	// including '?' (high speed index): a standard drive
		return SIO_NAK;
	}
}
