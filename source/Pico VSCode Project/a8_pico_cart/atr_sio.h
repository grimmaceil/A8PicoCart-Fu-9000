/**
 * Disk drive commands on an ATR image, for the 400/800 ATR mode.
 *
 * In that mode the boot ROM's SIO trap (A8PicoCart.asm, "400/800 ATR MODE")
 * hands each command frame for D1: to D4: the OS's SIO routine was about to
 * send over to the cartridge, which answers it here the way a drive would, and the
 * trap returns from SIO with the status. Kept free of Pico SDK and FatFs
 * headers so it can be unit tested on a PC (tests/test_atr_sio.c).
 */

#ifndef __ATR_SIO_H__
#define __ATR_SIO_H__

#include <stdbool.h>
#include <stdint.h>

// SIO status, as SIOV returns it in Y and STATUS
#define SIO_OK			0x01
#define SIO_TIMEOUT		0x8A	// no such device
#define SIO_NAK			0x8B	// command refused
#define SIO_DEVICE_ERROR	0x90	// the drive said "error" (e.g. write protected, read failed)

#define SIO_DEVICE_D1	0x31

typedef struct {	// (24 bytes: the small fields together, no padding)
	uint16_t sector_size;	// 128, 256 or 512; sectors 1-3 are 128 bytes in any case
	bool read_only;
	uint8_t unit;	// the drive it's in: 0 = D1: ... 3 = D4:
	uint32_t num_sectors;
	// one 128-byte page of a sector (page 0 = its first 128 bytes); 0 = OK
	int (*read_page)(void *ctx, uint32_t sector, uint8_t page, uint8_t *buf);
	int (*write_page)(void *ctx, uint32_t sector, uint8_t page, const uint8_t *buf);
	int (*format)(void *ctx);	// every sector to zero; 0 = OK
	void *ctx;
} atr_disk_t;

// How a 256-byte-sector image stores sectors 1-3 (the Atari always sees 128
// bytes of each). The names and the rules are the atari800 emulator's
// (src/sio.c, SIO_Mount and SeekSector):
// - logical: 3 x 128 bytes, then sector 4. The standard, 720 sectors =
//   183936 bytes.
// - physical: each in a 256-byte slot like any other sector, its data in the
//   slot's first 128 bytes. 720 sectors = 184320 bytes.
// - SIO2PC: 3 x 128 bytes, then 384 unused bytes, then sector 4. Also 184320.
// An image is logical unless its size is a whole number of 256-byte sectors.
// It's then physical if any of its bytes $180-$2FF isn't zero (physical has
// sector 3 there, SIO2PC the unused bytes), else SIO2PC.
enum { ATR_BOOT_LOGICAL, ATR_BOOT_PHYSICAL, ATR_BOOT_SIO2PC };

// Where an image file's sectors are
typedef struct {	// (12 bytes: the 32-bit fields first, no padding)
	uint32_t data_offset;	// of sector 1 in the file: 16 (ATR header) or 0 (XFD)
	uint32_t num_sectors;
	uint16_t sector_size;	// 128, 256 or 512
	uint8_t boot_layout;	// ATR_BOOT_*
	bool write_protected;	// by the ATR header
} atr_geometry_t;

#define ATR_HEADER_SIZE	16
#define ATR_PAD_OFFSET	0x180	// in the image: the bytes that tell physical
#define ATR_PAD_SIZE	0x180	// from SIO2PC (atr_set_boot_layout)

// True if a 256-byte-sector image has 768 bytes for sectors 1-3 (physical or
// SIO2PC), by its size (without the header).
bool atr_padded_boot(uint16_t sector_size, uint32_t image_bytes);

// Sector count of an image, from its sector size and its size without the
// header.
uint32_t atr_num_sectors(uint16_t sector_size, uint32_t image_bytes);

// Geometry from an ATR file's 16-byte header and the file's size; false if
// it isn't an ATR. If g->boot_layout isn't ATR_BOOT_LOGICAL on return, read
// the image's bytes ATR_PAD_OFFSET.. and call atr_set_boot_layout.
bool atr_header_geometry(const uint8_t hdr[ATR_HEADER_SIZE], uint32_t file_bytes, atr_geometry_t *g);

// Geometry of an XFD file (a raw image: no header) from its size; false if
// the size fits no disk.
bool atr_xfd_geometry(uint32_t file_bytes, atr_geometry_t *g);

// Physical or SIO2PC, for an image with padded boot sectors: pad is its
// ATR_PAD_SIZE bytes at ATR_PAD_OFFSET.
void atr_set_boot_layout(atr_geometry_t *g, const uint8_t *pad);

// File offset of one 128-byte page of a sector (sector from 1).
uint32_t atr_sector_offset(const atr_geometry_t *g, uint32_t sector, uint8_t page);

// Bytes in one sector: 128 for sectors 1-3, else the image's sector size.
uint16_t atr_sector_bytes(const atr_disk_t *d, uint32_t sector);

// One SIO command for the disk. cfb is the command frame as the OS built it
// (CDEVIC..CAUX2: device, command, aux1, aux2); a device other than the
// disk's drive (SIO_DEVICE_D1 + unit) gets SIO_TIMEOUT. buf holds the data frame of a
// command that sends one (put/write sector), and receives the data frame of
// one that returns one (read sector, status, PERCOM, format); it must hold
// at least 512 bytes. Returns the SIO status.
uint8_t atr_sio_command(const atr_disk_t *d, const uint8_t cfb[4], uint8_t *buf);

#endif
