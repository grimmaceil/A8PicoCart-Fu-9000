# Troubleshooting

## The Atari locks up

In this order, before switching off:

1. In a game of another console, a tune or a video: **`ESC`**, if it still answers.
2. **Press the cart's button** (on the cart, the Pico's reset), short, no key or fire held, and let go.
   On a 400/800 the menu often comes by itself within two seconds.
3. **Press RESET on the Atari, once.** The menu comes back. (Pressed before the button was let go it
   finds no cartridge: press it again.)
4. Only if RESET does nothing (a 400/800 whose 6502 has stopped: the rule with less than 48K):
   **switch the Atari off and on.** After a lock-up it can take that (seen on a real Atari, 2026-12-27); a 400/800's
   RESET is a key that a stopped 6502 can't answer ([The Atari 400 and 800](Atari-400-and-800.md#the-carts-button)).

## The cart doesn't start, or starts badly, on a 400 or 800

Above all on one with 48K or with an added or home-made RAM board. First: the
newest Fu 9000 firmware on the cart ([how](USB-Drive-and-Firmware.md)), the USB cable
unplugged, the 800's right slot empty; then switch on.

A cartridge has to switch off the RAM at its own addresses, by two lines of the slot: **RD5**
(pin 14) for $A000-$BFFF, **RD4** (pin A) for $8000-$9FFF. A stock 400 has no RAM there and doesn't connect
them; a RAM board must, and boards differ.

| You see | Likely cause | Do |
|---|---|---|
| No menu or a garbled one, with the original A8PicoCart firmware | Its timing is close to the limit on a 400/800 | Flash Fu 9000 |
| Memo Pad; RESET brings the menu | The cart was ready later than the Atari | Press RESET, and [report it](#reporting-a-problem) |
| Memo Pad or garbage; RESET doesn't help | The RAM at $A000 stays on | Check the RAM board's RD5 wire, and that RD4 and RD5 aren't swapped |
| 8K cartridges run, 16K ones crash; `?` twice shows `d16` | The RAM at $8000 stays on | Check the RAM board's RD4 wire |
| `Cart needs right slot empty`, and it is | RD4 reads high with no cartridge there | Check RD4's pull-down on the RAM board |
| Only 32K found | The upper 16K is missing | Check the RAM board and its select wire |
| The menu works, images fail, and the `?` line starts with `X` on a 400/800 | PHI2 is wired to the slot's pin S, possibly with too long a pulse | Undo that wire |
| Random crashes or restarts, or no start, worse when warm | Possibly a low or unsteady 5 V | Measure it (below) |

Two checks for any of them:

- **A BASIC cartridge instead of the cart,** and `PRINT FRE(0)`: about 37,900 is right with 48K. About 8K less:
  part of the upper RAM, or a wire. If BASIC doesn't start either, the RAM isn't switched off.
- **The slot's 5 V,** pin 13 against pin B (ground), the cart in and the Atari on: steady, 4.75 V or more. Only if you are
  used to measuring a live board: pin 13 touching its neighbour, RD5, can destroy the Pico.

The wiring rows come from a simulation of one such board (Claus Buchholz's 48K upgrade for the 400, 1982), which this
firmware starts on when it is wired right; for other boards, and for the 5 V, they are likely, not measured.

## Known issues and limits

- **The release, v0.4.2, in Atari 5200 games:** in 27 of 71 a sound or a colour goes wrong for a while (Mr. Do!'s Castle, Mountain King),
  and in ten RESET can lock up a 400/800 (Congo Bongo is one): leave them with `ESC`. Mended in the test builds since.
- **Atari 800: the cart in the right slot fries the Pico.** Left slot only:
  [The Atari 400 and 800](Atari-400-and-800.md#the-right-cartridge-slot).
- **An Atari with 8K** shows no menu: 16K is the least ([why](Atari-400-and-800.md#the-least-it-needs-16k-and-a-gtia-for-some-pictures)).
- **Games for an XL/XE** don't run on a 400/800, from any cartridge: Flicky and Street Fighter II (sf2)
  use the RAM under the OS ROM, which a 400/800 doesn't have. **Prince of Persia needs 128K** (a 130XE or an
  upgraded XL/XE).
- **A program that needs more memory than the Atari has** isn't refused: it loads and hangs, or the screen
  stays black. Most new `.XEX` games need 48K (Sokoban 2021 says so), many 64K, so an XL/XE; a 400 was
  sold with 8K or 16K. `?` twice in the menu shows what yours has ([the RAM line](Atari-400-and-800.md#the-ram-line)).
- **Disks with a loader of their own** (fast loaders, much copy protection, high-speed SIO) can't load from
  a cartridge on any Atari: use a real SIO device (SIO2PC, FujiNet, SDrive). Ali Baba and the Forty
  Thieves is one. Bruce Lee's protected `.ATX` stops part way, and so did Lemmings on the 800 (2026-11-28). Disk by disk: [the survey](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/docs/atr-survey.md).
- **Cartridges:** a SIC! cartridge's register (types 54 to 56) can't be read back at `$D5xx`. On an XL/XE the types that switch
  banks by counting accesses (52, 69, 70) miss an access that comes in the cycle right after another.
- **Tapes:** turbo tapes are refused, and a program with a tape routine of its own can't load its second part.
- **Games of other consoles:** a game's save is written at `ESC` or by **Save prefs**, not when the Atari is switched off in the game; no light guns; only the Atari 7800's, 5200's and 2600's are in colour.
  Some NES cartridges are refused (MMC5 among them), Klax shows one wrong line, and two
  Master System games stay black ([Games of Other Consoles](Console-Games.md)).
- **Music:** [what isn't played](Music.md#the-files).
- **Videos** made for the other TV standard (NTSC or PAL) have close colours, not exact ones.
- **The cart's button on a 400/800 with less than 48K** can lock a cartridge game or a 5200 or 7800 game up until the Atari is
  switched off and on
  ([why](Atari-400-and-800.md#the-carts-button)).
- **Not tried on a real one:** a PAL or SECAM Atari; an XE since v0.2.2, an Atari 400 since v0.3 (both worked then).

## Messages

The menu shows these in its error box (press a key on the keyboard, or
fire, to go on).

| Message | Why |
|---|---|
| `Unsupported ROM size` | A cartridge file without a CAR header whose size no type has: not 2K, 4K, 8K, 16K, 32K, 40K, 64K, 128K, 256K, 512K, 1 MB, 2 MB or 4 MB exactly, nor a size a 2600 cartridge has ([Cartridges](Cartridges.md#car-rom-and-bin-files)). |
| `CAR file is wrong size` | The file starts with `CART`, but the rest of its header doesn't fit: a type the cart doesn't have, or the file isn't 16 bytes longer than that type's image. |
| `Cart needs right slot empty` | An 800 with a cartridge in its right slot: take it out, and switch off and on |
| `Right slot cart: 400/800 only` | A file whose CAR header says type 21 or 59, on an XL/XE |
| `XEX too big (>4 MB)` | An XEX file over 4 MB |
| `Big cart: file not in flash`, `Flash check failed` | The cart couldn't read the file's place in its flash. Copy the file again; if it stays, a flash reset |
| `CAS file has turbo data` | A turbo tape: not supported |
| `No records in the CAS file`, `Bad CAS file`, `CAS boot record N is bad` | The tape image is empty or damaged |
| `Not an A8V video`, `A8V: bad file` | The video file is damaged (cut short, or its picture data broken) |
| `A8V: a newer version` | A video made for a later firmware, or in a picture mode the cart doesn't know |
| `A8V: bad header or record` | A header or first record the cart can't play (no records, no sound rate, a first picture missing): a damaged file or another program's. |
| `Not an iNES file`, `NES file too short`, `NES file is wrong size` | Not a NES cartridge's file, or a damaged one |
| `NES file has a trainer` | 512 bytes of extra code before the game: not supported |
| `NES: mapper not supported`, `NES: ROM size wrong for mapper` | A cartridge the cart can't play ([NES cartridges](Console-Games.md#nes-cartridges)), or a header with a wrong number |
| `GB: file too short`, `GB: bad header checksum`, `GB: size not as in its header` | Not a Game Boy cartridge's file, or a damaged one |
| `GB: for Game Boy Color only` | The game doesn't run on a plain Game Boy, which is what the cart plays |
| `GB: cartridge not supported` | A mapper that the cart doesn't have: MBC6, MBC7, TAMA5, the camera ([Game Boy cartridges](Console-Games.md#game-boy-cartridges)) |
| `5200: wrong file size`, `5200: file too big` | Not an Atari 5200 cartridge's file, or a damaged one: 4K, 8K, 16K, 32K or 40K, with or without a CAR header |
| `7800: wrong file size`, `7800: over 512K` | Not an Atari 7800 cartridge's file, a damaged one, or too big for the cart |
| `7800: board not supported` | A newer board that the cart doesn't have ([Atari 7800 cartridges](Console-Games.md#atari-7800-cartridges)) |
| `SMS: not a cartridge's size` | Not a Master System cartridge's file, or a damaged one: a cartridge is a multiple of 8K. Some old files have 512 bytes of a copier's in front |
| `Not a 2600 cartridge's size` | No 2600 cartridge has the file's size: another machine's file, or a damaged one |
| `NES: file too big for the cart`, `GB: over 2 MB`, `GB: over 32K of cartridge RAM`, `A26: over 512K`, `SMS: over 1 MB` | Too big for the cart (a NES game: over 1 MB) |
| `Not a module`, `Not a SID, SAP or NSF file`, `Not a VGM file` and the like, `...: not such a file`, `...: no song in it`, `...: cut short`, `The module is broken`, `The tune is broken` | Not a music file of the kind its name says, or a damaged one. `Not a module` also for a `.MED` of MED 2 or 3, `The module is broken` for one whose samples are files of their own |
| `YM: packed another way`, `YM: packed, but by frames`, `...: no such clock` | A rare form of its kind that the cart can't read |
| `Packed module: unpack it first` | An Amiga module packed with PowerPacker or the like: unpack it on a PC |
| `SID: a BASIC tune, not played`, `NSF: expansion chip not played` and others with `not played` | A kind of tune the cart has no player for ([Music](Music.md#the-files)) |
| `VGZ has samples: unpack to VGM` | A Mega Drive tune with sampled sounds: unpack it on a PC (it is a gzip file) and name it `.VGM` |
| `MP3: not Layer III`, `MP3: free format`, `VGM: no chip the cart has` | An MP2 or MP1 file, an MP3 in the rare "free format", a `.VGM` for sound chips the cart doesn't play ([Music](Music.md#the-files)) |
| `Music: over 2 MB`, `Music: over 8 MB`, `Atari tune: over 64K`, `Too big for the cart's memory`, `YM: too much for the RAM`, `No room for this kind` | Too big for the cart (8 MB: an `.MP3`; 64K: an Atari tracker's file). An `.MP3` over 2 MB on a drive formatted on a PC: [Music](Music.md#the-files) |
| `Drive full: not saved` | No room for the game's `.SAV` (or the settings' `SETTINGS.SAV`) after `ESC` ([Saved games](Console-Games.md#saved-games)); an older save is as it was |
| `Not saved: .SAV is read-only` | The game's `.SAV` has the read-only attribute from a PC: take it off over USB (Properties) |
| `Bad ATR file`, `Can't open ATR file` | The disk image is damaged or gone; with a drive list, its place first (`D2: Bad ATR file`) |
| `Nothing remembered to start`, `Remembered file not found` | Remember's file was moved or deleted: the menu shows its folder |
| `No tune of this playlist plays` | The `.M3U` is empty, or its tunes aren't where it says ([Playlists](Music.md#playlists)) |
| `Can't open file`, `Can't read file`, `Can't read directory`, `Can't read flash memory`, `Problem searching flash` | The cart's drive is damaged: copy your files off, then a [flash reset](USB-Drive-and-Firmware.md#the-flash-reset) |
| `Pico fault ...`, `Pico stalled in cmd ...` | The firmware crashed and restarted. Please report it, with the message |

No message, but no BASIC on a 400/800 or a 1200XL: see `/BASIC-ROM` in
[Disks and Tapes](Disks-and-Tapes.md#basic).

## Problem files

- **`.CAR`, `.ROM` and `.BIN` files** are taken by what is in
  them, not by their name: a header at the start, and without one the types of the
  file's size to pick from ([Cartridges](Cartridges.md#car-rom-and-bin-files)).
- **A game that doesn't run after a pick from the type list:** it may be
  another type of that size. Back to the menu (the cart's button) and pick
  another; with Remember on, the button also forgets the wrong pick.
- **An Atari 2600 `.BIN` or `.ROM`** that shows a black or garbled screen was
  started as an Atari computer's cartridge: pick `Atari 2600`, first or last in the list
  (no need to rename it `.A26`).
- **A file of nothing but $FF bytes** is a failed dump, not a game.
- **ROM2CAR** (in the Ultimate Cart project,
  https://github.com/robinhedwards/UltimateCart/) converts ROM/BIN files to
  CAR files with a drag and drop; a CAR file starts with no list.

## Reporting a problem

Say which Atari (400, 800, XL, XE; its RAM), what you started and what the
screen showed. **Add the file `CART.LOG`** from the cart's drive (connect the cart to a PC by USB; the menu doesn't show it): plain text, 4 KB
at most, with what was started, how it ended and what the cart measured, nothing else. The release v0.4.2 and those before it write none: then a photo of the menu after one `?` and after
a second ([what they show](The-Menu.md)). Issues:
https://github.com/grimmaceil/A8PicoCart-Fu-9000/issues
