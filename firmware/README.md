# Firmware

The releases only: v0.3 is the newest. The source is further on (v0.3.26: videos on PAL, NES, Game Boy
and Atari 2600 games; on the branch `sms`, an experiment, Master System games) and has no firmware file here yet: [where it stands](../docs/HANDOFF.md).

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
2. **Flash v0.3** ([Flashing](#flashing), steps 1-3, below; copy no files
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

## Release v0.3 (2026-12-13)

Download [`a8_pico_cart-v0.3-6bdab837.uf2`](a8_pico_cart-v0.3-6bdab837.uf2)
(md5 `6bdab83777352d39cfa4fbbb391a3d55`), the only firmware file here.
Older releases are in the repository's tags (`v0.2.2`).

v0.3 is test build v0.2.32 under its release name (the same code; only
the version text and the build date differ), tried on the user's 800 and
800XL: everything works on both; the v0.3 UF2 itself was checked on both
before the release ([../README.md](../README.md#what-was-tested)).

What's new since v0.2.2:

- one cartridge engine for both machines: every cartridge image, 2K to
  4 MB, served from the cart's flash on a 400/800 and on an XL/XE;
- bank 3 RAM (48K for a 32K 400/800) under cartridges too;
- 30 more cartridge types than the original, 64 in all: J(atari)Cart 8K
  to 1 MB, Flash MegaCart 4 MB, aDawliah, XEGS 64K banks 8-15, Right slot
  8K and 4K (the cart in the left slot) and Low bank 8K among the newest (the table:
  [../README.md](../README.md#cartridges));
- the USB drive no longer damages files (the bug above);
- Street Fighter II (sf2) runs right on the XL/XE (its text was corrupt);
- the menu's bus scan runs on the XL/XE too, as a measurement (`?`,
  `/TIMING.TXT`).

Everything the fork adds to the original:
[../README.md](../README.md#what-the-fork-adds).

Known issues: Flicky and sf2 are XL/XE-only games (they switch the OS ROM
out for the RAM under it, which a 400/800 doesn't have); the rest:
[../README.md](../README.md#known-issues-and-limits).

## Sample video

Copy one to the cart's drive with your games; the menu lists it and RETURN
plays it (any key, START, SELECT, OPTION or fire goes back to the menu).

- [../video/SAMPLE.A8V](../video/SAMPLE.A8V): a short sample clip in colour;
- [../video/SAMPLE GREY.A8V](../video/SAMPLE%20GREY.A8V): the same clip in
  hi-res grey, twice the rows
  (notes and credit: [../video/README.md](../video/README.md)).

**They need v0.3.3 or later** (in the source, with no UF2 here yet), which
plays them on NTSC and PAL machines. The released v0.3 plays only the first
file format, on NTSC machines, and answers `A8V: a newer version`: its own
sample is under the repository's tag `v0.3`, `video/SAMPLE.A8V`.

To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## Flashing

1. **Take the cartridge out of the Atari.** Never connect USB while the cart
   is in a powered Atari.
2. **Hold the Pico's BOOTSEL button and plug it into the PC by USB**, then
   let go. A drive called `RPI-RP2` appears.
   - Already running this firmware? Then it goes without the button, and the
     case stays shut: [Flashing without BOOTSEL](#flashing-without-bootsel).
3. **Copy the release's UF2, `a8_pico_cart-v0.3-6bdab837.uf2`, to
   `RPI-RP2`.** The Pico restarts by itself and comes back as a drive
   called `A8-PICOCART`. Files already on the cart stay there: flashing
   doesn't touch them. (Going from a build before v0.2.23 to v0.3, the
   drive must be made again once: the upgrade steps above, with the flash
   reset before any file goes back.)
4. **Copy your files to `A8-PICOCART`**: `.CAR`, `.ROM`, `.XEX`, `.ATR`,
   `.XFD`, `.ATX`, `.CAS`, `.TXT` and `.A8V`, in folders if you like.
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

To check the download: `certutil -hashfile a8_pico_cart-v0.3-6bdab837.uf2 MD5`
(Windows) or `md5sum a8_pico_cart-v0.3-6bdab837.uf2` (Linux/macOS) should
print `6bdab83777352d39cfa4fbbb391a3d55`.

## Using it

The menu's keys, BASIC, disks, the printer, carts over 128K, getting back
to the menu and the rest:
[Using the Fu 9000 firmware](../README.md#using-the-fu-9000-firmware) in
the main README.
