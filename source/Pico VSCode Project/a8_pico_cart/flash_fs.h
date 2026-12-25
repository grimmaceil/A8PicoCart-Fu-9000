/**
 *    _   ___ ___ _       ___          _   
 *   /_\ ( _ ) _ (_)__ _ / __|__ _ _ _| |_ 
 *  / _ \/ _ \  _/ / _/_\ (__/ _` | '_|  _|
 * /_/ \_\___/_| |_\__\_/\___\__,_|_|  \__|
 *                                         
 * 
 * Atari 8-bit cartridge for Raspberry Pi Pico
 *
 * Robin Edwards 2023
 *
 * Needs to be a release NOT debug build for the cartridge emulation to work
 */

#ifndef __FLASH_FS_H__
#define __FLASH_FS_H__

#include <stdbool.h>
#include <stdint.h>

// The file system's flash: 3840 4K blocks, from 1 MB to the 16 MB end. The
// first 15 hold the map (an 8-byte header, then 30716 entries: a FAT sector's
// slot each, 0 none); each of the others 8 slots of 512 bytes. The drive has
// a sector per slot (SECTOR_NUM, fatfs_disk.h), not per entry. Its journal, for
// a power cut, is apart from it: 0x0E0000-0x0F0FFF (flash_fs.c)
#define HW_FLASH_STORAGE_BASE  (1024 * 1024)	// the file system's start in flash (a cartridge's sector list: slots from here, bigcart.c)
#define NUM_FLASH_SECTORS 3840
#define NUM_FAT_SECTORS 30716

int flash_fs_mount();	// 0: there is one. First it mends what a power cut left half done: flash writes
void flash_fs_create();		// an empty one, with no header yet: a mount fails ...
void flash_fs_created();	// ... until this, when the volume is on it
void flash_fs_sync();	// what was written since the last one is kept from here on. Not from an interrupt that may meet a write
void flash_fs_read_FAT_sector(uint16_t fat_sector, void *buffer);
bool flash_fs_write_FAT_sector(uint16_t fat_sector, const void *buffer);	// false: no free slot, nothing written
bool flash_fs_verify_FAT_sector(uint16_t fat_sector, const void *buffer);	// true: these bytes are in its slot (false without one)
// where FAT sector fat_sector's 512 bytes lie in flash (an offset from the
// flash's start), or 0 if the map has no place for it (never written)
uint32_t flash_fs_sector_offset(uint32_t fat_sector);

// Remember's two flash sectors, just below the file system (remember.h)
const uint8_t *flash_remember_sector(int n);
bool flash_remember_write(int n, const uint8_t *record);
bool flash_remember_strike(int n, const uint8_t *page);
void flash_remember_erase(void);

#endif