# USB Drive and Firmware

## The USB drive

Plugged into a PC by USB (out of the Atari!), the cart is a USB drive called
**`A8-PICOCART`**, 15 MB (30,600 sectors of 512 bytes). Copy your files to
it, in folders if you like, and **eject it before unplugging**: the cart
writes its file table a quarter of a second after the last write, and a
cart pulled out too soon can lose what was just copied.

- Each time the cart starts on USB it makes the folders `/BASIC-ROM` (with
  a `README.TXT`) and `/PRINTER` if they're missing.
- A new drive also has `WELCOME.TXT`.
- When the drive is full, a copy fails with a write error on the PC; it
  never lands on another file. (Up to v0.2.22, and in the original
  firmware, a much-used, nearly full drive could silently damage files.)
- Checking a copy: Windows may show you its own cached copy right after
  writing. To be sure the cart has it, eject, unplug and plug in again
  before comparing.

## Upgrading to v0.4

From **v0.2.2, the original A8PicoCart firmware, or any build before
v0.2.23**, the drive must be made again once (its size changed: 30,716
sectors before, 30,600 now):

1. **Copy everything off the cart's drive** to the PC. (A file the old
   drive already damaged stays damaged in the copy: take a file you doubt
   from its original.)
2. **Flash v0.4** ([below](#flashing); copy no files yet).
3. **The flash reset:** with the cart in the Atari, hold fire on joystick 1
   while switching the Atari on, then press `R` at `Reset flash memory?`.
   This erases the cart's drive.
4. **Copy everything back** (the cart on USB again).

From v0.2.23 or later, flashing is enough: the files stay.

## Flashing

1. **Take the cartridge out of the Atari.** Never connect USB while the cart
   is in a powered Atari.
2. **Hold the Pico's BOOTSEL button and plug it into the PC by USB**, then
   let go. A drive called `RPI-RP2` appears. (The button is on the purple
   Pico: unscrew the case if it has one.)
   - Already running this firmware? On Windows, double-click `flash.bat` in
     the `firmware` folder instead of steps 2 and 3: no button, the case stays
     shut (another UF2: drag it onto `flash.bat`). By hand, on any system:
     eject the `A8-PICOCART` drive, open the cart's USB serial port (`COM4`
     or similar on Windows, any speed) and send `B`. It restarts as `RPI-RP2`.
3. **Copy the UF2 file, `a8_pico_cart-v0.4-e487c1ae.uf2`, to `RPI-RP2`.**
   The Pico restarts by itself and comes back as `A8-PICOCART`, with all
   its files.
4. Eject the drive, unplug, put the cart in the Atari (switched off), and
   switch on. The banner shows `V0.4`.

The firmware: [firmware/](https://github.com/grimmaceil/A8PicoCart-Fu-9000/tree/main/firmware)
in the repository. To check the download, `certutil -hashfile
a8_pico_cart-v0.4-e487c1ae.uf2 MD5` (Windows) or `md5sum` (Linux, macOS)
should print `e487c1aeabc74adcbe46ba6d0c9e648a`.

## The flash reset

If the cart's drive is damaged (files the PC can't read, a drive that
won't mount), it can be erased and made new: hold **fire on joystick 1**
while switching the Atari on, then press **`R`** at `Reset flash memory?`
(any other key cancels). Every file goes; the drive comes back with
`WELCOME.TXT`, `/BASIC-ROM` and `/PRINTER`, and Remember, BASIC and the
printer switch go back to their defaults. More: [The Menu](The-Menu.md#the-flash-reset-prompt).

## The log files

At every menu start the cart adds a line to `/TIMING.TXT` on its drive:
the firmware's version, the bus timing it measured (as `?` shows it), the
bus scan's map and the sample point it chose, and the RAM line. It starts
over after 16 KB. It's for finding faults: if your cart misbehaves on a
machine, this file tells the developers about that machine's bus.

`/NESTIME.TXT`, `/GBTIME.TXT`, `/A26TIME.TXT`, `/SMSTIME.TXT` (a console game's speed), `/TAPE.TXT` and
`/VIDTRACE.TXT` are logs too. Delete any of them when you like; the next release
is meant not to write them.

## USB serial

The cart is also a USB serial port while it's on USB (any terminal, any
speed). It answers four commands, each a single capital letter; anything
else is echoed back:

| Command | What it does |
|---|---|
| `?` | The start-up diagnostics and the flash chip's ID |
| `F` | A flash read test |
| `T` | A flash byte test (10-15 seconds; it can hang at one of its steps, which it announces: unplug the cart then) |
| `B` | Restart into the bootloader (`RPI-RP2`), for flashing. Eject the drive first |
