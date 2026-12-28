# Game saves for the NES, the Game Boy and the Master System (v0.4.3)

2026-12-28. **A design; nothing is built, it waits for the user's yes.** The user, 2026-12-24: "for all the consoles except 2600"; the hand-off's rule:
`NAME.SAV` beside the game, read at the start, written at `ESC` once core 1 is stopped. Read from the code of `121f9cb`; what is INFERRED says so.

## What the user sees

- A game with a battery (Zelda, Final Fantasy, Kirby, Pokemon) goes on where it was saved. The file is `NAME.SAV` beside the game, the RAM's plain bytes: the form PC emulators
  use, so a save can be carried to a PC and back over USB. The menu does not list it.
- **The save is written at `ESC` only.** The Atari switched off, or the cart's button pressed, in the game: what was saved since the start is lost, as today. The manual says so in the
  keys' table, not in a footnote.
- After `ESC` the screen stays black a little longer: about half a second for 8K, a second for 32K (INFERRED from the flash's data sheet). Nothing was saved: no wait, no write.
- A full drive: the menu's first line says `Drive full: game not saved`. (Cart 2 has 6 KB free: it would meet this.)

## Which RAM, how much

| | When | Bytes | Where it is |
|---|---|---|---|
| NES | the header's battery bit (byte 6, bit 1; 58 of the user's files) | 8,192 | `SRAM`, `nes_alloc`'s |
| Game Boy | the header's type at $0147 with a battery: $03 06 09 0D 0F 10 13 1B 1E, $FE, $FF | `$0149`'s 8K or 32K; MBC2's 512 | `ram`, at `AR_GB_RAM` |
| Master System | no header tells: any game whose cartridge RAM changed | 16,384 | behind the list, at `AR_NES_END` |

One rule writes it: **the RAM's CRC-32 at `ESC` is not the one it had at the start** (after the file was read, or the core's own fill where there is none). So a Master System game without
RAM leaves no file, and a game only looked at costs no erase. `remember_crc32` does it, 3 ms for 32K (INFERRED).

## How

All of it in `session.c`, core 0's side, in flash; no loop of core 1, no player and no core's hot path is touched, the menu's ROM keeps its bytes.

1. **`game_open`**, after the core's own open (it fills the RAM) and before `ns_open`: `sav`, `sav_n` from the table; the game's long name (`mus_entry`, `fno`) with `.SAV` for its
   extension goes over the name in the caller's `path`; `f_open` for reading, `f_read` of `sav_n` bytes at most into the RAM, close; the CRC. A longer file (a Game Boy clock's 48 bytes at
   the end) keeps its tail: the write is in place, from byte 0.
2. **`game_run`**, after `multicore_reset_core1`: the CRC again; if it is another, `f_open(path, FA_OPEN_ALWAYS | FA_WRITE)`, one `f_write`, `f_close`. The RAM is whole then (core 0's loop has
   ended) and in RAM, as a flash write wants its bytes.
3. A write that fails goes to the menu the way a watchdog's text does (`diag` in `atari_cart_main`: the first command's answer).

Why it holds:

- **The Atari waits for ever.** `p_menu` (`player.inc`) loops in RAM until `$D500` is `$11` with its token: no time limit, the screen off. No 6502 change, so no Altirra.
- **The watchdog is off:** `ACTIVATE_CART` is the one command `cmd_watch` leaves out.
- **A power cut in the write** leaves the drive whole (`flash_fs.c`'s journal), and nearly always the old save or the new: a sector's old slot stays until the map that names the new one is
  in flash (`flash_fs_sync`, at `f_close`). A mix of both is possible where the save's sectors lie in two of the map's blocks, or on a drive with no erased slot left (each sector is then
  replaced by itself). Not mended: a second copy would double the wait for a cut in half a second of black screen.
- **No PC on the drive meanwhile:** in an Atari USB is not started.
- **The sector list holds:** the write comes after the session's last read of the game.

To be measured, not assumed: core 0's stack at `f_write` in `game_run` (`cart_files_init`'s comment: a flash erase takes 4K of it).

## Not in it

The Game Boy cartridge's clock (its time would stand still while the cart is off anyway); the 5200 and the 2600 (no such RAM); a save without `ESC`; two games of one name with different
extensions in one folder (they would share the file, as on a PC: the consoles' folders are apart); more than one save a game.

## Proof before a cart

- The simulated Pico (`video_sim.mjs`) on the UF2, made-up programs that write their cartridge RAM, one a console: no file -> `ESC` -> the file's bytes are the RAM's; the same image again -> the
  program finds them; nothing written -> no erase; the drive full -> the message; a 48-byte tail stays. The control: the CRC forced equal must leave the file as it was.
- A power cut at every erase and page of that write (`tests/test_power_cut.c`'s way).
- The static gates: no DIFF at all.
- On the machine: Zelda or Kirby, saved, `ESC`, started again, then after the power switch.

Size: about 500 bytes of flash and 12 of RAM (INFERRED).
