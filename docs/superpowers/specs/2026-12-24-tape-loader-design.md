# Tapes in two parts, straight from flash (2026-12-24)

**The user:** "Xex shouldn't be using a buffer and read from flash! Cassettes too!" and "The cassette needs the two stage loader fixed and the headers
have the information we need to know where to stop and wait for the next cassette read." Not built yet; after the cartridges and the drive map's fix.

**Today:** `cas_boot` copies the boot's records to RAM (32K at most, `bigcart_feed_ram`), the XEX feed hands them over, and nothing answers the
program's own tape reads afterwards: SIO waits for a recorder, error $8A.

**What the tape says** (read from the files): the first record's boot header has the number of records of part 1 (NREC, 0 = 256). A record's control
byte is $FC (full), $FA (short) or $FE (end of file). Each 'data' chunk has its length and the gap before it.

| Tape | Records | Part 1 | End of file | Part 2 starts at |
|---|---|---|---|---|
| NECROMANCER.CAS | 134 | 4 | record 5 | record 6 (gap 21 s) |
| diag-8k-01-ram-v0.16.cas | 78 | 38 | record 39 | record 40 (gap 4 s) |

**What the OS does** (its ROMs, OS A and B $F354-$F35A, XL $C60D-$C614): after NREC records of a tape it reads ONE more, the end-of-file record, and only
then calls LOAD+6. So the tape stands at record NREC + 2 when the program starts.

**Design: one way for both parts, a record at a time.**

1. The cart keeps the file open and one position in it (`cas_t`, written and tested). A request gives the next record, straight from flash, checked by
   `cas_read_record` (written, nothing calls it yet). Nothing is copied ahead. `bigcart_feed_ram` and `cas_boot`'s 32K copy go.
2. Part 1: `CasBoot` asks for NREC + 1 records through the disk mode's `$D5xx` window (as a sector), then starts the program as the OS does.
3. There the tape stops. It moves only when the program asks SIO for the next record (device $60); gaps aren't waited for.
4. The program's reads: SIO sends no command frame for a tape, so the disk trap (VIMIRQ) never sees them. The one RAM vector the OS passes through
   while it waits for a tape is VVBLKI: a routine in the window sees device $60 with SIO waiting, takes the record and leaves SIO as SIO leaves, as
   the disk trap does. It takes the disk trap's place in the window (9 bytes are free beside it, and a tape needs no disk).
5. At $FE the program's own loader sees its end of file; at the tape's end SIO's time-out, as on a recorder.

**Not covered:** turbo tapes, and programs that read POKEY themselves or replace VVBLKI while they load.

**Tests:** `tests/test_cas.c` (stop after NREC + 1, the next record is part 2's first); Altirra with the two tapes above; then the 800 and the 800XL.
