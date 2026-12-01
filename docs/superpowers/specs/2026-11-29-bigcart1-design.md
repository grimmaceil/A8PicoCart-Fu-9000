# Carts over 128K, phase 1 (XL/XE): design

2026-11-29, branch `bigcart1`. The background, the budget and phase 0's
numbers are in [../../400-800-PORT.md](../../400-800-PORT.md), "Carts over
128K". This note says what phase 1 builds and why.

The user's words: "Flash at 125 MHz only while a big cart runs, the read
started on S5 low with the address rechecked, hot banks in cart_ram, every
byte checked before launch. Atarimax 1MB (42/75) and MegaCart 256K (30)
first."

**125 MHz is above the flash chip's datasheet rating.** The user's Boya
BY25Q128 is rated 108 MHz (120 MHz in a newer datasheet). Phase 0 measured
it clean at 125 MHz on the user's Pico, on USB power, at room temperature,
and failing at 133 MHz: there is no measured margin. The user chose to run
it there, and only while a big cart runs: the menu, every cart up to 128K,
disk images, XEX files, the video player and USB keep today's setup (flash
divider 4, 62.5 MHz), untouched.

## Scope

- **XL/XE only** (pin S = PHI2, `ras_mode` false). On a 400/800 a big CAR
  gets an error in the menu, as today, now saying why: `Carts over 128K:
  XL/XE only`. The 400/800 plan is at the end.
- **Types:** Atarimax 1 MB old (CAR 42) and new (75), MegaCart 256K (30).
  CAR files only: a headerless image over 128K keeps today's `Cart file/XEX
  too big (>128k)` (its type can't be told from its size: old and new
  Atarimax differ only in the start bank).
- No change to any existing bus loop, the 400/800 menu path or the reset
  sled; `tests/xl_identity.sh` must stay at 20 identical.

## Banking (behaviour only; sources under Credits)

| CAR | Cart | Banks | Mapped at | Bank select | Off | At power-on |
|---|---|---|---|---|---|---|
| 42 | Atarimax 1 MB (old) | 128 x 8K | $A000-$BFFF (S5, RD5) | any access to $D500-$D57F: bank = A0-A6 | any access to $D580-$D5FF: RD5 low | bank $7F |
| 75 | Atarimax 1 MB (new) | the same | the same | the same | the same | bank 0 |
| 30 | MegaCart 256K | 16 x 16K | $8000-$BFFF (S4 and S5, RD4 and RD5) | a write to $D500-$D5FF: bank = D0-D3 | D7 set: RD4 and RD5 low | bank 0 |

From atari800's `DOC/cart.txt` (types 30, 42, 75: sizes, bank bits, the
start banks; note that the **old** Atarimax starts in bank $7F and the
**new** one in bank 0) and Altirra's Hardware Reference Manual (the
cartridge port's S4/S5/CCTL/RD4/RD5). `cart.txt` speaks of the address
"written"; upstream's own 128K Atarimax loop takes reads of $D5xx as well,
and so does this engine (a real Atarimax decodes the address only).
Flash programming commands of the Atarimax are not emulated. The user's
images agree: the WUDSN unit test for type 42 has its start vector only in
bank $7F, the MegaCart one in bank 0.

## Engine A or B: B (uncached XIP reads, 8-bit)

Phase 0's numbers on the user's Pico at clk_sys 250 MHz, divider 2:

| | one read | the engine-shaped path | notes |
|---|---|---|---|
| A, direct SSI, 8-bit frames | 54 cycles | 77 cycles (308 ns) | the SSI reprogrammed (TMOD, frame size, CTRLR1): any flash access while it runs reads garbage; a poll loop and a timeout on the RX FIFO |
| B, uncached XIP, 8-bit load | 52-55 cycles | 72-75 cycles (288-300 ns) | the SSI as boot2 left it, only BAUDR (and the RX delay) changed |

B is at least as fast in the measured path (A's 14-clock transfer saves 6
flash clocks, but the DR0 write, the FIFO and its poll loop cost more than
that), and it is far simpler and safer: one `ldrb` that stalls the core
exactly as long as the read takes, no FIFO state to lose, and with the
SSI's mode unchanged a stray flash access is a slow correct read rather
than garbage. A would need 133 MHz-class savings to matter; it has none.

**RX sample delay 2** while the engine runs (boot2's is 1). At 250/2 delays
1 and 2 were both clean, 0 and 3 failed. The chip's output delay is fixed
in ns and grows as it warms, so the clean window moves later in an Atari:
of the two clean delays the later one is the one `fm_pick_delay`'s rule
chose, and the one taken here (`BIGCART_RX_DELAY`). One `#define` to
change; a decision for the user.

## The pieces

New files `bigcart.h` (pure logic, host-tested: the types, the bank maths,
the sector table, the hot plan, the check sums) and `bigcart.c` (the Pico
side: the file's sectors, the SSI, the preflight, the engines). Small
additions to `flash_fs.c` (where a FAT sector lies in flash) and
`atari_cart.c` (`load_file`'s table, `emulate_cartridge`, the diagnostics
line).

### The table: one entry per 512-byte file sector

`cart_ram` (128K), for a big cart:

- `[0, 8196)`: the table, `uint32_t tab[2049]` (1 MB + the 16-byte header
  = 2049 file sectors).
- `[8704, 131072)`: the hot sectors, 239 x 512 bytes.

`tab[s]` is **where file sector `s` can be read, less `s * 512`**: a
pointer into the uncached XIP window (`0x13000000 + 1 MB + map entry *
512`, the `flash_fs` sector map's entry for that FAT sector) or into the
hot area. So for a file offset `q` the byte is `*(uint8_t *)(tab[q >> 9] +
q)`: one shift pair, one table load, one byte load, the same instructions
for a hot byte and a flash byte. The engine keeps `base = bank * bank size
+ 16` (the CAR header), so `q = base + A0-A12`.

The file's sectors come from FatFs: for each 512 bytes of the file,
`f_lseek`, a one-byte `f_read`, and `fil.sect` is the FAT volume's sector,
which `flash_fs`'s map turns into a flash offset
(`flash_fs_sector_offset`). The file needn't be contiguous. A sector the
map doesn't have (never written) is an error.

Nothing else uses `cart_ram` at a cartridge's launch: the menu's directory
is at its start and is read again after any error; the reset sled is
built there only before the menu after the cart's button on a 400/800;
`/BASIC-ROM` and the video player use it only in their own modes.

### Hot sectors

239 sectors (119.5K) of the image are copied to RAM and served from there
with the full margin of a normal cart. Chosen per type by
`bigcart_hot_plan`: the start bank first, then banks 0, 1, 2, ... until
the room is used (whole sectors; a bank's last sector is shared with the
next bank because of the 16-byte header).

- Atarimax old (42): bank $7F, banks 0 to 12 and 7152 bytes of bank 13.
- Atarimax new (75): banks 0 to 13 and 7664 bytes of bank 14.
- MegaCart 256K (30): banks 0 to 6 and 7664 bytes of bank 7.

Every other byte is read from flash at each access.

### Preflight, before launch

In `load_file`, so its error reaches the menu as any load error does
(OPEN_ITEM answers 4 and the text):

1. At the normal setup, from flash code: the table and the hot sectors are
   made, and the payload is read once through FatFs for two sums over its
   bytes in order (`s1 += b; s2 += s1`, 32 bits each: any single wrong
   byte changes `s1`, a swap changes `s2`). The CAR header's checksum
   isn't trusted (an image with a wrong one still runs today).
2. Four passes (`BIGCART_PREFLIGHT_PASSES`; one as first built), each from
   RAM, interrupts off: BAUDR 2 and RX delay 2, then **every payload
   byte read as the engine reads it**, through the table (so the table,
   the hot copies and the flash at 125 MHz are all checked), and the same
   two sums. Then the normal setup again, and a few words of the firmware
   read back the normal way; if those are wrong (the chip left its
   continuous read mode) the flash is set up again through the boot ROM
   and boot2, as the SDK does after a flash write and as `fm_leave` does.
3. Sums differ: `Big cart: flash check failed`, no launch, the menu goes
   on (at divider 4). About 0.25 s a pass for 1 MB; the menu's re-sent command is
   told by its sequence number, as for Remember's writes.

### The engine

Entered from `emulate_cartridge` at ACTIVATE_CART and never left (the
cart's button resets the Pico). Before it: core 1 reset (it may have run
the ATR mode or a video earlier), interrupts off, the SSI to BAUDR 2 and
RX delay 2 from RAM. From there on nothing runs but the engine's RAM code:
`tests/ram_only.sh` checks every `bc_*` function as it checks `fm_*`.

Hand-written Thumb in a naked RAM function per cart family (`bc_run_s5`
for the Atarimax, `bc_run_s4s5` for the MegaCart), so that what runs
between the samples is these instructions and no others.

**The read** (the user's four steps):

1. The idle loop polls the pins (8 to 10 cycles a round). **S5 low with
   R/W high starts a read**, whatever PHI2 does: sample 1 has A0-A12.
2. `q = base + A0-A12`, `tab[q >> 9]`: 7 cycles.
3. **Sample 2, just before the load.** If A0-A12, R/W, S4 or S5 differ
   from sample 1 the address wasn't settled: no load; sample 2 becomes
   sample 1 and step 2 runs again (counted: `retry`). This is what keeps a
   short S5 glitch during an address change from costing a 212 ns flash
   read of the wrong byte.
4. One `ldrb`: 2 cycles from RAM, about 53 from flash.
5. **Sample 3.** If the address or the selects differ from sample 2 the
   byte is stale: **dropped, never driven** (counted: `stale`), and the
   new sample is looked at as a new cycle.
6. The byte to GPIO_OUT (with the RD4/RD5 bits as they are), D0-D7 to
   outputs. Then, off the path: **PHI2 high at sample 2 and low at sample
   3** means it fell while the byte was read; the address still holds, so
   the stale check passed, but the 6502 has already taken something else
   (counted: `missed`). Found by the review of `d275cf8`, which had no
   counter for it.
7. **Hold:** poll (7 cycles a round) until the address or a select
   changes, then D0-D7 to inputs, and the next sample is taken at once as
   a new sample 1 (sample 2 will tell whether it had settled). The first
   three polls also look at PHI2: a byte that went out with PHI2 high (at
   sample 3) and finds it low at the first poll, 5 cycles on, is counted
   `late`; at the second or third poll (9 cycles each: 36 and 72 ns
   later), `tight`.

As built, two things differ from the first plan. The hold loop no longer
counts PHI2 in every round (that made it 11 cycles, and its length is what
a read that follows another waits for: with the count the simulation's
flash reads back to back were late from 120 ns of address settle, without
it from 150). And the sample after the hold is taken straight away instead
of going back to the idle loop.

From sample 1 to the byte on the pins: about 30 cycles (120 ns) from RAM,
about 82 cycles (330 ns) from flash, plus up to one idle round (32-36 ns)
before sample 1 sees S5. So a flash byte is on the bus about 350-390 ns
after S5 falls: with S5 low by 120 ns into the cycle (the XL's MMU a gate
after a 6502C's address) that is 470-510 ns of the 559, against the 6502's
data set-up before PHI2 falls. **There is no margin to speak of for a
flash byte; a hot byte has all of it.** That is phase 0's finding, and the
user's choice to go on. The counters say what a real machine does.

**Bank switches, in the same loop.** A CCTL access is taken only from a
sample with **PHI2 high** (the address is valid for all of PHI2 high; a
CCTL glitch during an address change must never switch a bank) and
confirmed by a second sample.

- Atarimax: A7 clear: `base = (A0-A6) * 8192 + 16`, RD5 high, the S5 loop;
  A7 set: RD5 low, and a loop that only watches CCTL (S5 is ignored while
  the cart is off). Reads and writes alike.
- MegaCart: a write only; the data byte is the last sample before PHI2
  falls (as the XL/XE `CAPTURE_WRITE`); D7 clear: `base = (D0-D3) * 16384
  + 16`, RD4 and RD5 high; D7 set: both low. S4 low reads `base + A0-A12`,
  S5 low `base + 8192 + A0-A12` (its own copy of the read path, so the
  second half costs nothing more).

Then the engine waits for PHI2 low before polling again: a switch is
complete well before the next cycle's S5 (the simulation's "bank switch
followed at once by a read").

**The counters** are in RAM, each counted where it happens
(`bigcart_stats`, in RAM that start-up leaves alone, as `printer_kept`):
missed, late and tight after the byte is driven, stale and retry where
the read is lost or starts again anyway; nothing is counted between
sample 1 and the drive of a read that goes through. (As first built,
late, tight and retry lived in registers and reached RAM only at a $D5xx
access, so a crash inside a flash bank lost them: the review's finding.) After the cart's
button the menu's `?` shows them on row 6 in place of "XL/XE: PHI2 timing,
no scan": `Big42 m0 s0 l0 t3 r12 b5021` (the CAR type; missed, stale,
late, tight, retries, $D5xx accesses; each stops at its top). A power-on forgets them. USB can't show them: unplugging the cart
loses RAM.

### What the 6502 sees

Nothing new: no Atari RAM is used and no menu ROM change is needed. A big
cart is started as any cartridge is (the menu's reboot stub), and stopped
by the cart's button.

## Steps (one commit each; each builds and passes)

1. This note.
2. `bigcart.h` and its host tests. No behaviour change.
3. The load and the preflight; no engine yet. A big CAR on an XL/XE is
   checked and then refused with `Big cart OK: no engine yet`; on a 400/800
   `Carts over 128K: XL/XE only`. **Build 1 for hardware:** the flash at
   125 MHz in the Atari, and the menu alive afterwards.
4. The Atarimax engine (42, 75). **Build 2.**
5. The MegaCart 256K engine (30). **Build 3.**
6. Docs.

## Tests

- **Host** (`tests/test_bigcart.c`): the CAR types; `base` for every bank
  and both families; the table from a made-up fragmented sector list, every
  byte of an image found through it; the hot plan per type (the start bank
  whole, the low banks, exactly the room, each sector once); the sums.
- **Bus simulation** (`bus_sim.mjs bigcart=...`, the real UF2, an XL/XE
  bus): a made-up CAR in a flash file system (its sectors scattered), the
  menu's OPEN_ITEM and ACTIVATE, a model of the flash interface as
  `usb_sim.mjs`'s (uncached reads take 20 flash clocks times the divider;
  the SSI's registers). Hot and flash bytes of every kind of bank, bank
  switches, a switch followed at once by a read, the cart off and on,
  writes to the cart's addresses, **a stale address** (an address that
  changes after S5 fell: the first byte never driven, the counter up), the
  divider 2 only after ACTIVATE and never flash code after it. Controls
  that must fail: flash bytes with the address valid as late as the 6502A's
  worst case (the phase 0 STOP), and a flash model that reads wrong at
  divider 2 must end in the preflight's error with the menu served at
  divider 4. A 400/800 bus must get the XL/XE-only error.

  As built: the simulation's usual bus has the address **and the selects**
  as garbage from 20 ns until the address is valid, which no engine that
  starts on S5 can serve from flash (every false S5 costs a retry). So the
  engine runs have two new bus options: `s5clean` (the selects follow the
  address, as the XL/XE's MMU makes them) and `settle=20` (the address
  lines change together, over 20 ns). On that bus the runs pass with the
  address valid at 100 ns (NTSC and PAL) and up to 140 ns, and fail from
  150 ns; on the usual bus only the banks kept in RAM pass (at 140 ns).
  Both failures are in `run_all.sh` as controls.
- **Altirra** (the menu's 6502 side): a big cart loads and runs (a test
  cartridge that switches banks), the preflight error and the XL/XE-only
  message are shown and the menu goes on.
- `tests/ram_only.sh`: the `bc_*` functions.

What no test here can show: the chip, the bus timing, the 800XL. rp2040js
isn't cycle-exact, and the flash model's times are the model's.

## After the first hardware runs: the retry path (`1ac1aa1`)

On the 800XL the retry counter ran to its top in a cartridge's own menu
loop: the sample taken straight after a read still sees S5 low, and when
the next cycle isn't a cart read the second sample differs. So "retry" was
counted for nearly every read, and its count (8 cycles) stood on the path
of whatever read came next. Now nothing is counted there: the sample that
becomes sample 1 is kept in `lr`, and a byte that is driven for that
address is counted as "retried" after its drive (after the first three
polls, 4 cycles once per read). Everything from sample 1 to the drive is
as it was.

## Added after the first builds: 2 MB (`423f76d`)

MegaMax 2 MB (CAR 61) and MegaCart 512K, 1 MB and 2 MB (31, 32, 64), from
atari800's `DOC/cart.txt`: all 16K banks at $8000-$BFFF, bank 0 at
power-on; the MegaCarts by a byte written to $D5xx (5, 6, 7 bank bits, D7
for off), the MegaMax by the address of any access to $D5xx (A0-A6, A7
for off). One new engine, `bc_run_16k`, takes the bank mask and "by
address" in registers; the read path is the same macro. The Atarimax's and
the MegaCart 256K's engines were left as they were, because the user was
about to try them.

A 2 MB file has 4097 sectors: the table takes 16,388 bytes, the hot
sectors start at 16,896 and 223 fit (banks 0-5 and most of 6). Images up
to 1 MB keep the old layout. The preflight's work area moved from `.bss`
into the 508 bytes between table and hot sectors, because RAM is short.

## Decisions for the user

Each is one line to change.

- **RX sample delay 2** while a big cart runs (`BIGCART_RX_DELAY`; boot2's
  1 was clean as well).
- **A stale byte is dropped before it is driven** (the user's words).
  Driving first and letting the hold's first poll take it off again would
  put a flash byte on the bus 5 cycles (20 ns) sooner, at the price of a
  wrong byte on the bus for ~30 ns in a cycle that was stale anyway.
- **The preflight reads the image four times** (about 1 s for 1 MB) and
  compares with the file as FatFs read it, not with the CAR header's
  checksum.
- **Headerless files over 128K stay refused.**
- **Counters only after the cart's button**, on the `?` line: nothing new
  on the menu's screen, no Atari RAM, no menu ROM change.
- **Three builds for the 800XL** (the preflight alone, the Atarimax, the
  MegaCart) rather than one: the first tells whether 125 MHz reads clean
  inside the Atari at all, before anything depends on it.

## The 400/800: the plan, not built

1. **S5 isn't the XL's S5.** It comes from the 74LS42 (Z101) for any
   access to $A000-$BFFF, RD5 or not (finding 2), so the engine must keep
   its own "cart on" state (it does already) and never drive while off.
2. **No PHI2: RASTIME framing.** Pin S falls with PHI2 and is low ~140 ns
   (findings 1, 8). "PHI2 high" for the CCTL sample becomes the menu's
   sample point after the pin S fall (`ras_sample_delay`, with
   `ras_late_delay` for the late CCTL of finding 4); the write data is
   taken from the poll before the fall (`CAPTURE_WRITE`'s 400/800 form).
   The hold must end at the pin S fall as well as on an address change.
3. **The 800's address is late** (finding 10: reads at ~180 ns after the
   seen fall were wrong; the scan chose ~212 ns). A flash read started
   there ends at ~540 ns: too late by this engine's numbers, before the
   800's 74LS243 adds ~20 ns (finding 5). So on the 800 only S5's own fall
   can start the read, and whether the 74LS42's S5 is early and clean
   enough isn't known. **First a passive measurement** (phase 0 asked for
   it): on the menu's echo loop, the time from the pin S fall to S5 low
   and to the last address change, the latest seen over a second, shown
   with `?`. If S5 settles by ~100 ns the XL engine's method can be tried
   with the RASTIME framing; if not, big carts on the 800 need more of the
   image in RAM (a board with more RAM) or stay unsupported.
4. One step at a time on the real 800, each its own build.

## Credits

The method follows ziggystar12's flash-served carts in ascrnet's
A8PicoCart fork (GPL-3.0), from the description in our docs only: none of
that code was read for this work. Banking: atari800's `DOC/cart.txt`,
Altirra's Hardware Reference Manual. The flash read paths and the RAM-only
rules: this repo's phase 0 (`flash_measure.c`).
