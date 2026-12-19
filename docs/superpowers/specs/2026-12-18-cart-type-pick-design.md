# Cart files by content: the CAR header anywhere, a type list for headerless images

2026-12-18, branch `video-pal`, firmware v0.3.5. The user: "for .bin and
.rom files can you look for the cart header and if the pattern matches use
it, that way a file named wrong still works. Then without a header guess how
to treat it and offer the options to the user with the guess selected."
The user said "dive in": the calls below are the lead's, stated to the user.

## Why

A file's name says nothing reliable: dumps come as `.BIN`, `.ROM` or `.CAR`
whatever is inside, and today a `.ROM` with a header gets `Unsupported ROM
size` (the manual tells the user to rename it), a `.BIN` isn't listed, and a
headerless file of any size but 8/16/32/64/128K can't start. A headerless
image's type can't be read from its bytes (dropped 2026-12: the diagnostics
carts, menu4car and Time Wizard have a start address in every bank), so the
user picks it, from the types that fit its size, the cart's guess first.

## What the user sees

- The menu lists `.BIN` beside `.CAR` and `.ROM`.
- A `.CAR`, `.ROM` or `.BIN` with a CAR header starts as its header says,
  whatever its name.
- A headerless one (any of the three names): if its size has one type
  (2K, 40K, 4 MB), it starts. If several can run here, the list shows them in the
  file list's place (rows 5-21), the guess first and highlighted, the help
  line's right end (cols 24-39) `[Pick cart type]`. RETURN or fire starts the
  highlighted type; ESC, B, or the stick left on the first row go back to the
  folder (read again, the highlight on its first entry, as after a search).
  No type fits the size: `Unsupported ROM size`, as today.
- Remember restarts the file with the type picked, with no list.

## Decisions (one path)

1. **Header** = bytes 0-3 `CART`, bytes 4-6 zero, byte 7 a type in
   `bigcart_types[]`, and the file exactly 16 + that type's size. The
   checksum (8-11) is not checked (not trusted since bigcart1's design; the
   test images' `ALPHA.CAR` has 0 there). `CART` present but the rest not
   matching: `CAR file is wrong size` (today's message), not the list.
   Anything else is headerless, a `.CAR` included.
2. **Candidates** = the rows of `bigcart_types[]` whose `size` equals the
   file's size, minus what this machine refuses (the same tests as
   `load_file`'s: `right_slot_seen && bc_lo(t)`; `!ras_mode` and type 21 or
   59). The guess first, then the rest in table order.
3. **Guess by size** (replaces `bigcart_raw_type`): 2K 57, 4K 58, 8K 1,
   16K 2, 32K 12, 40K 18, 64K 13, 128K 14, 256K 23, 512K 24, 1 MB 42, 2 MB
   64, 4 MB 63. (8-128K as today; 256K/512K extend XEGS by size; 1 MB 42,
   the user's choice of the more common of 42/75: 42 has been in atari800
   since 2.x, 75 was added in 2022 (atari800, Altirra 4.10), and the 1 MB
   titles in the survey (Time Wizard, menu4car, Space Harrier, Prince of
   Persia) are 42; the two differ only in the power-on bank, $7F against 0;
   2 MB 64 the weakest.) Refused here: the first allowed candidate leads.
4. **Names**: each row gets a name of at most 30 characters ending in its
   CAR number, in flash with the table (`"XEGS 64K (13)"`, `"Standard 8K
   (1)"`, `"MicroCalc/Ultracart 32K (52)"`, `"4K (58)"`...), from the manual's
   table (docs/manual/Cartridges.md).
5. **Protocol** (no new command): OPEN_ITEM on a headerless cart file with
   two or more candidates writes the candidates as `DIR_ENTRY` records at
   `cart_ram[0]` (where the folder list is; the type in a field the folder
   code doesn't need), sets `num_dir_entries` and a pick flag, and answers
   `$D501 = 9`, `$D502` = the count, `$D503` = 1 (the menu's `back_ok`).
   `path` (atari_cart_main's local, kept across commands as MOUNT_ATR_400
   does) holds the file. GET_DIR_ENTRY serves the names unchanged (margin
   blank). OPEN_ITEM n with the flag set: the flag off, `load_file(path,
   type of entry n)`, then the usual success path (answer 1, Remember with
   the type, bank3_prepare, bigcart_park last) or answer 4 with the message.
   READ_CUR_DIR, SEARCH, UP_DIR and ROOT_DIR clear the flag. With the flag
   set ADD_DRIVE does nothing and GET_LONG_NAME answers length 0 (no scroll).
6. **The menu** (6502, 431 bytes free inline): `opened` answer 9: the list
   mode (`search_results_mode` = 2), then `check_read_dir` as the search
   does. `back_pressed` re-reads without UP_DIR for any nonzero mode (today
   `== 1`). ESC in mode 2 goes back instead of Find. `show_diag`: mode 2
   shows `[Pick cart type]` (16 characters) where a search shows `[Search
   results]`. RETURN and fire already send OPEN_ITEM n.
7. **Remember**: the record's byte 15 (written 0 and never checked by v1/v2
   readers: older firmware keeps the record and ignores it) holds the type
   picked; 0 for anything else. RESUME: `load_file(path, remembered type)`;
   a headerless file whose remembered type doesn't fit its size (or 0, an
   older record) gets the guess (no list at a power-on start).
8. `load_file(path, type, ask)`: type 0 = decide (header, else the list
   when `ask` and two or more candidates, else the guess). Without a list
   only the picked type or the guess ever starts, never another candidate
   unasked (review, 2026-12-19: the first allowed candidate started a 256K
   XEGS dump as J(atari)Cart, and a remembered 16K as OSS, on an 800 with a
   right-slot cartridge); a guess refused here gives its message. Its new work goes
   in flash functions (atari_cart_main is RAM code and RAM is nearly full).
9. Version v0.3.5. `/BASIC-ROM`'s own picker is unchanged (out of scope);
   a `.BIN` there is now listed when that folder is browsed, which is fine.

## Tests

- Host (`tests/run_tests.sh`, WSL): `test_bigcart.c`: the header rule (on
  made-up headers: right; wrong magic; bytes 4-6 non-zero; unknown type;
  size off by one; checksum ignored), the guess for every size (in the
  table, of that size), the candidate list (every row of the size, guess
  first, each once, none for other sizes, the refusals left out), the names
  (at most 30, unique, ending in their number); `test_remember.c`: byte 15
  round trip, old records 0.
- Bus simulation (`tests/sim`): a `.BIN` and a `.ROM` with a header open at
  once as their type; a headerless file answers 9 with the names in order
  (the guess first); a pick of a type other than the guess is served as that
  type (the model's banking), on both buses; ESC (READ_CUR_DIR) then
  ACTIVATE refused; Remember restarts with the picked type, no list; the
  folder lists a `.BIN`; the old runs that opened headerless `.ROM`s
  (`famfs` rom16-rom128, `cart16`, `launch16`) go through the list. Controls
  that must fail.
- Altirra (the real menu ROM against the device model): a headerless entry:
  the list screen (guess first, highlighted, the label), RETURN starts it;
  ESC returns to the folder, nothing starts.
- The bench (`tests/bench.py`, logged) for the full suites at the end.
