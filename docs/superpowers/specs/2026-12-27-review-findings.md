# Review of v0.4.2: the findings

2026-12-27, a Fable session, by [the brief](2026-12-27-review-brief.md). Reviewed: tag `v0.4.2` (firmware commit `55f266f`, UF2 md5 `b8a18492`), the
code since `v0.4.1`, the whole firmware for what can go, the documents. **No code was changed, nothing flashed, nothing pushed.**

`FW` = `source/Pico VSCode Project/a8_pico_cart`. Every proof's files are in `.superpowers/review042/` (git-ignored): the folder named with each
finding has its commands and outputs. Each fault went to a second agent whose only task was to refute it; its verdict is given. "Run" means
the real `a52.c` / `a52_open.c` built for a PC on debianai, or the whole cart (the v0.4.2 UF2 in rp2040js against the Atari model, "the lockstep") on
hal9000. **Nothing here ran on a real Atari**: what a fault looks or sounds like on the machine is inferred unless said.

## In short

- **Nine faults.** Three that a user can meet: a register write that reaches the chip as 0 in 27 of the 71 games (1.1); RESET on a 400/800
  that hangs the machine in 10 games (1.2); a second RESET at the wrong moment that loses the game until the cart's button (1.4). One against
  the pin-safety rule, in a set-up the manual forbids (1.3: a 5200 game with a right-slot cartridge). One picture fault in one game after RESET
  (1.5). Four small or latent (1.6 to 1.9). **All but 1.6 are in v0.4.2's new code. The mends are 1 or 2 lines each, 15 lines in all.**
- **What had never been tested** now runs in the whole-cart simulation: RESET and the cart's button in a 5200 game, a 5200 `.CAR` under
  another name, the other consoles, music and a video on 16K: they work but for the faults above. A PAL machine could not be simulated (section 3).
- **What can go:** about 14,000 bytes of flash and 870 of RAM in the firmware's C that nothing reaches or that is linked twice; 8,355 more that
  are the user's call (the USB serial tests, the XL/XE's bus scan); 71 KB of dead files; 242 bytes of the menu's ROM; about 2,000 lines of
  source, tests and history comments, the cores taken from others not counted (section 5).
- **The documents:** 17 statements the code doesn't bear out; the three biggest documents can lose 3,480 of their 7,260 lines (section 6).
- **No suite in git runs the 5200's bus loop or its 6502 player**, and none of the faults could have been found by a test in git (section 4).
- **The user's machines:** nothing needs them as proof. Worth a look there once mended, or before, to see how much shows: 1.1 (Mr. Do!'s
  Castle's music, Mountain King's colours), 1.2 (RESET on the 800 a few seconds into Congo Bongo: expect a black screen and the power switch),
  1.5 (RESET in The Dreadnaught Factor). **1.3 is not to be tried: it is the case the pin-safety rule is for.**

## 1. Faults, the worst first

### 1.1 A register write at a field's start reaches the chip as 0 (5200 games, every machine)

- **Where:** `FW/a5200/a52.c:348` (`a52_field`: sets `S.rv[1]` and `S.rv[2]`, not `S.rv[0]`), used at `a52.c:41` (`emit_line`).
- **What goes wrong:** the stream stores a value from A without a load when it believes A still holds it (`S.rv[0]`). The belief is kept over
  a field's end, but the 6502's wait before every field (`LDA VCOUNT / BNE` at `$BFEE`) leaves A = 0. A write the game makes in line 261
  (carried into the next field), late in line 260, or in the first 20 cycles of line 0, with the value the stream last loaded (not 0), goes out
  as 0; so does every later write of that value until the stream's next `LDA #`. The core sends a register only when it changes, so the chip keeps
  the 0 until the game writes another value there.
- **Which input, which machine:** every machine; any game whose writes fall there. Measured in **27 of the user's 71 games, 6,682 fields of
  17,040,000**: RealSports Baseball 2,220 fields, Mr. Do!'s Castle 2,204, Mountain King 1,519, Blue Print 131, Star Trek 130, Star Wars - The Arcade
  Game 94, Bounty Bob Strikes Back! 78, Astro Chase 77, Frogger II 61, Wizard of Wor 39, 17 more with 1 to 21. What gets the 0: a voice's volume
  and tone (`AUDC2`, `AUDC3`: Baseball, Mr. Do!, Star Trek), a colour (`COLPF3` in Mountain King, `COLBK` in James Bond), a player's or
  missile's place (`HPOSP3`, `HPOSM1`: at 0 it is off the screen: Bounty Bob, Gremlins, Wizard of Wor), sizes (Miner 2049er).
- **Proof (runs):** (a) a made-up game through the real core, `proofs/p1.c`: every field has `STA $D016` with no load before it.
  (b) The refuter's own 6502 over the bytes as core 1 serves them (`refute-a/ra1.c`): the Atari's COLPF0 is 0 where the game's is not in 596 of
  600 fields; A is 0 at `$BE00` in all of 20,000 field starts. (c) The 71 games, 240,000 fields each (`scan/REPORT.md`, 11), with three streams
  dumped: Mr. Do!'s Castle field 684 begins `A2 00 A0 B8 A2 40 8C 09 D4 8E 02 D2 8D 03 D2`: `STA $D203`, A never loaded.
- **Refuter:** stands; wider than first stated (it runs on past the first group, and it lasts because of the changes-only filter).
- **Mend:** `S.rv[0] = -1` beside `S.rv[2] = -1` in `a52_field()`: 1 line. Tried by the refuter on a copy: 0 wrong in 600 fields, `test_a52`
  passes, the streams of games not hit stay the same byte for byte.

### 1.2 RESET on a 400/800 hangs the machine in 10 games (the byte at `$9FFC` becomes 0)

- **Where:** `FW/a5200/a52.c:92-93` (`chuse`: the character sets' copies), against `a52_open.c:76` (`f->win[0x1FFC] = 0xFF`, once) and
  `a52.c:319` (screen bytes are kept off `$9FFC`: "or a RESET on a 400/800 finds a right slot cartridge").
- **What goes wrong:** sets are copied into the window 1K at a time from offset `$3C00` down. The eighth copy of a field lies at
  `$1C00-$1FFF`: its byte `$3FC` (character 127, row 4) lands on `$9FFC`. Nothing writes the `$FF` again and the windows are never cleared, so the byte
  stays. A 400/800's OS (rev A and B: `$F1A2 LDA $9FFC / BNE`, one test, before the left cartridge's) takes a 0 there for a right-slot cartridge
  and jumps through `($9FFE)`: `$0000` in every measured field. The player's init at `($BFFE)` is never reached. RESET always takes the whole
  cold start here (the player's init never returns, so COLDST stays `$FF`).
- **Which input, which machine:** a 400 or 800 with any RAM; SYSTEM RESET during one of **10 games** once it has shown eight sets in a field:
  Congo Bongo (0 at `$9FFC` in 234,782 of 240,000 fields, from about 7 s on), Mountain King 195,209, Vanguard 185,609, Star Trek 174,018, Star
  Wars - The Arcade Game 119,844 (one of the two windows), Castle Crisis 102,122, Rescue on Fractalus! 20,576, Zone Ranger 12,648, Zaxxon
  12,501, MegaMania 3,621. Not an XL/XE: its OS never reads `$9FFC` (no such operand in the ROM).
- **Proof:** the byte: a run, the 71 games (`scan/REPORT.md`, 1). The OS: its ROM disassembled and stepped with py65 on both revisions and three
  RAM sizes (`refute-c/osreset*.py`): with `$FF` it reaches the player, with 0 it never reads `$BFFE`; from `$0000` the 6502 ended in a jam
  opcode, an endless BRK loop or wandering in four cases tried, never back. A jammed 6502 takes no NMI: the power switch. **The whole cart**
  (the lockstep, `lockstep-a/REPORT.md`, case 9): Congo Bongo on an 800 with 48K, RESET 9.2 s into the game: the bus shows `r9FFC:00`, then
  `JMP ($9FFE)` reading `00 00`, the PC at `$0000`; no write to `$D5EF`, no field taken again, black to the run's end. A second RESET: the
  same. The cart's button and then RESET: the menu. (Mountain King at that moment still had `$FF` and came back after 0.40 s: its eighth set
  comes later.)
- **Refuter:** stands, narrower (10 games, not 12; Star Wars every other field).
- **Mend, two ways, the user's choice:**
  1. **Core 1 puts the `$FF` back when the OS comes:** both OS revisions touch `$BFFC` (`INC $BFFC`) 115,000 cycles or more before they read
     `$9FFC`, and nothing reads `$BFFC` in play. One more case in `emulate_a52`'s S5 chain: `else if (a == 0x1FFC) f->win[0x1FFC] = 0xFF;`:
     1 line, no window lost; the worst it does is one row of one character for a field. It is in core 1's loop: `critical_path.py` and the
     lockstep's RESET case must run again. Not built, not timed.
  2. **`chuse()` never uses the 1K at `$1C00`:** 2 lines, core 1 untouched. Measured cost: Castle Crisis loses a set to the OS's in 73,572 of
     240,000 fields (315 now), on every machine; Zaxxon, Montezuma and Congo Bongo show an older copy of a changed set a little more often.

### 1.3 Pin safety: a 5200 game is started with a cartridge in the 800's right slot

- **Where:** `FW/session.c:152-181` (`game_open`: no test of `right_slot_seen`), `FW/cart_engines.h:477-483` (`emulate_a52` answers every
  cycle with S4 low, whatever RD4 is).
- **What goes wrong:** a right-slot cartridge ties RD4 to +5V and has its own ROM at `$8000-$9FFF`, selected by the same S4. For that case
  the firmware refuses every cartridge image that shows ROM there (`Cart needs right slot empty`) and gives bank 3 no "free"; the manual
  says so (`Atari-400-and-800.md:58-60`, `Cartridges.md:205-207`). A 5200 game is the one thing since v0.4.2 that answers S4 without that guard
  (every other loop was read: S5 and `$D5xx` only): the Pico drives D0-D7 against the other cartridge's ROM.
- **Which input, which machine:** an Atari 800 with a cartridge in its right slot (the manual forbids it: RD4's 5 V on the Pico's pin is the
  bigger risk and is documented), a `.A52` or a 5200 `.CAR` started from the menu. Not a 400, not an XL/XE.
- **Proof (run):** the lockstep with the bus model's `rightslot` (`lockstep-a/REPORT.md`, case 7): the game starts with no message; RD4 is an
  input all through; the Pico drives D0-D7 in 263,538 reads with S4 low in 2.37 s. The same set-up with a 16K cartridge image: `Error:Cart needs
  right slot empty`, D0-D7 never driven at S4. The model has no second cartridge: on a real 800 the two drivers meet first at the OS's
  `LDA $9FFC` right after the start, and the machine most likely hangs there (the right cartridge's init is called first); the count of reads
  is the model's.
- **Refuter:** stands; the 5200 is the only session it holds for; low in likelihood (a forbidden set-up, rare cartridges).
- **Mend:** refuse it with the cartridges' message: `extern bool right_slot_seen;` and `mach == CV_A52 && right_slot_seen ? BIGCART_MSG_SLOT :`
  at the front of `game_open()`'s chain of refusals (`session.c:156`): 2 lines; "and 5200 games" in the manual's two places.

### 1.4 A RESET while the player fills the RAM loses the game until the cart's button

- **Where:** `source/Atari Boot ROM/a5player.asm:75-94` (`fill`: the cartridge off the bus between two writes of `$D5EF`), `FW/cart_engines.h:502-510`
  (core 1 waits for the next `$D5xx` access, with RD4 and RD5 low).
- **What goes wrong:** after every start and every RESET the cartridge is off the bus for 109.9 ms (181,176 cycles of the 6502) while page 6
  fills `$8000-$BFFF`. A RESET in that time: the OS cold starts, sizes 48K, finds no cartridge: MEMO PAD (a disk's boot with a drive on; an
  XL/XE: its own start without a cartridge). Core 1 waits for an access that never comes (neither OS has an instruction for `$D5xx`); core 0
  still runs the game. A third RESET changes nothing. The way back: the cart's button, then RESET.
- **Which input, which machine:** every machine; a second RESET 0.27 to 0.38 s after a first with 32K or 48K (about 0.14 to 0.25 s with 16K,
  derived), or a RESET that long after a game's start. A hand's double press covers it; RESET itself does nothing useful in a 5200 game.
- **Proof (run):** the lockstep (`lockstep-a/REPORT.md`, "RESET while the player fills the RAM"; `out/resetfill-800.txt`): an 800 with 48K,
  RESET at 2.3 s and at 2.62 s (PC `$060F`, the fill's loop): `ATARI COMPUTER - MEMO PAD`, RAMTOP `$C0`, RD4 and RD5 low at the end. An XL:
  not run.
- **Refuter:** stands; the window's place depends on the RAM; the button alone doesn't bring the menu on a 400/800.
- **Mend:** fill once a session. The RAM under the cartridge can't be written while the cartridge is on, so the fill after a RESET is not
  needed: at the first A5_GO core 0 turns `start`'s `JMP fill` into `JMP go` in both fields (`a52_open.c:147`): 2 lines, nothing in core 1's
  loop or the 6502's code, and the picture is back 110 ms sooner. It leaves the one window right after a game's start. Not built: needs the
  lockstep's RESET and button cases again, then the real 800.

### 1.5 After RESET the players' line delay is gone (The Dreadnaught Factor)

- **Where:** `FW/a5200/a52.c:263` (`all()`'s list `0x2FFFFFFF`: bit 28, VDELAY, is not in it), `a5player.asm:60` (`stx VDELAY`: 0).
- **What goes wrong:** a game's VDELAY reaches the real GTIA through the stream, only when it changes (`a52.c:218`, `:257`), and that is what
  draws delayed players right: the window holds the players' bytes a line each with no delay in them. After a RESET `go` writes 0 to the real
  VDELAY and asks for every register once more, but `all()` leaves VDELAY out. The real GTIA then has 0 and the game its own value until the game
  writes a different one. The comments (`a52.c:260` "VDELAY (ours)", `a5player.asm:59` "the core delays the players itself") say the
  opposite of what the code does.
- **Which input, which machine:** every machine; RESET in a game that sets VDELAY: of the 71 only **The Dreadnaught Factor** (values `$08` to
  `$70`, non-zero in about three fields of four in play). Its delayed players are then drawn one scan line too high; collisions (the Pico's)
  are not touched. Picture only.
- **Proof (runs):** `proofs/p1.c`: the game's `$F0` is in field 0's stream, and in none after A5_GO. The refuter's two register files, one
  cleared as RESET leaves it (`refute-b/vd.c`): after the "every register" field only `$D01C` differs (and STIMER's strobe); in Dreadnaught, RESET
  at four moments left the real VDELAY 0 for up to 20,000 fields.
- **Refuter:** stands, narrower (one game of 71). VDELAY is the only register passed on in play and missing from `all()` (its table of all 64).
- **Mend:** `0x2FFFFFFF` -> `0x3FFFFFFF` and the two comments: 1 line of code. Tried on a copy: the difference is gone, `test_a52` passes.

### 1.6 Five of the menu's messages lose their last letter

- **Where:** the strings: `FW/nes_video.c:745` `NES: ROM sizes wrong for mapper`, `FW/gb/gb_core.c:177` `GB: size not as its header says`,
  `FW/mos/mos_open.c:184` `NSF: expansion chip, not played`, `FW/vgm/vgm_open.c:60` `VGM: AY8910+SN76489, not played`, `:80`
  `VGZ with samples: unpack to VGM`: 31 characters each. The box: `A8PicoCart.asm:1146` `mva #30 text_out_len`.
- **What goes wrong:** the cores' headers allow "31 characters at most" (`music.h:79`, `nes_video.h:109`, `session.c:111` and four more),
  `bigcart.h:31` says 30, and the menu's box shows 30 (columns 8-37, the border at 38). The five end in `mappe`, `say`, `playe`, `playe`, `VG`.
  Older than v0.4.2; the 5200's own two messages fit.
- **Proof:** read only (the whole way of a message, by the refuter: no other path shows more). Not run.
- **Mend:** shorten the five strings by a character (5 lines) and make the seven comments say 30.

### 1.7 A screen line that wraps past `$FFFF` shows 47 bytes of the firmware's own RAM

- **Where:** `FW/a5200/a52.c:108` (`load()`: `s + k - 0x1000` is right only inside `mem[]`).
- **What goes wrong:** for a line that begins in the BIOS (`$F800-$FFFF`) and runs past `$FFFF`, the rest is read from `bios - 0x800`: in the
  published build `0x2000208a`, other variables. No crash (readable RAM); the picture has those bytes.
- **Which input:** RealSports Football with the original BIOS in `/5200-ROM`: one field, 4.4 s after its start, 24 lines (the game's own list is
  garbage there; a 5200 shows stripes too). Not with the built-in BIOS.
- **Proof (run):** gcc's address sanitizer on the original core: this read in those 6 runs and nothing else in 852 (`scan/REPORT.md`, 13a).
- **Refuter:** stands; small.
- **Mend:** zeros for the wrapped part of a BIOS line, as atari800 has there: 1 line.

### 1.8 Latent: a CHBASE written in a field's last line keeps `$E0`

- **Where:** `FW/a5200/a52.c:346-347` (`a52_field`: the carried events are shifted, `S.chp` goes to the field's own entry).
- **What goes wrong:** a game's CHBASE write in line 261 (or after cycle 108 of line 260) is carried into the next field with its placeholder
  `$E0`, never patched, and emitted after the field's own CHBASE: text of that field would show the Atari's own characters.
- **Which input:** none seen to show it. 18 such writes in 17 million fields (Koffi 10, Miner 2049er 8), all a restart's clear with the display
  off: no text line in the field after.
- **Proof (run):** the scan's dump of the field after one (`A2 00 A9 E0 A0 E0 8D 09 D4 8E 1A D0 8C 09 D4`); the refuter's count over 2.16
  million fields: 0 wrong text lines.
- **Refuter:** the mechanism stands, no effect measured: latent.
- **Mend:** drop a carried CHBASE event in `a52_field()` before the shift: 1 line.

### 1.9 A shift by 32 or more in `latch()`: the PC build and the cart take different ways (no difference seen)

- **Where:** `FW/a5200/a52.c:153`: `g &= ~0u << (x - 160)` with x up to about 202: undefined in C.
- **What goes wrong:** the M0+ shifts by the whole count (the object gets no bits: atari800's result), x86 by the count mod 32 (the object is
  kept). So the PC's tests and the study's comparison ran other code than the cart there: 1,342 times in 8 games (Kaboom! 562).
- **Proof (run):** the undefined-behaviour sanitizer (`scan/REPORT.md`, 13b); the published ELF disassembled (`lsls r6,r7`); the refuter's build
  with the cart's result made explicit gives the same field hashes in all 96 runs of the 8 games, and no collision read differs.
- **Refuter:** stands as undefined behaviour; the cart is the one that is right.
- **Mend:** `if (x > 160) g = x > 191 ? 0 : g & ~0u << (x - 160);`: 1 line, the cart's code does the same as before.

## 2. Measured against the core's limits: no fault

All from the 71 games, 240,000 fields each (`scan/REPORT.md`).

| Limit | The most seen | |
|---|---|---|
| Events in a line (`NEV` 64, `add()` doesn't check) | 19 (Mountain King) | far |
| Pieces of a field's stream (48) | 32 (Mountain King), then 26, 18 | far; the least room left in a piece is 4 bytes, never under 0 |
| The display list's copy (the players begin at `$300`) | `$232` (Mario Bros.) | never reached |
| Jam opcodes, jumps into `$C000-$F7FF` | none | |
| The window's room | Castle Crisis: a set falls back to the OS's in 291 fields, a line is dropped in 286 | the one game that fills it |
| The once-a-field chores | RealSports Baseball: no inputs read for up to 20 fields in a row (7,144 fields of 240,000), no pot scan for up to 61 | below |
| One chip or two (16K) | right for all 40; the closest: Pitfall II (n = 1) | |

**The chores in RealSports Baseball** (`a52.c:293`): while the game talks it writes AUDC1/AUDC2 once a line near cycle 110; such a write is
put off to the next line, so no line of the blank is free of writes and the chores (inputs, POTGO) wait: up to a third of a second. The game
reads no controls then. `P` and `ESC` are that much late, or lost if tapped shorter; a pause sets in up to a second late. The refuter tried a
variant on the PC (chores in any line of the blank, up to the line's first write: 2 lines changed): every field then ends with all 14. A
design change, the user's to decide; its stream has not run on a 6502.

**Addresses atari800 has nothing at, the core the same:** Bounty Bob Strikes Back! writes `$D500` 107,646 times (ANTIC's mirror on a 5200, if
it has one there: values 0-4 in lines 238-259), Miner 2049er reads `$D601`, `$F40B`; four games clear `$D500-$D7FF` once. The games play on the
user's machines; what a real 5200 does there was not looked up.

## 3. What was never tested: now run in the lockstep

The whole cart: v0.4.2's UF2 in rp2040js behind the pin-level bus model, against the diag repository's cycle model of the Atari (read, not
changed), on hal9000. `lockstep-a/REPORT.md` (the 5200's cases, game 38 unless said) and `lockstep-b/REPORT.md` (16K) have every command,
the bus lines quoted and the pictures. A field is compared with its baseline's by every byte ANTIC read and every register write, with its cycle.

| Case | Machine | Result |
|---|---|---|
| RESET in a 5200 game | 800, 48K, OS rev B | **works**: black for 0.40 s, every register again in the first field after it, the game goes on (two of its fields pass unseen), then the baseline's fields to the cycle; twice in a run; the registers as the baseline's in 72 fields |
| | 800, 16K | **works**: 0.27 s |
| | XL (its reset line modelled for this review: the diag model has none) | **works**: gone 1.64 s (0.30 s the modelled hold, 1.34 s the XL's cold start), three times, one of them a RESET inside a RESET |
| | 800, 9 s into Congo Bongo | **fault 1.2** |
| | 800, inside the fill's 110 ms | **fault 1.4** |
| The cart's button in a 5200 game | 800, 48K | **works**: the menu by itself, its list 0.9 s after the press (an `STA` cut in its address writes to `$AAAA`, the `$AA` slide, `gone`, the sled, the cold start) |
| | XL | **works**: the menu by itself after 1.9 s |
| | 800, 16K | hangs, as the manual says of every cartridge there. New: the RESET key then does nothing unless pressed in the vertical blank: ANTIC's list was in the cartridge, reads the empty bus as instructions with the interrupt bit, and OS rev B serves that bit before the key's. The model's 6502 path on an empty bus is not a real one's |
| A 5200 `.CAR` named `.CAR`, `.BIN`, `.ROM` | 800, 48K | **works**: each starts with no list and no message; 78 of 78 fields the same as `GAME.A52`'s to the cycle |
| A cartridge in the right slot | 800 | **fault 1.3** |
| A PAL machine with a 5200 game | | **could not run**: the cycle model is NTSC only. With 312 lines forced into it (an experiment, not a result): it starts, the same picture bytes, 49.86 fields a second |
| A NES, Game Boy, 2600 and Master System game, a tune, the video | 800, 16K against 48K | **works**: each starts; every field before ESC is the same as on 48K in picture, bus cycles, sound and the inputs' writes (78 or 79 fields each; 125 with keys in the Game Boy game, 161 in a 1 MB one); 0 underruns; no access at all to `$4000-$9FFF` in a session; ESC brings the menu's list after 0.6 s; a second start works, of another file too. The video's picture is right: all 192 lines of all 136 fields carry their own number |
| RESET in a console's game, a tune, a video | 800, 16K and 48K | **works**, the same on both: 2 black frames, the Atari's own blue screen for 10 frames (0.17 s: the OS opens its screen before it starts the cartridge), then the game where it had stopped, one field lost at most. A video goes on where it was; the manual says it starts again (section 6) |
| The same sessions with the empty bus as random bytes | 800, 16K | **works**: every field the same |

In no field of a 5200 game was a byte of the cart's late or wrong, and core 0 was never late with a field (games 38 and 20).

**Where the model is not the machine:** the RESET key is one NMI at a line's start, no bounce; the XL's reset holds the bus at `$FFFF` for a
chosen 300 ms; the button is 100 ms without a Pico, RD4 and RD5 read low meanwhile, and the boot ROM's own time is missing (a real Pico is
away some ms longer); the empty bus reads the address's high byte and an undocumented opcode is a 2-byte NOP; the right slot is only RD4 held
high, no second cartridge. So "works" here means: worth trying on the machine, not: seen on it.

## 4. Tests that are missing

- **No suite in git runs core 1's loop for the 5200 or its player.** `tests/sim`, `tests/altirra`, `tests/video`, `tests/bench.py` have no 5200
  session; `tests/test_a52.c` is core 0's side with core 1 stood in for by a C function and uses of `a5player.h` only one constant. The whole-cart
  runs are in the git-ignored `.superpowers/a5200-build`; the design's step 3 promised `tests/sim` runs. A change to `emulate_a52` or
  `a5player.asm` is caught by nothing the bench runs.
- **None of 1.1 to 1.5 could be found by a test in git**: no test runs a stream on a 6502 across a field's end, none presses RESET in a 5200
  game. `proofs/p1.c` and `refute-a/ra1.c` are small enough to become `test_a52.c`'s next cases.
- **The gates' name list** (`L="..."` in `docs/superpowers/plans/2026-12-19-nes-grey-first-build.md`) names `vt_irq`, which is `vid_in_irq`
  now, and has no `emulate_a52`, `emulate_a52_ras`, `a52_core1`; v0.4.2's gate run patched it by hand (`sed`). 33 names; DEVELOPMENT.md says 34.
  `critical_path.py` is in no gate list at all (run by hand for v0.4.2: 37 and 77 cycles).
- **`tests/xl_identity.sh` cannot pass** since v0.3.14 (it keeps `feed_XEX_loader`, which differs by design) and is in no gate: see 5.

## 5. What can go

The full tables, each row with its evidence: `.superpowers/review042/cango-firmware.md` and `cango-6502-tools-tests.md`. Bytes are input
sections of the published build's map. Nothing below was built without the thing in question unless said.

### The firmware's C

| What | Where | Saves |
|---|---|---|
| NES sound of MMC5, VRC6, Sunsoft 5B, FDS: their switches are only ever 0 | `nes/infones/InfoNES_pAPU.cpp:1182-1800` | 4,240 B flash, 170 B RAM |
| `%f %e %g` in the SDK's printf: no format string has them | two SDK defines | 2,189 B |
| `bigcart_types` and six maps linked twice (`static const` in a header, two users) | `bigcart.h:87-195` | 2,153 B |
| `stdio_init_all()` and seven `printf` to a UART on the cartridge's A0/A1 (on USB only: nobody can read it) | `main.c:81,110,116`, `fatfs_disk.c:53,92`, `flash_fs.c:176,188` | 1,443 B |
| 21 one-register write functions of the NES's sound, picked through a table | `InfoNES_pAPU.cpp:32-116` | about 1,144 B (estimate) |
| The same sine table three times, static helpers once a file (trk) | `trk/lfo.c:28`, `hvl_core.c:2`, `med_extras.c:65` | 750 B |
| Small leftovers in the NES's and the trackers' cores (PAL tables, unused state) | the helper's rows | 632 B flash, 552 B RAM |
| `bigcart_type_t.bank_size`: only a test reads it | `bigcart.h:68` | 512 B (256 once the table is single) |
| `atr_tpl_ok`: a check at run time of the ROM built into the same image; `test_atr_tpl.c` makes it | `atari_cart.c:1764-1771` | 371 B |
| `ns_colbk`: 192 zeros the 6502 doesn't read | `session.h:91` | 192 B |
| `f_puts` linked for one string; `cas_read_record`'s clone; `menu_short_name`'s second body | `fatfs_disk.c:58`, `cas.c:64`, `menu_names.c:24` | 508 B |
| Seven empty TinyUSB callbacks | `main.c:103-132, 220-240` | 84 B |
| **The 5200's own:** `S.tlatch` (never anything but 1: `a52.c:190, 219`, `a52_open.c:71`), `S.pfok` (written, never read), `S.consol` (a constant 15), the exports `A5_SRC`, `A5_RAM_END`, `A5_HB`, `A5_QK`, `A5_GO` (the firmware uses the number 10) | | about 40 B, 8 lines |
| Written and never read: `scan_first`, `scan_chosen`, `open3`, `r_cmp`, `r_match`, `vpad_t.pot/dx/dy`, `atx.last_index`; switches nothing sets: `BANK3_AUTO`, `BANK3_DETECT_ONLY`, `SHOW_BUS_TIMING_IN_MENU` | `atari_cart.c`, `bank3.h`, `vpad.h`, `atx.h` | about 25 B RAM, 37 lines |
| Lines only: `flash_verdict.h` (144 lines, only its test includes it), `usb_descriptors.c`'s other MCUs (112), unused macros and externs | | about 370 lines |

**Sum, not counting the user's calls: about 14,000 B of flash, 870 B of RAM.**

**The user's call** (they run, they are hooks or measurements): USB serial `F` and `T`, the flash tests (6,785 B, 394 lines; documented and
in `usb_sim`); `?` (510 B); the XL/XE's bus scan, whose result nothing uses but the diagnostics row's map (1,060 B in the menu's RAM set);
KSS without a name (803 B, known). **On purpose** (a set of the games' slot may not call another): the cores that exist twice, 67,165 B.

**History in comments:** about 204 lines in 25 of 69 own files, about 118 saved if each kept its why: `atari_cart.c` 66 (45 saved),
`bigcart.h` 18, `bc800.S` 15, `nes_video.c` 14, `nes_video.h` 11, `remember.h` 10. The 20 worst are listed in `cango-firmware.md`.
**Comments that are wrong now:** 250 or 125 MHz given as the cartridges' clock in 11 places (`atari_cart.c:1574, 2886`, `bigcart.c:10-12`,
`bigcart.h:384`, `session.c:105`, `bus_timing.h:34` and others); `vpad.h:12` names `RAW_N`, which is gone; `atari_cart.c:158` is the
comment of the function below it; `a52.c:260` and `a5player.asm:59` on VDELAY (1.5); `a52.c:259` "252 cycles" (43 registers: 258).

### The 6502 sources, the tools, the tests

Assembled with MADS from copies: each removal by itself and all together; not run in an emulator.

| What | Where | Saves |
|---|---|---|
| `xxd.exe`, `convert.bat`: the way to `rom.h` before `mkrom.py` | `source/Atari Boot ROM/` | 71,359 B of files |
| Dead in the menu: `WFC_RESENDS` (counted, never read), `test_text`, a `jmp` to the next instruction, the loader's `'L', 1, 2` header, `.if 0` `WaitForSync2`, 39 unused equates | `A8PicoCart.asm:123, 2227, 2122, 2241, 2532` | 20 B of ROM, 65 lines |
| Instructions that do nothing new (`mva #0` with A already 0, `cmp #0` after `lda`, `jsr`+`rts`) | `A8PicoCart.asm:1560, 547, 575, 885, 631, 1123...` | 27 B of ROM |
| The error box set up three times; `output_text` three times | `A8PicoCart.asm:1127, 1169, 1651; 1687-1765` | 195 B of ROM, 37 lines |
| `aplayer`'s image against `gplayer`'s: 36 bytes differ | `cplayer.h` | 1,008 B flash |
| The three players' common part, 167 lines in each (start, loader, resync, machine detection, the way out); `a5player.asm:110-147` the same way out | `vplayer.asm`, `nplayer.asm`, `cplayer.asm` | 334 lines with one include |
| `tests/xl_identity.sh` and, in C, `boot_rom_atr_mode`/`atrMode` kept only for it | `atari_cart.c:276-280`, `cart_engines.h:18` | 65 lines, 4 B RAM, a branch |
| `tools/dis6502.py` ("throwaway"), `tests/sim/package.json` and its lock, exported labels nothing reads (26 `#define` lines) | | about 115 lines |
| Written twice in the tests: the music hosts (about 200 lines), the three `bigtest` programs (182), the node harness in three scripts (153), the label-file reader 11 times (30) | `tests/music`, `tests/bigtest`, `tests/altirra` | about 565 lines |
| History in comments: `nplayer.asm:1-136` (its header is a list of changes against `vplayer`, then `vplayer`'s header copied), `version.inc`, the tests | | about 56 lines |

The ROM has 295 + 1,130 bytes free today, so its bytes are not needed now. Undecided (documented by-hand scripts, simulator options no runner
passes): listed in `cango-6502-tools-tests.md`.

## 6. The documents

The full list with every place checked and found right, and the line ranges to cut: `.superpowers/review042/documents.md`. A second agent
tried to refute each statement below against the source: all stand (corrections taken over).

### Statements the code doesn't bear out, the worst first

| Where | It says | The code | Put right |
|---|---|---|---|
| `README.md:304-305` | Mr. Robot stands still after ESC, "the menu asks for RETURN first" (present tense) | patched since v0.4.1 (`atari_cart.c:1732`), no RETURN prompt; `README.md:46, 94` say cured | delete the bullet |
| `Troubleshooting.md:63` | "`Not a module` also for a packed one" | a packer the cart knows gets `Packed module: unpack it first` (`trk/trk.c:244`) | name the message |
| `Troubleshooting.md:52` | `A8V: bad header or record`: "a picture mode other than APAC" | an unknown mode gives `A8V: a newer version` (`video.c:19`) | move the cause to that row |
| `Music.md:61-62` | not played: "a `.PT3` for more than one chip" | two chips play (`ay/pt3.c:67-85`); three are refused | "for three chips" |
| `Troubleshooting.md:55, 56, 64, 65` | four messages in full | the screen shows 30 characters (1.6) | with the mend of 1.6 |
| `Music.md:7-8`, `The-Menu.md:83`, `Quick-Start.md:64` | at a tune's end the folder's next starts | a file's own next tune first (`music.c:292`) | one clause |
| `Introduction.md:110-122` | eleven pages | thirteen; Music is missing (`manual/README.md:18`) | add it |
| `Printer-Text-and-Videos.md:58`, `README.md:274` | v0.3 is "the release before" | v0.4.1 is | "v0.3 (2026-12-13)" |
| `Disks-and-Tapes.md:5-6` | disks "with any amount of RAM" | no menu under 16K (`README.md:313`, `Troubleshooting.md:15`) | "from 16K on" |
| `README.md:85-86, 352-355`, `Hardware.md:117-118` | a 400/800 "looks for a cartridge ~30-40 ms after power-on" | that is RD5's deadline (the RAM sizing); the cartridge check comes 135 / 265 / 329 ms after the 6502 starts, the menu is there at ~t103 (`atari_cart.c:1559-1575`) | say both |
| `README.md:249` | 536 runs | 534 (`README.md:261`, the suite) | 534 |
| `Quick-Start.md:59`, `The-Menu.md:203`, `Troubleshooting.md:8` against `README.md:513, 617`, `Cartridges.md:243`, `Atari-400-and-800.md:76` | after the cart's button: RESET twice / RESET once | not decided from the source | one of them |
| `TEST-LOG.md:24` | "Gates as v0.4.1.5's" | `engine_identity` ended with rc 1 (one DIFF, `emulate_atr400_ras`, looked at: the brief) | say so there |
| `2026-12-26-atari5200-design.md:51, 63` | 22 and 60 cycles; `.ov_a52` 37,008 bytes | 37 and 77 (`fw042/gates.txt`); 34,008 (the map) | the build's numbers |
| `Music.md:23` | RESET does "what it does in a console's game" | `Console-Games.md` says nothing of the Atari's RESET | a line there: the game goes on, after the Atari's own blue screen for a moment (section 3) |
| `Printer-Text-and-Videos.md:49, 116`, `README.md:283` | "RESET on the Atari starts the clip again" | it goes on where it was: nothing in `video_run` goes back to the clip's start, and the lockstep shows the round's fields 6, 7, 8 after the key, not 0, 1, 2 (`lockstep-b/REPORT.md`). The sentence is from a look at the 800XL (v0.3.7) with a clip that goes round, which can't show which it is | "goes on" |
| the release page as published | twelve 5200 games, 48K and XL "not on a real one yet" | `release2.md` has it right and waits for the push | the push (not this session's) |

Left out, not wrong: `.MMD`, `thx.`, `hvl.` in Music.md's list; an `.MP3` of 8 MB only on a drive with clusters of 2K or more (`music.c:129`);
seven messages the table lacks; three known faults of HANDOFF's list that neither README nor Troubleshooting has (SIC!'s register, `$D5xx` twice
in a row on an XL/XE, Lemmings on the 800); Wizard of Wor's swapped controller is not in the manual.

### The three biggest documents

| Document | Lines | Would go | How |
|---|---|---|---|
| `docs/400-800-PORT.md` | 3,916 | 2,278 (58 %) | 1,453 of history to `docs/history/`, 289 that TEST-LOG or history already has, 536 that repeat other documents (cart files by content, credits, the SIO trap, the menu's keys) |
| `tests/README.md` | 2,538 | 540 | "What changed, by version" (307 lines) to history; about 50 lines only it says must be written back first |
| `docs/TEST-LOG.md` | 806 (276 KB) | 664 (259 KB) | lines 143-806 word for word to one page `docs/history/TEST-LOG-to-2026-12-25.md`; v0.4.2, v0.4.1, v0.4, v0.3.36 stay |

What must stay because something links to it (anchors, the finding numbers 1-25, comments in the source that name a section in words), what
to repoint after each move, and 15 statements in `400-800-PORT.md` and 20 in `tests/README.md` that are no longer true: in `documents.md`.

## 7. How it was done, and what was not

- Read by this session: the whole diff `v0.4.1..v0.4.2` but the tool-made tables (`a52_tab.c` equals `mka52tab.py`'s output), `a52.c`,
  `cpu52.h`, `a52_open.c`, `a5player.asm`, `emulate_a52`, the session's and the menu's way of a file. 1.1, 1.2, 1.3 and 1.5 were found
  by that reading; the rest by the runs and the agents.
- Agents: two for what can go, one for the documents, one scan of the 71 games (17 million fields, the counters proven not to change a field),
  two for the lockstep (25 and 32 runs), six refuters.
- **Looked at, no fault:** the 6502 (`cpu52.h`, by reading: flags, decimal mode, the stack, JMP's page wrap, the cycle table); the stream's
  room in a piece; the hand-over of fields between the cores; the pause; the inputs and the keypad; the arena and the sets (`.a52_ram`,
  `.ov_a52`: 3,000 bytes of RAM left above it); `game_magic` and the cartridge table (no 5200 type in it); `BASICOff`'s RAMTOP; a write into the
  cartridge's area answered by the cart (the menu's loop does the same, upstream's).
- **Not done:** nothing on a real Atari. No 6502 test suite was run through `cpu52.h` (none is on this PC, and nothing was downloaded). The
  16K start was not reviewed again (it had its own review). `MEASURE_SETTLE_MS` 100 on an 800 with 48K is a question for the machine
  (HANDOFF's question 3). A PAL machine: the Atari model is NTSC only (section 3).
- **The `video` suite on the published v0.4.2 ran while this review did** (the last session's queued run, 13:41-13:47):
  `video: 0 unexpected result(s) in 117 runs` (`.superpowers/fw042/video.txt`). The push that waited for it was not made: this session was told
  not to push.
- Three refuters ran short jobs on debianai (33 s to 4 minutes, 4 to 8 of its 56 threads) without a line in `runs.log`, one of them while
  the diag run was open. The lockstep batches were logged, but for about two minutes at 12:07 two of them ran at once on hal9000 (an END written
  early; no result is from a run cut then). Left on hal9000: `~/review042a`, `~/review042b` (5 GB of traces) and their transfer folders; on
  debianai `~/review042main`, `~/review042ra`, `~/review042rb`, `~/review042scan` (sources and outputs, no games): to delete when the proofs
  are no longer needed.
