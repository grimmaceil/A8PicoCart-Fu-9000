# Quick Start

A8PicoCart Fu 9000 is a cartridge emulator, disk drive, tape player, printer,
video and music player for the Atari 400, 800, XL and XE. When plugged into a PC
with a USB-C cable it appears as a USB drive called `A8-PICOCART` (15 MB),
so you can copy Atari software to it. When plugged into an Atari it shows a
menu of those files and starts the one you pick.

**ALWAYS REMOVE THE CARTRIDGE FROM YOUR ATARI BEFORE PLUGGING IN A USB
CABLE.**

**ATARI 800: NEVER PUT THE CART IN THE RIGHT SLOT: IT FRIES THE PICO.** Left
slot only (why: [The Atari 400 and 800](Atari-400-and-800.md#the-right-cartridge-slot)).

1. **Put the firmware on the cart** (once, and for each new release):
   [USB Drive and Firmware](USB-Drive-and-Firmware.md#flashing). Coming from
   the original A8PicoCart firmware, v0.2.2, or any build before v0.2.23,
   follow the [upgrade steps](USB-Drive-and-Firmware.md#upgrading-to-v042)
   instead.
2. **Copy your files to `A8-PICOCART`** from the PC: `.CAR`, `.ROM` and
   `.BIN` (cartridges), `.XEX` (programs), `.ATR`, `.XFD` and `.ATX` (disks),
   `.CAS` (tapes), `.TXT` (text) and `.A8V` (videos); [music](Music.md): `.SAP`, `.SID`,
   `.MOD`, `.MP3` and many more; and [games of other consoles](Console-Games.md): `.A78`, `.A52`,
   `.A26` (or a 2600's `.BIN`), `.NES`, `.GB`, `.GBC` and `.SMS`. You can make folders to sort them.
3. **Eject the drive** on the PC before unplugging the cable: the cart writes
   its file table a moment after the last copy.
4. **Insert the cart with the Atari switched off.** On an XL or a 400/800,
   the "S..A" side of the cartridge edge faces you; on an XE it faces up. On
   an **800, use the LEFT slot only** (the right slot fries the Pico) **and
   keep the right slot empty** (a cartridge there can damage the Pico too).
5. **Switch the Atari on.** The menu appears. Move with the cursor keys or
   the joystick, and press RETURN or fire to start the highlighted file.

![The menu after power-on](../../images/manual/menu-root.png)

## The things to know

- **Up/down:** the cursor keys, `-` and `=`, or the stick. **A page on/back:**
  `*` and `+`, or the stick right/left. **Start:** RETURN or fire.
  **Up a folder:** `B`. **Search:** `Esc`. All keys: [The Menu](The-Menu.md).
- **Letter keys work unshifted only** (`b`, not SHIFT+B).
- **Cartridges:** RETURN on a `.CAR`, `.ROM` or `.BIN`. The cart looks inside the file: with a
  header it starts at once, without one you pick its type from a list, the likeliest first:
  RETURN again starts it. [Cartridges](Cartridges.md#car-rom-and-bin-files).
- **Disks:** RETURN on a disk image boots it as D1:. To use several disks,
  press `>` on each to build the drive list (D1:-D4:, up to ten disks), then
  RETURN. **Hold SELECT** while a program reads the disk to change to the next
  one. [Disks and Tapes](Disks-and-Tapes.md).
- **BASIC is off** unless you tap **OPTION** in the menu ("BASIC" in inverse
  on the bottom line). On a 400/800 or a 1200XL (no BASIC built in) it
  needs an 8K BASIC image in the cart's `/BASIC-ROM` folder.
- **`X`** boots the Atari with no cartridge image (from a real disk drive,
  for example), with BASIC as the switch says.
- **Printing** from a disk program goes to text files in `/PRINTER` on the
  cart; `P` switches that off. [Printer, Text and Videos](Printer-Text-and-Videos.md).
- **`R` (Remember)** makes the cart start what you started last, at the next
  power-on.
- **On a 32K 400/800** the cart adds the missing 16K (the `K=48K` mark on the
  bottom line): [The Atari 400 and 800](Atari-400-and-800.md).
- **Back to the menu** from a game, or **a lock-up**: the cart's reset
  button, short, then RESET on the Atari, once (a 400/800 often needs
  none); only if RESET does nothing, switch the Atari off and on.
- **In a game of another console:** `ESC` ends it, `P` pauses, `M` shows its settings, `S` swaps the two
  joystick ports, paddles too; `-` and `=` set a Game Boy's brightness. START and SELECT are the console's, SHIFT is the second button. **Leave a game you saved in with
  `ESC`** (or **Save prefs** in the `M` menu): only then the cart keeps the save. All the keys: [Games of Other Consoles](Console-Games.md#keys-in-every-game).
- **Music:** RETURN on a tune plays it, then the file's other tunes and the folder's next. Up and down pick a control, left and right change it (the
  first is the tune); fire is the next picture, `C` the colours, `P` a pause; `Esc` shows the folder with the music going on, `Esc` again the menu.
  [Music](Music.md#the-controls).
- **A damaged drive:** hold fire on joystick 1 while switching on, then
  press `R` at `Reset flash memory?` (this erases the cart's files).
