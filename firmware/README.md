# Firmware

The releases only: v0.7 is the newest. Older ones are in the repository's tags (`v0.6`, `v0.5`, `v0.4.2`, `v0.4.1`, `v0.4`, `v0.3`, `v0.2.2`).

**WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

**UPGRADING FROM THE ORIGINAL A8PICOCART FIRMWARE, FROM v0.2.2, OR FROM
ANY BUILD BEFORE v0.2.23: THE CART'S DRIVE MUST BE MADE AGAIN ONCE.**

**Why:** the original firmware's USB drive is bigger than the flash it
lives in. It offers 30,716 sectors of 512 bytes, but the flash under it
has room for only 30,600 (3,825 blocks of 4 KB, 8 sectors each, after the
15 blocks of the sector map). The flash layer doesn't know which sectors
the PC has freed, so on a much-used, nearly full drive, once all 30,600
places are taken, a write to one of the other 116 sectors is put in a
place another file is using, and that file is quietly damaged: no error
on the PC, and a disk check finds nothing (the drive's file table is
right; the damage is below it). v0.3's drive is the flash's real size,
30,600 sectors, and a write that finds no room fails with an error on the
PC instead. A drive made by the old firmware keeps the old size until it
is made again, so it has to be erased once.

**How:**

1. **Copy everything off the cart's drive** to the PC. (A file the old
   drive already damaged stays damaged in the copy: take a file you doubt
   from its original.)
2. **Flash v0.7** ([Flashing](#flashing), steps 1-3, below; copy no files
   yet).
3. **The flash reset:** put the cart in the Atari, hold the fire button on
   joystick 1 while switching the Atari on, then press `R` at
   `Reset flash memory?`. This erases the cart's drive and makes it new at
   the right size.
4. **Copy everything back** (the cart on USB again), then eject the drive
   before unplugging.

From v0.2.23 or later, flashing is enough: the files stay.

The firmware of A8PicoCart Fu 9000, a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart), for the Atari 400,
800, XL and XE, on the same purple Pico clone and PCB as the original.
Running on a 400/800 was just the beginning: [how it grew](../README.md).
(The cart's USB drive keeps the original's name, `A8-PICOCART`.)

## Release v0.7 (2026-12-31)

Download [`a8_pico_cart-v0.7-615220c2.uf2`](a8_pico_cart-v0.7-615220c2.uf2)
(md5 `615220c20473480fea466378d9f86452`), the only firmware file here.

Tried on the user's Atari as its last test build, the same but for the number
([../README.md](../README.md#what-was-tested)).

What's new since v0.6:

- **three more pictures for the music**, out of the tune's spectrum: Spectrum, Mountains, Heat map; the phosphor saver off, or after 5 to 60 minutes; the
  flying toasters have the whole screen;
- **improved NES games**, from v0.6 on: Klax and Punch-Out sound better, Klax has no wrong line any more, Alien Syndrome shows its walls and scores, Kickle Cubicle starts (this one tried on a PC only)
  ([NES cartridges](../docs/manual/Console-Games.md#nes-cartridges)).

Everything else is v0.6's.

New in v0.6, since v0.5:

- **the NES games run on a core of this fork's own**, MIT: the same games, keys and saves, quicker and improved.

New in v0.5, since v0.4.2:

- **music with controls**: an equalizer, high and low pass, back and on in a tune, a loop, playlists, the folder's list with the
  music going on, fifteen pictures ([the controls](../docs/manual/Music.md#the-controls));
- **a screen saver** in the player and in the menu;
- **Atari 7800 games** (`.A78`) in full colour;
- **in every console's game**: `M`, a menu of its settings, kept with the power off; saved games; the Atari's paddles on the NES and the
  Master System; the Game Boy's brightness on `-` and `=` ([all the keys](../docs/manual/Console-Games.md#keys-in-every-game));
- **clearer sound**; a sound or a colour that went wrong in 27 of the 5200's games, and RESET in them on a 400/800;
- **`/CART.LOG`**, a short log for reporting a problem.

New in v0.4.2, since v0.4.1:

- **Atari 5200 games**: `.A52` files and `.CAR` files of the 5200's types, in the 5200's own colours;
- **a 400/800 with only 16K** starts the menu at power-on;
- **programs and tapes** show their screen with 16K, and with 32K when `K=48K` is off.

New in v0.4.1, since v0.4:

- **music**: RETURN on a tune plays it, with pictures that move to it: the Atari's own, C64, Amiga,
  Atari ST, Spectrum, PC and console tunes, and MP3 ([the files, the keys](../docs/manual/Music.md));
- **Mr. Robot** starts without asking for RETURN;
- the cart writes no log files any more (delete the old ones on USB: `/TIMING.TXT`, `/VIDTRACE.TXT`,
  `/TAPE.TXT`, `/NESTIME.TXT`, `/GBTIME.TXT`, `/A26TIME.TXT`, `/SMSTIME.TXT`);
- **Master System games**: hi-hats that were silent are heard.

New in v0.4, since v0.3:

- **cartridges**: a file is known by what is in it, `.BIN` files are listed, and a
  dump without a header gets a list of the types of its size. They run inside the flash
  chip's limits: the hardest memory test ran over an hour on each machine without an error;
- **disks and tapes**: Mr. Robot starts right on the 800 and the 800XL; tapes in two parts,
  no wait for a tape's leader;
- **programs** (`.XEX`) up to 4 MB;
- **the drive**: a power cut while the cart writes no longer damages it;
- **videos** on PAL machines too, packed sound, hi-res grey; the cart's button
  during a video brings the menu back;
- **games of four other consoles**: NES, Game Boy, Atari 2600 and Sega Master System,
  [their keys](../docs/manual/Console-Games.md).

Everything the fork adds to the original:
[../README.md](../README.md#what-the-fork-adds).

Known issues: [../README.md](../README.md#known-issues-and-limits).

## Sample video

Copy one to the cart's drive with your games; the menu lists it and RETURN
plays it (any key, START, SELECT, OPTION or fire goes back to the menu).

- [../video/SAMPLE.A8V](../video/SAMPLE.A8V): a short sample clip in colour;
- [../video/SAMPLE GREY.A8V](../video/SAMPLE%20GREY.A8V): the same clip in
  hi-res grey, twice the rows
  (notes and credit: [../video/README.md](../video/README.md)).

They play on NTSC and PAL machines. v0.3 (2026-12-13) can't play
them (`A8V: a newer version`): its own sample is under the tag `v0.3`.

To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## Flashing

1. **Take the cartridge out of the Atari.** Never connect USB while the cart
   is in a powered Atari.
2. **Hold the Pico's BOOTSEL button and plug it into the PC by USB**, then
   let go. A drive called `RPI-RP2` appears.
   - Already running this firmware? Then it goes without the button, and the
     case stays shut: [Flashing without BOOTSEL](#flashing-without-bootsel).
3. **Copy the release's UF2, `a8_pico_cart-v0.7-615220c2.uf2`, to
   `RPI-RP2`.** The Pico restarts by itself and comes back as a drive
   called `A8-PICOCART`. Files already on the cart stay there: flashing
   doesn't touch them. (Going from a build before v0.2.23 to v0.7, the
   drive must be made again once: the upgrade steps above, with the flash
   reset before any file goes back.)
4. **Copy your files to `A8-PICOCART`**: `.CAR`, `.ROM`, `.BIN`, `.XEX`, `.ATR`,
   `.XFD`, `.ATX`, `.CAS`, `.TXT` and `.A8V`, and the consoles' `.A78`, `.A52`, `.NES`, `.GB`,
   `.GBC`, `.A26` and `.SMS`, and music, in folders if you like.
5. **Eject the drive before unplugging** (in Windows: right-click, Eject).
   The cart writes its file table a moment after the last copy; pulling it
   out too soon can lose files.
6. **With the Atari switched off, insert the cart, then switch on.** The menu
   comes up.

### Flashing without BOOTSEL

For a cart that runs this firmware already (any Fu 9000 build; not a new Pico
or the original firmware: those need the button once).

**Windows:** the cart out of the Atari and on USB, then double-click
[`flash.bat`](flash.bat). It flashes the newest `.uf2` beside it; to flash
another one, drag that file onto `flash.bat`. It works through
[`flash.ps1`](flash.ps1) (from PowerShell: `.\flash.ps1 FILE.uf2`), which

1. ejects the `A8-PICOCART` drive, so the cart has written its file table;
2. sends `B` to the cart's USB serial port: the cart restarts as `RPI-RP2`;
3. copies the UF2 there and waits until the cart is back as `A8-PICOCART`.

The files on the cart stay. Eject the drive before unplugging. With more than
one cart on USB it stops and says so. If the cart doesn't answer, use
BOOTSEL as above: that always works.

**Linux and macOS:** the same by hand: eject the `A8-PICOCART` drive, send
`B` to the cart's serial port (`/dev/ttyACM0` or `/dev/cu.usbmodem...`, any
speed), copy the UF2 to `RPI-RP2`.

To check the download: `certutil -hashfile a8_pico_cart-v0.7-615220c2.uf2 MD5`
(Windows) or `md5sum a8_pico_cart-v0.7-615220c2.uf2` (Linux/macOS) should
print `615220c20473480fea466378d9f86452`.

## Using it

The menu's keys, BASIC, disks, the printer, carts over 128K, getting back
to the menu and the rest:
[Using the Fu 9000 firmware](../README.md#using-the-fu-9000-firmware) in
the main README.
