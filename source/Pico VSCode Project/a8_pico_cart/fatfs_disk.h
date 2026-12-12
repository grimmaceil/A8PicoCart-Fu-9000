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

#ifndef __FATFS_DISK_H__
#define __FATFS_DISK_H__

#include "flash_fs.h"

// The drive's sectors, FatFs's bounds, f_mkfs's and the USB drive's size:
// one per flash slot (flash_fs.h), 30600. Never more: the flash layer knows
// nothing of FAT, so a sector once written keeps its slot, and upstream's
// 30716 (one per map entry) left sectors with no slot once all were used
#define SECTOR_NUM ((NUM_FLASH_SECTORS - 15) * 8)
#define SECTOR_SIZE 512

void create_fatfs_disk();
bool mount_fatfs_disk();
bool fatfs_is_mounted();
uint32_t fatfs_disk_read(uint8_t* buff, uint32_t sector, uint32_t count);
uint32_t fatfs_disk_write(const uint8_t* buff, uint32_t sector, uint32_t count);
void fatfs_disk_sync();

#endif