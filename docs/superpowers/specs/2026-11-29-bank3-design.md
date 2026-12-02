# Bank 3 RAM: the cart as the third 16K of a 32K 400/800

Track 5 (branch `bank3`), 2026-11-29. The agreed rules are in
[400-800-PORT.md](../../400-800-PORT.md), "Future scope", first bullet. This
note is the design, written before the code; "As built" at the end is
filled in per step.

## What it is

An 800 with two 16K RAM cards (or a 400/800 upgraded to 32K) has RAM at
$0000-$7FFF. The cart serves $8000-$BFFF as RAM, so the machine is a 48K
one: the cart's S4 line is low for any access to $8000-$9FFF and S5 for
$A000-$BFFF, on a 400/800 whether or not RD4/RD5 are high (finding 2).

Names: bank 1 = $0000-$3FFF, bank 2 = $4000-$7FFF, bank 3 = $8000-$BFFF.

## The steps

1. **Detection only.** The menu and the Pico find out what RAM the machine
   has, and say so in the diagnostics. Nothing new is driven.
2. **By hand.** Key K in the menu (a developer key) switches "bank 3 at the
   next launch" on, only where step 1 found bank 2 and no bank 3. A disk
   image, an XEX or X=Boot started then gets the RAM.
3. **Automatic.** The same without the key. For when step 2 has proved
   stable on the user's 800.
4. **Under cartridges.** The cart's ROM where the cartridge is switched in,
   RAM where it isn't.

## Step 1: detection, three witnesses

1. **The OS.** Its power-on RAM test left RAMSIZ ($02E4): $80 on a 32K
   machine with the menu in, $A0 with 48K (the menu's ROM is at $A000),
   $40 with 16K. The menu reports it.
2. **The menu's probe** (`do_ram_probe`, after the bus timing scan, with
   IRQs and NMIs off). Twelve addresses: four in each of $4000-$5FFF,
   $6000-$7FFF (bank 2's halves: an 8K card gives only the first) and
   $8000-$9BFF (bank 3; RD4 is low in the menu, so a card there answers;
   $A000-$BFFF is the menu's ROM, RD5 high, and can't be probed, but a card
   covers both). At each: read and keep the byte, then write and compare
   $F0, $0F, $AA, $55, then put the byte back. The offsets ($0000, $0AA5,
   $135A, $1BFF) differ in every address bit between them, stay below the
   OS's display list and screen at the top of RAM ($xC20 up), and their high
   bytes are none of the patterns: an undriven bus reads back the last byte
   that was on it, the address's high byte, so it can't pass. The menu
   reports the passes per region (0-16).
3. **The Pico's view of the bus** (`ram_probe_loop`, while the probe runs:
   the menu loop plus a log). It never drives an S4 cycle. It logs every S4
   cycle below $9C00: the address, R/W and D0-D7 as they are one poll
   before pin S falls. From the log:
   - the probe's writes to bank 3, with their data: 16 pattern writes in
     the right order (`w16/20`: 16 right of 20 writes; 4 put the old bytes
     back). This proves the Pico sees the cycles it would serve, and
     latches their writes right, at the sample point in use, before
     anything depends on it;
   - the probe's compare reads: on how many of the 16 the bus had the
     pattern just written (`r0/16`). The Pico didn't drive, and the four
     cycles before the read put other bytes on the bus, so a match means
     something else drove it.

**The verdict** (`bank3_decide`, `bank3.h`; fail safe: anything that isn't
exactly the 32K picture is "no"):

| Verdict | When | Bank 3 RAM |
|---|---|---|
| free | RAMSIZ = $80, bank 2: 16 + 16 passes, bank 3: 0 passes, its four addresses read as open bus, 0 passes with RD4 high, and the Pico's view: 60 cycles and 20 writes logged, 16 right, 16 compare reads, none with the pattern on the bus | possible |
| rom | as "free", but one of bank 3's addresses doesn't read as open bus: a ROM there (a right slot cartridge) | never |
| card | bank 3: 16 passes | never |
| 16K | no pass anywhere, RAMSIZ at most $40 | never (a gap at $4000) |
| odd | anything else: some passes, an 8K card, RAMSIZ and the probe disagree, the Pico's log incomplete, or the pattern seen on the bus where the 6502 read something else | never |
| XL/XE | not a 400/800 (`ras_mode` off): no probe at all | never |

Shown on row 6 while `?` has the diagnostics on their second page (`?`
steps: off, banner and scan map, banner and RAM line, off), e.g.
`RAM 16+16+0 S80 b3:free w16/20 r0/16`.

The probe changes no RAM (each byte is put back), uses the menu's own zero
page temporaries, and 40 bytes of page 5 ($05C0, beside the scan's map) for
the line: menu-time only, as the scan map is.

## Step 2: serving

**RD4/RD5 are HIGH while the cart serves RAM. This differs from the agreed
rule 4 ("RD4/RD5 stay low"), on purpose; it is the first decision for the
user.** The reasons:

- **The 800's data buffer.** Between the CPU and RAM cards on one side and
  the cartridge on the other are the 74LS243s (finding 5). They pass a
  cartridge's byte to the CPU only while GBA is high, and GBA comes from the
  personality board's Z403/Z402 gates (service manual Fig 4-10), whose
  inputs include **RAM S4 and RAM S5**: the 74LS32 outputs (Z102) that are
  low when S4/S5 is low *and* RD4/RD5 is low, the same lines that select
  the RAM card in slot 3. So with RD4/RD5 low the 800 treats $8000-$BFFF as
  the RAM card's: the buffer doesn't turn towards the CPU, and whatever
  the cart drives never reaches the 6502. With RD4/RD5 high it is a
  cartridge read, the path every 16K cartridge uses.
- **Safety.** With RD4/RD5 high, Z102 holds the slot 3 RAM select off: a
  RAM card there cannot answer, by the motherboard's own logic. With them
  low the cart would drive into whatever the buffer does on a RAM cycle
  (the manual: off, or towards the cartridge side): at best nothing, at
  worst a fight with the buffer's outputs, on a machine with no third card
  at all.
- **The OS can't tell.** A 400/800's OS has no way to read RD4/RD5 (TRIG3
  is an XL/XE thing). OS rev. A/B look for a cartridge only where RAMSIZ
  says there is no RAM (`CPX #$90` at $F19E for $9FFC, `CPX #$B0` at $F1AF
  for $BFFC), and then by $9FFC/$BFFC being 0. RAM served by the cart
  counts as RAM in the power-on test, so the OS sees 48K and no cartridge.

**The safety argument (rule 3: never drive D0-D7 for an address a RAM card
also answers).** Two independent barriers, either one enough:

1. *The machine's own logic.* The cart drives D0-D7 at $8000-$9FFF only
   while it holds RD4 high, and at $A000-$BFFF only while it holds RD5
   high. Those are the conditions under which an 800 (Z102) and a 400
   deselect their RAM there: the same guarantee every cartridge relies on.
   The engines raise the RD line before their first cycle and never lower
   it while serving that half.
2. *Detection.* The cart serves bank 3 only after the verdict "free" in
   this run of the menu: three witnesses, all of which must agree (above).
   Any doubt is "odd". The verdict is kept in the Pico's RAM only, falls
   back to "unknown" when the Pico restarts, and a launch that the menu
   didn't make (Remember's start goes through the menu, so it has one) has
   none.

And in the engines: D0-D7 are driven only in a cycle with R/W high, the
select low and the RD line high, from the sample point to the pin S fall,
exactly as the ROM reads are; a write cycle is never driven (the existing
ROM loops drive on S5 without looking at R/W; the RAM loops look).

**What can still go wrong:** a read answered with a wrong byte, or a write
latched wrong or missed (timing: below). That corrupts the program's RAM,
it doesn't damage anything.

**Not on an XL/XE** (rule 1): everything here is under `ras_mode`; the
loops are new `*_ras`-only functions (`bank3_engines.h`, compiled in the
400/800 pass only). The XL/XE loops stay instruction-identical.

### Timing: latching writes

Nothing new is invented. A RAM write is latched the way the 400/800 loops
already latch `$D5xx` writes: the address, R/W and the selects from the
cycle's sample (`ras_sample_delay` after the pin S fall, the point the
menu's bus timing scan chose by echoing reads *and* writes), the data from
`CAPTURE_WRITE`: the poll before pin S falls at the cycle's end (RASTIME
falls ~10 ns after PHI2, inside the 6502's write hold). S4/S5 settle before
CCTL (finding 4), so a sample point that is good for `$D5xx` is good for
them.

The video player's lesson (the 800 froze when core 1's work after a write
ran past the next cycle's sample point): after a write the loop has from
the pin S fall to the next sample, ~53 cycles of 4 ns on the user's 800.
The RAM write's work after the fall is one byte store. A loop's handlers
never do more after the fall than the existing ones (the ATR loop's
`AW_DATA` refill is the longest, and is unchanged).

What is new is the load: every access to $8000-$BFFF is the cart's, not
just the menu's ~7000 reads and a trap now and then. ANTIC's reads too
(with 48K the OS puts the screen and display list at $BC20-$BFFF): the
video player already answers ANTIC from the cart's window on the 800. A
wrong byte in a million shows there first, as a flicker, and in the user's
memory test.

### The Pico's 16K

`cart_ram`'s users after a launch: a cartridge or XEX image from offset 0;
ATR mode's BASIC image in the last 8K. (The menu's directory, the reset
sled and the video player's buffers are menu-time.) Bank 3's 16K is at
`cart_ram + 104K` (below the BASIC image), so an XEX or cartridge image
over 104K leaves no room: such a launch goes without bank 3. It is
cleared when the launch is prepared, while the 6502 waits in the menu.

### The launches

- **A disk image and X=Boot** (ATR mode): `emulate_atr400_b3` on core 1
  (as built: see the end):
  the trap's window as before, RAM at $8000-$9FFF from the start, at
  $A000-$BFFF the menu's ROM (or BASIC) while AW_SHOW says so, RAM
  otherwise; RD4 and RD5 high throughout. The OS's power-on test at the
  cold start counts to $A000 (the menu's ROM); the start-up stub then
  hides the ROM, finds RAM at $A000 (the cart's now), clears it and sets
  RAMTOP/RAMSIZ/MEMTOP to $C0, as it does on a 48K 800 today. No change to
  the stub.
- **X=Boot with nothing for the cart to do** (the printer off, no BASIC):
  the cart used to go off; with bank 3 it serves only the RAM
  (`emulate_bank3`, mode `BANK3_ONLY`), and the OS's test counts 48K.
- **An XEX**: `emulate_bank3`, mode `BANK3_XEX`. The loader doesn't cold start; it
  already sets RAMTOP to $C0 and opens E: again (upstream's code, written
  for 64K machines), which is right once the RAM is there. RAMSIZ keeps
  the menu's $80 (as it keeps $A0 on a 48K 800 today).

### The key

K, a developer key (not on the switch line, as `?` isn't): command $33
switches "bank 3 at the next launch" over if the verdict is "free", and
answers with a line for row 6: `48K: ON  cart RAM at $8000-$BFFF`,
`48K: off`, or why not (`48K: no, RAM card at $8000`, `48K: no, 16K
machine`, ...). Off when the Pico starts; not in Remember.

Proposed for the switch line once it is trusted (40 characters):
` Opt=BASIC  P=PRINTER  R=REMEMBER  K=48K`.

## Step 3: automatic

One constant (`BANK3_AUTO`): on, the switch starts on whenever the verdict
is "free", and K switches it off for this session.

## Step 4: under cartridges

RAM where the cartridge isn't, as on a 48K 800:

- **8K (and 2K/4K, Phoenix-less types that use the 8K loop)**: ROM at
  $A000 (RD5), RAM at $8000-$9FFF (RD4 high now).
- **16K**: the cartridge fills $8000-$BFFF. Nothing to serve.
- **OSS (types A and B: Action!, MAC/65, BASIC XL)**: ROM at $A000 while a
  bank is in, RAM there while the cartridge has switched itself off, RAM at
  $8000-$9FFF always. RD5 stays high when the cartridge switches off: the
  cart then serves RAM instead of nothing.
- Listed for later, same pattern: XEGS 32-128K switchable, Williams,
  Atarimax 1 Mbit (128K: needs RAM outside `cart_ram`), SDX, Diamond,
  Express, Blizzard, Turbosoft, Atrax, MegaCart, SIC!, Bounty Bob, Microcalc.

## Tests

- Host: `test_bank3.c`: the verdict table, the log analysis, the text.
- Bus simulation: a RAM model of the machine (48K with a card that drives
  the bus on its reads, 32K, 16K, an 8K card) running the menu's probe:
  the verdict, and **the cart never drives a cycle the card answers**; a
  control firmware state that does drive must fail. The bank 3 loops:
  reads, writes latched at the scan's sample point, at the timing margins.
- Altirra: the 800 as 16K, 32K and 48K: the RAM line; with bank 3 on,
  RAMTOP after a disk boot, a program reading and writing $8000-$BFFF.

## As built

**Step 1** (`439b8a1`, `4e85343`): as designed. The log is 64 words; from
step 2 on it lives in `cart_ram` at 64K (above the menu's directory), not
in RAM of its own. The simulation's old "bus driven during other cycles"
check turned out to look only 40 ns into PHI2, before a 400/800 loop
starts to drive a read, so a RAM card's reads (`bus:`) and bank 3's writes
(`nodrive`) are checked at all three points of the cycle.

**Step 2:**
- **Two loops, not one per launch.** The Pico had 1596 bytes of RAM left;
  three loops didn't fit. `emulate_atr400_b3` is ATR mode's (its own: the
  cycle after the trap's `AW_GO` write is the cart's again, and a loop
  that also tests for other modes was late there in the simulation);
  `emulate_bank3(mode)` is the XEX feed's and the RAM-only one. 304 bytes
  are left.
- **The read path.** The first version worked out each cycle's offset with
  a branch per half and was too late for $A000-$BFFF in the simulation
  (the byte on the bus under 70 ns before PHI2 falls). Now one pointer per
  half (`ram`, and `hi`: the RAM's upper half or the ROM shown there) is
  chosen by S5, and the RAM is tested before CCTL: ~115 ns before the fall
  in the simulation, ~30 ns later than a ROM read.
- **The cycle after a `$D5xx` write.** The XEX feed's bank registers are
  written by the loader at $0700, so the next cycle isn't the cart's; the
  simulation models that. A program in bank 3 that wrote $D500/$D501
  itself while the feed is still there would get its next opcode late.
- **RAMSIZ after an XEX** stays $80 (the loader sets only RAMTOP, as it
  leaves $A0 on a 48K 800).
- **The clear** is at the command that prepares the launch (OPEN_ITEM,
  RESUME, MOUNT_ATR_400, NO_CART), not at ACTIVATE: 16K take longer to
  clear than the 6502 gives the cart there.
- **Key K's state** shows on row 6 when K is pressed. It is off again
  whenever the menu starts (RESET in the menu: the probe runs again), so
  by hand means each time. With step 3 the RAM line says `b3:ON` (`?`
  twice).

**After the independent review (2026-11-29), on top of `fd28d2a`:**
- **The probe makes 60 bus cycles in bank 3, not 40.** `STA (zp),Y` reads
  the address in the cycle before it writes it. With 40 expected, the
  verdict could never be "free" on a real 6502; the simulation's script
  had no such reads and Altirra's model has no log, so neither test saw
  it. The log's analysis already took only the read straight after a
  write as a compare read; the count is 60 now, the simulation and
  `test_bank3.c` make the reads, and a 40-cycle probe is a control
  (`nodummy`: "odd").
- **A ROM at $8000-$9FFF passed as "free"** (a cartridge in the 800's
  right slot: no compare passes, RAMSIZ $80, and no pattern on the bus). K
  would have made the cart drive against it. Now the menu also reports how
  many of bank 3's four addresses read as open bus (their own high byte)
  before anything is written; under four is `b3:rom`, never "free". This
  rests on a 6502 reading the last byte on the bus where nothing answers;
  if the user's 800 reads something else there, the verdict is `rom`
  (safe, but no bank 3) and the line shows it.
- **RD4 high, tried before anything is driven.** The probe's second pass
  over bank 3 with RD4 held high: `d0` on a 48K machine shows that the RAM
  card is switched off for RD4, the first barrier of the safety argument,
  on the user's own machine. "free" needs 0 there as well.
- **K only with the first scan's sample point** (`bank3_scans`): each
  further scan moves the point later (the scan drift), and the RAM's reads
  have ~30 ns less on the late side than the reads the scan checks.
- **The commands moved to flash**: `atari_cart_main` is in RAM, and the
  review's additions no longer fitted.
- `BANK3_AUTO` stays 0 in step 2's build; `BANK3_DETECT_ONLY` 1 builds
  step 1 (the probe and its line; K answers that it isn't in the build).

**After the user's 800 was measured (2026-11-30): step 2 redesigned.**
The detection-only build showed `w0` (with RD4 low the cart sees nothing
of the RAM's cycles: the 74LS243 leaves the cartridge side out, as Fig
4-10 reads), `o1` (an empty bank doesn't read as its address's high byte)
and `d0` (RD4 high switches the slot 3 card off). The W build then showed
`W16/20 E0` with and without the card: with RD4 high every write reaches
the cart and latches right one poll before pin S falls, and no write's
data is valid at the scan's sample point. So:
- **The verdict** is the OS's RAMSIZ $80, the 6502's probe (bank 2 whole,
  bank 3 nothing), `d0` and `W16` from the pass with RD4 high. The "three
  witnesses" above became these four; the Pico's passive view with RD4 low
  and the open bus test are gone (the first can't see, the second isn't
  true on the machine).
- **The safety argument** stands on its first barrier, now measured on the
  user's machine (`d0` with all three cards in), plus this verdict. What
  it can't cover is a cartridge in the 800's right slot: a rule in the
  port notes, and the simulation's contention control.
- **Serving** is unchanged: RD4/RD5 high, reads as a cartridge's, writes
  latched by `CAPTURE_WRITE` at the cycle's end, which is the point `W`
  measured.
- `BANK3_AUTO` is 0 again and `BANK3_CARTS` 0 keeps cartridges without
  bank 3 until steps 3 and 4 are taken up again on this.

**Step 4:** two more modes of `emulate_bank3` instead of loops of their
own: `hi`, the pointer for $A000-$BFFF, is the cartridge's bank or the
RAM's upper half. 8K (2K, 4K) cartridges and Williams. OSS needs a pointer
per 4K, so a different read path: left for later, with the rest.

**Step 3:** `BANK3_AUTO` 1. K then switches it off for this run of the
Pico (`bank3_user_off`).
