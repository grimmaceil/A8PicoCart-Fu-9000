# Hand-off: where A8PicoCart Fu 9000 stands

**Start a session here.** One page, kept current: what was true once goes to [history/](history/README.md). Written new on 2026-12-29
([the one before](history/HANDOFF-to-2026-12-29.md), word for word).

## Now

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch **`fu9000`** (the worktree `..\A8PicoCart-branches\A8PicoCart-list`, branch `music-list`, is at the same commit). Pushed up to v0.5 (2026-12-30: `main`, tag and release `v0.5`); what comes after it isn't |
| The release | **v0.5** (2026-12-30, the user: "Make it v0.5"), firmware commit `51045da`, `firmware/a8_pico_cart-v0.5-a48add87.uf2` (md5 `a48add877553a87a9bcb74dfb9ffa427`): v0.4.2.34 but for the number. On cart 3 since 2026-12-30; cart 2 has v0.4.2.34. What it has over v0.4.2: [the manual's list](manual/Introduction.md#new-in-v05) |
| The test build | **v0.4.2.34**, commit `cac4f11`, md5 `d9a1f433c363e370717d13ee9f3e2b90`, on cart 2 since 2026-12-30: "It all works!" v0.4.2.26 is a trial of the dance floor, on branch `dance-pairs`. Build by build: [TEST-LOG.md](TEST-LOG.md) |
| The documents | Gone through against the code on 2026-12-30, for v0.5: every key, the settings menu, the proven controllers, pictures of the console menu and the player's controls; the PDF made from them |

**Settled by the user on the test builds** (no retest): the NES's sound, the Game Boy's white, Robotron and most games' colours on the 7800, One-on-One and
Tower Toppler "better", saves both ways (Super Mario Land 2 on the 800XL), RESET from a game, the two MED 4 tunes play, a trak-ball in
7800, 2600, 5200, NES, Master System and the Atari's own games, the paddles, the 7800's too, well calibrated and without jitter on the NES and 5200, and Arkanoid with them (2026-12-30: "like a joystick"; **no trak-ball code, in the menus neither**).

**Not reported yet:** Commando's title; Xevious and Impossible Mission, as smooth as before v0.4.2.11?; the 7800's sound since v0.4.2.10; Xenophobe;
how long the screen is black at `ESC` after a save, and the wait at RETURN on a file; on the 5200 RESET a few seconds into Congo Bongo on the 800,
the music of Mr. Do!'s Castle, the colours of Mountain King, the dot in Castle Crisis (all on cart 3, `\5200`).

## Next

1. **The new NES core, our own, MIT: start here.** The user, 2026-12-30: "Is there another more open nes emulator for a future version?", then "start the new nes build". Nothing of it is begun.
   - **Why:** today's core is InfoNES, GPL 2 only, by way of two Pico ports, GPL 3: a clash (NOTICE, section 8). Of its lines about half are the ports'. No permissive one is made for a chip this small: fixNES and ObaraEmmanuel/NES (MIT) and
     LaiNES (BSD) are PC programs, agnes (MIT) has no sound. They are to compare with. **Nothing is copied or carried over from InfoNES or the ports, nor from any GPL emulator: written from NESdev's pages.**
   - **Ours already:** the 6502, `FW/a5200/cpu52.h` (all opcodes; the 5200 and the 7800 run on it; `CPU_MEM` gives it a machine's memory; the NES's has no decimal mode); the boards and the views over flash, `FW/nes_video.c`; the picture and the sound
     on the Atari, `nes_line`, `nes_sound`, `nes_frame` and the pads (`FW/nes_video.h`, `FW/session.c`); in `InfoNES_pAPU.cpp` only what `UPSTREAM.md`'s edits 22, 24 and 25 name; Arkanoid's knob (`FW/nes/nes_port.cpp`).
     **To write:** the picture chip, the five voices with their IRQs, the frame's timing. The pattern to follow: `FW/a7800/` and its [design](superpowers/specs/2026-12-28-atari7800-design.md), about 650 lines beside the shared 6502, against 8,900 for the NES today.
   - **To beat (v0.5):** `.ov_nes` 11.6 KB of RAM code and about 37 KB of flash for InfoNES; 16.7 ms a field at 250 MHz; a 6502 instruction 94 cycles in the mean ([where they go](superpowers/specs/2026-12-21-nes-cycle-budget-notes.md)). The sound and the picture are settled ("NES sounds good"):
     **today's core stays in until the new one plays as well**, every game of the user's compared, picture and sound, and the time on a simulated M0+.
   - **Tests at hand:** `tests/nes/` (the voices, the boards, the IRQs, the knob: the behaviour, from NESdev), `tests/sim/video_run.sh`'s NES lines, the core on a simulated M0+ (`tests/cores/arm.mjs`; the NES's harness `.superpowers/v0422/nesmean/arm/nesarm.cpp`). Games: `.superpowers/mend044/v05/games.txt`, `..\cart-files\NES`, the NAS (read only).
   - First a design, then the build; test builds are v0.5.1 and on.
2. **Cart 2:** v0.5 on the user's yes (it has v0.4.2.34, the same but for the number).
3. Then, all asked for by the user on 2026-12-29 ([design](superpowers/specs/2026-12-29-screen-layer-design.md)): **the player's list grown into the whole menu**, then whether consoles as `.a8p` files on the drive pay. The music's loudness stays ("pretty good as a baseline"). Then the [open list](#open).

**A release's papers:** the version, the UF2 into `firmware/` (the old one stays in its tag), the README's table, block and changelog, the manual's list "New in", `NOTICE` section 8, `LICENSE`'s list of our files, `tools/mkmenupics.py`, `tools/manual-cover.html`, `CITATION.cff`, the PDF.
**The push,** on the user's word each time: `main`, an annotated tag on the papers' commit, the release page with the UF2, `LICENSE` and `NOTICE`; `gh` here defaults to Robin's repository: always `-R grimmaceil/A8PicoCart-Fu-9000`.

## Questions for the user

Saved up while they are away; ask them together when they are at the PC.

1. The dance floor: a comb's edges, or one line across?
2. v0.5 on cart 2: flash it?
3. The purple board's 3.3 V regulator: the marking on the small 5-legged part near the USB socket (a photo will do).
4. The four XEX of `\ISSUE` on the 800 with 32K, `48K` in inverse: do they run? And does the cart start on the 800 with 48K since v0.4.2 (the README says "no report yet")?
5. `Goldrunner.mp3` and `CREEP.ay` in cart 2's `\MUSIC`: do they play? No MP3 or AY has been on a real Atari, and the manual says so.
6. The dot in Castle Crisis (dark grey, one scan line, where a destroyed brick stood; the price of RESET not hanging a 400/800): good enough?
7. A program that needs more RAM than there is hangs. Should the menu warn, with "start anyway" ([what was found](superpowers/specs/2026-12-26-ram-check-research.md))?
8. One clock for the whole cart: is [the design](superpowers/specs/2026-12-24-one-clock-design.md) right? And the low-voltage test ([design](superpowers/specs/2026-12-24-power-design.md)), an hour in an Atari?
9. The work folders of the review and its mends on the machines (2.9 GB on hal9000 with game images, `~/mend042-gates` and `~/review042*` on debianai, 1.5 GB in this PC's WSL): may they go? They were kept until the mends had run on a real Atari; they have.
10. The eight `tests\sim\node_modules` junctions serve nothing any more: may they go (`rmdir` only)?
11. `atrMode` out of the menu's two loops saves 36 bytes, a meant change in two timed functions: take it?

## Open

**Faults known** (first check what a game needs, RAM, OS, BASIC, NTSC or PAL, against the machine it failed on)

- **5200:** left as it is, on purpose ([the review](superpowers/specs/2026-12-27-review-findings.md)): RESET in the 110 ms after a 5200 game's start
  gives MEMO PAD; RealSports Baseball reads no controls for up to a third of a second while it talks; the dot (question 6).
- **7800:** a line with more colours than the Atari can change in time shows some wrong (One-on-One's scoreboard, streaks in Commando's logo); Fatal Run, Planet Smashers, Impossible Mission and One-on-One show fewer pictures. The core's
  overlay has 72 bytes left.
- **8K machines: the menu stays black**: the banner at $1000-$1E7E lies over the OS's screen, and the cart is ready at the last moment. It would take `MEASURE_SETTLE_MS` about 50 and the banner served from $8000-$9FFF (the user's idea; it fits). Not asked for
  as work; nobody here has such a machine.
- **CTIA machines:** no GTIA modes: videos, NES, Master System and the music's pictures are wrong there.
- Disks: Bruce Lee's ATX (a duplicate sector; CHKSUM one too low after the trap); Lemmings stops part way on the 800 ([atr-survey.md](atr-survey.md)). **Ali Baba is shelved by the user: no work on it.**
- PHI2 wired to a 400's pin S: one read of $D500 right after the menu's bus scan comes late since v0.4.2 (another session's simulation, 2026-12-29); the menu goes on. Not chased.
- SIC!'s register can't be read back at `$D5xx`. XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70).
- NES: one wrong line in Klax; no 5B sound. Master System: two games stay black, 2D48C1D3 and 78BBB2EC. Game Boy and 2600: only the last key of a pause counts.
- A console game's start runs the cartridge's flash check for nothing, 1.3 s a MB. RESET inside an XEX: 2 bytes. `flash_verdict.h` and its test serve nothing since USB `M` went.
- **The bench:** on hal9000 Altirra hangs at its start now and then ("0 commands", a wall-clock timeout, other cases each time): void, not a failure. Rerun those.

**Seen once, not again:** `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).

**Never tried on hardware:** a PAL, mixed or SECAM machine; an XE since v0.2.2; a 400 since v0.3 (a user with a 48K one offered to test:
[issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1)); an `.MP3` or `.AY`; the Joy2B+'s second button; a driving controller (the user's may be bad); CAR 53, 59, 69, 70; the printer, the text reader and Remember since 2026-12-01.

**Later, in the user's order when it comes up**

- **ColecoVision and real 5200 controllers.** A Coleco controller with a spinner shorts the Atari's +5 V: **never plug one in**. First the user's clone is measured (pin 7 open to every other pin with every key pressed).
  What is known, pin by pin: [the hand-off before](history/HANDOFF-to-2026-12-29.md#2-atari-5200-games-what-is-left), point 3.
- Videos: one file kind for NTSC and PAL; the picture rate on a PAL machine.
- CAR types that need a change in the engine: AST (47), DCart (112), Blizzard 32K (60), the scrambled Atrax (48, 49, 68).
- A real SIO disk on the two spare pins (GPIO 28, 29): the user says where COMMAND goes.
- NES: MMC5 (8 of the user's games) and the other boards refused. KSS tunes are built in without a name until a real file is at hand.

**Waiting on others:** Robin Edwards' answer to [the drive's bug](https://github.com/robinhedwards/A8PicoCart/issues/26) (2026-12-13); [issue 2](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/2), the licence of our
code in the original's files: answered (MIT). InfoNES v0.93J is GPL-2 only and its Pico ports GPL-3 ([the facts](history/SESSION-2026-12-21-NES.md#the-licence-question-for-the-owner)): one question to its author would settle it; not asked.
`NOTICE`, section 8, says it. The sample video is others' clip, without a licence: the user knows.

## Settled: read before any talk of clocks

- **The clock, decided 2026-12-24, not to be reopened:** a cartridge runs with the core at 214.3 MHz and the flash at 107.1 (rated 108), everything else at
  250 / 62.5. Too slow means fewer cycles, never a faster clock. 125 MHz for the flash is overclocking: both carts lose reads there under a hard load.
- **The crashes on the 800 are cured** since v0.3.32: BIGRAND108 ran about an hour there, over $A0 passes on the 800XL, no errors. [The hunt](history/CRASHES-2026-12-24.md).
- **A simulation can't show a power fault**: it knows timing, not voltage or noise. Only the machines are evidence.
- **The cart's button below 48K:** the 400/800 hangs until it is switched off and on (the user, 2026-12-28: "it works on 800 with 48kb only!!!"). A limit of the hardware, nothing to mend.

## Scope

One cartridge (a purple Pico clone, RP2040, 16 MB flash) for every Atari 8-bit computer, 400 to XE.
**Running on a 400/800 was just the beginning**; every feature is for the XL/XE as much:

- **The Atari's own:** cartridge images of 64 CAR types, 2K to 4 MB; disks (ATR, XFD, ATX; ten in a list, D1: to D4:); XEX to 4 MB; tapes in two parts; the printer
  to files; a text reader; videos; music (44 file types, pictures); Remember; 48K for a 32K 400/800.
- **Other consoles' games** come second (the user, 2026-12-25: "the atari computers is more important than the emulators"), by an emulator on the Pico and a small player on the
  6502: Atari 7800, 5200 and 2600, NES, classic Game Boy, Master System. Read in place from flash; 0 underruns is the bar.
- **Out** (the user): Game Boy Advance; colour for Game Boy Color games (Color-only games are refused; if they ever come, in 16 greys and only when the user asks). Light guns, mice of the ST and Amiga.
  No games in the repository.

## The user's decisions in force

- **Ask before every flash**, each time; one yes is one build on one cart. Never leave a script waiting for the cart. The user flashes from other projects too.
- **A push needs the user's word, each time**, and only what they have tested goes out.
- **Leave the cart's drive alone** (2026-12-28): no repairs, no file work on it but what a test needs or the user asks for. Full is not broken.
- **The Atari computers first, the consoles after** (2026-12-25), and **the 400/800 was just the beginning** (2026-12-23): so the documents lead. Short and current.
- **Choose for the user:** what the cart can tell by itself, it does (a 2600 game's board); a list only where it can't, the suggestion first, then the most common. A known header wins over a file's name.
- **XEX files and cassettes are read from flash, no buffer** (2026-12-24). An XEX that puts its screen where a small machine has no memory needs more RAM: not a fault. Programs with a disk loader of
  their own can't be reached by the trap.
- **Releases keep a short log** (2026-12-26): `/CART.LOG`.
- **Saves:** the battery's alone, in all the consoles that have one; what they fill is the user's affair (2026-12-28).
- **Music:** all popular 8- and 16-bit formats, the computers' first; **no 68000 on the cart** (SNDH by the PC converter). **The sixth picture is a surprise: never tell or show the user what it is.**
- **Console keys:** START is Start (the 2600's RESET), SELECT is Select, fire is A, SHIFT or a Joy2B+'s button 2 is B, SPACE is pad 2's. `S` swaps the two joystick ports, `SHIFT` and `SPACE` stay.
- **Pictures:** Game Boy grey only, one step under the brightest at the start, `-` `=` as they are ("Just leave it as is"), `Z` for 1:1. NES and Master System grey, lines 1:1; `X` sharper, off at the start. `G` for grey on the 7800. The 2600 in colour, two POKEY voices ("leave it be").
- **Licence:** as open as possible with attribution; the user's own code MIT. An unknown licence is credited and linked, not a blocker.
- The older ones (one path, one engine, no buffers, never delete the user's files): [400-800-PORT.md](400-800-PORT.md#standing-decisions-the-users).

## How the work is done

- **Rules:** one path, the simplest; tight code, dense comments (say so in every brief for an agent that writes code); the real machines decide; retest only what failed.
- **Before a build goes on the cart:** the gates in [DEVELOPMENT.md](DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart), then the user's yes.
- **Emulation and suites run on the network's machines, not on this PC** (hal9000 is the fastest), through the one line `~/.atari-bench/dispatch.py`: [DEVELOPMENT.md](DEVELOPMENT.md#the-bench). Agents too.
- **After a build:** its entry on top of [TEST-LOG.md](TEST-LOG.md), this page, the README's changelog, the manual's page and its list of what the release hasn't got ("After v0.5"; none yet). At a release, read the known issues through ([Troubleshooting](manual/Troubleshooting.md), README): only what is still true.
- **After a change to a document:** `python .superpowers/tools-2026-12-24/docs26/lnk.py .` (0 bad), `python tests/check_private.py .` (PASS); after one to the manual `python tools/mkmanual.py`.
- Commits on the work branch only, small, the reason in the message.
- **Sessions start in `source\A8PicoCart-NES`** (the user's remote can't change folders): its `CLAUDE.md` points here, every command begins with a `cd` to this folder.

## The carts

All three have the drive name `A8-PICOCART`. The files may be moved off and on for a test.

| Cart | State |
|---|---|
| **3** (volume 562177BD) | **v0.5** since 2026-12-30 18:09, 442 files, 0.5 MB free (before it: `2026-12-30-cart3-v0.4.2.34` in `cart-files`). `\2600` 123 games, 25 for paddles, and `0 PADDLE TEST`, there and in `\7800`. Trak-ball and paddle games in `\NES`, `\SMS`, `\GB`, `\GAMES`, named so. `\7800` 25 games, `\5200` 37 (the twelve of the mends among them), `\MUSIC` 128 files, `\ISSUE` (four games as XEX and CAR), `\1 TEST\5200` (stills, no longer needed) |
| **2** (volume 56217749) | **v0.4.2.34** since 2026-12-30, 0.3 MB free. `\7800` 25 games and `\2600`, each with `0 PADDLE TEST`, `\SMS` six paddle games, `\MUSIC` 137 files with the playlist `0 MIX.M3U`. Taken off for them: the other `\SMS` games, `\DISKTEST`, `\LOGS`, the 8 Mbit diagnostic, the traces, three doubles (all of it: `cart2-2026-12-29-v04215` in `cart-files`). `\BIGTEST` (490 KB) is the user's to delete |
| The remaining one | v0.3.32 since 2026-12-24 |

A flash: `.superpowers/tools-2026-12-24/flash3.ps1 -Uf2 ... -Md5 ... -Serial VOLUME -Backup FOLDER` (it copies the files first), then eject.

## Where things are

`.superpowers/` is git-ignored.

| What | Where |
|---|---|
| Every build that was flashed, by version and md5 (UF2; ELF and map of most) | `Documents\A8PicoCart-builds` |
| **The reference for `engine_identity`:** the last build's ELF | `.superpowers/mend044/v05/a8_pico_cart-v0.5.elf` |
| Build and gates | `.superpowers/mend044/`: `build.sh`, `v05/go.sh` (all the gates, about half an hour), their results beside it |
| The 7800's work | `.superpowers/a7800/`: `t/` every game's pictures against the 7800's (`play.sh`), the time on a simulated M0+ (`arm3.sh`), a field in Altirra (`alt.sh`), against Pi7800 (`cmp.sh 3000`); `ls/` the whole cart with a game (`prep.sh`, `go.sh`, on debianai) |
| The 5200's work, the music's | `.superpowers/sdd/2026-12-25-a5200`, `.superpowers/sdd/2026-12-25-music`; MED 4 `.superpowers/med4`, loudness `.superpowers/loud` |
| The review of v0.4.2 and the mends | `.superpowers/review042/`, `.superpowers/mend042/` (`v0421/lockstep-bisect/`) |
| The whole cart in step with a simulated Atari | hal9000's WSL `~/lockstep/root`; how: `.superpowers/ram16/halsetup.sh`, `halrun.sh` |
| Studies of the sound and the picture | `.superpowers/sound-study/`, `.superpowers/picture-study/`: a `REPORT.md` each |
| Tools of a session | `.superpowers/tools-2026-12-24` (quick build, single runs, margin sweep, flash scripts, link check), `.superpowers/tools-2026-12-30` (a build's sizes by core, edits of documents, the manual as a picture), `.superpowers/tools-2026-12-26` (build, stage and bench a tree, the rerun of hung Altirra cases, tunes on the PC, the menu's pictures from Altirra in `tools-2026-12-24/shots`): a `README.md` each |
| The tunes on the carts | `..\cart-files\MUSIC` (`.superpowers/cart2-music.py`: where each is from) |
| Free Game Boy test ROMs; the cores we took from | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| **Every file that was ever on a cart**, each content once, and every backup of a drive | `..\cart-files\` as on the cart; `INDEX.tsv`: which backup had what, where. `python cartfiles.py find TEXT`, `restore BACKUP FOLDER`; a new backup: `add`, `check`, then its folder may go. Older notes' `.superpowers/cart*` are backups in there, by the same name |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES`; `..\A8PicoCart-branches` | the NES version's old repository, merged in v0.3.22; old branches' worktrees: history |
