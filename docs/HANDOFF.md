# Hand-off: where A8PicoCart Fu 9000 stands

**Start a session here.** One page, kept current: what was true once goes to
[history/](history/README.md). Last updated 2026-12-26.

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch **`fu9000`**. **Pushed 2026-12-25** as `main`, tag and release `v0.4`, on the user's word |
| The release | **v0.4**, firmware commit `5374042`, UF2 `firmware/a8_pico_cart-v0.4-e487c1ae.uf2` (md5 `e487c1aeabc74adcbe46ba6d0c9e648a`): v0.3.36 under its release name |
| The next one, ready | **v0.4.1**, firmware commit `2977881`, UF2 `firmware/a8_pico_cart-v0.4.1-9227d75b.uf2` (md5 `9227d75bce864ccfbbd56f78a639d500`), the very build on the user's cart; the user, 2026-12-26: "Everything seems to work fine" (which machine: not said). Its papers are committed here; **the push waits for the user's word** |
| Tested, v0.4 | **Passed by the user on the 800 and the 800XL (2026-12-25)**: Mr. Robot, a cartridge, a console's game, a video, a tape in two parts, paddles swapped by `S`. The suites: [TEST-LOG.md](TEST-LOG.md). Bank 3's RAM too (the user, 2026-12-25: "works fine in v0.4"): settled |
| Next | [The next release](#the-next-release); [what the push left](#the-push) |

## The push

Done 2026-12-25: `main`, the tag `v0.4`, and the release with the UF2, `LICENSE` and `NOTICE` (its section 8 lists every licence text and
where it is). `gh` here defaults to Robin's repository: always `-R grimmaceil/A8PicoCart-Fu-9000`. The next push needs the user's word again. Left:

1. InfoNES v0.93J is GPL-2 only, its Pico ports GPL-3 ([the facts](history/SESSION-2026-12-21-NES.md#the-licence-question-for-the-owner)); one
   question to its author would settle it; not asked. And files of the original's without a known licence are linked with the GPL's cores.
   Both are said in [NOTICE](../NOTICE), section 8.
2. The sample video is a clip of others', without a licence: the user knows and published it.

The manual's menu pictures come from the real menu program in Altirra: `.superpowers/tools-2026-12-24/shots/` (`shots.py`, then `conv.py`); the music player's from `tools/mkmusicshot.py`. A release's new version goes into them with `tools/mkmenupics.py`.

## The next release

The user, 2026-12-25, on v0.4: "It had me press return on Mr. Robot atr. There is also logging and other stuff. It works so let's just
remember to remove it in the next release."

1. **The logs out.** What they are: [400-800-PORT.md](400-800-PORT.md#logs). **`A8_LOG=0` alone won't do:** it refuses every console's game
   (`game_open`, `session.c`), because the pads' record ($D5E0-$D5E9) reaches core 0 through the trace (core 1's pushes, `vt_irq`). So first
   the inputs get a way of their own, then the trace and the files go: `/TIMING.TXT`, `/VIDTRACE.TXT`, `/TAPE.TXT`, `/NESTIME.TXT`,
   `/GBTIME.TXT`, `/A26TIME.TXT`, `/SMSTIME.TXT`. It touches core 1's timed loops: the gates and a review. `?` in the menu stays. The manual's
   "The log files", "Reporting a problem" and `Games need a build with logs` go with them.
2. **`Press RETURN` before a disk out** (`launch_atr`, `A8PicoCart.asm`). It is there since v0.3.35 because POKEY keeps an `ESC` and Mr. Robot takes it
   for its pause ([finding 25](400-800-PORT.md#hardware-findings)). KBCODE can't be written, so **it needs another cure first**: taken out alone, the missing player is back.
3. The help line's `Cartridge: 214.3 MHz, flash 107.1 MHz` before a cartridge starts: a developer's line too ("other stuff").
4. **Game saves** for the NES, the Game Boy and the Master System (the user, 2026-12-24: "for all the consoles except 2600"): `NAME.SAV` beside
   the game, read at the start, written at `ESC` once core 1 is stopped.
5. **A music player with visuals, v0.4.1** (the user, 2026-12-25): SID and MOD files, on the video's path (a level a scan line, 60 levels), pictures that move to
   the music ("chroma", flying toasters, an equalizer, "surprise me"), palettes that change, in the Atari's own modes; from well-known open source.
   Approved the same day, with "all the formats including Amiga and Atari formats. Popular 8 an 16 bit era". The logs come out first (a C64's 64K needs the
   trace's room); game saves then go to v0.4.2. State: a study measures the formats, the display and the inputs: `.superpowers/sdd/2026-12-25-music/`
   (`BRIEF.md`, `research-*.md`, `check-*.md`); then the spec, the plan, the build.
   The computers' formats come first; a console's only if the firmware doesn't grow much (the user, 2026-12-25: "I don't think of the console as much as
   PCs but if we aren't growing the size too much then ok"). Atari ST: **no 68000 on the cart**, a C player
   that emulates the sound chip only (the user: "find a c player and port it directly to the pico! only emulate the sound chip. You can test emulate
   something better on the pc to verify proper playback"): YM files as they are, SNDH converted on the PC (`research-sndh.md`). Six pictures and seven palettes are drawn (`tmp/visuals/`; the user has seen all but the
   surprise: don't tell); to redo: the toasters silver, their wings smaller.
6. Small ones from the reviews, each checked against the code first: Bruce Lee's ATX (CHKSUM one too low after the trap); a console game's start runs the
   cartridge's flash check for nothing, 1.3 s a MB; Klax's line; Master System 78BBB2EC; RESET inside an XEX (2 bytes); on the Game Boy and the 2600
   only the last key of a pause counts.

**The music player, where it stands (2026-12-25):** design [spec](superpowers/specs/2026-12-25-music-player-design.md), plan 1 of 4 [here](superpowers/plans/2026-12-25-music-1-player-and-trackers.md) (logs out,
player, pictures, MOD/MED/S3M/XM/IT/AHX). Done and committed: items 1 to 3 of the list above (v0.4.1's base: logs, prompt and clock line out; gates passed, not flashed), the third player `mplayer`, `music.h`, the session (`music.c`), the pictures (`vis.c`), the trackers (`trk/`): plan 1 but for the release build.
Plan 2 (`mos/`: SID, SAP, NSF, 16 Atari trackers' formats) is on the user's cart ("really cool. seems to work fine"). In since, on the branch only: GBS (`gbs/`), VGZ/VGM of the Atari ST, YM, VTX,
PT3, AY (`vgm/`, `ay/`; KSS built in but without a name: no real file). SPC (`spc/`), MP3 (`mp3/`), the Mega Drive's YM2612 and the SN76489 for VGM/VGZ (`vgm/fm.c`). All formats of the plan are in, tested and on the cart; the user, 2026-12-26: "Everything seems to work fine": settled, no retest. The release papers are done; next: the push.
Heavy runs on the bench machines, not on this PC (the user, 2026-12-25).

**On the user's cart since 2026-12-26, morning, by their word ("flash and copy over test files"):** v0.4.1 of commit 2977881 (md5 9227d75b, `.superpowers/v0.4.1-2977881.uf2`): every format. `\MUSIC` has 126 files (two of them can't play: `Synth-a-sysmic.med` and `march of wonders.med` are MED 4, which the player refuses),
41 of them the new formats' (`.superpowers/cart-music-new/`; no MP3); `CARTS\TYPES` (21 test cartridges, in the backup below) went off for them. The user, the same day: "Everything seems to work fine". Before it:
from 01:10 v0.4.1 of commit 93220e3 (md5 c4e33068): trackers, SID, SAP, NSF. `\MUSIC` has 85 files (all kinds that build plays), `\1 TEST\5200` the four stills; `BIGTEST` went off for it. The whole
cart before that: `.superpowers/cart-backup/2026-12-26/`. **SPC and MP3 are in since too**: SPC checked on seven real tunes the user let be downloaded (2026-12-26; `.superpowers/sdd/2026-12-25-music/tmp/spc/`), MP3 by [plan 5](superpowers/plans/2026-12-26-music-5-mp3.md) ("Add native pico arm mp3 support").

**After it: Atari 5200 games, passthru** (the user, 2026-12-25: "the same as the a8 but they remapped the memory"; "emulate it passthru and use more screen modes, sound
maybe do more directly on the machine"). The study is done (`.superpowers/sdd/2026-12-25-a5200/`: `research-*.md`, `check-bus.md`, `check-judge.md`): **the Pico runs the game's 6502; the Atari's
own 6502 does each GTIA, ANTIC and POKEY write at the game's cycle from a stream at $BE00, and ANTIC fetches from a window at $8000.** In PC models all 71 of the user's games run, 68 or 69 with
99% of the fields right or more (Montezuma's Revenge 76-81%); at most 5.9 ms of core 0 (Bounty Bob 13.9); PAL and XL too. The other way, patched games on the Atari's own 6502, needs a list a game and fails for 8.
Nothing of it ran on a real machine and no firmware is written.

1. **First, stills on the real machines, no flash:** `.superpowers/sdd/2026-12-25-a5200/stills/`, four ordinary `.car` files with their pictures. Colours or players at another place in a line, or jumping, end the idea.
2. Then the design; what the checks found belongs in it: core 1 puts `pg[30]`, `pg[31]` back at `$BFF6` (a late field jams the 6502 otherwise); the RAM under the window filled with `$AA` before the start (the button; on 32K the
   button jams it as with any cartridge, so 48K isn't demanded); RESET and the start send every register again; `STA POTGO` a field; the inputs also between a game's writes (RealSports Baseball); -Os only,
   2,048 bytes to spare; the way back to the menu through a loop in RAM; the field from line 248; Bounty Bob's bank copy faster.

## Settled: read before any talk of clocks

- **The clock, decided 2026-12-24, not to be reopened:** a cartridge runs with the core at 214.3 MHz and the flash at 107.1 (rated 108), everything else at
  250 / 62.5. Too slow means fewer cycles, never a faster clock. 125 MHz for the flash is overclocking: both carts lose reads there under a hard load.
- **The crashes on the 800 are cured** since v0.3.32. BIGRAND108, which crashed every build before within minutes: about an hour, $1D5 passes, on the 800
  (v0.3.32); over $50 on the 800 and $A0 on the 800XL (v0.3.36), no errors. [The hunt](history/CRASHES-2026-12-24.md).
- **A simulation can't show a power fault**: it knows timing, not voltage or noise. Only the machines are evidence.
- **Not done, waits for the user:** one clock for the whole cart ([design](superpowers/specs/2026-12-24-one-clock-design.md), branch `oneclock`); the low-voltage
  test ([design](superpowers/specs/2026-12-24-power-design.md)): the core at 1.10 V in an Atari for an hour. It may need a replug: say so first.

## Questions for the user

Saved up while they are away; ask them together when they are at the PC.

1. The purple board's 3.3 V regulator: the marking on the small 5-legged part near the USB socket (a photo will do).
2. One clock for the whole cart: is [the design](superpowers/specs/2026-12-24-one-clock-design.md) right?
3. The 5200 stills on the 800 and the 800XL (the item above): copy the four `.car` files to the cart, start each, compare with its picture: the same, and steady for a minute?

**Sessions start in `source\A8PicoCart-NES`:** the user's remote can't change folders. That folder's `CLAUDE.md` points here; every command begins with
a `cd` to this folder.

## Scope

One cartridge (a purple Pico clone, RP2040, 16 MB flash) for every Atari 8-bit computer, 400 to XE.
**Running on a 400/800 was just the beginning**; every feature is for the XL/XE as much:

- **The Atari's own:** cartridge images of 64 CAR types, 2K to 4 MB; disks (ATR,
  XFD, ATX; ten in a list, D1: to D4:); XEX to 4 MB; tapes in two parts; the printer
  to files; a text reader; videos; Remember; 48K for a 32K 400/800.
- **Other consoles' games** come second (the user, 2026-12-25: "the atari computers is more important than the emulators"), by an emulator on the Pico and a small player on the
  6502: NES (from v0.3.22), classic Game Boy and Atari 2600 (v0.3.23), Master System (v0.3.29). Read
  in place from flash; 0 underruns is the bar.
- **Out** (the user): Game Boy Advance; colour for Game Boy Color games. If
  Color-only games ever come (they are refused now), it is in 16 greys, and only when
  the user asks. Light guns, mice of the ST and Amiga. No games in the repository.

## Open

**Faults known** (first check what a game needs, RAM, OS, BASIC, NTSC or PAL, against the machine it failed on)

- **Ali Baba is shelved** (the user, 2026-12-25: "never worked on the cart, shelve it"): no work on it. Bruce Lee's ATX: a duplicate sector. Lemmings stops
  part way on the 800 ([atr-survey.md](atr-survey.md)).
- SIC!'s register can't be read back at `$D5xx`. XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70).
- NES: one wrong line in Klax; no 5B sound; the noise channel's note length is twice the documented one (InfoNES's own; heard by nobody yet).
- Master System: two games stay black, 2D48C1D3 and 78BBB2EC ([what is left out](superpowers/specs/2026-12-23-sms-design.md#9-not-supported)).
- **The bench:** on hal9000 Altirra hangs at its start now and then ("0 commands", a wall-clock timeout, other cases each time): void, not a failure. On this PC all
  210 cases run. Cause not known.

**Seen once, not again, or not tried since**

- `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).
- RESET on the computer in a big cartridge crashed on v0.2.6; CAR 53, 59, 69, 70 on a real machine.
- The Joy2B+'s button 2 polarity: not read on a real pad.

**Later, in the user's order when it comes up**

- Videos: one file kind prepared for NTSC and PAL; the picture rate on a PAL machine.
- More CAR types, an engine change each: AST (47), DCart (112), Blizzard 32K (60), the scrambled Atrax (48, 49, 68).
- A real SIO disk on the two spare pins (GPIO 28, 29): waits for the user to say where COMMAND goes.
- NES: MMC5 (8 of the user's games) and the other boards refused.
- The documents shorter: `400-800-PORT.md`, `TEST-LOG.md` and `tests/README.md` are the biggest. After every step
  `python .superpowers/tools-2026-12-24/docs26/lnk.py .` and `python tests/check_private.py`; `engine_identity`'s list of names is the line `L="…"` in
  `superpowers/plans/2026-12-19-nes-grey-first-build.md`: move it to the script first.

**Waiting on others:** Robin Edwards' answer to [the drive's bug](https://github.com/robinhedwards/A8PicoCart/issues/26), reported 2026-12-13.

**Never tried on hardware:** a PAL, mixed or SECAM machine; an XE since v0.2.2; anything after v0.3 on a 400 (a user with a 48K one offered to test:
[issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1)); the Joy2B+'s second button, trak-ball and driving controller; the printer, text reader
and Remember since 2026-12-01.

## The user's decisions in force

- **Not faults (2026-12-24):** an XEX that puts its screen where a small machine has no memory needs more RAM: not compatible, nothing to fix.
  Programs with a disk loader of their own (Ali Baba, Ballblazer v1): probably not fixable by the trap; a real SIO disk on the spare pins would be the way.
- **XEX files and cassettes are read from flash, no buffer** (2026-12-24): so since v0.3.14 and v0.3.34.
- **No push at all until v0.4 has been tested; then one push.** Tested 2026-12-25; the push still needs the user's OK.
- **Ask before every flash**, each time; never leave a script waiting for the cart. The
  user flashes from other projects too.
- **Choose for the user:** what the cart can tell by itself, it does (a 2600 game's
  board); a list only where it can't, the suggestion first, then the most common.
- The type list is for the Atari's own dumps. A known header (CAR, NES, Game Boy) wins
  over a file's name.
- Console keys: START is Start (the 2600's RESET), SELECT is Select, fire is A, SHIFT or a
  Joy2B+'s button 2 is B, SPACE is pad 2's (OPTION before v0.3.36). S swaps the two
  joystick ports as if the plugs were, and back; SHIFT and SPACE stay (`vpad.c`, the user 2026-12-25). The 2600's button 2 and the Joy2B+ matter least (the user).
- Game Boy: the made-up lines have greys of their own; **Z** is 1:1; no other view. NES:
  grey, lines 1:1. The 2600: full colour, two POKEY voices. Its sound stays as it is
  (the user, 2026-12-25: "the 2600 is not capable, leave it be").
- Licence: as open as possible with attribution; the user's own code MIT. An unknown
  licence is credited and linked, not a blocker.
- **The documents say that the 400/800 was just the beginning** (2026-12-23): lead with what the cart does
  on every machine.
- **The Atari computers first, the consoles after** (2026-12-25): cartridge types and what the cart does for the Atari lead; the four consoles are one page,
  [manual/Console-Games.md](manual/Console-Games.md), keys first, credits and links at its end.
- Documents short and current. The older standing decisions (one path, one engine, no
  buffers, never delete the user's files, ...):
  [400-800-PORT.md](400-800-PORT.md#standing-decisions-the-users).

## How the work is done

- **Rules:** one path, the simplest; tight code, dense comments (say so in every brief for
  an agent that writes code); the real machines decide; retest only what failed.
- **Before a build goes on the cart:** the gates in
  [DEVELOPMENT.md](DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart), then the
  user's yes.
- **The bench** takes every suite it can (hal9000 is the fastest), one after the other:
  [DEVELOPMENT.md](DEVELOPMENT.md#the-bench).
- **After a build:** its entry on top of [TEST-LOG.md](TEST-LOG.md), this page, the README's
  changelog and the manual's page.
- Commits on the work branch only, small, the reason in the message.

## The carts

All three have the drive name `A8-PICOCART`. **A new yes for every flash**; the files may be moved off and on freely.

| Cart | State |
|---|---|
| **3** (volume 562177BD) | **v0.4** since 2026-12-25, 255 files, the list in `1 TEST\TESTS.TXT`. Before it: Mean Hamster's HamsterOS firmware 1.6.35 (back with their `A8Pico-Factory-1.6.35.uf2`); its files are in `.superpowers/cart3-2026-12-25` |
| **2nd** (volume 56217749; the user's or the test one of 2026-12-24) | **v0.4.1** (md5 9227d75b) since 2026-12-26, on the user's word. `\MUSIC` has one tune of each type, 36 files (`.superpowers/cart2-music/`), an `.MP3` and an `.AY` among them; `CARTS\TYPES` went off for them. All of it before: `.superpowers/cart-backup/2026-12-26-cart2/` |
| The remaining one | v0.3.32 since 2026-12-24 |

## Where things are

| What | Where |
|---|---|
| Every build that was flashed (UF2, ELF, map) | `Documents\A8PicoCart-builds`; the newest in `build\` too (git-ignored) |
| WSL `Ubuntu`: v0.4's tree, build and test log | `~/v040` |
| WSL `Ubuntu`: v0.3.30's clean tree, build and gate logs; the reference build of `engine_identity` | `~/v0330b` (`src`, `build`, `gates/`); `~/v0327` |
| Studies, prototypes, tools of a session (git-ignored) | `.superpowers/sdd/`, `.superpowers/tools-2026-12-23`; **`.superpowers/tools-2026-12-24`: the quick build, single runs, margin sweep, trace, flash scripts, the Pico's test programs (its `README.md`)** |
| Free Game Boy test ROMs; the cores we took from (git-ignored) | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| The carts' drives as they were | cart 1: `.superpowers/cart-2026-12-23`, `cart-2026-12-24*`; cart 2: `.superpowers/cart2-2026-12-24`; the NES folder's `.superpowers/cart-backup-2026-12-21` |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES` | the NES version's old repository: merged here in v0.3.22, retired |
| `..\A8PicoCart-branches` | old branches' worktrees, history |
