# NES Games

**In the source (from v0.3.22), not released.** The cart's Pico runs a NES
and the Atari shows its picture and plays its sound; everything else in
this manual works as before. Before v0.3.22 it was a fork of its own,
A8PicoNES: which of its builds ran on which machine is in the `v0.0.x` rows
of the repository's `docs/TEST-LOG.md`.

## Games

- **Files:** iNES cartridge files, `.NES` (with the `NES\x1A` header), up
  to 1 MB, copied to the drive like any other. The menu lists them;
  RETURN or fire plays one. No `.FDS`, `.NSF` or `.UNF`.
- **Mappers:** the [cartridge types](#cartridge-types) below. Any other gets
  [a message](Troubleshooting.md#messages) and nothing starts.
- **The picture:** grey (HIP: GTIA 9 and 10 on alternate fields), one NES
  line to one Atari line, 224 lines on NTSC, 239 on PAL, about 30 pictures
  a second (25 on PAL). **The sound:** POKEY.
- **Not there:** colour, saves (a game's battery RAM is not kept).
  An MMC3 game that keeps its background's tiles at `$1000` can split its
  screen on another line than a NES. The emulator is always an NTSC NES, one NES frame an Atari
  field (60 a second on NTSC, 50 on PAL): a PAL game runs a fifth fast on
  an NTSC Atari, an NTSC game a sixth slow on a PAL one.

## Cartridge types

The iNES header's mapper number says which board the game was on. An old
tool's name in the header ("DiskDude!") is seen and its false number not
believed.

| Mapper | Board, games |
|---|---|
| 0, 1, 2, 3, 4, 7, 66 | NROM, MMC1, UxROM, CNROM, MMC3, AxROM, GxROM: most of what was sold (MMC1's 512K board too: Dragon Warrior III and IV) |
| 9, 10 | MMC2 (Punch-Out) and MMC4 |
| 11, 144 | Color Dreams, Wisdom Tree (Crystal Mines, Bible Adventures); Death Race (its header may say 11: known by the file's checksum) |
| 34 | BNROM (Deadly Towers) and NINA-001 (Impossible Mission II) |
| 41, 228 | Caltron 6-in-1; Cheetahmen II (Action 52 is bigger than 1 MB: not) |
| 71, 232 | Camerica (Fire Hawk, Bee 52, Dizzy); the Quattro cartridges, the Aladdin's too |
| 79, 113, 146 | American Video Entertainment, Sachen (Krazy Kreatures, F-15 City War) |
| 206 | DxROM, MMC3's forerunner |
| 47, 118, 119 | MMC3 wired otherwise (Super Spike V'Ball with Nintendo World Cup; Goal! Two, Pro Sport Hockey; Pin-Bot, High Speed) |
| 64 | Tengen's RAMBO-1 (Klax, Shinobi, Skull & Crossbones) |
| 65, 69 | Irem H3001; Sunsoft FME-7 (Batman: Return of the Joker), without the sound chip of its 5B version |
| 38, 70, 86, 87, 89, 93, 94, 101, 140, 152, 180, 184, 240 | Japanese and Asian boards of one or two chips (86 without its speech chip) |

Not there: MMC5 (5: Castlevania III, Koei's games), Sunsoft-4 (68: After
Burner) and the rest. Klax shows one wrong line, near the picture's
bottom.

Tried so far, on the PC and in the simulator: a made-up cartridge of every
type, and games of 9, 11, 34 (NINA-001), 41, 47, 64, 69, 71, 79, 113, 118,
119, 144, 228 and 232. MMC1's 512K board: on the PC only. On an Atari: 0, 1, 2, 4 and 66.

## Controls

Two NES pads: port 1's and port 2's.

| NES | Atari |
|---|---|
| d-pad | the stick |
| A | the trigger |
| B | SHIFT (pad 1), SPACE (pad 2); a Joy2B+'s button 2 |
| Select | SELECT (both pads) |
| Start | START (both pads) |

| Key | What it does |
|---|---|
| `P` | Pause; `P` again goes on |
| `Z` | The aspect view, and back (pressed in a pause: once `P` goes on): the whole picture, all 256 columns averaged two to one, with black at both sides. Each game starts in the normal view, which fills the width. In the source since v0.3.29; not seen on an Atari yet |
| `S` | Swaps the two joystick ports, as if you swapped the plugs; `S` again swaps them back. SHIFT stays player 1's button and SPACE player 2's. While SPACE is held, no other key but SHIFT works |
| `ESC` | Ends the game: the menu again (the cart's button does too) |
| `J` | Port 1: a joystick (each game starts so) |
| `T` | Port 1: an Atari trak-ball (CX22 or CX80, switched to trak-ball) |
| `D` | Port 1: a driving controller (CX20) |
| `1`-`8` | Port 1: the trak-ball's or controller's speed (8, the start, moves on every count; each lower digit needs twice the counts) |
| `CONTROL` with any of these | The same for port 2 |

The settings last for the game; nothing shows when a key is pressed.

## Input devices

- **A joystick** in either port: the d-pad and A; B and the NES buttons
  from the keys above.
- **Joy2B+** (a joystick with buttons 2 and 3 on the pot lines): button 2
  is B, button 3 does nothing. Its polarity is still to be read on the
  owner's pad (TEST-LOG, v0.0.21).
- **Atari trak-ball** (`T`): rolling moves the d-pad (right is Right, down
  is Down).
- **Driving controller** (`D`): clockwise is Right.
- **Commodore 1351 mouse** in its joystick mode (its right button held at
  power-up): moves as a stick, no key. Not tried yet.
