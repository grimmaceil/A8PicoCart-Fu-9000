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

int flash_fs_mount();
void flash_fs_create();
void flash_fs_sync();
void flash_fs_read_FAT_sector(uint16_t fat_sector, void *buffer);
void flash_fs_write_FAT_sector(uint16_t fat_sector, const void *buffer);
bool flash_fs_verify_FAT_sector(uint16_t fat_sector, const void *buffer);
// where FAT sector fat_sector's 512 bytes lie in flash (an offset from the
// flash's start), or 0 if the map has no place for it (never written)
uint32_t flash_fs_sector_offset(uint32_t fat_sector);

// Remember's two flash sectors, just below the file system (remember.h)
const uint8_t *flash_remember_sector(int n);
bool flash_remember_write(int n, const uint8_t *record);
bool flash_remember_strike(int n, const uint8_t *page);
void flash_remember_erase(void);

#endif