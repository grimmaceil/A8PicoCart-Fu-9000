# The A8PicoCart Fu 9000 manual

For the release, **v0.6**. What is new in it: [New in v0.6](Introduction.md#new-in-v06), and [in v0.5](Introduction.md#new-in-v05), of the same day. What the test builds have since: [After v0.6](Introduction.md#after-v06-not-released-yet).

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

The user manual, chapter by chapter. The same pages, in this order, make
[A8PicoCart Manual.pdf](../../A8PicoCart%20Manual.pdf) (`tools/mkmanual.py`).

- [Introduction](Introduction.md)
- [Quick Start](Quick-Start.md)
- [The Menu](The-Menu.md)
- [Cartridges](Cartridges.md)
- [Disks and Tapes](Disks-and-Tapes.md)
- [Printer, Text and Videos](Printer-Text-and-Videos.md)
- [The Atari 400 and 800](Atari-400-and-800.md)
- [Games of Other Consoles](Console-Games.md)
- [Music](Music.md)
- [USB Drive and Firmware](USB-Drive-and-Firmware.md)
- [Hardware](Hardware.md)
- [Troubleshooting](Troubleshooting.md)
- [Credits](Credits.md)
