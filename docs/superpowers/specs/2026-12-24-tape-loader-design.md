# Tapes in two parts, straight from flash (2026-12-24)

**The user:** "Xex shouldn't be using a buffer and read from flash! Cassettes too!" and "The cassette needs the two stage loader fixed and the headers
have the information we need to know where to stop and wait for the next cassette read." Built on branch `tapes` (2026-12-24), not on a machine yet;
what differs from the plan below is under "As built".

**Before:** `cas_boot` copied the boot's records to RAM (32K at most, `bigcart_feed_ram`), the XEX feed handed them over, and nothing answered the
program's own tape reads afterwards: SIO waited for a recorder, error $8A.

**What the tape says** (read from the files): the first record's boot header has the number of records of part 1 (NREC, 0 = 256). A record's control
byte is $FC (full), $FA (short) or $FE (end of file). Each 'data' chunk has its length and the gap before it.

| Tape | Records | Part 1 | End of file | Part 2 starts at |
|---|---|---|---|---|
| NECROMANCER.CAS | 134 | 4 | record 5 | record 6 (gap 21 s) |
| diag-8k-01-ram-v0.16.cas | 78 | 38 | record 39 | record 40 (gap 4 s) |

**What the OS does** (its ROMs, OS A and B $F354-$F35A, XL $C60D-$C614): after NREC records of a tape it reads ONE more, the end-of-file record, and only
then calls LOAD+6. So the tape stands at record NREC + 2 when the program starts.

**Design: one way for both parts, a record at a time.**

1. The cart keeps the file open and one position in it (`cas_t`). A request gives the next record, straight from flash, checked by
   `cas_read_record`. Nothing is copied ahead. `bigcart_feed_ram` and `cas_boot`'s 32K copy go.
2. Part 1: `CasBoot` asks for NREC + 1 records through the disk mode's `$D5xx` window (as a sector), then starts the program as the OS does.
3. There the tape stops. It moves only when the program asks SIO for the next record (device $60); gaps aren't waited for.
4. The program's reads: SIO sends no command frame for a tape, so the disk trap (VIMIRQ) never sees them. The one RAM vector the OS passes through
   while it waits for a tape is VVBLKI: a routine in the window sees device $60 with SIO waiting, takes the record and leaves SIO as SIO leaves, as
   the disk trap does. It takes the disk trap's place in the window (9 bytes are free beside it, and a tape needs no disk).
5. At $FE the program's own loader sees its end of file; at the tape's end SIO's time-out, as on a recorder.

**As built**

- Point 4 holds, by the code of OS A, OS B and the XL OS rev. 2: SIO sets STACKP, CRITIC and then CASFLG ($030F, $FF for a cassette read only), and
  waits 10 or 120 frames with interrupts on: at least ten VBIs see it. Both tapes read part 2 through the OS (one through C:, one through SIOV itself
  with device $60); neither reads POKEY nor writes VVBLKI.
- `TapeVbi` ($D500) doesn't leave the VBI early as `CasTake` did: it points the NMI's return address at the hand-over (`AtrIrq.hooked`) and always runs
  the OS's VBI, so the clock loses nothing.
- Part 1's records go straight to LOAD, not through a buffer of the Atari's: the cart writes LOAD + 128n into the copy routine. `CasBoot` asks from the main
  program, with no SIO, VBI, key press or leader in it; status $88 ends part 1.
- The record after part 1 isn't thrown away: it goes where the OS has it, into the C: handler's buffer ($03FD), with BPTR, FTYPE, FEOF and BLIM as the
  OS's RBLOKV leaves them (run beside it in `test_tape`): a tape with no end-of-file record there keeps its first data record. The DCB isn't the OS's: it
  leaves device $60's there, the cart leaves it empty.
- Nothing of the Atari's RAM is kept: `CasBoot` runs in page 6 before the first record comes, the rest in the window. The stack page is never used (the
  user, 2026-12-02).
- VVBLKI goes back to the OS after the last record (the user, 2026-12-02): both tapes' programs never read the last end-of-file record, so "the tape is
  over" = nothing left but that one and 5 s without a request. Until then the cart's button can jam the 6502, as a VBI runs through the window.
- The window: `TapeVbi` takes all 61 bytes before `hooked`, `TapeRun` all 44 from $D5C0 to `AW_DCB` (the disk trap's
  two saved vectors, $D5E8-$D5EB, among them): none left. No RAM of the Pico's (`cas_t` lies where a disk
  session has its ATX state), no change in the bus loops.
- C:'s open for reading no longer waits 9.6 s for the leader (the user, 2026-12-24: pointless here, and it must not break compatibility). Its flag, CDTMF3 =
  3, can't just be cleared: the OS's VBI sets it to $FF in every frame its timer runs. `TapeRun.lead` puts the timer on its last frame instead, in the one
  VBI that sees the 3, and the OS ends its own wait; timer and flag are left as after the whole one. Beep and key stay.
- For the test on the real 800 the session's requests are counted beside `cas_t` and written to /TAPE.TXT at the start after the cart's button (`A8_LOG`):
  the serial `?` can't show them, as the way from the Atari to a USB port takes the cart's power.

**Not covered:** turbo tapes; programs that read POKEY themselves, or replace VVBLKI or keep interrupts off while they load; records over 512 bytes; a
program that loads more after RESET (the OS puts VVBLKI back), or reads its last end-of-file record over 5 s after the data (SIO's time-out); disks and P: from the cart beside a tape (the real bus has them).

**Tests:** `tests/test_cas.c` (stop after NREC + 1, the next record is part 2's first); `tests/test_tape.c` (the boot ROM's code and the real OS ROMs in a
6502 on the PC, a made-up tape in two parts, and the two tapes above given by hand); `tapetest` in the bus simulation; then the 800 and the 800XL,
which decide. No tape in Altirra (the user's rule): the old way loaded there and never on a machine.
