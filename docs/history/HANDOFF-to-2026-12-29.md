# The hand-off as it stood on 2026-12-29, before it was written again

**History.** What is current: [../HANDOFF.md](../HANDOFF.md). The text is as it was but for this head and its links.

**Start a session here.** One page, kept current: what was true once goes to
[history/](README.md). Last updated 2026-12-29.

| | |
|---|---|
| Work folder and branch | `source\A8PicoCart\A8PicoCart-400-800`, branch **`fu9000`**. **Pushed 2026-12-27** as `main`, tag and release `v0.4.2`, on the user's word. **Since then about 80 commits, none pushed**, 38 of them in `source\`: [why](#first-what-the-last-session-left-open) |
| The release | **v0.4.2**, firmware commit `55f266f`, UF2 `firmware/a8_pico_cart-v0.4.2-b8a18492.uf2` (md5 `b8a1849274ac7b50867f17c13af701df`): Atari 5200 games, the start with 16K, the loader's screen. It is v0.4.1.5 but for its name (2,588 of the 2,589 input sections the same size, the other is the name). The one before: tag `v0.4.1` |
| The test build | **v0.4.2.12, on cart 3 since 2026-12-29 08:47**, every suite passes: commit `21299f4`, md5 `4ede4ccced9392afef6b355baf065254`, MED 4 tunes ([its record](../TEST-LOG.md#v04212-med-4-tunes)). Before it v0.4.2.11, on cart 3 from 08:00, every suite passes: commit `83066f7`, md5 `63942e43ed09eadcc39ce782dbed5d38`, the 7800's picture in lines of many colours and in 320 pixels ([its record](../TEST-LOG.md#v04211-the-atari-7800s-picture)). Before it v0.4.2.10, on cart 3 from 2026-12-28 23:55: commit `34eabdd`, md5 `b8748338c0f510f348c55442e14e3535`, the 7800's sound without gaps ([its record](../TEST-LOG.md#v04210-the-atari-7800s-sound-without-gaps)). Before it v0.4.2.9, which started no game there: commit `0359181`, md5 `2063a49d75ca81b0242b4e7272caed17`, `G` for grey in 7800 games and the Game Boy one step darker ([its record](../TEST-LOG.md#v0429-g-for-grey-the-game-boy-one-step-darker)). Before them **v0.4.2.8**, commit `d5aafad`, md5 `4dc66b7b6559e74dfc28b142aae10c34`, with [Atari 7800 games](../superpowers/specs/2026-12-28-atari7800-design.md): [its record](../TEST-LOG.md#v0428-atari-7800-games). It holds v0.4.2.7, which went on no cart by itself: the Game Boy's softer white, battery saves, the short log ([record](../TEST-LOG.md#v0427-battery-saves-a-softer-game-boy-white-a-short-log)). On cart 2: **v0.4.2.3**, commit `121f9cb`, md5 `1c9600ddc51034cc5f78a12913105d08`: v0.4.2.2 with the NES's halted triangle. Before it **v0.4.2.2**, commit `65affdf`, md5 `d4e0ece1c22b0b7209766c233149d6da`: v0.4.2.1 with [clearer sound and a sharper NES picture on a key](../superpowers/specs/2026-12-28-nes-sound-picture-design.md). Under it **v0.4.2.1**, commit `57a9c7f`, md5 `ae045467a9908c7b771ced77290d6e74`: v0.4.2 with [the review's nine faults mended and what nothing reaches taken out](../superpowers/specs/2026-12-27-review-mends-design.md), 7,304 bytes smaller. Both as `a8_pico_cart-VERSION-MD5.*` in `Documents\A8PicoCart-builds` |
| Tested | **On the user's Atari: the 5200 games (v0.4.1.3, 2026-12-26), the 800 with 16K (v0.4.1.5, 2026-12-27: "it works with only 16kb now"): settled.** **v0.4.2 itself, on carts 2 and 3: "v0.4.2 is good", "All 5200 games work", on the 800 with 16K and the 800XL (the user, 2026-12-27): settled.** v0.4.1 and v0.4: settled. v0.4.2.1: RESET works (cart 2, 2026-12-28): [its record](../TEST-LOG.md#v0421-the-reviews-nine-mends-what-can-go). The suites: [TEST-LOG.md](../TEST-LOG.md) |
| Next | **[Where the next session starts](#first-what-the-last-session-left-open)**: **the music's loudness**: v0.4.2.12's MED 4 tunes play on the user's Atari ("ok. A little quiet for the med sound", 2026-12-29); what was measured and tried is in [its record](../TEST-LOG.md#v04212-med-4-tunes) (tools: `.superpowers/loud/`), what they are quiet against is asked. [What the push left](#the-push) |

## First: what the last session left open

**Cart 3 has v0.4.2.12 since 2026-12-29 08:47** (the user: "flash"; v0.4.2.11 from 08:00 that day; on 2026-12-28 v0.4.2.8 from 21:57, v0.4.2.9 from 23:28, v0.4.2.10 from 23:55), cart 2 v0.4.2.3 since 16:00; both got v0.4.2.2 that day (md5 `d4e0ece1`; the user: "flash the cart", then "flash the attached cart": cart 2 at 13:35 with its 283 files the same after, cart 3 after it with its 376). Of v0.4.2.1, which cart 2 had that morning, the user said: "reset on computer works fine, game comes right back." **No cart has v0.4.2 any more**: the sound and the picture of before are the release's UF2 in `firmware/`, a flash away. **Ask before every flash**, each time. **Cart 3 has the twelve games the mends are seen with** since that flash, in `\5200` (37 games now): the ten of fault 1.2 (Congo Bongo, Mountain King, Vanguard, Star Trek, Star Wars - The Arcade Game, Castle Crisis, Rescue on Fractalus!, Zone Ranger, Zaxxon, MegaMania), Mr. Do!'s Castle and The Dreadnaught Factor (staged in `.superpowers/cart3-next/5200-faults`, each CRC as the census's). To try there: RESET a few seconds into Congo Bongo on the 800 (v0.4.2: a black screen and the power switch); the dot in Castle Crisis; Mr. Do!'s Castle's music, Mountain King's colours. Cart 2 has none of them (6 KB free while `\BIGTEST` is on it).

**Where the next session starts.**

0. **Atari 7800 games: built, in v0.4.2.8** (the user, 2026-12-28: "Before you flash I have a new emulator for you to research for open source and implement on the Atari screen as the 5200 ... the pico should be fine using open source emulator especially arm a0 more and the 5200 graphics \"driver\"", "Lol a 7800", "Flash based cart engine too", "Shared"): [the design and its results](../superpowers/specs/2026-12-28-atari7800-design.md), [how it works](../DEVELOPMENT.md#atari-7800-games), its core `a7800/` (from Pi7800, `UPSTREAM.md`). The user on v0.4.2.8: the colour good on most games, smearing in some (`G` came of it), the sound rough (mended in v0.4.2.10), Robotron not working (mended in v0.4.2.9; on v0.4.2.10: "robotron works", settled). They play on the 800XL (`/CART.LOG`). Tools: `.superpowers/a7800/` ([below](#where-things-are)).
1. **What the user sees of v0.4.2.11** (cart 3): "it's better Tower Toppler is better in color" (2026-12-29). Not reported: Commando's title, whether Xevious and Impossible Mission move as before. On v0.4.2.10: "robotron works": settled. "One on One looks bad and the grey didn't fix it like I had hoped", and Commando's title screen: both mended in v0.4.2.11. Not reported yet: Xenophobe, the 7800's sound. Settled by their words on v0.4.2.8: the NES's sound ("NES sounds good"), the Game Boy's white ("looks good!", one step darker at the start since). A flash of another cart needs a yes of its own (`Documents\A8PicoCart-builds\a8_pico_cart-v0.4.2.11-63942e43.uf2`; `.superpowers/tools-2026-12-24/flash3.ps1`, the cart by its volume serial, its files copied first). What they look for:
   - **7800 games** (`.a78`): colours, the sprites, the speed, the sound; left button = trigger, `SHIFT`, `SPACE` or a Joy2B+'s second = right, `START` = RESET, `OPTION` = PAUSE. Fatal Run and Planet Smashers show fewer pictures a second, at the right speed. 25 games are in cart 3's `\7800`. Cart 2 has 6 KB free: room for the games first.
   - **A Game Boy game, `-` four times, then `=`:** the white comes down in steps, black stays black (their words of 2026-12-28: "tone down the screen or the white maybe leave black as black and compress the shades from the white end"). The steps stay as they are (asked for finer ones, then told the Atari has only even brightnesses: "Just leave it as is", 2026-12-28).
   - **A game with a battery** (Zelda, Kirby's Adventure, Pokemon): save in the game, `ESC`, start it again: the save is there. How long is the screen black at `ESC`? The game's folder has `NAME.SAV` on USB. The writing works on their 800XL: v0.4.2.8 left `\GB\Super Mario Land 2 - 6 Golden Coins.SAV` (8,192 bytes, a game's data) after `ESC`, found in the copies of cart 3 since. On 2026-12-29: "Apparently Mario 3 save worked because I'm past the first stage. Is Mario 3 supposed to save automatically?" `/CART.LOG` says it was Super Mario Land 2 (which saves by itself after a level), and its `.SAV` was written again: saves work both ways on their 800XL, settled.
   - **RETURN on a file:** is the wait longer than before? (`/CART.LOG`'s write.)
2. **The bass of v0.4.2.3: settled** (the user on v0.4.2.8, which has it: "NES sounds good", 2026-12-28).
3. Cart 2 has 6 KB free: a first save there says `Drive full: game not saved`. `\BIGTEST` (530 KB) is the user's to delete.


**How v0.4.2.1 was decided** (it ran on cart 2 for a morning; v0.4.2.2 holds all of it). Asked which of [the review's faults](../superpowers/specs/2026-12-27-review-findings.md) to mend and how, the user said (2026-12-27): "Use your best judgement all the work is laid out". So the session chose (each "call" in [the design](../superpowers/specs/2026-12-27-review-mends-design.md) is theirs to overturn; the list is under [the questions](#questions-for-the-user)), built it by [the plan](../superpowers/plans/2026-12-27-review-mends.md) and proved it without a cart: [the record](../TEST-LOG.md#v0421-the-reviews-nine-mends-what-can-go). Two results were not as planned, both looked into and harmless: one more of the scan's 852 runs changed (Joust: the same writes, loaded another way), and the menu's time before a game moved by microseconds (three commits, found by a bisect). A fault found later is bisected in the simulation, not on a machine: the set-ups stay (question 10).

**Nothing is pushed, and the push that waited can't go as it was.** The user, 2026-12-27: "yes, push the docs and update the release page", for when `video` had passed on the published v0.4.2 (it has: `.superpowers/fw042/video.txt`). It was not done (the review was told "no push"). Now `fu9000` holds firmware no machine has run, and a manual and PDF that describe it, and only what the user has tested goes out. So nothing goes until they say; or the documents that hold for v0.4.2 are picked onto a branch from `origin/main` (`33be96c`) and that is pushed, with the release page's text (`.superpowers/fw042/release2.md`): question 11.

**Two studies wait for the user's word; nothing is built** (their questions of 2026-12-28: "Can you do anything to make the music player and console sound clearer...", "The nes specifically", "is there a sharper linear blend for the greyscale 256 to 160 pixels grey?"). Question 13.

- **Sound** (`.superpowers/sound-study/REPORT.md`), ranked for the NES: (1) a 61-entry table, as POKEY's four volumes don't add evenly (six NES games 5.5-17 dB -> 19-25); (2) each voice's mean over the scan line where the NES core takes one point (false tones 17 -> 33 dB under); (3) `nes_level`'s high-pass at 156 Hz for 39 (SMB3 13.4 -> 20.5 dB, less bass); (4) the notes, 3 to 21 cents sharp (one line). No room for a second level a line (cplayer 60 of 62 cycles, nplayer 52 of 64); dither and error feedback make it worse.
- **Picture** (`.superpowers/picture-study/REPORT.md`, `compare.png`: the user has the sheet): way "e", each field one clock wide: edges +21 %, 73 cycles a byte pair for 91, flicker +44 %.

**The three big documents are short** (the last of "Later"): `TEST-LOG.md` 806 lines to 141 (before v0.4.2.1's row), `tests/README.md` 2,528 to 2,152, `400-800-PORT.md` 3,917 to 1,786; every line that left is word for word in that document's page under [history/](README.md).

## The push

Done 2026-12-27: `main`, the tag `v0.4.2`, and the release with the UF2, `LICENSE` and `NOTICE` (its section 8 lists every licence text and
where it is). `gh` here defaults to Robin's repository: always `-R grimmaceil/A8PicoCart-Fu-9000`. The next push needs the user's word again, and can't be `fu9000` as it stands ([above](#first-what-the-last-session-left-open)). Left:

1. InfoNES v0.93J is GPL-2 only, its Pico ports GPL-3 ([the facts](SESSION-2026-12-21-NES.md#the-licence-question-for-the-owner)); one
   question to its author would settle it; not asked. And files of the original's without a known licence are linked with the GPL's cores.
   Both are said in [NOTICE](../../NOTICE), section 8.
2. The sample video is a clip of others', without a licence: the user knows and published it.
3. [Issue 2](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/2) (which licence our code in the original's files has): answered 2026-12-26 on the user's word: MIT, as all of the user's own code.
   [NOTICE](../../NOTICE), section 1, says it, on GitHub too (documents pushed the same day, `6e098ca`). Still open there, until they answer.

The manual's menu pictures come from the real menu program in Altirra: `.superpowers/tools-2026-12-24/shots/` (`shots.py`, then `conv.py`); the music player's from `tools/mkmusicshot.py`. A release's new version goes into them with `tools/mkmenupics.py`.

## The next release

In the user's order. Test builds are v0.4.2.N until they call one good. **First v0.4.2.11 and the user's word on it** ([above](#first-what-the-last-session-left-open)); what follows is built on it.

### 1. Game saves, and a short log: built (v0.4.2.7)

[Battery saves](../superpowers/specs/2026-12-28-game-saves-design.md) (the user, 2026-12-28: "Well saves only happen when someone uses it so up to them how to use the space. Put saves in other emulators too.") and
[the short log](../superpowers/specs/2026-12-28-short-log-design.md), `/CART.LOG` (the user, 2026-12-26: "releases should keep short logs in future release versions"). Both wait for a cart. The work's scripts: `.superpowers/mend043/` (`v0427/go.sh` runs all four gates).

### 2. Atari 5200 games: what is left

**In v0.4.2, done**: [the design](../superpowers/specs/2026-12-26-atari5200-design.md), [how it works](../DEVELOPMENT.md#atari-5200-games), [the record](../TEST-LOG.md#v042-atari-5200-games-a-start-with-16k), the study in `.superpowers/sdd/2026-12-25-a5200/`. Left:

1. **Stills on the real machines, no flash** (less needed since games play there): four ordinary `.car` files, on cart 3 in `\1 TEST\5200`; how each must look: `.superpowers/sdd/2026-12-25-a5200/stills/*.png`. Settled by the games: they play. Delete the folder when the cart is on USB.
2. **"All 5200 games work" (the user, 2026-12-27: the 25 on cart 3, cart 2's twelve among them): no retest.** More when cart 2 is on USB again: **`\BIGTEST` goes (the user's yes, 2026-12-26; they delete it themselves in Explorer, the session's safety check refuses it; backup `.superpowers/cart2-backup-2026-12-26/`)** and fill its 530K from
   `.superpowers/sdd/2026-12-25-a5200/tmp/census/games/`; nothing else goes (`\DIAG` wasn't in that yes). Castle Blast and Koffi need the original BIOS in `/5200-ROM`.

3. **ColecoVision and real 5200 controllers** (the user, 2026-12-26: "auto detect what is connected on just the pico side and read them"; "make sure first that there is no risk"). The controller is in the Atari's port, so
   only the 6502 can read it, by writes the cart puts into the stream: no parts, no change to the Atari. Not built: first the user's clone measured.
   - **Pin 7 is the danger: +5V on an Atari.** A standard Coleco hand controller leaves 7 and 9 open (two pinouts found, no factory schematic) and has only switches and diodes: stick (common pin 8 = ground) and left button (pin 6) are an
     Atari stick's. One with a **spinner** (Super Action, Roller, wheel) switches 7 and 9 to pin 8: a short of +5V, **never plug one in**. A clone: pin 7 open to every other pin with every key and direction pressed.
   - **Keypad and right button** go to pin 5 (POT1), not grounded on an Atari: a key joins it to one to three of pins 1-4, the right button to 6. Quiet at 228, below it with a key down (a Joy2B+ is the other way round): that is the detection; idle it
     can't be told from a stick. Which key: port A's four lines as outputs, one high at a time, POT1 read, as Atari's own keyboard controller is scanned (rows pins 1-4). Only after pin 5 has moved: a Sega pad's chip would fight outputs.
   - **A real 5200 controller** has 15 pins: needs an adapter. Its keypad is 8 lines (3 columns, 5 rows), so one controller takes both ports' eight direction lines, POT0-1, TRIG0-1: wires only, not drawn yet.

### 4. Small ones

**Emulation runs on hal9000, not on this PC** (the user, 2026-12-27; for agents too, whatever an older brief says; the bench is free when `runs.log` has no open run). The lockstep is set up there: WSL `Ubuntu`,
`~/lockstep/root` (this PC's paths below it: node, `tests/sim`, the diag repo's `tools`, `.superpowers/ram16/run16` with its images and v0.4.1.3/4); `scp` files to `hal9000:C:/atari-bench/cart/lockstep/`, start with `ssh hal9000 "wsl -d Ubuntu -- bash SCRIPT"`; how: `.superpowers/ram16/halsetup.sh`, `halrun.sh`. 12 at once.

**The start with 16K and the loader's screen (v0.4.1.4, .5) are in v0.4.2**: [the record](../TEST-LOG.md#v042-atari-5200-games-a-start-with-16k). Not reported: 32K with `48K` in inverse and the four XEX.

**An XEX that needs more RAM than there is should say so** (a report from a 400, 2026-12-26: Kooky Klimber, Kooky Diver, Robot Dungeon, Sokoban 2021): the cart has the file's load addresses and the
menu the RAM's size, nothing compares them, so it hangs. **Researched, waits for the user's word** (`specs/2026-12-26-ram-check-research.md`): compare the file's addresses, a warning with "start anyway"; no emulation; a CAR that copies itself to RAM can fail with 16K, which its header doesn't show. Only Sokoban 2021's need is published (48K); of the others and that 400 nothing is known: the photo after `?` twice and the files would tell.
**The user tries it on the 800** (they take the memory out one board at a time): `\ISSUE`, the user's own eight files (Downloads, 2026-12-26: Kooky Diver, Kooky Klimber, Robot Dungeon 2121, Sokoban 2021, each as
XEX and as CAR type 12), on cart 3 since 2026-12-26, for cart 2 in `.superpowers/cart2-next/ISSUE`; also copied to the NAS on the user's word. In an emulated 800 without the cart's own 16K: **48K: all eight run. 32K: the four CARs run, the
XEX don't (Sokoban: wrong colours and level). 16K: none.** The XEX load up to $8E20-$B2BF; the CARs copy 16K of themselves to $4000-$7FFF. **With 32K and K=48K on, the four XEX run too, in the lockstep with the real firmware** (v0.4.1.3 and .4: every byte
right, 0 wrong reads, the pictures the same as on 48K); K off: the title comes, the game is garbage after START. The user, 2026-12-27: "all the xex require 48kb": whether `48K` was in inverse then is asked, not answered. `K` pressed once switches it off, kept with Remember. If it was on: a fault of the
real bus in `emulate_bank3(BANK3_XEX)` no simulation shows; then a photo of the failing screen and of the RAM line (`?` twice, `t16/16`). The cart can't fill $4000-$7FFF, so a 16K 400 can run none of them.

Small ones from the reviews, each checked against the code first: Bruce Lee's ATX (CHKSUM one too low after the trap); a console game's start runs the
cartridge's flash check for nothing, 1.3 s a MB; Klax's line; Master System 78BBB2EC; RESET inside an XEX (2 bytes); on the Game Boy and the 2600
only the last key of a pause counts.

The music player is done ([its session](SESSION-2026-12-26.md)); KSS is built in without a name until a real file is at hand.

## Settled: read before any talk of clocks

- **The clock, decided 2026-12-24, not to be reopened:** a cartridge runs with the core at 214.3 MHz and the flash at 107.1 (rated 108), everything else at
  250 / 62.5. Too slow means fewer cycles, never a faster clock. 125 MHz for the flash is overclocking: both carts lose reads there under a hard load.
- **The crashes on the 800 are cured** since v0.3.32. BIGRAND108, which crashed every build before within minutes: about an hour, $1D5 passes, on the 800
  (v0.3.32); over $50 on the 800 and $A0 on the 800XL (v0.3.36), no errors. [The hunt](CRASHES-2026-12-24.md).
- **A simulation can't show a power fault**: it knows timing, not voltage or noise. Only the machines are evidence.
- **Not done, waits for the user:** one clock for the whole cart ([design](../superpowers/specs/2026-12-24-one-clock-design.md), branch `oneclock`); the low-voltage
  test ([design](../superpowers/specs/2026-12-24-power-design.md)): the core at 1.10 V in an Atari for an hour. It may need a replug: say so first.

## Questions for the user

Saved up while they are away; ask them together when they are at the PC.

1. The purple board's 3.3 V regulator: the marking on the small 5-legged part near the USB socket (a photo will do).
2. One clock for the whole cart: is [the design](../superpowers/specs/2026-12-24-one-clock-design.md) right?
3. The four XEX of `\ISSUE` on the 800 with 32K, `48K` in inverse: do they run? And does v0.4.2 start on the 800 with 48K (the README and the release page say "no report yet")?
4. `Goldrunner.mp3` and `CREEP.ay` in cart 2's `\MUSIC`: do they play? No MP3 or AY has been on a real Atari; the release page and the manual say so and change with the answer.
5. **Answered, 2026-12-28:** the hang was the cart's button below 48K. The user: "cart reset to menu only work with 48kb+ and will never work on a machine with less ram. it works on 800 with 48kb only!!!" A known limit, not a fault: nothing to mend. And of v0.4.2.1 on the machine: "reset on computer works fine, game comes right back."
6. **The dot in Castle Crisis** (the user, 2026-12-28: "I didn't test Castle Crisis, not on cart": put it and the other games of fault 1.2 on when a cart is on USB) (v0.4.2.1: dark grey, one scan line, where a destroyed brick stood, in 42 % of its fields; Zaxxon in 18 of 240,000; no other game): good enough? The other ways cost cycles in core 1's loop or a character set in Castle Crisis.
7. **What to try at the first flash of v0.4.2.1** (on cart 2 since 2026-12-28): RESET a few seconds into Congo Bongo on the 800 (v0.4.2: a black screen and the power switch); RESET in a 5200 game, then the cart's button, on the 800 and the 800XL (the menu by itself); Mr. Do!'s Castle's music, Mountain King's colours, The Dreadnaught Factor after RESET; on USB, that the drive and the serial commands still come. **Never 1.3** (a 5200 game with a cartridge in the right slot).
8. **Answered by the session (13), built in v0.4.2.2:** USB serial `F`'s second half tested the flash at 125 MHz, a clock no cartridge has had since v0.3.30; it now tests the cartridges' real 214.3 / 107.1 (`214.3 MHz / 2 (flash 107.14 MHz), delay 2 (the cartridges')`). `T` still measures at 250 / 2 = 125 and says so in its first line.
9. K9: `atrMode` out of the menu's two loops saves 36 bytes; `engine_identity` then shows a meant DIFF in both (their set-up only, the loops line for line): take it?
10. When may the review's and this work's set-ups go ([where](#where-things-are))? They are kept for a bisect until v0.4.2.1 has run on the machines; hal9000's `~/review042a` has game images in it.
11. The push ([above](#first-what-the-last-session-left-open)): wait until v0.4.2.1 is tested, or pick the documents that hold for v0.4.2 onto a branch from `origin/main` and push that, with the release page's text?
12. The eight `tests\sim\node_modules` junctions serve nothing since K8 (the simulators import from `vendor/` only): may they go (`rmdir` only)?
13. **Answered, 2026-12-28: "Yes build it."** The sound and the picture go into test build v0.4.2.2: [the design](../superpowers/specs/2026-12-28-nes-sound-picture-design.md). The session's picks the user did not overturn: the dot stays until seen (6), serial `F` tests the real clock (8, in v0.4.2.2), K9 left (9), the set-ups stay until v0.4.2.1 has run on the machines (10), one push when the build is called good (11). The junctions (12) wait for a plain yes.
14. **Answered, 2026-12-28:** game saves: "Well saves only happen when someone uses it so up to them how to use the space. Put saves in other emulators too." Built.

**Answered by the session on the user's word** ("Use your best judgement all the work is laid out", 2026-12-27), the old questions 5 to 7; each call is theirs to overturn:

- All nine faults are mended.
- 1.2 (RESET on a 400/800 in 10 games): one line at the field's end; core 1 untouched, no character set lost; its price is the dot (question 6).
- 1.4: the RAM is filled once a session. The 110 ms after a game's start stay open (a RESET there: MEMO PAD).
- RealSports Baseball's late controls: left (the mend would change the stream of games the user called good).
- USB serial `F` and `T`, `?` and the XL/XE's bus scan: kept.
- What can go: taken as far as no timing function's code changes (removals 01 to 04 and 06 to 11, K1 to K8). `bank_size`, the NES's expansion sound and every rewrite stay.
- The menu's ROM: not a byte changed (242 could go).

**Sessions start in `source\A8PicoCart-NES`:** the user's remote can't change folders. That folder's `CLAUDE.md` points here; every command begins with
a `cd` to this folder.

## Scope

One cartridge (a purple Pico clone, RP2040, 16 MB flash) for every Atari 8-bit computer, 400 to XE.
**Running on a 400/800 was just the beginning**; every feature is for the XL/XE as much:

- **The Atari's own:** cartridge images of 64 CAR types, 2K to 4 MB; disks (ATR,
  XFD, ATX; ten in a list, D1: to D4:); XEX to 4 MB; tapes in two parts; the printer
  to files; a text reader; videos; **music** (v0.4.1, 44 file types, pictures); Remember; 48K for a 32K 400/800.
- **Other consoles' games** come second (the user, 2026-12-25: "the atari computers is more important than the emulators"), by an emulator on the Pico and a small player on the
  6502: NES (from v0.3.22), classic Game Boy and Atari 2600 (v0.3.23), Master System (v0.3.29), Atari 5200 (v0.4.2). Read
  in place from flash; 0 underruns is the bar.
- **Out** (the user): Game Boy Advance; colour for Game Boy Color games. If
  Color-only games ever come (they are refused now), it is in 16 greys, and only when
  the user asks. Light guns, mice of the ST and Amiga. No games in the repository.

## Open

**Faults known** (first check what a game needs, RAM, OS, BASIC, NTSC or PAL, against the machine it failed on)

- **The release, v0.4.2, has [the review's nine faults](../superpowers/specs/2026-12-27-review-findings.md)**: RESET in a 5200 game can hang a 400/800 (10 games), a register write reaches the chip as 0 (27 games). Mended in v0.4.2.1 only. **Left in v0.4.2.1 too (calls):** a RESET in the 110 ms after a 5200 game's start gives MEMO PAD; RealSports Baseball reads no controls for up to a third of a second while it talks; the dot in Castle Crisis and Zaxxon (1.2's mend).
- **Ali Baba is shelved** (the user, 2026-12-25: "never worked on the cart, shelve it"): no work on it. Bruce Lee's ATX: a duplicate sector. Lemmings stops
  part way on the 800 ([atr-survey.md](../atr-survey.md)).
- **8K machines: the menu stays black** (Altirra, 800 with 8K, v0.4.1, 2026-12-26): the banner at $1000-$1E20 lies over the OS's screen there. In the manual since. **And the start** (2026-12-27, the user asked): with 8K the OS looks for the cartridge 60-75 ms after its 6502 starts (emulated 800: served at 60 ms: starts, at 75: Memo Pad), ~100-110 after power-on; the menu is there at ~110: too late or by luck. It would take both: `MEASURE_SETTLE_MS` ~50, and the banner out of the RAM. **The user's idea for it: serve the banner from the cart's $8000-$9FFF** (RD4/S4): it fits, all 3,711 bytes ($1000-$1E7E in RAM now: 1,600 of picture, 2,111 of display list and colour code, which lie on the 8K machine's list at $1C20 and screen at $1C40). For 8K machines only: with 48K the menu's own screen is at $9C40, and the bank 3 check needs $8000-$9FFF free. An idea, not asked for as work yet; nobody here has an 8K machine to try it on.
  CTIA machines: no GTIA modes, so videos, NES, Master System and the music's pictures are wrong there (by the chip; not tried).
- SIC!'s register can't be read back at `$D5xx`. XL/XE: a `$D5xx` access right after another isn't counted (CAR 52, 69, 70).
- NES: one wrong line in Klax; no 5B sound; the noise channel's note length is twice the documented one (InfoNES's own; heard by nobody yet).
- Master System: two games stay black, 2D48C1D3 and 78BBB2EC ([what is left out](../superpowers/specs/2026-12-23-sms-design.md#9-not-supported)).
- **The bench:** on hal9000 Altirra hangs at its start now and then ("0 commands", a wall-clock timeout, other cases each time): void, not a failure. On this PC all
  212 cases run. Cause not known.

**Seen once, not again, or not tried since**

- `NO DRIVE` for D2: in the ten-disk test with bank 3 (2026-12-01).
- RESET on the computer in a big cartridge crashed on v0.2.6; CAR 53, 59, 69, 70 on a real machine.
- The Joy2B+'s button 2 polarity: not read on a real pad.

**Later, in the user's order when it comes up**

- Videos: one file kind prepared for NTSC and PAL; the picture rate on a PAL machine.
- More CAR types, an engine change each: AST (47), DCart (112), Blizzard 32K (60), the scrambled Atrax (48, 49, 68).
- A real SIO disk on the two spare pins (GPIO 28, 29): waits for the user to say where COMMAND goes.
- NES: MMC5 (8 of the user's games) and the other boards refused.

**Waiting on others:** Robin Edwards' answer to [the drive's bug](https://github.com/robinhedwards/A8PicoCart/issues/26), reported 2026-12-13.

**Never tried on hardware:** a PAL, mixed or SECAM machine; an XE since v0.2.2; anything after v0.3 on a 400 (a user with a 48K one offered to test:
[issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1)); an `.MP3` or `.AY`; the Joy2B+'s second button, trak-ball and driving controller; the printer, text reader
and Remember since 2026-12-01.

## The user's decisions in force

- **Not faults (2026-12-24):** an XEX that puts its screen where a small machine has no memory needs more RAM: not compatible, nothing to fix.
  Programs with a disk loader of their own (Ali Baba, Ballblazer v1): probably not fixable by the trap; a real SIO disk on the spare pins would be the way.
- **XEX files and cassettes are read from flash, no buffer** (2026-12-24): so since v0.3.14 and v0.3.34.
- **A push needs the user's word, each time**, and only what they have tested goes out.
- **Releases keep a short log** (2026-12-26; before it, 2026-12-25, all logs were to go, and v0.4.1 and v0.4.2 have none): [what it holds](#1-game-saves-and-a-short-log-built-v0427).
- **Music (2026-12-25):** all popular 8- and 16-bit formats, the computers' first; **no 68000 on the cart**, only the sound chip is emulated (SNDH by the PC
  converter). **The sixth picture is a surprise: never tell or show the user what it is.**
- **Ask before every flash**, each time (the pause of 2026-12-27 ended on 2026-12-28 with "flash the cart"); never leave a script waiting for the cart. The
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
- **The Atari computers first, the consoles after** (2026-12-25): cartridge types and what the cart does for the Atari lead; the five consoles are one page,
  [manual/Console-Games.md](../manual/Console-Games.md), keys first, credits and links at its end.
- Documents short and current. The older standing decisions (one path, one engine, no
  buffers, never delete the user's files, ...):
  [400-800-PORT.md](../400-800-PORT.md#standing-decisions-the-users).

## How the work is done

- **Rules:** one path, the simplest; tight code, dense comments (say so in every brief for
  an agent that writes code); the real machines decide; retest only what failed.
- **Before a build goes on the cart:** the gates in
  [DEVELOPMENT.md](../DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart), then the
  user's yes.
- **The bench** takes every suite it can (hal9000 is the fastest), one after the other:
  [DEVELOPMENT.md](../DEVELOPMENT.md#the-bench).
- **After a build:** its entry on top of [TEST-LOG.md](../TEST-LOG.md), this page, the README's
  changelog and the manual's page. At a release, read the known issues through: only what is still true ([Troubleshooting](../manual/Troubleshooting.md), README).
- **After a change to a document:** `python .superpowers/tools-2026-12-24/docs26/lnk.py .` (0 bad) and `python tests/check_private.py .` (PASS).
- Commits on the work branch only, small, the reason in the message.

## The carts

All three have the drive name `A8-PICOCART`. **A new yes for every flash**; the files may be moved off and on freely.

| Cart | State |
|---|---|
| **3** (volume 562177BD) | **v0.4.2.12** (md5 4ede4ccc) since 2026-12-29 08:47, on the user's word ("flash"), 404 files the same after it, a copy of them in `.superpowers/cart3-2026-12-29-v04212/` (before it: v0.4.2.11, v0.4.2.10, v0.4.2.9, v0.4.2.8, v0.4.2.2); `\7800` with 25 games (staged in `.superpowers/cart3-next/7800`), 2.2 MB free; `\ISSUE` (the four games as XEX and CAR, for the 800's memory test) and `\5200` with 37 games. `\MUSIC` has 126 files: the two MED 4 tunes (`march of wonders.med`, `Synth-a-sysmic.med`) are back since 2026-12-29, on the user's word; the player says `Not a module` to both (tried with its own code), which is right for this build: it knows MED from MMD0 on. `\1 TEST\5200`: the stills. `BIGTEST` and `CARTS\TYPES` went off. All of it before: `.superpowers/cart-backup/2026-12-26/`; Mean Hamster's HamsterOS files, its first contents: `.superpowers/cart3-2026-12-25` |
| **2nd** (volume 56217749; the user's or the test one of 2026-12-24) | **v0.4.2.3** (md5 1c9600dd, the test build) since 2026-12-28 16:00, on the user's word ("Flash attached"), 283 files the same after it, a copy of them in `.superpowers/cart-backup/2026-12-28-cart2/` (before: v0.4.2.2 from 13:35, v0.4.2.1 that morning, v0.4.2 since 2026-12-27); twelve games in `\5200` (Super Breakout and Frogger new). **`BIGTEST` still there, 6 KB free:** when the user has deleted it, copy `.superpowers/cart2-next/` (`ISSUE`, `5200`, 308K) onto the cart. `\MUSIC` has one tune of each type, 36 files (`.superpowers/cart2-music/`), an `.MP3` and an `.AY` among them; `CARTS\TYPES` went off for them. All of it before: `.superpowers/cart-backup/2026-12-26-cart2/` |
| The remaining one | v0.3.32 since 2026-12-24 |

## Where things are

| What | Where |
|---|---|
| Every build that was flashed, and v0.4.2.1 (UF2, ELF, map, named by version and md5) | `Documents\A8PicoCart-builds`; the newest in `build\` too (git-ignored) |
| **The reference for `engine_identity`:** v0.4.2's own ELF | `Documents\A8PicoCart-builds\a8_pico_cart-v0.4.2-b8a18492.elf` (md5 `1ae210ba`) |
| The review of v0.4.2 and the mends: proofs, patches, results (git-ignored) | `.superpowers/review042/` (the review's proofs, `lockstep-a/`); `.superpowers/mend042/design/` (every patch and report; the gates' runbook `gates/REPORT.md` with its scripts); `.superpowers/mend042/v0421/` (the build, every result, `lockstep-bisect/`) |
| Their set-ups on the machines (question 10) | hal9000's WSL: `~/review042a` (2.9 GB, the lockstep, game images among it), `~/mend042-gates`; debianai: `~/mend042-gates`, `~/review042main`, `~/review042ra`, `~/review042rb`; this PC's WSL: `~/mend042-gates` (1.5 GB, the builds) |
| The 7800's work (git-ignored) | `.superpowers/a7800/`: `t/` the pictures of every game against the 7800's (`play.sh`), the time on a simulated M0+ (`arm3.sh`), a field in Altirra (`alt.sh`), the core against Pi7800 (`cmp.sh 3000`), `sheet.png`; `ls/` the whole cart with a game (`prep.sh`, `go.sh`, on debianai; `find.py`, `find.sh`: which pictures the cart left out, every byte checked). `.superpowers/mend044/`: `build.sh`, `static.sh`, `v0428/go2.sh` all the gates |
| The sound and the picture study of 2026-12-28 (git-ignored) | `.superpowers/sound-study/`, `.superpowers/picture-study/`: a `REPORT.md` each |
| WSL `Ubuntu`: v0.4.1's tree and build; v0.4's | `~/music/build/d2`; `~/v040` |
| WSL `Ubuntu`: v0.3.30's clean tree, build and gate logs; an older reference build of `engine_identity` | `~/v0330b` (`src`, `build`, `gates/`); `~/v0327` |
| Studies, prototypes, tools of a session (git-ignored) | `.superpowers/sdd/`, `.superpowers/tools-2026-12-23`; **`.superpowers/tools-2026-12-26`: build, stage and bench a tree, the rerun of hung Altirra cases, tunes through the PC's player (its `README.md`)**; the music's and the 5200's studies: `.superpowers/sdd/2026-12-25-music`, `2026-12-25-a5200`; **`.superpowers/tools-2026-12-24`: the quick build, single runs, margin sweep, trace, flash scripts, the Pico's test programs (its `README.md`)** |
| The tunes on the carts | cart 3: `.superpowers/cart-music-new` (41), the rest from the studies in `.superpowers/sdd/2026-12-25-music/tmp`; cart 2: `.superpowers/cart2-music` (`cart2-music.py`: where each is from) |
| Free Game Boy test ROMs; the cores we took from (git-ignored) | `.superpowers/roms/gb` (`SOURCES.md`); `.superpowers/upstream-2026-12-23` |
| The carts' drives as they were | cart 1: `.superpowers/cart-2026-12-23`, `cart-2026-12-24*`; cart 2: `.superpowers/cart2-2026-12-24`; the NES folder's `.superpowers/cart-backup-2026-12-21` |
| The bench's hosts file | `..\A8PicoCart-release\.superpowers\bench-hosts.json` |
| `source\A8PicoCart-NES` | the NES version's old repository: merged here in v0.3.22, retired |
| `..\A8PicoCart-branches` | old branches' worktrees, history |
