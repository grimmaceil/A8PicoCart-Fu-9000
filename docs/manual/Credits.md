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

## NES games

- **InfoNES** by Jay Kumogata (Jay's Factory): the NES emulator. Its
  v0.93J files are under the GNU GPL version 2 (its `readme.html`: "GPL2").
  His repository, with a later version:
  https://github.com/jay-kumogata/InfoNES. It is based on pNesX by Racoon,
  NesterJ and nester by Darren Ranalli, and DarcNES by Alastair Bridgewater.
- **pico-infones** by Shuichi Takano: InfoNES on the Raspberry Pi Pico
  (GPL version 3): https://github.com/shuichitakano/pico-infones
- **pico-infonesPlus** by Frank Hoedemakers and PicoPlus-devel, where the
  firmware's InfoNES files come from (GPL version 3):
  https://github.com/PicoPlus-devel/pico-infonesPlus
- The NES session, the 6502 player, the views over flash and the virtual
  pad by grimmaceil, developed with Claude (Anthropic). The mappers from
  the NESdev wiki's pages (https://www.nesdev.org/wiki/Mapper; several of
  them are Disch's notes); the trak-ball from Atari's CX22 service manual
  and CX80 manual, the driving controller from the Altirra Hardware
  Reference Manual (behaviour only).

## Game Boy games

All of it is under the MIT licence; what came from where is in the
firmware's `gb/UPSTREAM.md`.

- **Peanut-GB** by Mahyar Koshkouei: the emulator.
  https://github.com/deltabeard/Peanut-GB
- **SameBoy** by Lior Halphon: parts inside Peanut-GB.
  https://github.com/LIJI32/SameBoy
- **pico-gameboy** by Ilya Maslennikov: its sound code; the sprites, the
  window's latch, the VBlank interrupt's delay.
  https://github.com/xrip/pico-gameboy
- **minigb_apu / MiniGBS** by Alex Baines and Mahyar Koshkouei: where that
  sound code comes from. https://github.com/baines/MiniGBS
- **CrankBoy** by its contributors, Risolvi Productions and Paul Sorensen:
  the line by table lookup, the covered pixels skipped, the batches.
  https://github.com/CrankBoyHQ/crankboy-app
- How the cartridges bank and are told apart, none of their code copied:
  Pan Docs by the gbdev community (https://gbdev.io/pandocs/), SameBoy,
  mGBA by Jeffrey Pfau (https://github.com/mgba-emu/mgba), hhugboy
  (https://github.com/tzlion/hhugboy) and the Mooneye Test Suite by Joonas
  Javanainen (https://github.com/Gekkio/mooneye-test-suite).

## Atari 2600 games

- **Pi2600** by Ivan Vettori (GPL version 3): the emulator is this fork's
  code in its shape, and under its licence.
  https://github.com/ivanvddr/Pi2600
- **Stella** by Bradford W. Mott, Stephen Anthony and the Stella Team (GPL
  version 2 or later): what a 2600 does cycle by cycle, the byte patterns
  that tell the cartridge boards apart (most of them MESS's), the pictures
  to compare with. None of its code is copied.
  https://github.com/stella-emu/stella
- The sessions, the 6502 player and the picture's code of both machines by
  grimmaceil, developed with Claude (Anthropic).

## Master System games

In the source since v0.3.29. The emulator is this fork's own code; what came from
where is in the firmware's `sms/UPSTREAM.md`.

- **A8Pico-CPM** by Juergen Leber (MIT licence): the Z80 is in the shape of
  its engine, and under its licence.
  https://github.com/JuergenLeber/A8Pico-CPM
- **PiSMS** by Ivan Vettori (GPL version 3): the idea of drawing a tile by a
  table. https://github.com/ivanvddr/PiSMS
- **Gearsystem** by Ignacio Sanchez (GPL version 3 or later): what happens
  when in a line, RESET and PAUSE. https://github.com/drhelius/Gearsystem.
  The rest of the console was written after reading it and PiSMS, and is
  under GPL version 3.
- **MAME** by its developers (BSD licence): the picture chip and the
  cartridge types, read, not copied. https://github.com/mamedev/mame
- **TotalSMS** by ITotalJustice (MIT licence): to compare with.
  https://github.com/ITotalJustice/TotalSMS
- **How a Master System behaves:** Charles MacDonald's document on its picture chip
  (https://www.smspower.org/uploads/Development/msvdp-20021112.txt) and his
  display timing (https://www.smspower.org/forums/8161-SMSDisplayTiming);
  SMS Power! and its authors (https://www.smspower.org/Development/); Maxim's
  smsbioses (https://github.com/maxim-zhao/smsbioses).
- **For the Z80's tests alone:** z80 by Nicolas Allemand, superzazu (MIT licence;
  https://github.com/superzazu/z80), with zexdoc and zexall by Frank D.
  Cringle and J.G. Harston (GPL version 2 or later); z80emu by Lin Ke-Fong
  (https://github.com/anotherlin/z80emu).

## Software the firmware and tools use

- [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1
  (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT),
  [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence,
  BSD-style). The inflate decoder follows Mark Adler's puff.c
  ([zlib](https://github.com/madler/zlib)).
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

The fork's own files are under the MIT licence: `LICENSE` in the repository
has the text and the list. Upstream A8PicoCart states no licence:
it is credited and linked, as every project here is. The NES and 2600 cores, and the
Master System's but for its Z80, are under the GPL (`NOTICE`).
How to cite the fork:
[CITATION.cff](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/CITATION.cff).
