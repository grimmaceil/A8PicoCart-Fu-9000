# Credits

## A8PicoCart (the original)

From the original A8PicoCart manual (revision 3, 30/9/2023):

> Original idea, hardware and firmware by Robin Edwards (electrotrains at atariage). Altirra LLE OS used with permission from Avery Lee (phaeron at atariage). XEX loader, OS modifications and many helpful discussions thanks to Jonathan Halliday (flashjazzcat at atariage).

- Design, hardware and firmware by Robin Edwards (electrotrains at atariage):
  https://github.com/robinhedwards/A8PicoCart. If you build an A8PicoCart,
  his project page has his donation link.
- XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at
  atariage). The fork still uses his XEX loader, first published in the
  Ultimate Cart: https://github.com/robinhedwards/UltimateCart. Part of the
  firmware comes from Robin Edwards's UnoCart:
  https://github.com/robinhedwards/UnoCart
- Altirra LLE OS used with permission from Avery Lee (phaeron at atariage).
  The fork's disk mode no longer installs it (it traps the computer's own OS
  instead), but the original's ATR mode was built on it.
- Three cartridge types (Phoenix 8K, Blizzard 4K, 2K) added to the original
  by ascrnet (Abel), 2023.

## A8PicoCart Fu 9000 (this fork)

- **A8PicoCart Fu 9000** (the Atari 400/800 port, where it began; the cartridge engine,
  disks, tapes, the printer and text reader, videos, the music player's session and pictures, Remember,
  48K for a 32K machine, the consoles' sessions and players, saved games, the tests and the docs) by grimmaceil, developed with Claude (Anthropic):
  https://github.com/grimmaceil/A8PicoCart-Fu-9000
- **The video player and its converter** (`tools/a8video`) by grimmaceil,
  developed with Claude (Anthropic); the converter's sound clean-up comes
  from the author's own atari-diag-cassettes project (`tools/mkhello.py`,
  MIT). The repository's sample clip is credited in its
  [video/README.md](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/video/README.md).
- **The videos' colours:** two measured palettes from the MiSTer Atari800 core, put there by Wojciech
  Mostowski (the core itself is Mark Watson's): https://github.com/MiSTer-devel/Atari800_MiSTer
- **Carts over 128K from flash:** the method follows ziggystar12's
  flash-served carts in ascrnet's fork (https://github.com/ascrnet/A8PicoCart,
  PR #1), reimplemented from its description (that code is GPL-3.0; none of
  it is copied).
- **How the cartridge types bank:** the Atari800 emulator's `DOC/cart.txt`
  and Altirra's Hardware Reference Manual (Avery Lee), behaviour only.
- **Disk and tape formats** (behaviour only, no code): ATX is Jorge Cwik's
  (ijor) VAPI format, read from its public description and Altirra's
  Hardware Reference Manual on how an 810 reads, steps and retries; CAS is
  Ernest R. Schreurs' cassette format, read from its description in the
  atari800 emulator's documentation and A8CAS (Tomasz Krasuski).
- **The 400/800's hardware:** the Atari 400/800 Service Manual and Field
  Service Manual; Peter Dell's (WUDSN) Atari 800 notes; the atari800
  emulator's and the MiSTer Atari 800 core's cartridge notes.

## Games of other consoles

Whose work the emulators and the Atari 5200's BIOS are, with links:
[Games of Other Consoles](Console-Games.md#credits-and-links).

## The music player

The session, the pictures and the glue by grimmaceil, developed with Claude (Anthropic). What plays each kind of file
stands on:

- `.MOD`, `.MED`, `.S3M`, `.XM`, `.IT`: [libxmp](https://github.com/libxmp/libxmp) by Claudio Matsuoka and Hipolito Carraro Jr.
- `.AHX`, `.HVL`: [Hively Tracker](https://github.com/pete-gordon/hivelytracker) by Pete Gordon.
- `.SAP`, the Atari trackers' files, `.NSF`: [ASAP](https://github.com/pfusik/asap) by Piotr Fusik. The trackers' own players in it are by Janusz Pelc, Marcin
  Lewandowski, Radek Sterba, Marek Konopka, David Spilka, Henryk Karpowicz and Jerzy Kut.
- `.SID`: cRSID by Hermit (Mihaly Horvath), by way of [Rockbox](https://github.com/Rockbox/rockbox).
- `.YM`, `.VTX`, `.AY`, the Atari ST's `.VGZ`: [AtariAudio](https://github.com/arnaud-carre/AtariAudio) by Arnaud Carré; the Z80 after
  [A8Pico-CPM](https://github.com/JuergenLeber/A8Pico-CPM) by Juergen Leber.
- `.PT3`: [pt3player](https://github.com/Volutar/pt3player) by Volutar, after Sergey Bulba.
- `.GBS`: the Game Boy's credits ([Games of Other Consoles](Console-Games.md#credits-and-links)).
- `.SPC`: [snes_spc](https://github.com/blarggs-audio-libraries/snes_spc) by Shay Green.
- The Mega Drive's `.VGM`: written after MAME's `fm.cpp` (Jarek Burczynski, Tatsuyuki Satoh), in [libvgm](https://github.com/ValleyBell/libvgm).
- `.MP3`: [minimp3](https://github.com/lieff/minimp3) by lieff.
- The text under the pictures: [font8x8](https://github.com/dhepper/font8x8) by Daniel Hepper.
- The flying toasters: Jack Eastman's idea, from After Dark (Berkeley Systems, 1989); ours are drawn anew.

Each one's terms: [NOTICE](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/NOTICE), section 11.

## Software the firmware and tools use

- [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1
  (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT),
  [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence,
  BSD-style). The inflate decoder is an altered version of Mark Adler's puff.c
  ([zlib](https://github.com/madler/zlib)).
- [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the
  6502 code), the Arm GNU Toolchain, CMake.
- Tests: [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee
  (the test emulator), [GHDL](https://github.com/ghdl/ghdl) by Tristan Gingold,
  [rp2040js](https://github.com/wokwi/rp2040js) by Uri
  Shaked / Wokwi (MIT), its second core by mingpepe, with the RP2040 boot ROM data (Raspberry Pi,
  BSD-3-Clause).
- Way of working: [Superpowers](https://github.com/obra/superpowers) by Jesse
  Vincent (obra), MIT: the skills Claude followed for the designs, plans,
  debugging and reviews.

## Test cartridges used on real machines

WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time
Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier
(Chris Hutt). Not in the repository.

## Licence

The fork's own files are under the MIT licence: `LICENSE` in the repository
has the text and the list. Upstream A8PicoCart states no licence:
it is credited and linked, as every project here is. The NES, 2600 and 7800 cores, the
Master System's but for its Z80, and the music player's code for `.SAP`, `.SID` and the Mega Drive are under the GPL,
the `.SPC` player under the LGPL (`NOTICE`).
How to cite the fork:
[CITATION.cff](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/CITATION.cff).
