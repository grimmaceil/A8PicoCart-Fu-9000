# A8PicoNES: hand-off, 2026-12-21

**History, as it was written. Where things stand now: [../HANDOFF.md](../HANDOFF.md).**

**The plan in force (written later the same day, the user's order): `docs/superpowers/plans/2026-12-21-ram-then-nes-cartridges.md`.**
**Newest (2026-12-23):** the lock-up's record says the flash stopped answering
(all zeros) with a session at 125 MHz. v0.0.26 (md5 `ab194800`, on the cart)
keeps it at 62.5: 15.8 minutes of SMB3 on the user's 800, 0 underruns, no
lock-up (TEST-LOG's top row).

**Before it (2026-12-22, evening):** Super Mario Bros 3 locks up core 0 on the 800
(v0.0.24, three times; a HardFault's shape, cause not known). v0.0.25 (md5
`5cfe975c`, on the cart) records the fault in `/VIDTRACE.TXT` and mends the sound's balance:
TEST-LOG's top row. Next: the user plays SMB3 to a lock-up, presses the cart's
button, plugs the cart in; read the `FAULT` lines against v0.0.25's ELF
(`.superpowers/keep-2026-12-21/builds/`).

**Before it (2026-12-22):** v0.0.24 (md5 `9021648f`, MMC3, review clean) is
on the NES cart with Super Mario Bros 3 (PRG 1), not played yet. The user, on
the 800: SMB3 two minutes or more ended with ESC (0 underruns, the status bar
steady, how the music sounds), then one earlier game. If the music is harsh:
SMB3's DPCM level sits under the other voices and 36-46% of its samples are
capped; the remedy the review found is a one-pole DC blocker before
`nes_level` (a running mean, `NES_RAW_FULL` unchanged: the other games keep
their loudness).

**Newest (2026-12-22, it outranks the paragraph below):** the ESC run on
v0.0.17 passed (the 800, Galaga: 0 underruns, misses a drawn frame 21,969 ->
1,630, mean busy 13,179 -> 10,678 us, ESC back to the menu). **v0.0.23 (md5
`082fd60b`) is on the NES cart; Super Mario
Bros / Duck Hunt ran 6 min on the 800 with 0 underruns (mean 8,943 us).**
The user: all three played fine (a one-button joystick: B is SHIFT). Done:
Contra,
Super Mario Bros / Duck Hunt and Tetris two minutes each, each ended with ESC
(`/NESTIME.TXT` holds only the last session: read it after each, or note the
last game), 0 underruns; a plain stick, P, ESC; a Joy2B+ if there is one
(`PRINT PADDLE(0),PADDLE(1)`, each button up and held). Open for the user:
keep two 6502 players (E5's study says yes); the licence; the fault-release
fix for the cart project (v0.3.19 has the gap). **D5 (MMC3, Super Mario Bros
3) is done in software: v0.0.24, md5 `9021648f`, not flashed yet**
(TEST-LOG's top row: what to check).

**Where it stands (2026-12-22):** stages A, B, P, C1, D1-D4, E3, E4 and
Tasks R and F2 are done in software, each reviewed and simulated (the plan marks each task with its
commits). On hardware: v0.0.6 (A1-A3) and v0.0.14 (B2-B4, P1, P2: NES lines
one to one, 224 NTSC / 239 PAL) checked on the 800 and the 800XL; v0.0.16 (D1,
D2: the program and graphics read in place from flash) passed the D2 gate on
the 800 (Galaga, the scene: 0 underruns, 21,969 flash-cache misses a drawn
frame); v0.0.17 (C1: the picture, sound and line code in RAM) is on the cart,
waiting for a Galaga run ended with ESC (the logs of its first runs show no ESC
press; the simulator's ESC path is the same as v0.0.16's). Ready and not yet
flashed: **v0.0.23** (md5 `082fd60b`): mappers 2, 3, 7, 66 and 1 (Contra, Super
Mario Bros / Duck Hunt, Tetris), the raw inputs and virtual pad (E3), the
stick every line with the trak-ball and driving controller (E4), and the
whole-branch review's fixes (Task R: a fault releases D0-D7 on either core). Free RAM 53,384 (v0.0.23; v0.0.3: 9,056). Next: the ESC run on
v0.0.17; the owner's Joy2B+ read in BASIC (TEST-LOG, v0.0.21); then v0.0.23
on the cart with the checks of TEST-LOG's v0.0.18-v0.0.23 rows. Docs, credits
and the licence question: Task F2, done 2026-12-22 ([the licence
question](#the-licence-question-for-the-owner) waits for the owner). Left in
the plan: E5 (one player, decision 3), D5 (MMC3, on the owner's word), A5's
NES statics, F1 (only when a feature needs the RAM), F2's one `fil_read`
(code). The task ledger with every report:
`.superpowers/sdd/2026-12-21-ram-then-nes-cartridges/`. The cart's last
hand-off: [SESSION-2026-12-21.md](SESSION-2026-12-21.md).

Start here. The fork is the A8PicoCart firmware (merged with the cart's
v0.3.19, `cart/video-pal` 2325b93) plus NES games played through the Atari.
Design and plan: `docs/superpowers/specs/2026-12-19-nes-grey-first-build-design.md`,
`docs/superpowers/plans/2026-12-19-nes-grey-first-build.md`. The task-by-task
record with every ruling is the progress ledger in the git-ignored
`.superpowers/sdd/2026-12-19-nes-grey-first-build/progress.md` (with each
task's brief and report beside it).

## Where it stands

**Corrected 2026-12-22** (this section is 2026-12-21's): v0.0.17 is on the
cart (TEST-LOG); the games are mappers 0, 1, 2, 3, 7 and 66 up to
1,048,592 bytes (plan D1, D3, D4); the picture one to one since v0.0.14
(P2); the controls as below plus the setting keys and the Joy2B+'s button 2
(E3, E4: the README's "NES games").

- **v0.0.3 is on the user's NES cart** (UF2 md5 2a28cf3b8349ad0443cae2697f101d64,
  commit 905fbad; flashed over USB serial, `B` on the cart's port). The user
  on the real machine: "Looks good."
- It plays mapper-0 `.NES` files of 24,592 or 40,976 bytes from the menu:
  HIP grey (GTIA 9 and 10 on alternate fields, the sixth line blended into the
  fifth), about 30 pictures a second, POKEY sound a level a scan line, two
  pads. A = trigger; B = SHIFT (player 1), START (player 2); NES Select =
  SELECT; NES Start = OPTION; P pauses; ESC back to the menu.
- Measured on the user's 800XL with v0.0.1 (one field, no blend): mean
  13,692 us a NES frame (skipped frames 6-8 ms, drawn 18-23 ms), 0 underruns
  in 1,788 fields. v0.0.3's own `/NESTIME.TXT` and `/VIDTRACE.TXT` have not
  been read yet: ask for them (the trace must show 9 entries a field with the
  six input writes; that is the hardware proof of the input path).

## How it is built (what a new session must know)

**Corrected 2026-12-22** (2026-12-21's text below): the picture, sound and
line code runs from RAM in a session (C1); the program is read through
`nes_prg[72]` (D1) and the graphics in place through `nes_chr[24]`, no copy
(D2); the inputs are ten raw registers at `$D5E0-$D5E9` one a blank line
(E3) and the sticks every line, which `vt_irq` keeps out of the trace's
ring (E4); `nes_open` still refuses a build without the logs
(`nes_session.c:89-90`); a fault on either core releases D0-D7 (Task R).

- Core 1 runs the cart's `emulate_video`, **not edited**. Core 0 runs the
  InfoNES core (`FW/nes/`, mapper 0, code from flash at 125 MHz for the
  session) with the session loop in `FW/nes_session.h` and the hooks in
  `FW/atari_cart.c` (`nes_open`, `nes_run`).
- The program ROM is read in place: `nes_prg[65]`, a word per 512-byte file
  sector (`FW/nes_video.c`, `nes_map`); the 8K of graphics is copied to RAM.
- The inputs: the 6502 player `nplayer.asm` writes six raw registers to
  `$D5F8-$D5FD` a field; core 1's existing trace path (`VT` -> inter-core
  FIFO -> `vt_irq`'s ring) carries them; `ns_frame` reads the newest. So NES
  input needs `A8_LOG=1`. A store in core 1's write chain was tried and
  rejected: it moved the read paths (57 -> 59/61 cycles on the 400/800 loop).
- A fault on core 1 releases D0-D7 first (`hardfault_report`, all in RAM):
  the one pin behaviour that differs from the cart's.

## The rules that held all session

**Corrected 2026-12-22:** since Task MOVE `emulate_atr400` is byte for byte
v0.3.19's: the identity check against v0.3.19 has no DIFF but what a task
names (`vt_irq` from E4, decision 5).

- Pins first (the user: not short the Atari, nor the Pico). Before any
  hardware build: `tests/engine_identity.py` against the cart commit's own
  build (`~/nes-ref19-build` in WSL; the 34 names in the plan's Global
  Constraints: 33 `same`, `emulate_atr400` differs in three stack slots'
  order, accepted by the user), the firmware simulation with every pin
  watched (`tests/sim/video_run.sh` with `NES_ROM`, `NES_ROM2`: every pin
  line `{13-20, 26, 27}`), and the bench (`tests/bench.py sim`, through the
  shared `runs.log`).
- The cart's repo is never written. `cart` is fetch-only; updates come by
  `git merge cart/video-pal`. `origin` is the user's private GitHub repo.
  The user may later merge this fork back into the cart project themselves.
- The firmware's names stay the A8PicoCart's. Test builds are `v0.0.x`.
- WSL from this PC: a script file run as `wsl -d Ubuntu -- bash -l
  /mnt/c/.../script.sh` from PowerShell. MADS: the diag repo's
  `tools/bin/mads.exe`, from Git Bash.

## Open

**Corrected 2026-12-22:** Task 7's minors: the first plan's done note (F2);
Task 8 and the credits: done (F2); the whole-branch review: Task R; "XEX on
the 800" was not a fault (SESSION-2026-12-21.md); RAM step 4 is built (A1,
the NES row in it); the disk mode's slot order is gone (MOVE). Still open:
vsim's ESC held one field (a test change; the press-age check covers it
in part), the trace's core 0 stamp stands still in a pause
(`nes_session.c:68-69`, a code change), no fade-in on resume, PAL on no
real machine, the licence question.

- Task 7's four review minors (ESC held one field in vsim; the trace's core 0
  stamp per field, it stands still in a pause; two stale `player=nes`
  mentions; one long comment line).
- Task 8: README/DEVELOPMENT/TEST-LOG for the NES, credits (InfoNES,
  pico-infonesPlus) and the GPL texts; the licence question before anything
  is published. Then the whole-branch review.
- No fade-in on resume from a pause. PAL untested. The cart's own open item
  "XEX on the 800" came in with v0.3.19. The cart's planned RAM step 4
  (an 88,216-byte arena) is smaller than a NES session's 97,080 bytes.
- Disk mode on the 800XL with v0.0.3 (the `emulate_atr400` slot order).

## Next: a flash-based NES cartridge engine (the user, 2026-12-21)

**Corrected 2026-12-22:** designed (`2026-12-21-nes-mapper-engine-design.md`),
approved by the owner and built (D1-D4: mappers 0, 1, 2, 3, 7, 66).

"A flash based cart engine like the atari cart engine": NES games with
bank switching, read in place from flash, as the cart's `bc800.S` /
`bigcart.h` serves Atari cartridges through views of 512-byte pieces. The
user put Super Mario Bros - Duck Hunt (81,936 bytes), Contra (131,088) and
Tetris (49,168) on the cart: none is mapper 0. Not designed yet: brainstorm
first. Starting facts: the emulator reads program ROM in one place
(`K6502_rw.h`, through `nes_prg`) plus the sprite-DMA copy, so a bank switch
can be a rewrite of table entries; graphics are read through `PPUBANK[]`
1K pointers (CHR in flash would be read at 125 MHz in the picture's inner
loop, and CHR-RAM games need 8K of RAM); upstream's mapper files are in
pico-infonesPlus (`infones/mapper/`), each needs its own state; the speed
margin on the 800XL was about 18% with mapper 0.

Kept outside git, in `.superpowers/`: `keep-2026-12-21/` (the v0.0.1 and
v0.0.3 UF2s, the ELF and map, the HIP pictures, scripts),
`hw-2026-12-21/` (the 800XL's files), `cart-backup-2026-12-21/` (the cart's
drive before the first flash).

## The input side, as the owner described it on 2026-12-21 (not designed yet)

- **The Atari always passes the raw inputs; the Pico decides.** Two ports
  only, the same reads on a 400/800 and an XL/XE: PORTA, TRIG0, TRIG1,
  CONSOL, SKSTAT, KBCODE (the key with its SHIFT and CONTROL bits), POT0-3.
  One read and write a blank line, not a burst; slow things polled less
  often (the pots one POKEY scan a field).
- **A virtual pad on the Pico** that every core reads (NES now; Game Boy and
  Sega Master System later; the 2600's own emulator is "coming"): the
  Atari's scan never changes per core.
- **Joy2B+** for the NES/GB/SMS cores: buttons 2 and 3 on the port's two pot
  lines. A pot value of **228 is open** (nothing there, or the button up); a
  pressed button reads low. Paddles are no conflict: they are read as
  paddles only by the 2600 core.
- **Encoders** (driving controllers, trackballs) on the stick lines: the
  stick byte every scan line where the mode has the cycles; decoded on the
  Pico **with a speed adjustment**.
- **A Commodore 1351 mouse and other devices** could be supported the same
  way (not looked into: the 1351's proportional mode is made for the SID's
  pot timing). The owner: the 1351 has a joystick mode, entered by holding
  its right button at power-up, "that may work": its movement then comes as
  pulses on the stick lines, which the per-line stick samples and the
  speed adjustment would take like an encoder's. To be tried.
- **The Atari 8-bit mouse and trackball encoder standard is to be covered**
  (the owner): the trak-ball's own mode on the stick lines (the references
  must settle its exact convention), decoded on the Pico from the per-line
  stick samples, with the speed adjustment. **Not the ST or Amiga mouse
  yet** (the owner).
- **Light guns: out of scope, a note only.** The owner's idea: a rolling
  byte with the frame count in the input stream, so the frame a NES game
  flashes its target on can be matched with what the gun saw (the picture
  reaches the screen some fields after the emulator drew it).
- A 2600 source would use a 4-colour-a-line mode (its colour registers and
  line geometry match the computer's); Pico 2600 emulators exist. It should
  not drive the order of work.

**Corrected 2026-12-22:** the cycle notes are written and their options
built (B2-B4, P1, C1); the mapper design approved and built (D1-D4); the
raw inputs, the virtual pad, Joy2B+ and the encoders built (E3, E4), one
player (E5) not yet.

Also from that conversation: a modular single stream engine (video modes and
sound as data, one 6502 player, shared code where it costs no cycles), and a
cycle budget of both cores and the 6502 (`docs/superpowers/specs/2026-12-21-nes-cycle-budget-notes.md`,
when written). The mapper engine's design is drafted
(`2026-12-21-nes-mapper-engine-design.md`), not yet approved; the proposed
gate is 0 underruns in two minutes of play. On v0.0.3 the owner reported:
"pacman played fine".

## Scaling by core (the owner, 2026-12-21)

- **NES (256 x 240) and Sega Master System (256 x 192) need scaling**; the
  SMS only across (its 192 lines are the Atari's 192).
- **Game Boy (160 x 144) and the 2600 are 1 to 1 in pixels.** The 2600's
  pixel is the computer's colour clock, so its shape is exact. The Game
  Boy's pixels are square and the Atari's 160-wide pixels are not: "GB
  aspect a little off" (accepted by the owner). Its four shades are one
  4-colour mode with no per-line writes.
So the stream engine's scaler is a per-core part: none, across only, or
across and down (the NES's 3-to-2 and the blended sixth line).

## The licence question (for the owner)

Nothing is published until you decide: the repository is private, no
release, no UF2 given out. The facts, each with its source (the texts;
the FSF's GPL FAQ, https://www.gnu.org/licenses/gpl-faq.html, by its
anchors below; GitHub's "Licensing a repository", docs.github.com; read
2026-12-22), in full:
`.superpowers/sdd/2026-12-21-ram-then-nes-cartridges/F2-facts.md`
(git-ignored).

**What the firmware holds, and on what terms:**
- InfoNES v0.93J's files (Jay Kumogata): **GPL version 2 only** (its
  `readme.html` says "GPL2", no "or later"; GPL v2 §9). His later
  repository (v0.97J) has an Apache-2.0 `LICENSE`; nothing says whether
  that covers the v0.93J files.
- pico-infones' and pico-infonesPlus's changes to them (Shuichi Takano;
  Frank Hoedemakers / PicoPlus-devel), `zapper.h`: **GPL version 3**.
- The A8PicoCart's code, menu ROM and `keytable.bin` (Robin Edwards) and
  the XEX loader (Jonathan Halliday): **no licence** (upstream's tree has
  no licence file; GitHub's "Licensing a repository": without one, no one
  may reproduce, distribute or make derivative works).
- Permissive: the Pico SDK (BSD-3-Clause), TinyUSB (MIT), FatFs
  (BSD-style), the toolchain's libgcc (GPL with the runtime exception) and
  newlib (each part's notice). This fork's own code: yours, no notice yet.

**What the texts require:**
- Building it, running it on your cart, keeping it private: nothing (v2
  §0; v3 §2: only giving copies to others has conditions).
- Giving the firmware to anyone (a UF2 posted, a cart given or sold): the
  linked firmware is one program, under the GPL as a whole (v2 §2(b), v3
  §5(c); FAQ `#GPLStaticVsDynamic`). Then: the complete source with it or
  a written offer (v2 §3, v3 §6), the licence text and notices with every
  copy, changed files marked with their dates (`UPSTREAM.md` does that),
  and for a cart given with the firmware v3's Installation Information
  (§6); also the permissive parts' notices (BSD-3 clause 2 in the
  documentation, MIT's, newlib's).
- InfoNES's only notice is upstream's `infones/doc/readme.html`:
  "Copyright (c) 1999-2004 Jay's Factory", the GPL2 grant and a
  no-warranty line. The source files carry none, and it is not in this
  repository (`UPSTREAM.md`: not copied), so a copy given out needs it
  beside `doc/GPL2` (v2 §1: the notices kept intact), with `GPL2J` (the
  Japanese text, for reference) if wanted.
- Two things stop that today: GPL v2-only and GPL v3 cannot be combined
  (FAQ `#v2v3Compatibility`), and code with no licence can be put under
  the GPL only by its authors. Where the conditions cannot all be met,
  there is no distribution at all (v2 §7, v3 §12).

**Your choices:**
1. **Keep it private**, as now: nothing to do.
2. **Ask Robin Edwards** (and Jonathan Halliday for the loader) for a
   licence: a GPL-compatible grant lets the firmware go out under the GPL.
   The public Fu 9000 has the same upstream question, without GPL code.
3. **Publish under the GPL:** your own code you can license; upstream's
   needs choice 2; the version needs an answer first: InfoNES v0.93J under
   v3 (Jay Kumogata: his Apache-2.0, or "v2 or later") or the v3 changes
   under v2 (Shuichi Takano, Frank Hoedemakers).
4. **Keep the NES apart:** the cart's firmware without the NES core holds
   no GPL code (the Fu 9000's); the NES code could be published alone, as
   source, under the GPL, but the version question of choice 3 applies
   here too: the InfoNES files with the Pico ports' v3 changes are
   themselves v2-only plus v3 code. Separate programs on one medium are an
   aggregate (FAQ `#MereAggregation`); one firmware linking both is one
   program.
