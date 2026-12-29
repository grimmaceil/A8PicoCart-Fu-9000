# A short log on the cart's drive

2026-12-28. **Built in test build v0.4.2.7 (first v0.4.2.6); on the user's carts since v0.4.2.8.** The user, 2026-12-26, on what to ask someone who reports a bug: "releases should keep short logs in future release versions". v0.4.1 and v0.4.2 write none; v0.4 wrote seven files and a trace.

## What it is

One file, **`/CART.LOG`**, plain text, 4K at most, then it starts over. The menu doesn't list it (no extension of its own list); on a PC it opens as text. Two kinds of line:

```
v0.4.2.7 R39/148 s58 | RAM 16+16+0 S80 free d0 W16+16 r0 | power on
  /NES/SMB3.NES
v0.4.2.7 R39/148 s58 | RAM 16+16+0 S80 free d0 W16+16 r0 | ESC, 5400 fields, 0 late
  /5200/CONGO.A52
v0.4.2.7 R39/148 s58 | RAM 16+16+0 S80 free d0 W16+16 r0 | button
```

- **At OPEN_ITEM and RESUME, the file's path, before anything else is done with it.** So the most common report, "it froze and I switched it off", has the file's name as the last line: at the next menu start it would be too late, a power-on keeps no RAM.
- **At a menu start, the machine and how the last run ended:** version, `R` (400/800) or `X` (XL/XE), pin S's low and period, the sample point, the RAM line that `?` shows; then `power on`, `button`, `ESC` with a console's
  or a video's fields and late ones, `fault core 1 at 1000ABCD`, a tape's records (`button, 57 records`), or the menu's own fault (`menu: fault at 1000ABCD, cmd 05`, `menu: stalled in cmd 01`). RESET in the menu with nothing run since writes nothing. A 5200 game's end is `ESC` alone: the Atari's own chips make its
  fields, nothing counts them. After the menu's own fault no RAM line follows (the menu goes on after its message): the next file's OPEN_ITEM writes that end first, with `-` for the RAM.
- No running number (v0.4 had one): the order says it, and nothing has to be read back.

## How

- `runlog.c`, a file of its own so that `atari_cart.c`'s bus loops compile as before (inside it, `emulate_atr400` got other stack slots): `runlog_boot`, `runlog_end`, `runlog_start`, `runlog_open`. A line that
  would pass 4K starts the file over. It mounts the drive itself and leaves it unmounted, as the menu's directory reads do.
- **Before the file is loaded, never after:** a cartridge's or a game's sector list points into the flash, and a write moves blocks.
- The menu start's line is written in RAM_REPORT on a 400/800, in RAM_PROBE on an XL/XE: the 6502 waits in RAM for the answer, as in v0.4.
- Kept over the button in RAM that start-up leaves alone (as `printer_kept`): a magic word, the fault's core and pc (`hardfault_report`, two stores), a tape's records.
- No loop of core 1 changes. Cost: 956 bytes of flash, 64 of RAM, and one FAT write a line, about 0.1 s (INFERRED), at a menu start and at RETURN on a file.
- A full drive: no log, nothing said.
