# Firmware

The firmware of A8PicoCart Fu 9000, a fork of Robin Edwards'
[A8PicoCart](https://github.com/robinhedwards/A8PicoCart) with Atari
400/800 support, for the same purple Pico clone and PCB as the original.
(The cart's USB drive keeps the original's name, `A8-PICOCART`.)

## Release candidate: v0.2.24

Not in this folder yet: it is put here, under its release name, when it is
released. Until then the release is v0.2.2, below.

What's new since v0.2.2:

- one cartridge engine for both machines: every cartridge image, 2K to
  4 MB, served from the cart's flash on a 400/800 and on an XL/XE;
- bank 3 RAM (48K for a 32K 400/800) under cartridges too;
- more cartridge types, J(atari)Cart 8K to 1 MB and Flash MegaCart 4 MB
  among them (the list: [../README.md](../README.md#using-the-fu-9000-firmware));
- the USB drive no longer damages files: upstream's drive was larger than
  the flash's room for it, and on a much-used, nearly full drive a write
  could land on another file's sector without an error.

**Upgrading from v0.2.2, or from any build before v0.2.23** (upstream's
own firmware included: its drive has the same 30,716 sectors). The drive's
size changed (30,600 sectors, 58 KB smaller), so it must be made again
once:

1. Copy everything off the cart's drive to the PC.
2. Flash the new UF2 ([Flashing](#flashing), steps 1-3, below; copy no
   files yet).
3. The flash reset: with the cart in the Atari, hold fire on joystick 1
   while switching the Atari on, then press `R` at `Reset flash memory?`.
   This erases the cart's drive.
4. Copy everything back.

Known issues:

- sf2 (Street Fighter II, Flash MegaCart 4 MB) shows corrupt text on the
  800XL; under investigation.
- Flicky and sf2 are XL/XE-only games: they don't start on a 400/800.

## Current 400/800 release: v0.2.2

Download [`a8_pico_cart-v0.2.2-bc800c-nobuf-a750d0f1.uf2`](a8_pico_cart-v0.2.2-bc800c-nobuf-a750d0f1.uf2) (MD5 `a750d0f17241cc8f4236b5b410168da0`). The user reports that everything appears to work on Atari 400, 800, XL and XE, “as far as I can tell”; all listed carts over 128K work on Atari 400, 800, XL and XE, including 1 MB carts on the 800 and 800XL; cassette emulation works too. See [the hardware log](../docs/TEST-LOG.md).

## The old build: `a8_pico_cart.uf2`

`a8_pico_cart.uf2` is **an old build (2026-11-28): don't flash it.** It
has upstream's drive bug (fixed in v0.2.23: the [upgrade
steps](#release-candidate-v0224)) and none of the work since. Its record:

| | |
|---|---|
| Built from | commit `f81d94d` (2026-11-28) |
| md5 | `7f8e6d733be4fccf6eee696b20799549` |
| Tested on | an Atari 800 (OS rev. B NTSC, 48K) and an 800XL; results in [../docs/400-800-PORT.md](../docs/400-800-PORT.md) and [../docs/atr-survey.md](../docs/atr-survey.md) |
| Previous | `ef40fd3`, md5 `19d321493de886a8da2a4c7f488dfcdd` (in git history: `git show aed0d15:firmware/a8_pico_cart.uf2`) |

## Sample video

Copy this to the cart's drive with your games; the menu lists it and
RETURN plays it (NTSC Ataris; any key, START, SELECT, OPTION or fire goes
back to the menu).

- A short sample clip is in [../video/SAMPLE.A8V](../video/SAMPLE.A8V)
  (its notes and credit: [../video/README.md](../video/README.md)).

To make your own: [../tools/a8video/README.md](../tools/a8video/README.md).

## Flashing

1. **Take the cartridge out of the Atari.** Never connect USB while the cart
   is in a powered Atari.
2. **Hold the Pico's BOOTSEL button and plug it into the PC by USB**, then
   let go. A drive called `RPI-RP2` appears.
   - Already running this firmware? Instead of BOOTSEL you can eject the
     `A8-PICOCART` drive, open the cart's USB serial port (e.g. `COM4` on
     Windows, any speed) and send `B`: it restarts into `RPI-RP2`.
3. **Copy the release's UF2, `a8_pico_cart-<release>.uf2`, to `RPI-RP2`.**
   Until the release candidate is released, the current release is
   `a8_pico_cart-v0.2.2-bc800c-nobuf-a750d0f1.uf2` (above).
   `a8_pico_cart.uf2` is an old build (2026-11-28): don't flash it. The
   Pico restarts by itself and comes back as a drive called `A8-PICOCART`.
   Files already on the cart stay there: flashing doesn't touch them.
   (Going from a build before v0.2.23 to v0.2.23 or later, the drive must
   be made again once: the upgrade steps above, with the flash reset
   before any file goes back.)
4. **Copy your files to `A8-PICOCART`**: `.CAR`, `.ROM`, `.XEX` and `.ATR`,
   in folders if you like.
5. **Eject the drive before unplugging** (in Windows: right-click, Eject).
   The cart writes its file table a moment after the last copy; pulling it
   out too soon can lose files.
6. **With the Atari switched off, insert the cart, then switch on.** The menu
   comes up.

To check the download: `certutil -hashfile a8_pico_cart-<release>.uf2 MD5`
(Windows) or `md5sum a8_pico_cart-<release>.uf2` (Linux/macOS) should print
the release's md5, `<release md5>`. For v0.2.2, the release until then:
`a750d0f17241cc8f4236b5b410168da0`.

## Using it

The menu's keys, BASIC, disks, the printer, carts over 128K, getting back
to the menu and the rest:
[Using the Fu 9000 firmware](../README.md#using-the-fu-9000-firmware) in
the main README.
