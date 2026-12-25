# A8PicoCart Fu 9000

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too. (The original A8PicoCart board is the same: nothing on the PCB protects those pins.)

![A8PicoCart hardware installed in an Atari 800XL](images/atari-800xl-a8picocart.jpg)

**One cartridge for every Atari 8-bit computer, 400 to XE. It began as a fix, to make the A8PicoCart run on
a 400/800, and that was just the beginning:**

| | |
|---|---|
| 27 November 2026 | **The beginning:** the cart runs on the Atari 400 and 800 |
| 5 December, v0.2.2 (released) | On the XL/XE as on the 400/800: disks through the computer's own OS, ten in a list; a printer to files, a text reader, videos, Remember; cartridges over 128K. 48K for a 32K 400/800 |
| 13 December, v0.3 (released) | One cartridge engine for all machines: 64 types, 2K to 4 MB. The USB drive no longer damages files |
| 24 December, v0.3.26 (in the source) | Three more consoles: NES, Game Boy and Atari 2600 games. Programs to 4 MB, videos on NTSC and PAL, cartridge files known by what is in them |
| v0.3.29 | A fourth console: [Sega Master System games](#master-system-games) in 16 greys, on every machine, 400 to XE; `Z` in a NES or Master System game: the aspect view |

> **In the source, not released: v0.3.26.** It plays games of three
> consoles on the Atari, picture and sound: [NES](#nes-games) in grey,
> [Game Boy](#game-boy-games) and [Atari 2600](#atari-2600-games). All
> three run on the owner's 800, NES games on an 800XL too.

> **A8PicoCart Fu 9000 is a fork of Robin Edwards'
> [A8PicoCart](https://github.com/robinhedwards/A8PicoCart)** (repository
> `robinhedwards/A8PicoCart`; this one is
> [`grimmaceil/A8PicoCart-Fu-9000`](https://github.com/grimmaceil/A8PicoCart-Fu-9000)).
> The hardware, the firmware it builds on and the menu are his; his README
> follows below. Same PCB and purple Pico clone as the original: only the
> firmware changes.
>
> **The release is v0.3** (2026-12-13):
> [`firmware/a8_pico_cart-v0.3-6bdab837.uf2`](firmware/a8_pico_cart-v0.3-6bdab837.uf2),
> md5 `6bdab83777352d39cfa4fbbb391a3d55`, the only firmware file in
> [firmware/](firmware/README.md) (older releases: the repository's tags).
> What it adds to the original: [What the fork adds](#what-the-fork-adds).
> **v0.3.26** (2026-12-24) is in the source, not released, with no firmware
> file yet. Since v0.3 the video player plays any `.A8V` on NTSC and PAL
> Ataris, with packed sound and hi-res grey, and the cart's button during a
> video brings the menu back ([Videos](#videos)); a cartridge file goes by
> its CAR header whatever its name, `.BIN` is listed, and a dump without a
> header gets a list of the types of its size; and the three consoles
> above. Version by version: the [Changelog](#changelog).
>
> **The manual:** [`A8PicoCart Manual.pdf`](A8PicoCart%20Manual.pdf) (every
> key and feature, with screenshots), also chapter by chapter in
> [docs/manual/](docs/manual/README.md), the pages the PDF is made from
> (`tools/mkmanual.py`).
>
> **To flash:** cart out of the Atari, hold the Pico's BOOTSEL button while
> plugging it into a PC by USB, and copy the UF2 to the `RPI-RP2` drive
> that appears. The cart comes back as the `A8-PICOCART` drive: copy your
> `.CAR`, `.ROM`, `.BIN` (from v0.3.5), `.XEX`, `.ATR`, `.XFD`, `.ATX`, `.CAS`, `.TXT` and `.A8V` files
> there (from v0.3.23's source also `.NES`, `.GB`, `.GBC` and `.A26`; `.SMS` in v0.3.29's), in folders if you like, and eject it before unplugging. **Coming
> from v0.2.2, from upstream's firmware or from any build before v0.2.23,
> take the [upgrade steps](#upgrading-to-v03) instead:** the drive is made
> again once before the files go back. Full steps and the md5 check:
> [firmware/README.md](firmware/README.md); how to use it: [Using the Fu
> 9000 firmware](#using-the-fu-9000-firmware).

## NES games

(In the source since v0.3.22. Before that it was a fork of its own,
A8PicoNES, with builds `v0.0.x`: their rows are in
[docs/TEST-LOG.md](docs/TEST-LOG.md).)

Copy `.NES` files to the `A8-PICOCART` drive like any other; the menu lists
them and RETURN plays one on the Atari. The Pico's core 0 runs the NES
(InfoNES, through pico-infones and pico-infonesPlus: [Credits](#credits));
core 1 serves its picture and sound through the cart's video transport to a
6502 player in the Atari's RAM. Every cart feature stays.

- **What plays:** iNES files (`.NES` with the `NES\x1A` header) of mappers
  0, 1 (MMC1), 2, 3, 4 (MMC3), 7 and 66, and since 2026-12-23 of
  [these too](docs/manual/NES-Games.md#cartridge-types), up to 1 MB (1,048,592 bytes), read in place
  from the cart's flash; other files get the menu's message. The picture
  one NES line to one Atari line: 224 lines on NTSC (NES lines 8-231), 239
  on PAL (0-238); across, NES columns 8-247 (240 of 256) to the line's 160
  colour clocks, 3 to 2 (`nes_video.c`); HIP grey (GTIA 9 and 10 on
  alternate fields), about 30 pictures a second (25 on PAL); POKEY sound.
- **On the owner's 800 and 800XL** (NTSC): mapper 0 games (Pac-Man,
  Galaga) up to v0.0.17, 0 underruns; Contra, Super Mario Bros / Duck Hunt
  and Tetris (mappers 2, 66, 1) on the 800 with v0.0.23; Super Mario Bros 3
  (mapper 4) on the 800 with v0.0.26, 15.8 minutes, 0 underruns. The other
  mappers have run only in the host emulator and the simulations. No PAL
  machine has run it.
- **Controls:** two NES pads, port 1's and port 2's.

  | NES | Atari |
  |---|---|
  | d-pad | the stick |
  | A | the trigger |
  | B | SHIFT (pad 1), SPACE (pad 2); a Joy2B+'s button 2 |
  | Select | SELECT (both pads) |
  | Start | START (both pads) |

  `P` pauses and resumes; `S` swaps the two joystick ports, as if the plugs
  were swapped (SHIFT stays pad 1's B, SPACE pad 2's), and back; while SPACE is
  held the Atari sees no other key but SHIFT; `Z` is the aspect view, all 256 columns averaged two
  to one with black at the sides, and back; `ESC` ends the game (the menu again), as does
  the cart's button. Setting keys, for the session (each game starts with
  sticks at 8): `J` a stick, `T` an Atari trak-ball (CX22 or CX80,
  switched to trak-ball), `D` a driving controller (CX20), `1`-`8` an encoder's
  speed (8 moves on every count); with `CONTROL` for port 2. Nothing shows
  on a setting key. The Joy2B+'s button polarity is still to be read on
  the owner's pad (TEST-LOG, v0.0.21).
- **Limits:** grey only; no saves (a game's battery RAM is not kept);
  MMC3's scan line counter is right for the usual setup, the background's
  tiles at `$0000` and the sprites' at `$1000`: a game with them the other
  way round, or both in one, can split its screen on another line; the emulator is always an NTSC NES (`nes_port.cpp`),
  one NES frame an Atari field (60 a second on NTSC, 50 on PAL): a PAL
  game runs a fifth fast on an NTSC Atari, an NTSC game a sixth slow on a
  PAL one; files up to 1 MB; a build with the logs (`A8_LOG=1`, the
  default: `game_open` refuses a game without them).
- **Flash and go back:** no build with it is released; one built from the
  source goes on as any ([firmware/README.md](firmware/README.md)), and the
  Fu 9000's v0.3 UF2 takes the cart back. Neither touches the drive (it
  starts at 1 MB in the flash); v0.3 doesn't list the consoles' files.
- **Built and tested:** [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md), "NES
  games"; what each test checks:
  [tests/README.md](tests/README.md). A build goes on the cart only after its
  [gates](docs/DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart). The plans, a done note on each task:
  `docs/superpowers/plans/2026-12-19-nes-grey-first-build.md` and
  `docs/superpowers/plans/2026-12-21-ram-then-nes-cartridges.md`.
- **Licence:** the NES core is GPL; nothing is published until the owner
  settles the question: [NOTICE](NOTICE), section 8.

## Game Boy games

(In the source since v0.3.23, not released. Runs on the owner's 800.)

Copy `.GB` files to the drive; RETURN plays one. A `.GBC` file plays too if
it also runs on a plain Game Boy, in grey. The Pico runs the Game Boy
(Peanut-GB: [Credits](#credits)) and the Atari shows its four greys, all 160
pixels across, a new picture every field.

| Game Boy | Atari (port 1) |
|---|---|
| d-pad | the stick |
| A | the trigger |
| B | SHIFT; a Joy2B+'s button 2 |
| Select | SELECT |
| Start | START |

| Key | What it does |
|---|---|
| `Z` | The other view: the normal one fills 216 lines, each two Game Boy lines made three, the made-up one a mix of its neighbours in greys of its own with a little dither; the other is the Game Boy's 144 lines as they are, in the middle of a black screen |
| `-` `=` | Darker, brighter: five steps, each game starts at the middle one |
| `P` | Pause; `P` again goes on, and shows what `Z`, `-` or `=` did in between |
| `S` | Swaps the two joystick ports: the stick in port 2 plays; `S` again swaps them back |
| `ESC` | Ends the game: the menu again (the cart's button does too) |

- **What plays:** games without a mapper and with MBC1, MBC2, MBC3 (its
  clock runs while the game does) and MBC5, up to 2 MB, with up to 32K of
  RAM in the cartridge. Also MBC1 multicarts, MMM01, HuC1, HuC3 (its clock
  stands still, no infrared), Wisdom Tree's and M161, tried only on made-up
  cartridges and mooneye's test ROM, never on a real one's dump.
- **Not there:** saves (a game's battery RAM is lost at `ESC`), Game Boy
  Color, the link cable, bigger games, the last mappers (MBC6, MBC7, TAMA5,
  the camera), and changes a game makes inside a line.
  The menu says why it refuses a file.
- **Speed:** a Game Boy frame an Atari field: right on NTSC, a sixth slow
  on PAL.
- **Sound:** the four channels as one level a scan line on POKEY.
- Like the NES it needs a build with the logs; `/GBTIME.TXT` on the drive
  has the last game's frames, times and underruns.

## Atari 2600 games

(In the source since v0.3.23, not released. Runs on the owner's 800.)

Copy the cartridge files to the drive as they are: `.BIN`, `.ROM` or
`.A26`. RETURN on an `.A26` plays it; for a `.BIN` or `.ROM` the menu lists the
Atari computer's cartridge types too, and RETURN on `Atari 2600`, first for most
games (v0.3.24), plays it. A 2600 file doesn't say which cartridge it is
from: the cart finds out by its size and content.

It plays in full colour: the 8-bit Atari's GTIA has the 2600's own
128 colours, four of them on a line, a new four on each. The core follows
Pi2600: [Credits](#credits).

| 2600 | Atari |
|---|---|
| Joysticks | the sticks and triggers, ports 1 and 2 |
| A second button | a Joy2B+'s button 2; SHIFT (port 1), SPACE (port 2) |
| A third button | a Joy2B+'s button 3 |
| Paddles | paddles, nothing to switch on |
| RESET (it starts most games) | START |
| SELECT | SELECT |
| Difficulty left, right | `L`, `R`: each press flips it; both start at B |
| Colour or black and white | `C`; it starts at colour |
| | `S` swaps the two joystick ports, as if the plugs were swapped, and back |
| | `P` pauses and goes on; `ESC` ends the game, as the cart's button does |

- **What plays:** 2K and 4K, F8, F6, F4 and EF (with the extra 128 bytes of
  RAM or without), FA, E0, E7, FE, 3F up to 512K, UA, 0840, CV and DPC
  (Pitfall II), told apart by size and content.
- **Not there:** a fifth colour in one line (it shows as one of the four),
  the black comb at the left of some games where no colour is free for it,
  the Supercharger, ARM cartridges, 3E, the keypads, the light gun. In
  Omega Race SHIFT or a Joy2B+ is the second button, not CBS's Booster Grip
  itself; homebrew made for that grip only sees a Joy2B+ as both buttons held.
- **NTSC and PAL:** 224 lines on NTSC, 239 on PAL. The cart knows a PAL
  game by its lines and changes its colours to the machine's. A 2600 frame
  an Atari field: an NTSC game runs a sixth slow on a PAL Atari, a PAL game a
  fifth fast on an NTSC one.
- **Sound:** the 2600's two voices, a level a scan line each.
- Like the NES it needs a build with the logs; `/A26TIME.TXT` on the drive
  has the last game's frames, times and underruns.

## Master System games

(In the source since v0.3.29, not released yet; tried on an 800.)

Copy `.SMS` files to the drive, unzipped; RETURN plays one, on a 400/800 and
an XL/XE alike. The Pico runs the Master System (this fork's own code:
[Credits](#credits)) and the Atari shows it as it shows the NES: 16 greys,
about 30 pictures a second, all 192 lines.

| Master System | Atari |
|---|---|
| d-pads | the sticks, ports 1 and 2 |
| Button 1 (START in most games) | the trigger |
| Button 2 | SHIFT (pad 1), SPACE (pad 2); a Joy2B+'s button 2 |
| PAUSE, RESET on the console | START, SELECT |
| | `Z`: the aspect view, as in a NES game, and back |
| | `S` swaps the two joystick ports, as if the plugs were swapped, and back |
| | `P` pauses and goes on; `ESC` ends the game, as the cart's button does |

- **What plays:** games up to 1 MB on Sega's, Codemasters' and the 4 PAK's
  cartridge types. On a PC 332 of the 334 games tried show a picture; on a
  simulated Pico none of the 24 tried was late. Nobody has played one
  through.
- **Not there:** colour, saves, FM sound, the light gun, the paddle, the
  sports pad, the SG-1000's kind of picture; Game Gear games.
- **Speed:** a frame an Atari field: a PAL game runs a fifth fast on an NTSC
  Atari, any other a sixth slow on a PAL one.
- Like the NES it needs a build with the logs; `/SMSTIME.TXT` on the drive
  has the last game's frames, times and underruns.
- **More:** [the manual's page](docs/manual/Master-System-Games.md);
  [the design](docs/superpowers/specs/2026-12-23-sms-design.md).

## What the fork adds

![The v0.3 menu after power-on, on an 800XL](images/manual/menu-root.png)

Everything below is in v0.3 (videos on PAL: v0.3.1; cartridge files by
content: v0.3.5) and not in the original
A8PicoCart (upstream's last firmware, 2023-10-29).

### The Atari 400 and 800

Where the fork began. The original works on the XL/XE only; the fork runs on the 400 and 800
too, every feature below included.

- **The bus timing of a 400/800.** On those machines cartridge pin S
  carries RASTIME, not PHI2: the cart measures pin S at start-up, times
  each bus cycle from its fall, and at every menu start **scans for the
  sample point** that reads clean on that machine and uses the middle of
  it. The menu re-sends any command the cart missed. Details: [The 400/800
  port](#the-400800-port).
- **A faster start after power-on** (a 400/800 looks for a cartridge
  ~30-40 ms after power-on), and **RD4/RD5 driven at 12 mA** against the
  800's 680-ohm pull-downs.
- **48K for a 32K 400/800.** If the menu finds no RAM at $8000-$BFFF (an
  800 with two 16K cards, for example), the cart is that RAM ("bank 3"):
  for disks, XEX files and `X`, and under a cartridge wherever the
  cartridge shows nothing. `K` switches it off and on.
- **Two compatibility patches** for images a 400/800's OS wouldn't start
  ($FF at $9FFC for 16K images with 0 there; $FF at bank 3's $BFFC under
  an image at $8000 only): applied only where needed, and documented in
  [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md), "Compatibility patches".

### Cartridges

- **One engine for every cartridge, 2K to 4 MB, on every machine.** The
  original copied an image of up to 128K into the Pico's RAM and served it
  on the XL/XE. The fork serves every image from the cart's flash, through
  a 16K buffer in RAM for the bank in sight, by the same code on a 400/800
  and on an XL/XE (`bc800.S`); the machines differ only in the bus timing.
- **30 more CAR types**, 64 in all. New in the fork:

  | CAR type | Cartridge | Sizes |
  |---|---|---|
  | 23, 24, 25 | XEGS | 256K, 512K, 1 MB |
  | 36, 37, 38 | Switchable XEGS | 256K, 512K, 1 MB |
  | 67 | XEGS 64K, banks 8-15 | 64K |
  | 30, 31, 32, 64 | MegaCart | 256K, 512K, 1 MB, 2 MB |
  | 61 | MegaMax | 2 MB |
  | 63 | Flash MegaCart | 4 MB |
  | 42 | Atarimax 1 MB Flash (old) | 1 MB |
  | 75 | Atarimax 1 MB Flash (new) | 1 MB |
  | 55, 56 | SIC! | 256K, 512K |
  | 104-111 | J(atari)Cart | 8K, 16K, 32K, 64K, 128K, 256K, 512K, 1 MB |
  | 69, 70 | aDawliah | 32K, 64K |
  | 21 | Right slot 8K | 8K (400/800 only; the cart in the left slot: it works from there) |
  | 59 | Right slot 4K | 4K (400/800 only; the cart in the left slot: it works from there) |
  | 53 | Low bank 8K | 8K |

  The original's 34 types (1, 2, 3, 8-15, 17, 18, 22, 26-29, 33-35, 39-41,
  43-46, 50-52, 54, 57, 58) are all kept, now on the 400/800 as well.
  Up to v0.3.4 `.ROM` files without a header are typed by their size, as
  in the original (8K, 16K, 32K XEGS, 64K XEGS, 128K XEGS). Which types have been on a real
  machine so far: [docs/cart-survey.md](docs/cart-survey.md) (53, 59, 69
  and 70 only in the bus simulation: no image to try).
- **Cartridge files by what is in them** (v0.3.5, in the source; the
  user's `.BIN` and `.ROM` files work on a real Atari, 2026-12-19). The
  menu lists `.BIN` beside `.CAR` and `.ROM`. A CAR
  header is used whatever the file is called. A dump without one shows
  the types of its size that run on that machine, the cart's guess first
  (8K and 16K standard, 64K Williams, 32K and 128K-512K XEGS, 1 MB AtariMax 8 Mbit old, 2 MB
  MegaCart), then the most common types first (v0.3.25), and RETURN or fire starts the highlighted one; 4 MB has
  one type and starts at once. Up to 512K the last line is `Atari 2600`
  (v0.3.23: [its games](#atari-2600-games)). Remember keeps the type picked.
  From v0.3.9 (not on a real Atari yet) types that run alike are one
  choice (XEGS with Switchable XEGS, Standard 16K with MegaCart 16K, two
  pairs of twins: a 64K dump has 9 choices, was 11), under the inverse
  header `Select ROM/BIN type`; from v0.3.10 each type keeps its own line,
  a choice's lines highlighted together and moved through as one.
  [docs/manual/Cartridges.md](docs/manual/Cartridges.md#car-rom-and-bin-files).

### Disks, tapes and programs

- **Disk images on every machine: ATR, XFD and protected ATX.** The
  original's ATR mode worked on the XL/XE only, through a patched OS
  loaded into the RAM under the OS ROM. The fork traps the computer's own
  disk routine (SIO) from the cart's $D5xx window: no Atari RAM used, any
  OS. ATX images load at a real drive's pace, because the timing is the
  protection.
- **Up to four drives (D1:-D4:) and a list of ten disks**, chosen in the
  menu (`>` and `<`). D1: goes through the list in turn: **hold SELECT**
  for the next disk, and for many programs the cart **flips by itself**
  when the program looks for something that isn't on the disk.
- **BASIC as a switch in the menu** (tap OPTION) for disks and `X`: off
  unless switched on, so games that need it off just run. On a 400/800
  and a 1200XL, which have no BASIC built in, the cart shows an 8K BASIC
  image from `/BASIC-ROM` on its drive.
- **`X` boots the Atari with no cartridge image** (the printer and BASIC
  still work).
- **Cassette images (`.CAS`)**: tapes in one part and in two load from the cart, without the wait for a real tape's leader (two parts: v0.3.34 on, tried on an 800).

### Printer, text, videos, Remember

- **A printer:** what a disk program (or one started by `X`) prints to P:
  goes to text files on the cart (`/PRINTER/TEXTFILE0001.TXT`, ...), a
  file per print; with the switch off (`P`), P: goes to a real printer on
  the SIO bus.
- **A text reader:** `.TXT` files open in the menu, print files included.
- **Video clips with sound (`.A8V`)**, and the converter that makes them
  from any clip (Windows, Linux, macOS): on NTSC machines in v0.3; in
  v0.3.1 any file on NTSC and PAL machines (and on a mixed one, an NTSC
  ANTIC with a PAL GTIA or the other way round; a SECAM machine plays as
  PAL), at the right speed and pitch on all (the cart measures the
  machine's field time), a file of the other standard with the machine's
  nearest colours:
  [Videos](#videos), [video/README.md](video/README.md).
- **Remember** (`R`): after a power-on the cart starts by itself what was
  started last, with the same drive list and switches.

### The menu

- A banner with the fork's name and the version.
- **Both joystick ports** (the original: port 1), the stick's right and
  left as a page on and back, and on a list's first entry the stick's left
  as `B` (up a folder).
- The switch line at the bottom (`Option=BASIC P=PRINTER R=REMEMBER
  K=48K`): each word in inverse while on (K=48K on a 32K 400/800 only);
  the drive list's place left of each name.

### The USB drive

- **It no longer damages files.** Upstream's flash layer gave the drive
  116 sectors more than the flash has room for; on a much-used, nearly
  full drive a write could land on another file's sector, without an
  error. The drive is now 30,600 sectors, and a write that finds no room
  fails with a write error on the PC. (This is why the drive must be made
  again once when upgrading: [the steps](#upgrading-to-v03).)
- A new drive gets the folders `/BASIC-ROM` and `/PRINTER`.

### Diagnostics

- **On the Atari:** `?` in the menu shows the bus timing and the sample
  point scan's map, and (twice) the RAM probe. `/TIMING.TXT` on the cart's drive logs the
  bus timing of every menu start.
- **Over USB serial** (any terminal, any speed; the original's port only
  echoed): `?` the boot diagnostics and the flash chip's ID, `F` a flash
  read test, `T` a flash byte test, and `B` a restart into the bootloader,
  so flashing needs no BOOTSEL.

### Tests and docs

- The firmware runs in an RP2040 emulator against simulated XL/XE and
  400/800 buses (516 runs, and 94 that play videos and the consoles' games), the
  disk, tape and cartridge modes in Altirra with the real OS ROMs (200 cases), plus unit tests; every
  loop with timing is checked instruction by instruction against the build before. [tests/README.md](tests/README.md).
- Where the project stands and what is open: [docs/HANDOFF.md](docs/HANDOFF.md). The record, every
  hardware result, the development guide: [docs/README.md](docs/README.md).

## What was tested

**v0.3 is test build v0.2.32 under its release name:** the same code (the
two builds' symbols are identical; only the version text and the build
date differ). On the user's 800 (OS rev. B NTSC, 32K in two RAM cards plus
the cart's bank 3) and 800XL (64K, XL OS rev. 2), 2026-12-13:
**everything the user tried works on both machines**, the games put on
the cart for the test included (five disks: Mr. Robot, Zaxxon, Airwolf,
Arkanoid, Elite). The one failure, Galaxian, was a blank image (8 KB of
$FF), not the cart. Before it: the long big-cartridge tests with bank 3 on
and off, disks and a tape on the 800, and Street Fighter II (sf2, Flash
MegaCart 4 MB) on the 800XL, whose corrupt text was fixed in the builds
of 2026-12-12 ([docs/TEST-LOG.md](docs/TEST-LOG.md)). **The v0.3 UF2
itself** (2026-12-13): `v0.3` in `/TIMING.TXT`, a few cartridges, a few
disks and a cassette work, sf2 on the 800XL, the memory test with bank 3
on the 800.

The release before, v0.2.2, was reported working on the Atari 400, 800,
XL and XE (2026-12-05). The cartridge engine of v0.3 has been tried on the
800 and the 800XL, and by a user on a 48K Atari 400 ([issue 1](https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues/1):
"it ran everything I tried", 1 MB cartridges too); not on an XE. The
printer, the text reader and Remember were last tried on 2026-12-01.

**The video player in the source has played on the user's NTSC 800 and
800XL** (2026-12-19): clips on v0.3.3 to v0.3.5, the packed sound and the
hi-res grey (mode 2) included; on v0.3.7 RESET during a video started the
clip again (the 800XL); on v0.3.8 the cart's button during a video brings
the menu back by itself, on both machines. **No PAL, mixed or SECAM
machine has run it** (none among the user's): those are tried in
simulation only. What it passed there, 2026-12-14/15, again 2026-12-18
after a round of fixes, and for v0.3.8 on 2026-12-19: the host tests
(`tests/run_tests.sh`: the player on simulated NTSC, PAL and mixed
machines, 997 runs for v0.3.8), the real firmware on both simulated cores
playing clips on an NTSC, a PAL and both mixed machines, with controls
that must each fail for their own reason (`tests/sim/video_sim.mjs`), and
the 6502 player on the MiSTer core's logic in GHDL, NTSC and PAL
(`tests/ghdl`). [docs/TEST-LOG.md](docs/TEST-LOG.md).

**Since v0.3, in the source, on the same two machines** (2026-12-19 to 2026-12-23):

- Cartridge files without a header: `.BIN` and `.ROM` files work (v0.3.5); the right type is
  highlighted (v0.3.24). v0.3.25's list (the most common first) is on the cart, not tried yet.
- XEX files from flash, to 4 MB: every one tried works on the 800XL (v0.3.19), Blue Max and Alien Swarm
  on the 800 (v0.3.21). Those that fail on an 800 are made for an XL/XE's memory.
- NES games: Super Mario Bros 3 on the 800 for 15.8 minutes, no picture late (v0.0.26); Contra, Super
  Mario Bros / Duck Hunt, Tetris, Galaga and Pac-Man too. Game Boy and Atari 2600 games on the 800:
  "Everything is working well" (v0.3.23), the console keys right (v0.3.24).
- Mr. Robot (a disk) stands still without its player if ESC was the last key pressed before it started: that is
  its pause, from a drive too. Press any other key; the menu asks for RETURN first.

Each feature's last result, machine by machine: [docs/400-800-PORT.md](docs/400-800-PORT.md#status).

## Known issues and limits

- **Games written for an XL/XE's memory don't run on a 400/800**, from
  this cart or any other: Flicky and sf2 switch the OS ROM out for the RAM
  under it, which a 400/800 doesn't have. **Prince of Persia needs 128K**
  (a 130XE or an upgraded XL/XE), so it runs on neither a 400/800 nor a
  64K XL.
- **Disks:** programs with their own disk loader (custom SIO code, fast
  loaders, much copy protection) can't be served from the cartridge port
  on any Atari: use an SIO device (SIO2PC, FujiNet, SDrive) for those.
  Disks that replace the computer's serial interrupt handler (Ali Baba and
  the Forty Thieves) don't load past their first part yet. Disks that need
  BASIC run on a 400/800 too, with the menu's BASIC switch and an 8K BASIC
  image in `/BASIC-ROM` (Alice in Wonderland on the 800).
  ([docs/atr-survey.md](docs/atr-survey.md))
- **Tapes:** a tape in two parts is not tried on an XL/XE yet, and a program that
  reads the tape without the OS's SIO can't load its second part.
- **Videos:** v0.3 plays them on NTSC machines only, and refuses a file of
  today's converter (`A8V: a newer version`). The source (v0.3.3 and
  later: today's converter writes packed sound) plays every file on both
  standards; on the other standard's machine the cart converts the
  colours as it plays (close, not exact). A SECAM Atari plays a video as
  PAL, in SECAM's colours; with the SECAM GTIA (the FGTIA; some have a PAL
  one) the pictures' brightness lines get 8 brightnesses of 16 (the
  Altirra Hardware Reference Manual; not tried).
- **The cart's button on a 400/800 with less than 48K** can lock a
  cartridge game until a power cycle ([The cart's
  button](#using-the-fu-9000-firmware), below).
- Everything else that is open: [docs/HANDOFF.md](docs/HANDOFF.md#open).

## The 400/800 port

The fork's first step, and the ground for the rest: the same timing work carries the cartridge engine, the
videos and the consoles' games on every machine.

**Why the original fails on a 400/800.** On the XL/XE, cartridge pin S is
PHI2, the clock the cart times every bus cycle from. On a stock 400 or 800,
pin S carries **RASTIME** instead (400: Z104C on the motherboard; 800: the
personality board): NAND(PHI1, PHI2 delayed ~100ns by an LC delay line).
It falls when PHI2 falls, is low for only ~100ns, and is high for the rest
of the cycle. The firmware took its rise for "PHI2 high", ~100ns into PHI1,
and read the address bus and S4/S5/CCTL before they had settled. The result
was wrong bytes, missed menu commands, and the cart driving the data bus
during CPU writes to RAM: the garbled menu, freezes and crashes reported on
400/800s.

**What the firmware does now**
- At start-up it measures pin S. PHI2 is low half the cycle; RASTIME is
  low for under a third. On a 400/800 it times each bus cycle from the pin S
  fall (= PHI2 falling) and reads the bus ~200ns later, when the address is
  valid, putting data on the bus as early as the XL/XE code does
  (`bus_timing.h`, `cart_engines.h`).
- It serves the menu sooner after power-on. A 400/800 releases reset ~30-40ms
  after power-on and looks for a cartridge at once, while the Pico spent tens
  of ms copying and clearing RAM before `main()` at its slow boot clock.
  That work is now done after the clock is raised (`memmap_custom.ld`).
- It drives RD4/RD5 at 12mA. The 800 pulls them down with 680 ohms
  (R108/R109), more than the Pico's default 4mA can hold high comfortably.
- At menu start, on a 400/800, it **scans its bus sample point** with the
  menu's help (the menu echoes test reads back) and uses the middle of the
  window that works on that machine (the 800: 53 core cycles, 212 ns after
  PHI2's fall). On an XL/XE the scan is a measurement only (the map in `?`
  and `/TIMING.TXT`); the sample point there is fixed at the same 53.
  The menu re-sends any command the cart missed.
- **Disk images through the OS's own SIO routine.** Upstream's XL/XE ATR
  mode loaded a patched OS into the RAM under the OS ROM, which a 400/800
  doesn't have and which XL/XE programs may want. Now the cart traps the
  ROM OS's own SIO routine (through VIMIRQ) on all machines, with the
  trap's code in the cart's $D5xx window: no Atari RAM used, no OS ROM
  needed in the firmware. The Pico's second core serves the bus while the
  first reads and writes the image. See [docs/atr-400-800.md](docs/atr-400-800.md).

**On an XL/XE** the cartridges run on the same engine as on a 400/800
(`bc800.S`) since v0.2.19; upstream's cartridge loops are gone. Only the
menu's bus loop and the XEX loader's are upstream's, instruction for
instruction, at v0.3 (`tests/xl_identity.sh`); since v0.3.14 the XEX loader reads from flash, by a loop
of the fork's own.

A 400 or 800 with the "PHI2 on pin S" modification (or an Incognito/RAMROM
board that provides PHI2) is detected as an XL and works as one. The whole
story, the hardware findings and the open work:
[docs/400-800-PORT.md](docs/400-800-PORT.md).

**Credits.** A8PicoCart by Robin Edwards (electrotrains); XEX loader and
OS modifications by Jonathan Halliday; Altirra LLE OS by Avery Lee, used
by upstream's XL/XE ATR mode (no longer in this fork; see Credits below).
This fork, A8PicoCart Fu 9000, by grimmaceil, developed with
Claude (Anthropic). Upstream states no licence: it is credited and linked. The NES, Game
Boy, Atari 2600 and Master System emulators stand on other people's work: see Credits
below and [NOTICE](NOTICE). Citation:
[CITATION.cff](CITATION.cff); sources:
[docs/400-800-PORT.md#references](docs/400-800-PORT.md#references).

**Development and tests.** The development environment (Pico SDK 1.5.1,
CMake, the Arm GNU toolchain, MADS, Node, Altirra), how to build the
firmware and the menu ROM, every test suite and how to run it, and how to
flash and diagnose a cart: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
What each test checks: [tests/README.md](tests/README.md). The full
attribution list is under [Credits](#credits) below.

## Using the Fu 9000 firmware

How to use what the fork adds, as of v0.3 (videos, cartridge dumps without a header and the consoles' games: v0.3.26, in the source). The full manual, with every
key, the screens and every message: [docs/manual/](docs/manual/README.md)
(also as [`A8PicoCart Manual.pdf`](A8PicoCart%20Manual.pdf)).

### Upgrading to v0.3

From v0.2.2, from upstream's own firmware, or from any build before
v0.2.23 (their drive has 30,716 sectors; v0.3's has 30,600), the drive
must be made again once:

1. **Copy everything off the cart's drive** to the PC. (A file the old
   drive already damaged stays damaged in the copy: take a file you doubt
   from its original.)
2. **Flash** v0.3 ([firmware/README.md](firmware/README.md), "Flashing",
   steps 1-3; copy no files yet).
3. **The flash reset:** with the cart in the Atari, hold fire on joystick 1
   while switching the Atari on, then press `R` at `Reset flash memory?`.
   This erases the cart's drive.
4. **Copy everything back** (the cart on USB again).

From v0.2.23 or later, flashing is enough: the files stay.

### Keys and features

- **The menu.** RETURN or the fire button starts the highlighted file. Up
  and down: the arrow keys, `-` and `=`, or the stick (a joystick in port 1
  or 2). A page on and back (17 files): `*` and `+`, the cursor right and
  left keys, or the stick right and left; on the first page's first entry
  of a folder or a search's list the stick's left goes back, as `B`. `B` goes up a folder, `Esc` searches, `X` boots the
  Atari with no cartridge image (the printer and BASIC below still work).
  The switches on the bottom line (BASIC, PRINTER, REMEMBER, and 48K on a
  32K 400/800) show their word in inverse while they are on. Letter keys
  work unshifted only.
- **BASIC: tap OPTION in the menu.** For disk images and `X`. Off when the
  cart starts (unless Remember kept it on), so games that need BASIC off
  just run (no need to hold OPTION). On an XL/XE it is the built-in BASIC. On a 400/800 or a 1200XL,
  which have no BASIC built in, put an 8K BASIC image in the folder `/BASIC-ROM` on the
  cart's drive (the first `*.rom`, else `*.bin`, else `*.car`, and only
  then its size is checked: keep one image there; the folder is made when
  the cart is on USB) and the cart shows it to the Atari.
- **Disks: `>` and `<` make the drive list.** `>` (or INSERT) adds the
  highlighted `.ATR`, `.XFD` or `.ATX` image to the list, `<` (or CLEAR)
  takes the last one off; the list's place shows left of each name. Up to
  ten disks: the first four are D1: to D4:, and **D1: goes through all of
  them in turn** (the others, ` 5:` to ` 0:`, are D1:'s later disks).
  RETURN boots D1:; with an empty list, the highlighted image alone.
  To change the disk in D1: for a program that asks for the next one,
  **hold SELECT** while it reads the disk again. For many programs the
  cart **flips by itself** when the program looks for something that isn't
  on the disk (a DOS 2 file search that reaches the directory's end, a
  read that is repeated after a pause, an empty sector that another disk
  has). A save disk in D2: stays where it is. Disk images work through the
  computer's own disk routine (SIO): programs with their own disk loader
  can't be reached from the cartridge port.
- **Protected disks (`.ATX`)** are listed and started like ATRs, read-only,
  and load at a real drive's speed, because the timing is the protection.
- **Cassette images (`.CAS`):** boot tapes load on real machines, a record at a time from flash. A program that reads its second part through the OS gets it from the cart (v0.3.34 on).
- **Printer: key P.** With PRINTER on (the default) what a disk program
  (or one started by `X`) prints to P: goes to the cart (cartridges, XEX
  files and tapes print to the SIO bus), **a file per print**: `/PRINTER/TEXTFILE0001.TXT`,
  `TEXTFILE0002.TXT`, ... A new file starts with the first print after a
  program is started, and after 10 seconds without printing. With PRINTER
  off, P: goes to the Atari's own SIO bus (a real printer). The switch is
  kept through RESET and the cart's button; with Remember on, over
  power-off too.
- **Text files (`.TXT`)** open in the menu: RETURN or fire opens, `-` and
  `=` or the stick move a line, `+` and `*` or the stick left and right a
  page, `Esc` or fire goes back to the list. The print files are text
  files, so a print can be read on the Atari.
- **Videos (`.A8V`)**: see [Videos](#videos) below.
- **Games of other consoles** (in the source): [NES](#nes-games),
  [Game Boy](#game-boy-games) and [Atari 2600](#atari-2600-games), and as an experiment the
  [Master System](#master-system-games), above.
- **Remember: key R.** With REMEMBER on, the cart starts by itself, after
  a power-on, what was started last, with the same drive list and
  switches. The cart's button forgets it.
- **Cartridges over 128K** run on every machine (on the 800 with the
  right slot empty): Atarimax 1 MB, MegaCart 256K to 2 MB, MegaMax 2 MB
  (CAR types 30, 31, 32, 42, 61, 64, 75), XEGS and switchable XEGS 256K to
  1 MB (23-25, 36-38), SIC! 256K and 512K (55, 56), J(atari)Cart 8K to
  1 MB (104-111), aDawliah (69, 70), XEGS 64K banks 8-15 (67) and Flash
  MegaCart 4 MB (63); also Right slot 8K and 4K and Low bank 8K (21, 59,
  53; the right-slot ones on a 400/800 only, the cart in the left slot). Not every type has been on a
  real machine yet: [docs/cart-survey.md](docs/cart-survey.md).
- **Cartridge dumps without a header** (v0.3.5): RETURN on a `.ROM`,
  `.BIN` or `.CAR` without a CAR header lists the types of its size that
  run on the machine and `Atari 2600` (v0.3.23), the cart's guess first (v0.3.24: by the
  start block an Atari cartridge has; without one `Atari 2600`; a NES or Game Boy header plays at once), under the inverse header `Select ROM/BIN type` (v0.3.9;
  before it `[Pick cart type]` on the help line); from v0.3.9 types that run alike are one choice
  (v0.3.10: their lines, `XEGS 64K (13)`, `Switchable XEGS 64K (34)`,
  `XEGS 64K banks 8-15 (67)`, under one highlight). RETURN or fire starts the
  highlighted type, `Esc`, `B` or the stick left on the first row go back
  to the folder. A file with a header starts as its header says, whatever
  its name. With Remember on, a power-on starts the file as the type
  picked, with no list.
- **The drive** is 30,600 sectors from v0.2.23 (the fix for upstream's
  flash layer): after flashing over an older build it must be made again
  once, by the [upgrade steps](#upgrading-to-v03). Until then a
  write that finds no room fails (a write error on the PC) and never lands
  on another file.
- **A 400/800 with 32K gets 48K by itself.** If the menu finds no RAM at
  $8000-$BFFF (an 800 with two 16K cards, for example), the cart is that
  RAM for disk images, XEX files and `X`, and under a cartridge wherever
  the cartridge shows nothing: "K=48K" shows at the end of the
  switch line, "48K" in inverse while it is on. **K** switches it off (the mark in
  normal video) and on again; if it can't come on the mark stays normal,
  and `?` twice shows why. A 48K machine and the XL/XE show nothing and are
  not changed.
- **Atari 800: the cart goes in the left slot only**, never the right (the
  right slot fries the Pico: the warning at the top), and **the right slot
  must stay empty** while this cart is in the left one (see the note above: the cart's pin on RD4 can be
  damaged).
- **The cart's button** (see [Reset button](#reset-button)) brings the menu
  back from a running program: press it, and if the menu doesn't come by
  itself, press RESET on the Atari. It also switches Remember, BASIC and
  the drive list back to their defaults; the printer switch stays.
  **On a 400/800 with less than 48K** (an 800 with its third RAM card out,
  which is how bank 3 RAM is used, or a 16K 400/800) **a cartridge game,
  and a disk program that uses bank 3's RAM, usually lock up at the button
  and need a power cycle.** The button switches the whole Pico off until
  ~20 ms after it is let go: for that time nothing answers at $8000-$BFFF,
  where the cartridge (or bank 3's RAM) was, and the 6502 runs whatever the
  empty bus gives it until it meets an opcode that stops it. With 48K the
  RAM there keeps it going until the menu is back. Keep the press short; on
  a 32K 800, prefer power off/on to the button for cartridge games. The
  cartridge slot has no reset line, and the button is on the Pico's RUN
  pin, so the firmware can't change this (only a button on a spare pin
  could: GPIO 28 and 29 are free). The cart's own menu runs from the
  cart's ROM too, so on such a machine the button there can also need a
  power cycle. **Two spare pins, GPIO 28 and 29, are kept free for soft
  buttons** that the firmware would read (a button to GND, the internal
  pull-up): not fitted, no hardware changes for now.

What these build on: the cartridge, its menu and the XEX loader are Robin
Edwards' and Jonathan Halliday's (below); the big carts follow
ziggystar12's method in ascrnet's fork; ATX is Jorge Cwik's VAPI format
and CAS is Ernest R. Schreurs' cassette format, both read from their
public descriptions, with Altirra (Avery Lee) as the reference our tests
compare with. The full list is under [Credits](#credits).

## A8PicoCart (UnoCart on a Raspberry Pi Pico clone)

The A8PicoCart is a multi-cart for the Atari 8-bit (XL/XE) which you can make at home with only basic soldering skills.
It is based on my earlier UnoCart design but uses a very inexpensive Raspberry Pi Pico clone (£2-3) for an easy build.

When plugged into a PC by USB it becomes a Mass Storage device allowing ROM/CAR/XEX & ATR files to be copied to the cartridge.
When plugged into an Atari these files are shown on the menu and the device will either emulate the selected cartridge type or
act as a XEX file launcher. It also has (very) limited support for ATR files allowing you to do some programming and save your
work to an ATR file.

This page contains everything you need to build the project - firmware to flash to your purple Pico clone, Kicad PCB design files to make a PCB and 3d print files for a nice case. The source code for everything is also here. There is also a manual detailing the full capabilities of the cartridge.

If you build an A8PicoCart consider donating to help fund this and my future projects:

<a href="https://www.paypal.com/donate/?hosted_button_id=L92YLK2PJH4Z2" target="_blank"><img src="./images/githubbutton_pp.svg" height="30px"/></a>
(Robin Edwards' own donation link, from his original A8PicoCart README: it goes to him, for the A8PicoCart hardware and original firmware.)

<img src="./images/800xl.jpg" alt="Cased A8PicoCart in a 800xl" width="600">
<img src="./images/manual/menu-root.png" alt="The A8PicoCart Fu 9000 v0.3 menu" width="600">

## Quick Start

Get yourself a purple Raspberry Pi Pico clone (see [this thread](https://forums.raspberrypi.com/viewtopic.php?t=337976) for details) and order a PCB using the KiCad board files provided. You have a choice of two PCB designs - the XE design is for use uncased, with the Pico on the top surface. The XL/XE version is desgined to be mounted in a case (though can be used uncased too) with the Pico on the bottom/back surface. Once you have the Pico clone and PCB, solder the pico as pictured below, depending on your PCB version. Program the firmware onto the device by pressing BOOTSEL on the board and connecting to USB on a PC and drag the firmware (UF2 file) onto the device. It should then remount as A8-PICOCART so you can copy Atari CAR & XEX files to it. Unmount, then plug into your Atari and play! Optionally solder a reset button to reset back to the menu.

**Note**: this project does not work with the official green RPi Pico board. Although the official board has the same
number of physical pins (and will therefore fit in the PCB) - the actual pin functions are different and attempting to use
it may damage the Pico and/or your Atari. The purple clones are cheaper and have a greater number of usuable GPIO pins - 
this is required for the cartridge port emulation to work.

**Warning**: always disconnect from PC/USB before plugging into your Atari or you will damage your Atari and/or PC. This warning mainly
applies to the XE/uncased version of the PCB. The newest version of the XL/XE board makes it physically impossible to connect USB when the
cartridge is inserted in an Atari.

<img src="./images/pcbs2.jpg" alt="Purple Pico mounted on the PCBs" width="600">
<img src="./images/USB_mode.png" alt="USB Mass Storage mode" width="600">

## Videos

The cart plays short video clips with sound, on NTSC and PAL machines alike (v0.3.1 and later, in the source; the released v0.3: NTSC machines and its own files only; on real hardware so far the user's NTSC 800 and 800XL, no PAL machine). Copy an `.A8V` file to the cart's drive like any other file: the menu lists it, RETURN plays it, and any key, START, SELECT, OPTION or the fire button of either joystick goes back to the menu. RESET starts the clip again; the cart's button during a clip brings the menu back by itself (v0.3.8; before it the Atari locked up until switched off and on). A file made for the other standard plays too, at the right speed and pitch: the player measures the machine (its ANTIC chip says how many lines a TV field has, its GTIA chip whose colours it shows, so a mixed PAL/NTSC machine plays too, and a SECAM one plays as PAL), the cart measures how long its fields take (the mean of 16) and fits the sound to that, and each picture comes in with its sound. Its colours are true only on the standard it was made for (`--standard pal`); on the other the cart looks up the machine's nearest hues, an approximation.

- **Try it:** [video/SAMPLE.A8V](video/SAMPLE.A8V) in colour and [video/SAMPLE GREY.A8V](video/SAMPLE%20GREY.A8V) in the sharper grey (v0.3.3 or later).
- **Make your own** from any clip your PC can open (mp4, avi, mov ...): the scripts in [tools/a8video](tools/a8video/) set up what they need on the first run (Python 3 is the only thing to install; ffmpeg, for the sound, is optional).

  Windows (PowerShell, from this folder; or drag the clip onto `tools\a8video\convert.bat`):

      .\tools\a8video\convert.ps1 MYCLIP.mp4 -Start 5 -End 20

  Linux / macOS:

      tools/a8video/convert.sh MYCLIP.mp4 --start 5 --end 20

  It writes `MYCLIP.A8V`; copy it to the cart's drive. A picture takes about 0.06 to 0.08 seconds to make, so a minute of video (1,798 pictures at 29.97 a second) takes 2 to 3 minutes (the first run with a palette also builds a 33.5 MB table, 15 to 40 seconds, kept in the temp folder): keep clips under a minute or so (a file is about 30 to 100 KB a second, and the drive is about 15 MB). Options (`-Preview`/`--preview`, `-Grey`/`--grey` for black and white at twice the rows: 16 greys, 75 x 192, the sharpest picture; `--standard pal` for a PAL Atari's colours) and details are in [tools/a8video/README.md](tools/a8video/README.md).
- **Frames:** the file has the clip's own frames, each once. A clip up to 29.97 frames a second (NTSC file) or 25 (PAL file) keeps every frame (15 stays 15, in a smaller file but not half: the sound stays, and each picture, stored as its difference from the one before, costs more; a made-up clip at 14.99 a second made 0.81 of 29.97's file); a faster one is thinned evenly to that rate. No frame is ever added.
- **The file format:** an `.A8V` file starts with a 64-byte header: `A8V1`, the format's version (2; 1 is the format of v0.3, which still plays, and `tools/a8video/a8vupgrade.py OLD.A8V NEW.A8V` rewrites one as 2), its options (the TV standard: NTSC or PAL; the picture mode: APAC with a palette per line, or hi-res grey; whether the sound is packed, 6 bits a sample, as the converter writes it), the number of frames and the sound's rate. A clip's sound ends at the level it starts at, so it goes round without a pop. The player plays only what it knows and refuses anything else with a message, so a file from a later format can't be misread. The layout: [video/README.md](video/README.md).

## Inserting the cartridge

Depending on which PCB you choose the Pico clone may be mounted on the front or back of the PCB. When you insert
the cartridge in the Atari make sure the "S..A" side of the cartridge edge (NOT the "1..15" side) is facing upwards (XE) or towards you (XL).

(Fu 9000 note) **Atari 800: the left slot only, never the right:** the right slot fries the Pico (the warning at the top).

## Purple Pico clones

The firmware is designed for the Purple Pico clones with USB C connector and 16Megs of flash and a single button (BOOTSEL).
I've received these devices with two different types of SPI flash chips - Winbond and (slower) Z-bit. The firmware has been tested with both types.

The project defines a custom board with a higher value for PICO_FLASH_SPI_CLKDIV so it supports the slower Z-bit flash.

Be aware that it's possible you might get one with another type of flash memory chip that has not been tested.

(Fu 9000 note) Which pad of the PCB carries which signal, the purple board's pin against the official Pico's at the same place, and what a green Pico on this PCB would short (six bus lines to ground, RD4 on its RUN pin): [docs/manual/Hardware.md](docs/manual/Hardware.md#the-purple-boards-header-pins-and-why-not-a-green-pico).

## Reset button

You can solder a push button to the cartridge to get back to the menu and avoid wear on your Atari power switch.
When you reset the cartridge the Atari will crash - just push reset on the Atari itself to get back to the menu.

The button used is a 6x6mm thru-hole tactile momentary switch. If you are going to print a case, then 9mm+ height is suitable.
When you solder the button to the PCB - make sure the lower two holes in the PCB are bridged only when the button is pressed.

It works simply by pulling the RUN pin on the pico clone to ground to reset.

On an Atari 400/800 with less than 48K (an 800 with its third RAM card out,
as for bank 3 RAM) a cartridge game usually locks up at the button and needs
a power cycle: while the Pico is reset, nothing answers in the cartridge's
addresses. See "The cart's button" above.

## 3D print files

The STL files can be used to print a 3 part (front, back and logo) cartridge shell. The 2-tone logo is achieved by
changing the filament at the correct z-position when printing a8pico_logo.stl. You'll also need two M3 15mm screws.

<img src="./images/3d_print_case_v2.jpg" alt="Cased A8PicoCart" width="480">
<img src="./images/3d_print_case_v2_end.jpg" alt="Cased A8PicoCart" width="480">

## Changelog

* 7 Oct 2023 - Add new PCB & case design files to make it impossible to insert USB when plugged into Atari. Add support for Microcart (CAR type 52) cartridges. Updated manual.
* 29 Oct 2023 - Adds 3 new cartridge types (thanks to ascrnet)
* 27 Nov 2026 - (A8PicoCart-400-800 fork) Atari 400/800 work in progress: RASTIME bus timing, faster power-on, stronger RD4/RD5, late-CCTL sampling, ATR prototype for the 400/800, on-screen and USB diagnostics, emulator-based tests. See docs/400-800-PORT.md.
* 28 Nov 2026 - The fork is named A8PicoCart Fu 9000.
* 1 Dec 2026 - (Fu 9000, branch `merge-all`) The tested branches in one build: the ten-disk menu, print files and the text reader, the video tools, ATX images, carts over 128K on the XL/XE, 48K on a 32K 400/800. See "Using the Fu 9000 firmware" above.
* 5 Dec 2026 - (Fu 9000) Release v0.2.2: the 400/800 port with disks, tapes, the printer and the text reader, videos, Remember, 48K for a 32K 400/800, and carts over 128K on every machine.
* 13 Dec 2026 - (Fu 9000) Release v0.3: one cartridge engine for every image, 2K to 4 MB, served from flash on the 400/800 and the XL/XE; 30 more CAR types (64 in all); bank 3 RAM under cartridges; the USB drive no longer damages files (upgrading needs the drive made again once); Street Fighter II's text on the XL/XE fixed; the bus scan on the XL/XE as a measurement. See "What the fork adds" above.
* 15 Dec 2026 - (Fu 9000) v0.3.1, in the source (no firmware file yet): the video player plays any .A8V on NTSC and PAL machines, the sound's rate fitted to the machine's measured field time, a file of the other standard with the nearest colours; .A8V format version 2 (the clip's own frames, up to 29.97 a second NTSC, 25 PAL; version 1 still plays; a8vupgrade.py); the converter's `--standard`. Not on real hardware yet.
* 18 Dec 2026 - (Fu 9000) In the source: a video goes round without a pop (its sound ends at the level it starts at; `video/SAMPLE.A8V` patched to match), the converter writes the sound at 6 bits a sample (all the four voices play: a quarter less), and `-Grey` makes hi-res grey, 16 greys at 75 x 192. Not on real hardware yet.
* 18 Dec 2026 - (Fu 9000) v0.3.1 fixed, still in the source: the player measures the machine's ANTIC (its lines a field) apart from its GTIA (its colours), so mixed PAL/NTSC machines play; the picture at the same lines on PAL as on NTSC; the converter places each frame at its own time and keeps the end's fade. Not on real hardware yet.
* 19 Dec 2026 - (Fu 9000) v0.3.2 to v0.3.9, in the source (no firmware file yet): the cart converts a clip of the other standard by the colour each row shows (measured palettes), and the converter's search is 9x faster (v0.3.2); packed 6-bit sound, no pop at the loop, `video/SAMPLE.A8V` patched, hi-res grey (v0.3.3); the menu's error box closes on fire too, and the `/BASIC-ROM` README names the 1200XL (v0.3.4); cart files by content: a CAR header used in `.CAR`, `.ROM` and `.BIN` whatever the name, `.BIN` listed, a type list for a dump without a header, the guess first, Remember keeping the type (v0.3.5); a diagnostic video trace, `/VIDTRACE.TXT` (v0.3.6, v0.3.7); the video player's 6502 code in the Atari's RAM, so the cart's button during a video brings the menu back by itself (v0.3.8); the type list grouped by the engine's settings, under the inverse header `Select ROM/BIN type` (v0.3.9). On the user's NTSC 800 and 800XL: the packed sound and the grey, the `.BIN` and `.ROM` files, and the cart's button during a video work; v0.3.9 not tried yet, and no PAL machine.
* 23 Dec 2026 - (Fu 9000) v0.3.22, in the source (no firmware file): the NES games of A8PicoNES merged in. Super Mario Bros 3 on the user's 800, 15.8 minutes with 0 underruns (its last build of its own, v0.0.26).
* 23 Dec 2026 - (Fu 9000) v0.3.23, in the source (no firmware file): Game Boy (`.GB`, `.GBC`) and Atari 2600 (`.A26`, `.BIN`, `.ROM`) games from the menu; `LICENSE` and `NOTICE`. Works on the owner's 800.
* 23 Dec 2026 - (Fu 9000) v0.3.24, in the source (no firmware file): a NES or Game Boy game named `.BIN` or `.ROM` plays by its header; the type list's guess goes by the start block Atari cartridges have, with `Atari 2600` first when there is none. In console games START is Start (the 2600's RESET) and SELECT Select; port 2's B or second button is OPTION. Works on the owner's 800.
* 23 Dec 2026 - (Fu 9000) v0.3.25, in the source (no firmware file): an Atari 2600 game starts at once as the cartridge type the cart finds in it, with no second list; the Atari computer's type list has the most common types first. Not on real hardware yet.
* 24 Dec 2026 - (Fu 9000) v0.3.26, in the source (no firmware file): the NES sound's wave and length tables are this project's own, from the NES's documented behaviour, in place of DarcNES's; the balance stays as it was. Not on real hardware yet.
* 24 Dec 2026 - (Fu 9000) v0.3.29, in the source (no firmware file): Sega Master System games (`.SMS`) from the menu, in 16 greys; `Z` in a NES or Master System game shows all 256 columns two to one (the aspect view).

## Credits

* Design, hardware and firmware by Robin Edwards (electrotrains at atariage)
* XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at atariage)
* Altirra LLE OS used with permision from Avery Lee (phaeron at atariage)
* A8PicoCart Fu 9000 (this fork: Atari 400/800 support, the cartridge engine, disk drives, printer, text reader, videos, the consoles' sessions and players, tests, docs) by grimmaceil, developed with Claude (Anthropic)
* Video player and its converter (tools/a8video) by grimmaceil, developed with Claude (Anthropic); the converter's sound clean-up comes from the author's own atari-diag-cassettes tools/mkhello.py (MIT). video/SAMPLE.A8V is the retained sample clip, credited in video/README.md (behind a spoiler)
* Carts over 128K from flash (XL/XE): the method follows ziggystar12's flash-served carts in ascrnet's fork (https://github.com/ascrnet/A8PicoCart, PR #1), reimplemented from its description (that code is GPL-3.0; none of it is copied). How the cart types bank: the Atari800 emulator's `DOC/cart.txt` and Altirra's Hardware Reference Manual (behaviour only)
* NES emulator (in the firmware): InfoNES v0.93J by Jay Kumogata (Jay's Factory; his repository, with a later version: [InfoNES](https://github.com/jay-kumogata/InfoNES); based on pNesX by Racoon, NesterJ and nester by Darren Ranalli, DarcNES by Alastair Bridgewater), ported to the Raspberry Pi Pico by Shuichi Takano ([pico-infones](https://github.com/shuichitakano/pico-infones)), extended by Frank Hoedemakers and PicoPlus-devel ([pico-infonesPlus](https://github.com/PicoPlus-devel/pico-infonesPlus), commit 9be9fbf); its files and every local edit: `source/Pico VSCode Project/a8_pico_cart/nes/infones/UPSTREAM.md`. The NES session, player, views and virtual pad around it by grimmaceil, developed with Claude (Anthropic). The NES mappers from the NESdev wiki's pages; the trak-ball from Atari's CX22 service manual and CX80 manual, the driving controller from the Altirra Hardware Reference Manual (behaviour only)
* Game Boy emulator (in the firmware), all MIT: [Peanut-GB](https://github.com/deltabeard/Peanut-GB) by Mahyar Koshkouei, commit d0bcca7, with parts of [SameBoy](https://github.com/LIJI32/SameBoy) by Lior Halphon in it; the sound is minigb_apu, by Alex Baines ([MiniGBS](https://github.com/baines/MiniGBS)) and Mahyar Koshkouei, from [pico-gameboy](https://github.com/xrip/pico-gameboy) by Ilya Maslennikov, commit ef43fce, which also showed the sprites, the window's latch and the VBlank interrupt's delay; the line by table lookup, the covered pixels skipped and the batches after [CrankBoy](https://github.com/CrankBoyHQ/crankboy-app) by its contributors, Risolvi Productions and Paul Sorensen, commit ca3a78e. How the cartridges bank and are told apart (behaviour only, no code): [Pan Docs](https://gbdev.io/pandocs/), SameBoy, [mGBA](https://github.com/mgba-emu/mgba), [hhugboy](https://github.com/tzlion/hhugboy) and the [Mooneye Test Suite](https://github.com/Gekkio/mooneye-test-suite). What came from where: `source/Pico VSCode Project/a8_pico_cart/gb/UPSTREAM.md`
* Atari 2600 emulator (in the firmware): this fork's code in the shape of [Pi2600](https://github.com/ivanvddr/Pi2600) by Ivan Vettori, commit 74ed86f, and under its licence, GPL version 3. What a 2600 does cycle by cycle, the byte patterns that tell the cartridge boards apart (most of them MESS's) and the pictures to compare with: [Stella](https://github.com/stella-emu/stella) by Bradford W. Mott, Stephen Anthony and the Stella Team (GPL version 2 or later; none of its code is copied). What came from where: `source/Pico VSCode Project/a8_pico_cart/vcs/UPSTREAM.md`
* Master System emulator (in the source since v0.3.29): this fork's code. The Z80 is in the shape of [A8Pico-CPM](https://github.com/JuergenLeber/A8Pico-CPM)'s by Juergen Leber, commit 5b93664, and under its MIT licence. The rest was written after reading [PiSMS](https://github.com/ivanvddr/PiSMS) by Ivan Vettori, commit e4e6f8a (GPL version 3; a tile drawn by a table), and [Gearsystem](https://github.com/drhelius/Gearsystem) by Ignacio Sanchez, commit 113f02e (GPL version 3 or later; the order of a line, RESET, PAUSE), and is under GPL version 3. Read, no code copied: [MAME](https://github.com/mamedev/mame) by its developers (BSD-3-Clause; the picture chip, the cartridge types); to compare with: [TotalSMS](https://github.com/ITotalJustice/TotalSMS) by ITotalJustice, commit 05bbb8b (MIT). Facts: Charles MacDonald's [VDP document](https://www.smspower.org/uploads/Development/msvdp-20021112.txt) and [display timing](https://www.smspower.org/forums/8161-SMSDisplayTiming), [SMS Power!](https://www.smspower.org/Development/) and its authors, Maxim's [smsbioses](https://github.com/maxim-zhao/smsbioses), commit c273af6. For the Z80's tests only: [z80](https://github.com/superzazu/z80) by Nicolas Allemand (superzazu), commit d64fe10 (MIT), and the zexdoc and zexall that come with it, by Frank D. Cringle and J.G. Harston (GPL version 2 or later); [z80emu](https://github.com/anotherlin/z80emu) by Lin Ke-Fong, commit 1c418fa. What came from where: `source/Pico VSCode Project/a8_pico_cart/sms/UPSTREAM.md`

**Attribution list** (this fork; the full list with sources is in [docs/400-800-PORT.md](docs/400-800-PORT.md#credits)):

* **Licences:** this fork's own files are under the MIT licence ([LICENSE](LICENSE) has the text and the list). Robin Edwards's A8PicoCart states none: it is credited and linked. Its XEX loader (Jonathan Halliday, Robin Edwards) was published before in the [Ultimate Cart](https://github.com/robinhedwards/UltimateCart) under GPL version 2 or later, and part of `atari_cart.c` in the [UnoCart](https://github.com/robinhedwards/UnoCart) under GPL version 3 or later; the NES core is GPL version 2 and version 3, the 2600's GPL version 3, the Game Boy's MIT, the Master System's GPL version 3 with an MIT Z80. [NOTICE](NOTICE) names every project, its terms and its repository
* Firmware libraries: [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1 (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT), [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence, BSD-style); the Arm GNU Toolchain's libgcc (GPL with the GCC Runtime Library Exception) and newlib (each part's own notice, in the toolchain's `license.txt`); the inflate decoder follows the structure of Mark Adler's puff.c ([zlib](https://github.com/madler/zlib))
* The NES core, GPL: InfoNES v0.93J's files under GPL version 2 (its `readme.html`: "GPL2", no "or later"); pico-infones' and pico-infonesPlus' changes under GPL version 3 (their `LICENSE`). The two texts are in `source/Pico VSCode Project/a8_pico_cart/nes/infones/` as upstream ships them: `LICENSE` byte for byte, `doc/GPL2` the same text (git stores it with LF line ends; upstream's has CRLF)
* Tools: [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the 6502 code), [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee (test emulator), Arm GNU Toolchain, CMake
* Test-only: [rp2040js](https://github.com/wokwi/rp2040js) by Uri Shaked / Wokwi (MIT; 1.4.3 with a second core, kept in `tests/sim/vendor/rp2040js` with its LICENSE); the RP2040 B1 boot ROM data (Raspberry Pi, BSD-3-Clause; rp2040js's copy, in the same folder)
* References (behaviour only, no code): Altirra Hardware Reference Manual (Avery Lee); the atari800 emulator's and the MiSTer Atari 800 core's cartridge notes; the Atari 400/800 Service Manual and Field Service Manual; Peter Dell's (WUDSN) Atari 800 notes
* Disk and tape image formats (behaviour only, no code): ATX is Jorge Cwik's (ijor) VAPI format, read from its public description and Altirra's Hardware Reference Manual on how an 810 reads, steps and retries; CAS is Ernest R. Schreurs' cassette format, read from its description in the atari800 emulator's documentation and A8CAS (Tomasz Krasuski). Altirra's own 810 and recorder are what our tests compare with
* Test cartridges used on hardware (not in the repo): WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier (Chris Hutt)
* Video converter: its sound clean-up comes from the atari-diag-cassettes project's `tools/mkhello.py` (MIT, grimmaceil)

