# The A8PicoCart Fu 9000 manual (v0.3 and v0.3.26)

The release is v0.3. The source (v0.3.26, not released) adds more: each page says from which
version. The PDF was last made at v0.3.26. One page is an experiment's, v0.3.S1:
[Master System Games](Master-System-Games.md), not tried on an Atari.

> **WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

The user manual, chapter by chapter. The same pages, in this order, make
[A8PicoCart Manual.pdf](../../A8PicoCart%20Manual.pdf) (`tools/mkmanual.py`).

- [Introduction](Introduction.md)
- [Quick Start](Quick-Start.md)
- [The Menu](The-Menu.md)
- [Cartridges](Cartridges.md)
- [Disks and Tapes](Disks-and-Tapes.md)
- [Printer, Text and Videos](Printer-Text-and-Videos.md)
- [NES Games](NES-Games.md)
- [Game Boy Games](Game-Boy-Games.md)
- [Atari 2600 Games](Atari-2600-Games.md)
- [Master System Games](Master-System-Games.md)
- [The Atari 400 and 800](Atari-400-and-800.md)
- [USB Drive and Firmware](USB-Drive-and-Firmware.md)
- [Hardware](Hardware.md)
- [Troubleshooting](Troubleshooting.md)
- [Credits](Credits.md)
