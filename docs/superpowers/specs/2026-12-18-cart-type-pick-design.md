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

## 2026-12-19, v0.3.9: types that run alike share a row; the list's header

The user tested v0.3.5's `.BIN` and `.ROM` on hardware: they work. Then:
"I would like to shorten the list by combining the options that use the
same engine to one shared option. The user will often be guessing"; "merge
based on cart engine settings xegs is compatible just the same then group
it"; and a reverse text header "select rom/bin type". The groups are the
lead's, from the table by engine settings; each is served as its fullest
member.

1. **`as`**, a byte in `bigcart_type_t` (in its padding: the table stays
   2048 bytes): the row a pick list shows and serves in this row's place, 0
   itself. 2 to 26 (MegaCart 16K is Standard 16K plus a D7 off switch); 12,
   13, 14, 23, 24, 25 to 33, 34, 35, 36, 37, 38 (Switchable XEGS: XEGS plus
   that switch); 67 to 34 (13's twin); 111 to 75 and 21 to 53 (exact twins;
   53 runs on every machine). A game for the plain type never writes the
   off switch.
2. **Names**: a group's row's name has every member's number, 36
   characters at most (the menu's name width): `Standard/MegaCart 16K (2,
   26)`, `XEGS 32K (12, 33)`, `XEGS 64K (13, 34, 67)`, `XEGS 128K (14,
   35)`, `XEGS 256K (23, 36)`, `XEGS 512K (24, 37)`, `XEGS 1 MB (25, 38)`,
   `AtariMax 8 Mbit 1 MB new (75, 111)`, `Low bank/Right slot 8K (53, 21)`. A
   member has none.
3. **The guess** is the group's row (16K 26, 32K 33, 64K 34, 128K 35, 256K
   36, 512K 37; the rest as before): `bigcart_guess` returns it, so neither
   the list nor `load_file`'s no-list start maps it.
4. **The candidates**: each row of the size goes in as its group's row,
   once, the refusal tested on that row (so 21's row, refused on an XL/XE,
   is 53 there, which isn't). `BIGCART_PICK_MAX` 9. A file with a CAR
   header keeps its own type. Remember stores the row picked; an older
   record's member type (13) is no candidate: the guess, its group's row.
5. **The menu**: in the type list (mode 2) row 5 has `Select ROM/BIN type`
   in inverse at column 4 (`show_diag`), the types from row 6 (`list_row`,
   set in `read_dir_ok`), the guess highlighted there; the help line's
   columns 24-39 ` X=Boot Esc=Back` (ESC goes back there) in place of
   `[Pick cart type]`. The folder's and a search's lists as before. 51
   bytes of the ROM's 386.

The lists (400/800; an 800 with a right-slot cartridge; an XL/XE): 2K 57;
4K 58, 46, 59 / 58, 46 / 58, 46; 8K 1, 44, 39, 104, 53 / 1, 44, 39, 104 /
as the 400/800; 16K 26, 3, 45, 15, 40, 105 / 3, 45, 15, 105; 32K 33, 22,
27, 52, 69, 106 / 22, 52, 69, 106; 40K 18 / none; 64K 34, 8, 9, 10, 11,
28, 50, 70, 107 / 8, 9, 10, 11, 50, 70, 107; 128K 35, 43, 17, 29, 41, 51,
54, 108 / 43, 17, 41, 51, 108; 256K 36, 30, 55, 109 / 109; 512K 37, 31, 56,
110 / 110; 1 MB 42, 38, 32, 75 / 42, 75; 2 MB 64, 61 / none; 4 MB 63 /
none (the XL/XE's as the 400/800's but 4K).

Tests: `test_bigcart.c`'s oracle by engine settings proves each link and
that none is missing, the lists above by hand, the names; the bus
simulation's lists follow `as` from the table; Altirra checks the header,
the rows and the help line (docs/history/TESTS-README-to-2026-12-27.md, "From v0.3.9").

## 2026-12-19, v0.3.10: every type on its own line, a group under one bar

The user, after v0.3.9: "group, select and tab multiple lines"; "the user
has just different engines grouped together"; "no indent but select the
lines together ... and also make that the tab (as a group)". The choices
stay v0.3.9's (one an engine setting, `as`); what a choice shows changes.

1. **Names**: every row has its own name again (v0.3.5's: its CAR number
   last); 67's row moves after 34's, so each group's rows are in the order
   of their CAR numbers.
2. **Lines** (`bigcart_lines`): for each choice in `bigcart_candidates`'
   order, every member of its group, in the table's order. 64K: `XEGS 64K
   (13)`, `Switchable XEGS 64K (34)`, `XEGS 64K banks 8-15 (67)`, then
   `Williams 64K (8)` ... 11 lines, 9 choices (`BIGCART_LINES_MAX` 11);
   every list fits rows 6-21: no page turns.
3. **Protocol** (no new command): `load_file` writes a `DIR_ENTRY` a line
   (its name the member's, its one-byte name the group's row's type: any
   line starts the choice alike); OPEN_ITEM's `$D502` is the lines' count.
   GET_DIR_ENTRY's `$D501` is the mark: 1 on a type list's line of the
   line above's group, else 0 (it was `isDir`, which the menu never read).
4. **The menu**: `output_entry` keeps the mark in `grp_mark` ($0800, a
   byte an entry; `read_dir_ok` clears it); the bar spans the highlighted
   group's lines (`draw_cursor`: from its first line, `cur_rows` rows);
   down skips marked lines, up lands in the group above and the bar takes
   its first line; RETURN and fire open the group's first line, served as
   its fullest member as in v0.3.9. No indent. Header and help line as in
   v0.3.9. A folder's lines are never marked: it moves as before.

Tests: `test_bigcart.c` (every row named, its number last; the lines for
every size and machine: each choice's members, ascending, nothing else;
64K's eleven the most; the 13 sizes' lines by hand); the bus simulation
(each line's name and mark; OPEN_ITEM of the group's first line; a pick
after a three-line group, 64K's Williams; the control: no mark expected);
Altirra (the bar over rows 6-7, the guess's two lines; after down row 8
alone; after down and up rows 6-7 again; the control: a model with no
marks, the bar one row).

## 2026-12-23, v0.3.23: the Atari 2600's types, a second list

The user: "Atari 2600, like bin, ROM, cart types, just be another selection
on the cart menu. I mean, if you pick the wrong one, it crashes anyway."
And: "look if there is a header and then prompt, and show the different
kinds of options just on a secondary menu, so they don't get mixed in with
the computer ones. Just make the computer list say Atari 2600."

1. **The computer's list** gets one line, last: `Atari 2600`, for every size
   a 2600 cartridge has (`vcs_size`: 2K to 512K in steps of 2K, and the DPC's
   10K). The guess stays first: RETURN twice starts what started before. A
   size with one Atari type (2K, 40K) now lists two lines; with a right-slot
   cartridge a 256K or 512K lists J(atari)Cart and `Atari 2600` (it got the
   guess's refusal). No Atari type that size: straight to 2. A CAR header: no
   list, as before.
2. **The 2600's list**, in the first one's place: the boards the core looks
   for in a file of that size (`vcs_types`), its guess first. An `.A26`
   shows it straight away; one board (10K, 12K): it starts. At a size only
   3F and FC have, with neither found, 3F leads. The extra RAM ("SC") has no line: the core finds it under any pick.
3. **Protocol** (no new command, the menu ROM unchanged): the one-byte names
   go on past the CAR types: 200 the line, 201 + `K_*` (cvideo.h) a board's.
   OPEN_ITEM on 200 answers 9 again, on a board 6 (or 4 and the message).
   `vcs_open` gets the board, or -1 for its guess; the guess is asked for
   before a session is made (the core writes its state alone).
4. **Remember:** as an `.A26` before: not remembered, the record stays.

Tests: `test_bigcart.c` (every size's list by hand, the names);
`tests/vcs/run_vcs.sh` (each board of a size on every made-up cartridge: its
own as the guess, any other ends its frames); the bus simulation
(`nestest`: both lists, a pick's board in the core's state, ESC; every type
list's last line); Altirra (the menu's own program from the first list
into the second, RETURN and ESC there); the real UF2 with every pin watched (`video_run.sh`: a 4K
and an 8K `.BIN` through both lists, an 8K `.A26` on another board, and on
one it crashes on, ESC still answered).

## 2026-12-23, v0.3.24: known headers first, the guess by the start block

The user: "The bin and rom files should still look for known cart headers to
match carts for all systems, especially the Atari ones."

1. **Headers**, in a `.BIN`, `.ROM` or `.CAR`: a CAR header, as before; then
   `NES`, `$1A`; then the Game Boy's logo (its first eight bytes, at `$104`):
   those two play at once (`game_magic`). A 2600 file has none. `.NES`, `.GB`,
   `.GBC` and `.A26` go by their name, as before.
2. **No header:** the same list, but the first line is the first candidate (the size's
   guess, then the table's order) whose **start block** the file has: the six bytes
   the Atari's OS reads at `$BFFA` (a right slot's: `$9FFA`), at the place where that type
   shows them at power-on (`bigcart_start_at`, from the engine's own table).
   Valid (`bigcart_starts`): 0 at `$BFFC`; the init address, and with
   `$BFFD`'s D2 the run address, in what the type shows.
3. **None valid:** `Atari 2600` leads, if the size is one of its; else the size's guess.
4. **Without a list** (Remember, one type) nothing changes: the size's guess.
   The menu ROM is unchanged: it highlights the first line.

Measured on the user's files, headers ignored: of 48 `.car` files (mostly type tests, few
games) the size alone leads with the right choice for 26, the start block
for 38. Not told apart: types with the block at one place (9, 10 and 11 from 8; 41
and 17 from 43; 56 from 31; 38 and 25 from 42; 61 from 64). Of 2,200 2600 files 2,027
lead with `Atari 2600`; 173 look like an Atari type.

Tests: `test_bigcart.c` (every type's place by hand, nine blocks on each); the bus
simulation (`nestest`: a NES and a Game Boy game named `.BIN` and `.ROM`; `wil64`: Williams leads
by its block, the control the size's order; every list's first line).

## 2026-12-23, v0.3.25: no second list for the 2600; the most common types first

The user, after v0.3.24 on the 800: "it highlights it but it seems like I'm
seeing a bunch of cart type options I never saw before"; "Before the carts were
auto selected for the 2600 now I see more options"; "sort the list by most
popular or common first if you cannot make a suggestion".

1. **The 2600's list is gone** (the sections above: `vcs_types`, `vcs_lines`, a board
   picked by hand). An `.A26`, and `Atari 2600` in the computer's list, plays on the board
   the core finds (`board`), as an `.A26` did before v0.3.23's list. Of the user's 2,201 files
   the core takes the size of 2,116, and finds a board for every one; the
   other 85 it refuses by size.
2. **The computer's list** keeps the suggestion on top (the start block's type,
   `Atari 2600`, or the size's guess); the rest is in the order of `bigcart_types[]`,
   now by size and then by how common a type is. The table's first row of a size is
   the size's guess (`bigcart_guess` has no list of its own any more). 64K's is
   Williams 64K, was XEGS 64K.
3. **How common:** MAME's software lists `a800.xml` (479 parts) and `xegs.xml` (44),
   counted by size and slot type:

   | Size | Cartridges counted |
   |---|---|
   | 8K | standard 160, right slot 5, Phoenix 4, OSS 8K 1 |
   | 16K | standard 185, Blizzard 9, OSS type B 6, OSS 034M 4, OSS 043M 3 |
   | 32K | XEGS 10, aDawliah 4, Ultracart 1 |
   | 64K | Williams 34, XEGS 18, SpartaDOS X 6, Diamond 3, Turbosoft 2, Express 1 |
   | 128K | XEGS 15, ATRAX 15, Turbosoft 9, SpartaDOS X 8 |
   | 256K, 512K | SIC! 1 each |
   | 1 MB | AtariMax 2 |

   Then the user's own CAR files (AtariMax 128K before MegaCart 128K; AtariMax 1 MB
   first). MegaCart, SIC!Cart, J(atari)Cart and Switchable XEGS are homebrew types
   that nobody counted: their places are INFERRED.
4. **Remember** from before v0.3.9 may have a folded type (13): it is now looked up as
   its group's row (34) itself, since the size's guess no longer is that row.

On 161 different `.car` files, headers ignored, the first line is right for 105 (v0.3.24's
order: 103).

Tests: `test_bigcart.c` (every size's list by hand in the new order), `nestest` (an
`.A26` answers 6, and so does `Atari 2600` in a `.BIN`'s list, on the board known by hand),
`pickcar` (the control: the CAR numbers' order must fail), `rom64` with
`nostart` (the control of the start block: XEGS leads by it, Williams by the size), Altirra (`Atari 2600`, the
list's last line, picked), `video_run.sh` (a 4K and an 8K `.BIN`).
