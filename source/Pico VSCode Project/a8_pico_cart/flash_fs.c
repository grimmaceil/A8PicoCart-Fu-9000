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

#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

#include <stdio.h>
#include <string.h>

#include "flash_fs.h"
#include "remember.h"

// Implements 512 byte FAT sectors on 4096 byte flash sectors.
// Doesn't really implement wear levelling (e.g. the fs_map) so not for heavy use but should be
// fine for the intended use case.
//
// The power may go at any erase or page (the switch, the cart's button, the USB cable), and the drive must live:
// docs/superpowers/specs/2026-12-24-drive-power-cut-design.md, tests/test_power_cut.c. So a 4K block that holds
// something is only ever erased by flash_replace (below), and a sector's old slot stays taken until the map that
// names the new one is in flash (flash_fs_sync).

// (HW_FLASH_STORAGE_BASE: flash_fs.h)
#define MAGIC_8_BYTES "RHE!FS30"

// (NUM_FAT_SECTORS, NUM_FLASH_SECTORS: flash_fs.h)
typedef struct {
    uint8_t header[8];
    uint16_t sectors[NUM_FAT_SECTORS];  // map FAT sectors -> flash slots
} sector_map;

// not zeroed at power-on (saves boot time): flash_fs_mount() reads all of it
// from flash, or fails before it's used, and flash_fs_create() clears it
sector_map __uninitialized_ram(fs_map);
static uint16_t map_dirty;      // bit n: block n of the map is not in flash as it is here

uint8_t used_bitmap[NUM_FLASH_SECTORS];    // a bit for each slot the map names, here or still in flash: not to be written

static uint16_t write_sector;   // the open block: the flash sector we are writing to
static uint8_t write_sector_bitmap;   // 1 for each of its slots still erased. Good over a sync and a mount: only a slot handed out clears its bit

// each sector entry in the sector map is a slot's number, in 512s from the file system's start:
//  13 bits of sector (indexing 8192 4k flash sectors)
//   3 bits of offset (0->7 512 byte FAT sectors in each 4k flash sector)
#define SLOT(entry)     (HW_FLASH_STORAGE_BASE + (entry) * 512)    // where it is, from the flash's start
#define IN_FLASH(offset) ((const void *)(XIP_BASE + (offset)))

// (the SDK's: from RAM, interrupts off, the flash deaf meanwhile, so buffer must be in RAM; its cache emptied after)
static void flash_erase(uint32_t offset, uint32_t size)
{
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(offset, size);
    restore_interrupts(ints);
}

static void flash_program(uint32_t offset, const void *buffer, uint32_t size)
{
    uint32_t ints = save_and_disable_interrupts();
    flash_range_program(offset, buffer, size);
    restore_interrupts(ints);
}

/*
 The journal, below Remember's sectors: 16 blocks of 4K, erased in one go (64K: by the data sheets 150-250 ms, some
 10-16 a use, where a 4K erase is 50) at every 16th use, and a block of 512 records, 8 bytes each: the number of the
 block to replace with its complement above it, and the CRC of its new 4K. A page or a strike cut half way leaves no
 record: of each of the number's bits just one of the two is 0, so one bit too many or too few and the halves are no
 complements. Record n goes with journal block n & 15. $FF: not used yet; 0: struck out, done with. At most the last one
 is neither: flash_fs_mount does it again.
*/
#define JOURNAL         0x0E0000    // (memmap_custom.ld: the firmware ends before it)
#define JOURNAL_RECORDS 0x0F0000
_Static_assert(JOURNAL_RECORDS + FLASH_SECTOR_SIZE <= REMEMBER_FLASH_OFFSET, "the journal ends before Remember's sectors");
static uint16_t jn;     // the next record: found by flash_fs_mount, which comes before every write

// Record jn's 8 bytes; the $FFs around them program nothing. Not inlined: its page is on the stack only while it runs
static void __attribute__((noinline)) journal_record(uint32_t number, uint32_t sum)
{
    uint32_t page[FLASH_PAGE_SIZE / 4];
    memset(page, 0xFF, sizeof page);
    page[jn * 2 & 63] = number;
    page[(jn * 2 & 63) + 1] = sum;
    flash_program(JOURNAL_RECORDS + (jn * 8 & ~255), page, sizeof page);
}

// The second half of flash_replace, and the mount's repair: the block itself, then the record struck out
static void journal_apply(uint32_t block, const void *new4k)
{
    flash_erase(SLOT(block * 8), FLASH_SECTOR_SIZE);
    flash_program(SLOT(block * 8), new4k, FLASH_SECTOR_SIZE);
    journal_record(0, 0);
    jn++;
}

// The only way a block that holds something is erased: after a power cut at any step the block has its old 4K or the
// new, once the drive is mounted. new4k in RAM. 34 pages, a 4K erase, 1/16 of a 64K one
static void flash_replace(uint32_t block, const void *new4k)
{
    // A journal block with bytes in it is passed over, its record with it: a cut before the commit left them, or another
    // program that was in this flash
    const uint32_t *j;
    while (jn & 15 && (*(j = IN_FLASH(JOURNAL + (jn & 15) * FLASH_SECTOR_SIZE)) != 0xFFFFFFFF || memcmp(j, j + 1, FLASH_SECTOR_SIZE - 4)))
        jn++;
    if (jn == 512) {
        flash_erase(JOURNAL_RECORDS, FLASH_SECTOR_SIZE);    // (all struck: nothing is lost with them)
        jn = 0;
    }
    if (!(jn & 15))
        flash_erase(JOURNAL, 16 * FLASH_SECTOR_SIZE);
    flash_program(JOURNAL + (jn & 15) * FLASH_SECTOR_SIZE, new4k, FLASH_SECTOR_SIZE);
    journal_record(block | ~block << 16, remember_crc32(new4k, FLASH_SECTOR_SIZE));     // from here on it is the new 4K
    journal_apply(block, new4k);
}

// An erased slot's map entry: the open block's next, or the first of a block no
// map names, erased and opened. 0 if there is none (no entry: block 0 is the map's)
static uint16_t getNextWriteSector()
{
    if (!write_sector_bitmap) {
        uint16_t i = write_sector;
        while (used_bitmap[i])
            if ((i = (i + 1) % NUM_FLASH_SECTORS) == write_sector)
                return 0;
        flash_erase(SLOT(i * 8), FLASH_SECTOR_SIZE);
        write_sector = i;
        write_sector_bitmap = 0xFF;
    }
    uint16_t entry = write_sector << 3 | __builtin_ctz(write_sector_bitmap);
    write_sector_bitmap &= write_sector_bitmap - 1;
    return entry;
}

// The slots the map names. An entry past the flash ($FFFF: a map torn by a power cut before there was a journal) is none:
// its place would be Remember's sectors, round the flash's end
static void init_used_bitmap() {
    memset(used_bitmap, 0, NUM_FLASH_SECTORS);
    memset(used_bitmap, 0xFF, 15);    // first 15 flash sectors used by fs map
    for (int i=0; i<NUM_FAT_SECTORS; i++) {
        uint16_t mapEntry = fs_map.sectors[i];
        if (mapEntry < NUM_FLASH_SECTORS * 8)
            used_bitmap[mapEntry >> 3] |= 1 << (mapEntry & 7);
        else
            fs_map.sectors[i] = 0;
    }
}

int flash_fs_mount()
{
    // First of all what a power cut left in the journal: a last record that isn't struck, its halves and its CRC right:
    // its block may be anything, and is written again. (fs_map is the 4K of RAM for it: read from flash below)
    const uint32_t *r = IN_FLASH(JOURNAL_RECORDS);
    for (jn = 512; jn && (r[jn * 2 - 2] & r[jn * 2 - 1]) == 0xFFFFFFFF; jn--) ;
    if (jn && (uint16_t)(r[jn * 2 - 2] ^ r[jn * 2 - 2] >> 16) == 0xFFFF) {
        jn--;
        memcpy(&fs_map, IN_FLASH(JOURNAL + (jn & 15) * FLASH_SECTOR_SIZE), FLASH_SECTOR_SIZE);
        if (remember_crc32((uint8_t *)&fs_map, FLASH_SECTOR_SIZE) == r[jn * 2 + 1])
            journal_apply(r[jn * 2] & 0xFFFF, &fs_map);
        else
            jn++;
    }

    map_dirty = 0;
    memcpy(&fs_map, IN_FLASH(HW_FLASH_STORAGE_BASE), sizeof fs_map);
    if (memcmp(fs_map.header, MAGIC_8_BYTES, 8) != 0) {
        printf("mountFlashFS() - magic bytes not found\n");
        return 1;
    }
    init_used_bitmap();
    return 0;
}

// A new file system. Its header goes first, with the map's block 0, and comes last, when the volume is made
// (create_fatfs_disk): a power cut in between leaves no header, and the next USB start formats (main.c). Not the old
// files with their bytes gone, nor a header with no volume, which nothing would format
void flash_fs_create()
{
    printf("flash_fs_create()\n");
    memset(&fs_map, 0, sizeof(fs_map));
    flash_replace(0, &fs_map);
    map_dirty = 0x7FFE;
    flash_fs_sync();
}

void flash_fs_created()
{
    memcpy(fs_map.header, MAGIC_8_BYTES, 8);    // (strcpy put its NUL in sectors[0])
    map_dirty |= 1;
    flash_fs_sync();
}

// The map's changed blocks into flash, each whole or not at all. The last one first: block 0 has the drive's first
// megabyte, the FATs and the root folder, so a new file's name comes after its data. Only when all are there are the
// old slots free (the open block stays open)
void flash_fs_sync()
{
    if (!map_dirty)
        return;
    for (int i=14; i>=0; i--)
        if (map_dirty >> i & 1)
            flash_replace(i, (uint8_t*)&fs_map+(4096*i));
    map_dirty = 0;
    init_used_bitmap();
}

void flash_fs_read_FAT_sector(uint16_t fat_sector, void *buffer)
{
    uint32_t offset = flash_fs_sector_offset(fat_sector);
    if (offset)
        memcpy(buffer, IN_FLASH(offset), 512);
    else
        memset(buffer, 0, 512);
}

// Where a FAT sector lies in flash: a map entry times 512 from the file
// system's base (bigcart.c reads big cartridges from there, byte by byte)
uint32_t flash_fs_sector_offset(uint32_t fat_sector)
{
    if (fat_sector >= NUM_FAT_SECTORS || !fs_map.sectors[fat_sector])
        return 0;
    return SLOT(fs_map.sectors[fat_sector]);
}

// Into an erased slot; with none left (a drive whose slots were all used once), into the sector's own, or for a sector
// without one the first free one, by its block's flash_replace, the 7 other sectors in it as they were.
// False, and nothing written, if no slot is free. Only a sector without one
// can meet that: on a drive formatted with more sectors than slots (30716,
// before v0.2.23), until the flash reset
bool flash_fs_write_FAT_sector(uint16_t fat_sector, const void *buffer)
{
    uint16_t old = fs_map.sectors[fat_sector], mapEntry = getNextWriteSector();
    if (mapEntry)
        flash_program(SLOT(mapEntry), buffer, 512);
    else {
        if (!(mapEntry = old)) {
            uint16_t i = 0;
            while (used_bitmap[i] == 0xFF)
                if (++i == NUM_FLASH_SECTORS) {
                    if (!map_dirty)
                        return false;
                    flash_fs_sync();    // (sectors written again and again with no sync: their old slots are free after one)
                    i = 0;
                }
            mapEntry = i << 3 | __builtin_ctz(~used_bitmap[i]);
        }
        uint8_t buf[FLASH_SECTOR_SIZE];     // (stack_room.sh counts it)
        memcpy(buf, IN_FLASH(SLOT(mapEntry & ~7)), FLASH_SECTOR_SIZE);
        memcpy(buf + (mapEntry & 7) * 512, buffer, 512);
        flash_replace(mapEntry >> 3, buf);
    }
    if (mapEntry != old) {      // (the old slot stays in used_bitmap: the map in flash names it until the sync)
        fs_map.sectors[fat_sector] = mapEntry;
        used_bitmap[mapEntry >> 3] |= 1 << (mapEntry & 7);
        map_dirty |= 1 << ((fat_sector + 4) >> 11);     // (2 bytes each after 8 of header, 4096 a block)
    }
    return true;
}

// The sector's bytes are in flash. (Never written is not: it reads as zeros, but a cartridge's sector list wants a slot)
bool flash_fs_verify_FAT_sector(uint16_t fat_sector, const void *buffer)
{
    uint32_t offset = flash_fs_sector_offset(fat_sector);
    return offset && memcmp(buffer, IN_FLASH(offset), 512) == 0;
}

/*
 Remember's two sectors (remember.h): raw flash just below the file system,
 so the state is read without FatFs and a write can't be half done.
*/
_Static_assert(REMEMBER_FLASH_OFFSET + REMEMBER_SECTORS * REMEMBER_SECTOR_SIZE == HW_FLASH_STORAGE_BASE &&
    REMEMBER_SECTOR_SIZE == FLASH_SECTOR_SIZE && REMEMBER_PROGRAM_SIZE % FLASH_PAGE_SIZE == 0 &&
    REMEMBER_STRIKE_SIZE == FLASH_PAGE_SIZE,
    "Remember's sectors end where the file system starts");

// sector n (0 or 1) as it is in flash
const uint8_t *flash_remember_sector(int n)
{
    return (const uint8_t *)(XIP_BASE + REMEMBER_FLASH_OFFSET + n * FLASH_SECTOR_SIZE);
}

// Erases sector n and programs record into it: REMEMBER_PROGRAM_SIZE bytes,
// which must be in RAM (flash can't be read while it's programmed). True if
// the sector then reads back as the record. Not inlined, and not static: the
// bus simulation stands in for it (rp2040js can't write flash).
bool __attribute__((noinline)) flash_remember_write(int n, const uint8_t *record)
{
    uint32_t offset = REMEMBER_FLASH_OFFSET + n * FLASH_SECTOR_SIZE;
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(offset, FLASH_SECTOR_SIZE);
    flash_range_program(offset, record, REMEMBER_PROGRAM_SIZE);
    restore_interrupts(ints);
    return memcmp(flash_remember_sector(n), record, REMEMBER_PROGRAM_SIZE) == 0;
}

// Programs page (REMEMBER_STRIKE_SIZE bytes, in RAM) over the start of
// sector n without erasing it: bits only go from 1 to 0 (remember.h, the
// records struck out). One page program, about a millisecond. True if the
// sector's first byte then reads as the page's. Not inlined, and not static:
// the bus simulation stands in for it.
bool __attribute__((noinline)) flash_remember_strike(int n, const uint8_t *page)
{
    uint32_t offset = REMEMBER_FLASH_OFFSET + n * FLASH_SECTOR_SIZE;
    uint32_t ints = save_and_disable_interrupts();
    flash_range_program(offset, page, REMEMBER_STRIKE_SIZE);
    restore_interrupts(ints);
    return flash_remember_sector(n)[0] == page[0];
}

// Both sectors erased: nothing is remembered (the menu's flash reset)
void flash_remember_erase(void)
{
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(REMEMBER_FLASH_OFFSET, REMEMBER_SECTORS * FLASH_SECTOR_SIZE);
    restore_interrupts(ints);
}
