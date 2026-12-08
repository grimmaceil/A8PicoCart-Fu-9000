# More cartridge types (v0.2.21)

The user, 2026-12-07, after every cartridge they have passed on the 800 and
the 800XL with v0.2.20: "Add support for the other cartridge types. flicky
and sf2 are both great games." Approved the same day ("yes") as laid out
below.

## Why, and what success is

More games run from the cart. Success: **Flicky** (`Flicky (512K, type
110).car`, J(atari)Cart 512K) and **sf2** (`sf2-v1.14 (Flash MegaCart 4MB,
type 63).car`) start and play on the 800XL, and on the 800 as far as their
own memory needs allow (a 16K-window cart leaves the 800 32K). TheCart's
`Right slot 8 KB (21)` and `Flash MegaCart 4 MB (63)` tests pass on the
800. Every new banked type passes its BIGRAND on both machines. Nothing
that passes on v0.2.20 changes.

## What changes in v0.2.21: no engine change

`bc800.S` stays instruction for instruction as in v0.2.20 (the user's rule:
changes to the bus side go to the real 800 one at a time). Everything here
is in the type descriptions (`bigcart.h`), the views they make, and
`bigcart.c`'s room for them. Banking as atari800's `src/cartridge.c`
(master) implements it, behaviour only.

### New rows in `bigcart_types` only

| CAR | Name | Rule (atari800's) | Row |
|---|---|---|---|
| 104-111 | J(atari)Cart 8K, 16K, 32K, 64K, 128K, 256K, 512K, 1 MB | 8K banks at $A000-$BFFF; any access (read or write) to $D500-$D5FF: bank = A0-A6 & (banks - 1), A7 set: off; power-on bank 0 | `BC_K8(n)`, `BC_T_ADDR`, amask 0, aval 0, off 0x80 both: as Atarimax 1 MB (75) |
| 69, 70 | aDawliah 32K, 64K | 8K banks at $A000-$BFFF; every access to $D5xx (read or write) moves to the next bank, 4 or 8, wrapping; never off; power-on bank 0 | `BC_T_COUNT` with an identity map, map_mask 3 / 7 (the engine's count wraps at map_mask + 1, as Microcalc's) |
| 67 | XEGS 64K (banks 8-15) | as XEGS 64K: a write to $D5xx, $8000-$9FFF = bank (byte & 7), $A000-$BFFF = the image's last 8K | type 13's row. atari800 shows $FF at $8000 while bit 3 of the byte is clear (power-on included); here $8000 shows bank byte & 7 always. A program for this cart writes 8-15, which pick the same banks. **My call:** the simpler row |

### A new layout: an 8K at $8000 only (21, 53, 59)

| CAR | Name | Shows |
|---|---|---|
| 21 | Right slot 8K | the image at $8000-$9FFF; $A000-$BFFF not the cart's |
| 53 | Low bank 8K | the same |
| 59 | Right slot 4K | $FF at $8000-$8FFF, the image at $9000-$9FFF; $A000-$BFFF not the cart's |

- One new layout, `BC_LLO`: the image at the end of $8000-$9FFF ($FF before
  it, for the 4K), $A000-$BFFF never shown. `bc_lo` is true for it (the
  16K read loop, S4 counts, RD4 high); its $A000 half is "not shown", so
  on a 400/800 with bank 3 on it is bank 3's RAM there, as everywhere the
  cartridge shows nothing.
- **No $9FFC patch for `BC_LLO`.** $9FFC = 0 is how the 400/800's OS finds
  a right-slot cartridge (OS rev B: reads $9FFC at $F1A2, `JMP ($9FFE)` at
  $F23C); the patch is for 16K-window images only.
- **On an XL/XE, 21 and 59 are refused** with a menu message (30
  characters at most), e.g. `Right slot cart: 400/800 only`. The user's
  800XL's OS (`xl_rev2.rom`) has no reference to $9FFC or $9FFE at all: it
  starts only a left cartridge. **53 is served on both machines**, as
  atari800 does.
- A cartridge in the 800's right slot already refuses every `bc_lo` type
  (`right_slot_seen`): `BC_LLO` is one of them.

### Flash MegaCart 4 MB (63)

| | |
|---|---|
| Banks | 16K at $8000-$BFFF, 256 in the image |
| Power-on | bank 254 |
| Switch | a write to $D500-$D51F (A5-A7 = 0): the byte written is the bank; **$FF: the cart off**, both 8Ks (so the image's bank 255 is never shown) |
| Row | `BC_K16(4096)`, `BC_T_DATA`, amask 0xE0, aval 0, start bank 254, and "$FF is off" |

- **"$FF is off"** isn't expressible by the rule's bit tests (`off_lo`,
  `off_hi`) or by a `uint8_t` map (254 is `BC_KEEP`). The smallest addition
  to the description that says it (a flag, one bit or byte) is the
  builder's choice; `bc_rule` gets one test.
- **The read-back of $D500-$D51F** (atari800 returns the bank there) is
  not in this build: it needs the engine to drive D0-D7 in a $D5xx read,
  which is the engine group below.
- **Limits that go up:** `BIGCART_MAX_IMAGE` 2 MB → 4 MB, `BC8_VIEWS_MAX`
  129 → 257 (256 banks and "off").
- **Room, below bank 3's RAM (104K of `cart_ram`):** the views for 257
  states of two rows are 65,792 bytes. With the buffer and core 1's view
  (16,640), the switch table (1,024), the flash setup's work area (512),
  the $FF block (512) and the pieces (9,216): 93,696 bytes, under 106,496.
  The file's sector list (8,193 words, 32,772 bytes) does not fit beside
  them. **It is used only until the launch's check ends** (the views and
  the preflight read it; nothing reads it once the cartridge runs), so it
  goes after the pieces and may run past 104K into bank 3's RAM and up to
  `cart_ram`'s end (93,696 + 32,772 = 126,468 ≤ 131,072); bank 3's RAM is
  cleared after the preflight instead of before it. The builder confirms
  that nothing else holds data in `cart_ram`'s top 24K at that point (the
  reset sled's and BASIC's top 8K: used at the menu's start and in ATR
  mode, not while a cartridge is loaded) and keeps a static assert for
  each limit: the tables and work area ≤ 104K; the sector list ≤ 128K.
- **The launch's check** (`BIGCART_PREFLIGHT_PASSES`: every byte read 4
  times at the run's flash setup, about 0.25 s a pass per MB) would take
  about 4 s at 4 MB: the command watchdog's limit. It must stay well under
  it at 4 MB without making smaller images' check weaker than now. **The
  builder's choice** of the simplest way (fewer passes over 2 MB, or the
  watchdog updated between passes), stated in the code's comment.
- **The engine:** the builder checks `bc800.S` for anything that assumes 2
  MB or 129 views (none is expected: the switch table holds view
  addresses, the fill works within the view in sight) and proves it in the
  bus simulation with a 4 MB image; no instruction of it changes.

## Not in this build

**The engine group, each a build of its own** (an engine change goes to the
real 800 one at a time):
- **$D5xx read-back:** the cart drives D0-D7 in a read of a type's
  registers: SIC! (54-56, an open problem already), Flash MegaCart 4 MB's
  bank, DCart 512K (112: a page of the bank at $D500-$D5FF; also needs a
  write-only address trigger), AST 32K (47: the image read through $D5xx).
- **Blizzard 32K (60):** its count of $D5xx accesses must stop at "off"
  (the engine's count wraps).
- **The scrambled Atrax images (48, 49, 68):** their address and data lines
  are crossed (atari800 decodes the whole image at load); the engine reads
  the file as it is, so they need a decoded copy. How (and whether the cart
  writes one to its drive) is the user's decision when we get there. Type
  17, the decoded Atrax 128K, already runs.

**Can't be done:** The!Cart 32, 64, 128 MB (62, 65, 66: bigger than the
cart's flash); the RAM carts (94-103: RAM the Pico can't spare, written
back to the image); the 5200's types; 76-93 and 160 (atari800 has the
numbers but no code to follow).

**Dropped: headerless images by their start address.** The idea was to
tell XEGS 128K from Atarimax 128K, and Atarimax old from new at 1 MB, by
the bank with the start address. The user's images defeat it: the
diagnostics carts, menu4car and Time Wizard have a start address in every
bank, by design. Their `.car` copies run. A headerless file keeps its size
rule (8K, 16K, 32K, 64K, 128K).

## How it is built (the user's standing rules)

- One path per type; no fallbacks.
- Tight, bare-metal code, the smallest objects: a new description field
  is a bit or a byte, maps are `const` in flash, no second copies; dense
  comments are welcome.
- Every banking rule cited to atari800's `cartridge.c` behaviour in the
  comment.
- `bc800.S` unchanged (the build proves it: the same bytes as v0.2.20's in
  the RAM code section, or the diff shows none).

## Tests

- **Host** (`tests/test_bigcart.c`): each new row's rule for every v (the
  J(atari)Cart's A7, aDawliah's count, 63's $FF and bank 254 at power-on,
  67 as 13); `BC_LLO`'s views, sources and flags, with and without bank 3;
  no $9FFC patch for it; the 4 MB tables and the sector list within their
  limits (static asserts too).
- **BIGRAND** (`tests/mkbigtest.py --rand`): an image for every new banked
  type the program can drive: 104-111 (at least 110 and 111), 67, 63 (banks
  0-254). aDawliah's count switching is a new kind for it: if the program
  can't hop by counting simply, 69 and 70 are left to the simulation.
- **The bus simulation** (`tests/sim`): the engine with a 4 MB type 63
  image (switches across its banks, off and on, the power-on bank 254), a
  J(atari)Cart 512K, a type 21 on the 400/800's bus (the OS's cold start:
  $9FFC = 0 seen, `JMP ($9FFE)` taken), on both machines' buses.
- **`tests/run_tests.sh`**, `tests/ram_only.sh`, `tests/check_private.py`.
- **The real machines (the user):** Flicky and sf2 on the 800XL and the
  800; TheCart's 21 on the 800 (and its message on the 800XL) and 63 on
  both; the new BIGRANDs; and a few v0.2.20 passes again (TheCart type 1
  with bank 3 on the 800, BIGRAND 30, the 1 MB diagnostics with bank 3) to
  show nothing else moved.

## Build

v0.2.21 (`source/Atari Boot ROM/version.inc`, `rom.h` regenerated with
`tools/mkrom.py`), UF2 `a8_pico_cart-v0.2.21-types-<md5_8>.uf2` in the
builds folder. Flashed only when the user asks. The cart's drive needs about
8.5 MB for sf2, TheCart's 4 MB test and Flicky: the user is asked before
any BIGRAND file is moved off it.

## Docs

`docs/400-800-PORT.md` (the type list, the 4 MB limit, the build table),
`docs/cart-survey.md` (a v0.2.21 section: the new types and what tests
them), `docs/DEVELOPMENT.md` if a compatibility rule is added (the XL/XE's
refusal of 21 and 59 is a message, not a patch), the README's list of
types if it has one.
