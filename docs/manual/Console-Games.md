# Games of Other Consoles

Beside the Atari's own software the cart plays cartridge files of six consoles, on
every machine, 400 to XE: **Atari 7800, Atari 5200, Atari 2600, NES, Game Boy and Sega Master System**. Copy
the files to the drive; RETURN or fire plays one. Whose work the emulators are:
[Credits and links](#credits-and-links).

## Keys in every game

| Key | What it does |
|---|---|
| `ESC` | **Ends the game:** its save is written, the menu comes back |
| `P` | **Pause:** the picture stays, silent; `P` again goes on |
| `M` | **[The settings menu](#the-settings-menu)**; `M` again goes on |
| `S` | **Swaps the two joystick ports,** as if you swapped the plugs: sticks, triggers and paddles. **Leave a joystick in one port and paddles in the other,** and `S` picks which one plays. `S` again swaps them back |
| START | Start. On a 2600 and a 7800 its RESET, which starts most games; on a Master System its PAUSE |
| SELECT | Select. On a Master System its RESET, on a 5200 its PAUSE |
| SHIFT | Player 1's second button |
| SPACE | Player 2's second button. While it is held, no other key but SHIFT works |

- SHIFT stays player 1's and SPACE player 2's after an `S`.
- **Kept for the next game, with the power off too:** the picture's settings (`Z`, `X`, `-` `=`, `G`), the memory card's and the sound's, in `SETTINGS.SAV` in the drive's first folder,
  written as a game ends or by **Save prefs**. The rest lasts until the game ends.
- **The cart's button** ends a game too, but [without the save](#saved-games); not a 5200 or 7800 game on a 400/800 with less than 48K:
  [there it locks up](Atari-400-and-800.md#the-carts-button).
- **RESET on the Atari** doesn't end a game: its blue screen (a black one in a 5200 or 7800 game) shows for a moment, then the game goes on.

## Keys of one console

| Console | Key | What it does |
|---|---|---|
| Atari 5200 | `0`-`9` `*` `#` | The controller's keypad; `+` is `#` too. Some games start, or pick a level, by it |
| Atari 5200 | OPTION | The 5200's RESET |
| Atari 7800 | OPTION | The 7800's PAUSE, for the games that have one (`P` stops every game) |
| Atari 7800 | `G` | A grey picture, as on a black and white TV, and the colours again: for games whose colours smear. (Two colours of the same brightness look the same then) |
| Atari 2600 | `L` `R` | The left and the right difficulty switch; both start at B |
| Atari 2600 | `C` | Colour, or black and white |
| NES, Master System | `X` | A sharper picture and back. Sharp suits a game that stands still; the start's, smooth, one that scrolls |
| NES, Master System | `Z` | The whole picture at its right width, black at both sides, and back (`X` does nothing there) |
| Game Boy | `-` `=` | [Darker, brighter](#the-game-boys-brightness) |
| Game Boy | `Z` | The Game Boy's 144 lines as they are, in the middle of the screen, and back |

Pressed in a pause, a key shows once the game goes on; on the Game Boy and the 2600 only the last one counts, `S` included.

### The Game Boy's brightness

A Game Boy's white fills most of its screen, and on a TV that glares. **`-` makes it darker, `=` brighter,** in five steps: the white comes down and the two
greys with it, black stays black. A game starts at 4, one under the brightest. **Brightness** in the settings menu is the same, and it is kept.

![The five steps: white, the two greys and black](../../images/manual/gameboy-brightness.png)

## The settings menu

`M` stops the game, in a pause too, and shows its settings, all at once.

![The menu of the NES and the Master System, of the Game Boy, the Atari 2600 and the Atari 7800](../../images/manual/console-menu.png)

(NES and Master System, Game Boy; below, the 2600 and the 7800 over our own paddle tests.)

| Stick or key | What it does |
|---|---|
| Up, down | Another line: a joystick in either port, or the arrow keys, with CONTROL or without |
| Left, right | Changes it |
| Fire, RETURN, SPACE | The next value; or does what the line says, as you let go |
| `M`, `P` | The game goes on |

| Line | Console | The same as |
|---|---|---|
| **Go on** | all | `M` |
| **Picture** | NES, Master System: Smooth, Sharp | `X` |
| | 2600: Color, B & W | `C` |
| | 7800: Color, Grey | `G` |
| **View** | NES, Master System: Full, Aspect. Game Boy: Full, 1:1 | `Z` |
| **Brightness** | Game Boy: 1 to 5 | `-` `=` |
| **Left, Right difficulty** | 2600: B, A | `L`, `R` |
| **Memory card** | 2600, 7800: In, Out | [The memory card](#the-memory-card) |
| **Equalizer**, its seven bands | NES, Master System, Game Boy: Off, On; -12 to +12 dB each | the [music player's](Music.md#the-equalizer-and-the-filters) |
| **High pass, Low pass** | NES, Master System, Game Boy | the music player's |
| **Ports** | all | `S` |
| **Save prefs** | all but the 5200 | Writes the settings, the game's save and the memory card now: `Done` or `Failed` ([Saved games](#saved-games)) |
| **End the game** | all | `ESC` |

**The sound's settings are the music player's own,** so what suits your TV is set once. The bands count while the equalizer is on. The game is silent in the
menu: you hear a change when it goes on. The 2600, 7800 and 5200 have none of these.

## Sticks and buttons

| Atari | Atari 5200 | Atari 7800 | NES | Game Boy | Atari 2600 | Master System |
|---|---|---|---|---|---|---|
| Stick | stick, all the way | joystick | d-pad | d-pad | joystick | d-pad |
| Trigger | bottom button | left button | A | A | fire | button 1 (Start in most games) |
| SHIFT (player 1), SPACE (player 2), a Joy2B+'s button 2 | top button | right button | B | B | second button | button 2 |
| A Joy2B+'s button 3 | | | | | third button | |
| START | START | RESET | Start | Start | RESET | PAUSE |
| SELECT | PAUSE | SELECT | Select | Select | SELECT | RESET |
| OPTION | RESET | PAUSE | | | | |
| Paddles | in six games | yes | Arkanoid | | yes | in seven games |
| Players | 2 | 2 | 2 | 1 (port 1) | 2 | 2 |

**Wizard of Wor** has its one player on the 5200's second controller: the cart gives that one the Atari's port 1.

### Controllers that are proven

Played on a real Atari, an NTSC 800 or 800XL. Nothing has to be switched on for any of them.

| Controller | Works | Not tried yet |
|---|---|---|
| **Joystick** | The menu, the music player, the Atari's own games, all six consoles | |
| **Atari paddles** | The Atari's own games; the 2600; the 5200 (Kaboom!); the NES's Arkanoid; the Master System's Woody Pop, Galactic Protector, Megumi Rescue, BMX Trial, OutRun and Super Racing; the 7800 (our own paddle test) | OutRun 3-D; the two Japanese Arkanoids |
| **CX22 Trak-Ball,** which plays as a joystick | The Atari's own games; the 2600 (Centipede), the 5200, the 7800, and the NES and Master System (Marble Madness) | Game Boy. In the cart's menus a joystick or the keys are better |
| **Joystick in one port, paddles in the other,** `S` between them | Yes | |
| **Driving controller** | Not proven: no success yet, with one that may be broken | |
| **Joy2B+,** a joystick with more buttons on the paddle lines | | In simulation only |

**Never plug in a real 5200 or ColecoVision controller:** an Atari's port has +5V where some of them have a switch to ground.

### Paddles

One pair is two players: the first paddle player 1, the second player 2, each with its button. Either port, or `S`.

- **2600:** every paddle game. Many use only a part of the turn, as on a 2600.
- **5200:** Gorf, Kaboom!, Castle Crisis, Star Wars Arcade, Super Breakout and Missile Command take the stick as a place, not a direction: paddles fit them, and a
  joystick moves the place along.
- **NES:** Arkanoid, for its own knob. START starts, SELECT picks one or two players; a joystick plays it too. The Japanese Arkanoid and Arkanoid II know them as well
  (in II both play at once). No other NES game the cart plays takes a paddle.
- **Master System:** the paddle of Japan, one button. Woody Pop, Galactic Protector (two players), Megumi Rescue, BMX Trial, OutRun, OutRun 3-D and Super Racing find
  it by themselves; Super Racing in port 1 only. **Center the knob before the game starts:** OutRun looks for a paddle only then; hold the button for gas.
- **7800:** as on a 2600, for the few new games that take them; Atari made none.

## What plays

| | Atari 5200 | Atari 7800 | NES | Game Boy | Atari 2600 | Master System |
|---|---|---|---|---|---|---|
| Files | `.A52`, `.CAR` | `.A78` | `.NES` | `.GB`, `.GBC` | `.A26`, `.BIN`, `.ROM` | `.SMS` |
| Up to | 40K | 512K | 1 MB | 2 MB | 512K | 1 MB |
| Picture | **full colour** | **full colour** | grey | four greys | **full colour** | 16 greys |
| Pictures a second (NTSC) | 60 | 60, fewer when a lot moves | about 30 | 60 | 60 | about 30 |

- **A file goes by its header** whatever its name: a 7800, NES, Game Boy or Master System game called
  `.BIN` or `.ROM` plays at once. A 2600 file has none: RETURN on its `.BIN` or `.ROM` shows
  [the type list](The-Menu.md#the-type-list), with `Atari 2600` highlighted for most games.
- **Remember** doesn't keep a console's game: what it had stays.
- **Not there:** colour for the NES, the Game Boy and the Master System; light guns.
- **Speed:** one frame an Atari field. A game made for NTSC runs a sixth slow on a PAL
  Atari, one made for PAL a fifth fast on an NTSC one.
- **Sound:** POKEY plays each console's own voices; a 5200's are POKEY's to begin with.
- **A game that doesn't start** says why: [Messages](Troubleshooting.md#messages).

## Saved games

A NES, Game Boy or Master System cartridge with a battery (Zelda, Final Fantasy, Kirby, Pokemon) keeps its saves on the cart's drive. (On a
real Atari so far a Game Boy game's.)

- **Save in the game as it wants it, then leave with `ESC`:** that is when the cart writes the save, and the next start of the game has it.
  **Switch the Atari off or press the cart's button in the game, and what it saved since its start is lost.**
- **Or without leaving:** `M`, then **Save prefs:** it writes the game's save and the memory card as well as the settings. The menu stands still while the cart writes, up to some seconds; `Done`, and it is on the drive.
- **After `ESC`, wait for the menu before you switch off.** The screen stays black while the save is written: mostly a moment, the first save
  of a big game up to some seconds.
- **The file is `NAME.SAV` beside the game,** 8K for most, 32K at most. The menu doesn't list it. It is made only when the game has written something. To start
  afresh, delete it over USB.
- **PC emulators use the same file:** copy it either way, with the game's name. Copied as read-only it loads, but the cart can't write it: `Not saved: .SAV is read-only`.
- **Two games of one name in one folder** (`Tetris.nes`, `Tetris.gb`) share a save: keep the consoles in folders of their own.
- **`Drive full: not saved`** in the menu: there was no room, and an older save is as it was. Free some room before you play on.
- A Game Boy game's clock isn't kept. A 5200 game has no saves.

### The memory card

Some 2600 and 7800 games, most of them homebrews, keep high scores and settings on a **SaveKey**, a small memory card for the second joystick port
(the AtariVox has the same memory). The cart has one, always plugged in: a game that knows the card finds it by itself, the others never see it, and a joystick in port 2
plays beside it.

- **One card for all games,** as a real one: `SAVEKEY.SAV` in the drive's first folder, 32K, made when a game first writes to it; written as the saves above, by `ESC` or **Save prefs.**
- **Memory card: Out** in [the settings menu](#the-settings-menu) unplugs it, for every game until you plug it in again. A game mostly looks for the card as it starts.
- A new card is empty: delete the file over USB. The AtariVox's voice isn't there, nor a real card in the Atari's own port.

### Atari 5200 cartridges

A 5200 has the Atari computer's own chips at other addresses, so nothing is converted: the Pico runs the game, and
**your Atari's ANTIC, GTIA and POKEY make its picture and sound**, in the 5200's modes and colours.

- **Files:** `.A52`, of 4K, 8K, 16K (one chip or two: the cart finds out), 32K and Bounty Bob Strikes Back's 40K; and a file
  with a CAR header of type 4, 6, 7, 16, 19 or 20, whatever its name. A dump without a header is known only by `.A52`: rename a `.BIN`.
- **All 71 games tried** run on a PC as in the atari800 emulator; 25 have been played on an 800 with 16K and an 800XL, and all of them work. Known to differ: in Montezuma's
  Revenge a few characters move a moment late.
- **The BIOS** is Altirra's, in the firmware. Two homebrews, Castle Blast and Koffi, need Atari's own: put it, a file of
  2,048 bytes, in a folder `/5200-ROM` on the drive.
- **Not there:** a real 5200 controller or a ColecoVision one (**don't plug one in**: an Atari's port has +5V where some of them
  have a switch to ground), players 3 and 4, a PAL Atari's right speed (a sixth slow).

### Atari 7800 cartridges

The Pico runs the game and its picture chip, MARIA; **your Atari's ANTIC, GTIA and POKEY show and play it**. The 7800's
colours are the Atari's own. It can have 25 of them on a line where the Atari has four and its players: the cart changes them while the line is drawn.

- **Files:** `.A78`, up to 512K, with the 128 bytes of header they come with; one without a header is known by its size. The game is played from the cart's flash.
- **All 58 games tried** run on a PC as in the Pi7800 emulator. Boards: plain up to 48K, SuperGame (with RAM, and 144K), Activision's, Absolute's, and a POKEY in
  the cartridge (Ballblazer, Commando).
- **The picture:** mostly the 7800's. In a line with many colours a small thing can have a near colour for a moment; in the fine lines (320 pixels: text, One-on-One
  Basketball, Tower Toppler) a colour can be off by more. `G` makes the picture grey, with fewer colours to go wrong.
- **When a lot moves** (Fatal Run, Planet Smashers) some pictures are left out; the game keeps its speed and its sound.
- **Not there:** light guns, the two difficulty switches, the high score cartridge, a YM2151, the boards of some newer homebrews
  (`7800: board not supported`); a PAL Atari's right speed.
- A `.A78` holds 7800 games alone: a 2600 game is a `.A26`.

### NES cartridges

The iNES header's mapper number says which board the game was on.

| Mapper | Board, games |
|---|---|
| 0, 1, 2, 3, 4, 7, 66 | NROM, MMC1, UxROM, CNROM, MMC3, AxROM, GxROM: most of what was sold |
| 9, 10 | MMC2 (Punch-Out), MMC4 |
| 11, 144 | Color Dreams, Wisdom Tree; Death Race |
| 34 | BNROM (Deadly Towers), NINA-001 (Impossible Mission II) |
| 41, 228 | Caltron 6-in-1; Cheetahmen II (Action 52 is over 1 MB: not) |
| 71, 232 | Camerica (Fire Hawk, Bee 52, Dizzy); the Quattro cartridges |
| 79, 113, 146 | American Video Entertainment, Sachen |
| 206 | DxROM, MMC3's forerunner |
| 47, 118, 119 | MMC3 wired otherwise (Super Spike V'Ball, Goal! Two, Pin-Bot, High Speed) |
| 64 | Tengen's RAMBO-1 (Klax, Shinobi) |
| 65, 69 | Irem H3001; Sunsoft FME-7 (Batman: Return of the Joker), without the 5B's sound |
| 38, 70, 86, 87, 89, 93, 94, 101, 140, 152, 180, 184, 240 | Japanese and Asian boards of one or two chips |

Not there: MMC5 (Castlevania III, Koei's games), Sunsoft-4 (After Burner) and the rest; `.FDS`
and `.UNF` files. (`.NSF` files are [music](Music.md).) Klax shows one wrong line near the bottom. An MMC3 game that keeps its
background's tiles at `$1000` can split its screen on another line than a NES. On an Atari
mappers 0, 1, 2, 4 and 66 have played; the others in tests on a PC.

### Game Boy cartridges

No mapper, MBC1, MBC2, MBC3 (its clock runs while the game does), MBC5, with up to 32K of RAM.
Also MBC1 multicarts, MMM01, HuC1, HuC3, Wisdom Tree's and M161, tried only with made-up
cartridges. A `.GBC` file plays, in grey, if it also runs on a plain Game Boy. The normal view fills 216
lines: each two Game Boy lines are three here, the made-up one a mix of its neighbours. Not
there: Color-only games, the link cable, MBC6, MBC7, TAMA5, the camera, changes a game makes
inside a line.

### Atari 2600 cartridges

The Atari's GTIA has the 2600's own 128 colours: four on a line, a new four on each. The cart
finds out by size and content which cartridge a file is from (in brackets the emulators' short name):

| Size | Types |
|---|---|
| 2K, 4K | Atari 2K and 4K, CommaVid (CV) |
| 8K | Atari (F8), Parker Bros (E0), M-Network (E7), Amiga Power Play (FC), Activision (FE), Tigervision (3F), UA Limited (UA), EconoBanking (0840), Fotomania (0FA0) |
| 10K, 12K | Pitfall II (DPC); CBS RAM Plus (FA) |
| 16K, 32K | Atari (F6, F4), M-Network (E7), Tarzan (JANE), Amiga Power Play (FC), Tigervision (3F) |
| 64K | Homestar Runner (EF), Dynacom Megaboy (F0), Amiga Power Play (FC), Tigervision (3F) |
| to 512K | Tigervision (3F), Amiga Power Play (FC) |

The Atari types also with 128 bytes of extra RAM. Not there: a fifth colour in one line (it shows as
one of the four), the Supercharger, ARM cartridges, 3E, the keypads. In Omega Race SHIFT is the
second button; CBS's Booster Grip itself doesn't work.

### Master System cartridges

Sega's own type, Codemasters' and the 4 PAK's, with up to 16K of RAM; the cart finds out which. All
192 lines show; the 8 columns at the left edge, which most games leave blank, and about 6 at
the right don't in the normal view. Not there: Game Gear and SG-1000 games, the sports pad,
the FM sound. Two colours of the same brightness look the same, something that blinks every other
frame is always there or never, and two games stay black.

## Credits and links

The full terms of each: [NOTICE](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/NOTICE).

### Atari 5200

The core, the 6502 player and the session are this fork's own code, by grimmaceil, developed with Claude (Anthropic).

- **Altirra's 5200 OS ROM replacement** by Avery Lee: the BIOS, unchanged, under its notice.
  https://www.virtualdub.org/altirra.html
- **atari800** by its developers (GPL version 2 or later): how a 5200 behaves, and what the core is compared with, picture by
  picture. None of its code is copied. https://github.com/atari800/atari800

### Atari 7800

- **Pi7800** by Ivan Vettori (GPL version 3): the emulator is this fork's code in its shape, and under its licence; it is also what the core is
  compared with, picture by picture. https://github.com/ivanvddr/Pi7800
- The 6502, the player and the session are the 5200's; the picture's code by grimmaceil, developed with Claude (Anthropic).

### NES

- **InfoNES** by Jay Kumogata (Jay's Factory): the NES emulator. Its
  v0.93J files are under the GNU GPL version 2 (its `readme.html`: "GPL2").
  His repository, with a later version:
  https://github.com/jay-kumogata/InfoNES. It is based on pNesX by Racoon,
  NesterJ and nester by Darren Ranalli ([a copy](https://github.com/pqrs-org/NesterDC)), and DarcNES by Alastair Bridgewater
  ([a copy](https://github.com/iPodLinux-Community/iDarcNES)); its processor thanks VirtuaNES by Norix.
- **pico-infones** by Shuichi Takano: InfoNES on the Raspberry Pi Pico
  (GPL version 3): https://github.com/shuichitakano/pico-infones
- **pico-infonesPlus** by Frank Hoedemakers and PicoPlus-devel, where the
  firmware's InfoNES files come from (GPL version 3):
  https://github.com/PicoPlus-devel/pico-infonesPlus. Its sampled sound (DMC) follows **Mesen2** by Sour
  (GPL version 3 or later): https://github.com/SourMesen/Mesen2
- **Joy2B+** by ascrnet, the joystick with more buttons: read from its published wiring and test
  program: https://github.com/ascrnet/Joy2Bplus
- **The sound:** the voices are InfoNES's, reworked here by grimmaceil, developed with Claude (Anthropic): our own wave and length tables, each voice averaged
  over the scan line, the notes' true pitch, the triangle and the noise put right. All that brings it to the Atari, the levels through POKEY, the equalizer
  and the filters, is this fork's own.
- The NES session, the 6502 player, the views over flash and the virtual
  pad by grimmaceil, developed with Claude (Anthropic). The mappers from
  the NESdev wiki's pages (https://www.nesdev.org/wiki/Mapper; several of
  them are Disch's notes), Arkanoid's knob too (https://www.nesdev.org/wiki/Arkanoid_controller);
  which files are the Japanese games, and the colours' brightness: the tables of FCEUX (https://github.com/TASEmulators/fceux).

### Game Boy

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

### Atari 2600

- **Pi2600** by Ivan Vettori (GPL version 3): the emulator is this fork's
  code in its shape, and under its licence.
  https://github.com/ivanvddr/Pi2600
- **Stella** by Bradford W. Mott, Stephen Anthony and the Stella Team (GPL
  version 2 or later): what a 2600 does cycle by cycle, the byte patterns
  that tell the cartridge boards apart (most of them MESS's), the pictures
  to compare with. None of its code is copied.
  https://github.com/stella-emu/stella
- **The SaveKey,** the memory card for the 2600 and 7800: AtariAge's, after the memory in the
  [AtariVox](https://store.atariage.com/products/atarivox-speech-synthesizer) by Richard Hutchinson. Ours is written from its chip's data sheet.
- The session, the 6502 player and the picture's code (the Game Boy's too) by
  grimmaceil, developed with Claude (Anthropic).

### Sega Master System

The emulator is this fork's own code; what came from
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
- **MAME** by its developers (GPL version 2 or later; the files read, BSD): the picture chip and the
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
