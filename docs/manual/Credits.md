# Credits

## A8PicoCart (the original)

From the original A8PicoCart manual (revision 3, 30/9/2023):

> Original idea, hardware and firmware by Robin Edwards (electrotrains at atariage). Altirra LLE OS used with permission from Avery Lee (phaeron at atariage). XEX loader, OS modifications and many helpful discussions thanks to Jonathan Halliday (flashjazzcat at atariage).

- Design, hardware and firmware by Robin Edwards (electrotrains at atariage):
  https://github.com/robinhedwards/A8PicoCart. If you build an A8PicoCart,
  his project page has his donation link.
- XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at
  atariage). The fork still uses his XEX loader.
- Altirra LLE OS used with permission from Avery Lee (phaeron at atariage).
  The fork's disk mode no longer installs it (it traps the computer's own OS
  instead), but the original's ATR mode was built on it.
- Three cartridge types (Phoenix 8K, Blizzard 4K, 2K) added to the original
  by ascrnet (Abel), 2023.

## A8PicoCart Fu 9000 (this fork)

- **A8PicoCart Fu 9000** (the Atari 400/800 port, the cartridge engine,
  disks, tapes, the printer and text reader, videos, Remember, bank 3 RAM,
  the tests and the docs) by grimmaceil, developed with Claude (Anthropic):
  https://github.com/grimmaceil/A8PicoCart-Fu-9000
- **The video player and its converter** (`tools/a8video`) by grimmaceil,
  developed with Claude (Anthropic); the converter's sound clean-up comes
  from the author's own atari-diag-cassettes project (`tools/mkhello.py`,
  MIT). The repository's sample clip is credited in its
  [video/README.md](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/video/README.md).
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

## A8PicoNES (NES games)

- **InfoNES** by Jay Kumogata (Jay's Factory): the NES emulator. Its
  v0.93J files are under the GNU GPL version 2 (its `readme.html`: "GPL2").
- **pico-infones** by Shuichi Takano: InfoNES on the Raspberry Pi Pico
  (GPL version 3): https://github.com/shuichitakano/pico-infones
- **pico-infonesPlus** by Frank Hoedemakers and PicoPlus-devel, where the
  firmware's InfoNES files come from (GPL version 3):
  https://github.com/PicoPlus-devel/pico-infonesPlus
- The NES session, the 6502 player, the views over flash and the virtual
  pad by grimmaceil, developed with Claude (Anthropic). The mappers from
  the NESdev wiki's pages; the trak-ball from Atari's CX22 service manual
  and CX80 manual, the driving controller from the Altirra Hardware
  Reference Manual (behaviour only).

## Software the firmware and tools use

- [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1
  (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT),
  [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence,
  BSD-style).
- [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the
  6502 code), the Arm GNU Toolchain, CMake.
- Tests: [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee
  (the test emulator), [rp2040js](https://github.com/wokwi/rp2040js) by Uri
  Shaked / Wokwi (MIT), with the RP2040 boot ROM data (Raspberry Pi,
  BSD-3-Clause).

## Test cartridges used on real machines

WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time
Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier
(Chris Hutt). Not in the repository.

## Licence

Upstream A8PicoCart has no licence file; its rights remain with its author.
The NES core is under the GPL (above; the texts are in the firmware's
`nes/infones/` folder); the licence of a firmware with it is the owner's to
decide, and nothing is published before that.
How to cite the fork:
[CITATION.cff](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/CITATION.cff).
