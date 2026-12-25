# The drive survives a power cut (2026-12-24)

**The fault** (the review, `.superpowers/review-2026-12-24/3-storage-and-usb.md`, C1, I1-I3; read in the code, v0.3 has it too): `flash_fs.c` erases a 4K block and programs
it again in place. Power lost in between:
- a map block (`write_fs_map`): the files can't be found; without block 0's header the next USB start formats the drive (`main.c:84`, `:121`);
- a data block on a drive whose slots were all used once (`flash_erase_with_copy_sector`): seven sectors of other files are gone.

**Goal:** after a cut at ANY flash step the drive mounts, every file not being written is whole, and a sector being written is the old one or the new one. The layout of the
drive stays as it is: a cart's files stay, and v0.3 still reads the drive (the way back). No setting, no second format.

**One mechanism: `flash_replace(block, new4k)`, the only way a block that holds something is erased.**

1. The 4K go to a journal block; then a record (the block's number with its complement above it, the journal block's CRC-32) is programmed: the
   commit. A record half programmed or half struck is none: a bit too many or too few, and the halves are no complements.
2. The block is erased and programmed. The record is struck out (programmed to zeros).
3. `flash_fs_mount`, first of all: a record that isn't struck, its halves and its CRC right: step 2 again.

Where: below Remember (`0x0FE000`), the firmware ends at about `0x05E000`: 16 journal blocks at `0x0E0000` (64K, erased in one go every 16th use: by the data
sheets 150-250 ms, some 10-16 a use, where a 4K erase is 50), the records' block at `0x0F0000`: 512 of 8 bytes; record n goes with journal block n & 15; when it is full it is erased (nothing is pending then).
At the mount n is the first record still $FF. Before `flash_replace` programs a journal block it looks at it: one that isn't all $FF (a cut left it half
programmed, or it is another program's that was in the flash) is passed over. An assert: the firmware ends below `0x0E0000`.

**The rest of `flash_fs.c` follows from it:**

- `write_fs_map`: each changed map block by `flash_replace`.
- A sector is written as today into a free, erased slot. Its old slot is NOT free before the map that names the new one is in flash: `flash_fs_write_FAT_sector` frees nothing,
  the sync does it, by `used_bitmap` made again from the map (the open block, `write_sector`, stays open).
- The flash reset (and a new drive): the header goes first, with the map's block 0, and comes last, when the volume is finished (`create_fatfs_disk`). A cut in between
  leaves no header, and the next USB start formats.
- No free, erased slot: the sector's own block, or for a sector without one the first with room, with the 512 new bytes in it, by `flash_replace`. The map doesn't change for a
  sector that has a slot. `flash_erase_with_copy_sector` goes.

**With it, small:** `fatfs_disk_write` leaves a sector alone whose bytes are in flash already; `sync_callback` returns 0 (it returned nothing: USB could stop answering some 80 minutes after a copy); the PC's eject cancels the alarm and syncs before it answers.
(`/TIMING.TXT` stays as it was, a line at every menu start: in our logs only 1 start in 5 repeats its line, and with the journal the write is safe.)

**Test, on the PC first:** the firmware's own `flash_fs.c`, `fatfs_disk.c` and FatFs on a made-up flash (NOR's rule: a program only clears bits), power cut after every erase and
every 256-byte page of: a mount, a sector written, a file written, 32 KB copied, a print, a log line; the flash reset; and a cut within the mount's own repair, and in the middle of a record's page. Drives: fresh, one whose slots were
all used, and some with another program's bytes in the journal's place. After each cut: the mount, every other file's bytes, the written file old or new. The control: today's code must fail it. A drive made by today's code mounts, its
files the same; today's code reads a drive the new code wrote.
**Then:** `run_tests`, `ram_only`, `stack_room`, the bench's `sim`; a cart with the user's yes.
