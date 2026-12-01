# A8PicoCart Fu 9000

> **A8PicoCart Fu 9000 is a fork of Robin Edwards'
> [A8PicoCart](https://github.com/robinhedwards/A8PicoCart)** (repository
> `robinhedwards/A8PicoCart`; this one is
> [`grimmaceil/A8PicoCart-Fu-9000`](https://github.com/grimmaceil/A8PicoCart-Fu-9000)). The
> hardware, the firmware it builds on and the menu are his; his README
> follows below. The fork adds:
> - **the Atari 400 and 800** (the original works on the XL/XE only);
> - **disk images (ATR, XFD) on every machine**, through the computer's own
>   disk routine: up to four drives (D1:-D4:) chosen in the menu, up to ten
>   disks in the list for drive 1 to go through, and disk
>   changes for multi-disk programs (a key, or by the cart itself);
> - **a printer**: what a program prints to P: goes to a text file on the
>   cart;
> - **BASIC as a switch in the menu** for disk images, on a 400/800 from a
>   BASIC image on the cart.
>
> The disk drives, the printer and the BASIC switch are in the source but
> not yet in the released UF2 ([firmware/README.md](firmware/README.md)).
>
> **Work in progress:** on a real 800 the menu and 8K carts start every
> time, and 19 of the 29 ATR disks tested play, multi-part loads included;
> the 800XL needs work on ATRs. Status, hardware findings, next steps and
> credits: **[docs/400-800-PORT.md](docs/400-800-PORT.md)**; every build's
> results on hardware: [docs/TEST-LOG.md](docs/TEST-LOG.md); all the docs:
> [docs/README.md](docs/README.md).
>
> Same PCB and Pico clone as the original; only the firmware changes.
> **To flash:** cart out of the Atari, hold the Pico's BOOTSEL button while
> plugging it into a PC by USB, and copy
> [`firmware/a8_pico_cart.uf2`](firmware/a8_pico_cart.uf2) to the
> `RPI-RP2` drive that appears. It comes back as `A8-PICOCART`: copy your
> `.CAR`/`.ROM`/`.XEX`/`.ATR` files there and eject it before unplugging.
> Full steps, the build's md5 and usage notes (OPTION on an XL/XE, getting
> back to the menu): [firmware/README.md](firmware/README.md).
>
> On an XL/XE the bus
> timing is the original's: the XL/XE emulation loops compile to the same
> instructions as upstream's, except Microcalc, which no longer calls a
> divide routine in flash in the middle of a bus cycle.
>
> **Why the original fails on a 400/800.** On the XL/XE, cartridge pin S is
> PHI2, the clock the cart times every bus cycle from. On a stock 400 or 800,
> pin S carries **RASTIME** instead (400: Z104C on the motherboard; 800: the
> personality board): NAND(PHI1, PHI2 delayed ~100ns by an LC delay line).
> It falls when PHI2 falls, is low for only ~100ns, and is high for the rest
> of the cycle. The firmware took its rise for "PHI2 high", ~100ns into PHI1,
> and read the address bus and S4/S5/CCTL before they had settled. The result
> was wrong bytes, missed menu commands, and the cart driving the data bus
> during CPU writes to RAM: the garbled menu, freezes and crashes reported on
> 400/800s.
>
> **What the firmware does now**
> - At start-up it measures pin S. PHI2 is low half the cycle; RASTIME is
>   low for under a third. On a 400/800 it times each bus cycle from the pin S
>   fall (= PHI2 falling) and reads the bus ~200ns later, when the address is
>   valid, putting data on the bus as early as the XL/XE code does
>   (`bus_timing.h`, `cart_engines.h`).
> - It serves the menu sooner after power-on. A 400/800 releases reset ~30-40ms
>   after power-on and looks for a cartridge at once, while the Pico spent tens
>   of ms copying and clearing RAM before `main()` at its slow boot clock.
>   That work is now done after the clock is raised (`memmap_custom.ld`).
> - It drives RD4/RD5 at 12mA. The 800 pulls them down with 680 ohms
>   (R108/R109), more than the Pico's default 4mA can hold high comfortably.
> - At menu start, on a 400/800, it **scans its bus sample point** with the
>   menu's help (the menu echoes test reads back) and uses the middle of the
>   window that works on that machine.
>   The menu re-sends any command the cart missed.
> - **ATR files on every machine, through the OS's own SIO routine.**
>   Upstream's XL/XE ATR mode loaded a patched OS into the RAM under the OS
>   ROM, which a 400/800 doesn't have and which XL/XE programs may want. Now
>   the cart traps the ROM OS's own SIO routine for D1: (through VIMIRQ) on
>   all machines, with the trap's code in the cart's $D5xx window: no Atari
>   RAM used, no OS ROM needed in the firmware. The Pico's second core serves
>   the bus while the first reads and writes the ATR. Meant for software that
>   uses the OS's SIO routine (the OS boot, most boot disks, DOS 2.x and
>   MyDOS); custom SIO loaders, fast loaders and copy protection can't be
>   reached from the cartridge port on any Atari (use an SIO device for
>   those). On an XL/XE hold OPTION for games that need BASIC off. See
>   [docs/atr-400-800.md](docs/atr-400-800.md).
>
> **Atari 800: keep the right cartridge slot empty.** With A8PicoCart in
> the left slot, never put a cartridge in the 800's right slot at the same
> time: a right-slot cartridge ties RD4 to +5V, and the Pico's pin on that
> line is a 3.3V input/output wired straight to the cartridge edge, so it
> can be damaged. (On upstream's board as well: no part of the PCB
> protects that pin.)
>
> **Limits.** ATR only through the OS's SIO (above). A 400 or 800 with the
> "PHI2 on pin S" modification (or an Incognito/RAMROM board that provides
> PHI2) is detected as an XL and works as before. Carts over 128K: on the
> XL/XE only, and not tried on hardware yet (branch `bigcart1`: Atarimax
> 1 MB, CAR types 42 and 75, MegaCart 256K to 2 MB, types 30, 31, 32 and
> 64, and MegaMax 2 MB, type 61, served from flash
> with the flash chip at 125 MHz while such a cart runs, which is above
> the Boya chip's rated 108/120 MHz); a 400/800 gets an error in the menu
> ([docs/400-800-PORT.md](docs/400-800-PORT.md), "Carts over 128K").
>
> **Testing.** By building; by comparing the XL/XE code instruction by
> instruction with the original; by running the firmware in an RP2040
> emulator against simulated XL/XE and 400/800 buses
> ([tests/README.md](tests/README.md)); the ATR mode also in Altirra with the
> real 400/800 OS ROMs; and on a real 800 and 800XL (test log in
> [docs/TEST-LOG.md](docs/TEST-LOG.md)).
>
> **Credits.** A8PicoCart by Robin Edwards (electrotrains); XEX loader and
> OS modifications by Jonathan Halliday; Altirra LLE OS by Avery Lee, used
> by upstream's XL/XE ATR mode (no longer in this fork; see Credits below).
> This fork, A8PicoCart Fu 9000, by grimmaceil, developed with
> Claude (Anthropic). Upstream has no licence file. Citation:
> [CITATION.cff](CITATION.cff); sources:
> [docs/400-800-PORT.md#references](docs/400-800-PORT.md#references).
>
> **Development and tests.** The development environment (Pico SDK 1.5.1,
> CMake, the Arm GNU toolchain, MADS, Node, Altirra), how to build the
> firmware and the menu ROM, every test suite and how to run it, and how to
> flash and diagnose a cart: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
> What each test checks: [tests/README.md](tests/README.md). The full
> attribution list is under [Credits](#credits) below.

## A8PicoCart (UnoCart on a Raspberry Pi Pico clone)

The A8PicoCart is a multi-cart for the Atari 8-bit (XL/XE) which you can make at home with only basic soldering skills.
It is based on my earlier UnoCart design but uses a very inexpensive Raspberry Pi Pico clone (£2-3) for an easy build.

When plugged into a PC by USB it becomes a Mass Storage device allowing ROM/CAR/XEX & ATR files to be copied to the cartridge.
When plugged into an Atari these files are shown on the menu and the device will either emulate the selected cartridge type or
act as a XEX file launcher. It also has (very) limited support for ATR files allowing you to do some programming and save your
work to an ATR file.

This page contains everything you need to build the project - firmware to flash to your purple Pico clone, Kicad PCB design files to make a PCB and 3d print files for a nice case. The source code for everything is also here. There is also a manual detailing the full capabilities of the cartridge.

If you build an A8PicoCart consider donating to help fund this and my future projects:

<a href="https://www.paypal.com/donate/?hosted_button_id=L92YLK2PJH4Z2" target="_blank"><img src="./images/githubbutton_pp.svg" height="30px"/></a>
(Robin Edwards' own donation link, from his original A8PicoCart README: it goes to him, for the A8PicoCart hardware and original firmware.)

<img src="./images/800xl.jpg" alt="Cased A8PicoCart in a 800xl" width="600">
<img src="./images/menu.jpg" alt="A8PicoCart Menu" width="600">

## Quick Start

Get yourself a purple Raspberry Pi Pico clone (see [this thread](https://forums.raspberrypi.com/viewtopic.php?t=337976) for details) and order a PCB using the KiCad board files provided. You have a choice of two PCB designs - the XE design is for use uncased, with the Pico on the top surface. The XL/XE version is desgined to be mounted in a case (though can be used uncased too) with the Pico on the bottom/back surface. Once you have the Pico clone and PCB, solder the pico as pictured below, depending on your PCB version. Program the firmware onto the device by pressing BOOTSEL on the board and connecting to USB on a PC and drag the firmware (UF2 file) onto the device. It should then remount as A8-PICOCART so you can copy Atari CAR & XEX files to it. Unmount, then plug into your Atari and play! Optionally solder a reset button to reset back to the menu.

**Note**: this project does not work with the official green RPi Pico board. Although the official board has the same
number of physical pins (and will therefore fit in the PCB) - the actual pin functions are different and attempting to use
it may damage the Pico and/or your Atari. The purple clones are cheaper and have a greater number of usuable GPIO pins - 
this is required for the cartridge port emulation to work.

**Warning**: always disconnect from PC/USB before plugging into your Atari or you will damage your Atari and/or PC. This warning mainly
applies to the XE/uncased version of the PCB. The newest version of the XL/XE board makes it physically impossible to connect USB when the
cartridge is inserted in an Atari.

<img src="./images/pcbs2.jpg" alt="Purple Pico mounted on the PCBs" width="600">
<img src="./images/USB_mode.png" alt="USB Mass Storage mode" width="600">

## Videos

The cart plays short video clips with sound on an Atari with an NTSC picture. Copy an `.A8V` file to the cart's drive like any other file: the menu lists it, RETURN plays it, and any key, START, SELECT, OPTION or the fire button goes back to the menu. (PAL machines aren't supported.)

- **Try it:** [firmware/SAMPLE.A8V](firmware/SAMPLE.A8V), a short sample clip, and [firmware/DEMO.A8V](firmware/DEMO.A8V), a 10 second demo made for this project (a title card, a bouncing ball, a fade, a tune).
- **Make your own** from any clip your PC can open (mp4, avi, mov ...): the scripts in [tools/a8video](tools/a8video/) set up what they need on the first run (Python 3 is the only thing to install; ffmpeg, for the sound, is optional).

  Windows (PowerShell, from this folder; or drag the clip onto `tools\a8video\convert.bat`):

      .\tools\a8video\convert.ps1 MYCLIP.mp4 -Start 5 -End 20

  Linux / macOS:

      tools/a8video/convert.sh MYCLIP.mp4 --start 5 --end 20

  It writes `MYCLIP.A8V`; copy it to the cart's drive. A picture takes about a second to make, so a minute of video takes about 20 minutes: try a short part first, and keep clips under a minute or so (a file is about 30 to 100 KB a second, and the drive is about 15 MB). Options (`-Preview`/`--preview`, `-Grey`/`--grey` for black and white) and details are in [tools/a8video/README.md](tools/a8video/README.md).

## Inserting the cartridge

Depending on which PCB you choose the Pico clone may be mounted on the front or back of the PCB. When you insert
the cartridge in the Atari make sure the "S..A" side of the cartridge edge (NOT the "1..15" side) is facing upwards (XE) or towards you (XL).

## Purple Pico clones

The firmware is designed for the Purple Pico clones with USB C connector and 16Megs of flash and a single button (BOOTSEL).
I've received these devices with two different types of SPI flash chips - Winbond and (slower) Z-bit. The firmware has been tested with both types.

The project defines a custom board with a higher value for PICO_FLASH_SPI_CLKDIV so it supports the slower Z-bit flash.

Be aware that it's possible you might get one with another type of flash memory chip that has not been tested.

## Reset button

You can solder a push button to the cartridge to get back to the menu and avoid wear on your Atari power switch.
When you reset the cartridge the Atari will crash - just push reset on the Atari itself to get back to the menu.

The button used is a 6x6mm thru-hole tactile momentary switch. If you are going to print a case, then 9mm+ height is suitable.
When you solder the button to the PCB - make sure the lower two holes in the PCB are bridged only when the button is pressed.

It works simply by pulling the RUN pin on the pico clone to ground to reset.

## 3D print files

The STL files can be used to print a 3 part (front, back and logo) cartridge shell. The 2-tone logo is achieved by
changing the filament at the correct z-position when printing a8pico_logo.stl. You'll also need two M3 15mm screws.

<img src="./images/3d_print_case_v2.jpg" alt="Cased A8PicoCart" width="480">
<img src="./images/3d_print_case_v2_end.jpg" alt="Cased A8PicoCart" width="480">

## Changelog

* 7 Oct 2023 - Add new PCB & case design files to make it impossible to insert USB when plugged into Atari. Add support for Microcart (CAR type 52) cartridges. Updated manual.
* 29 Oct 2023 - Adds 3 new cartridge types (thanks to ascrnet)
* 27 Nov 2026 - (A8PicoCart-400-800 fork) Atari 400/800 work in progress: RASTIME bus timing, faster power-on, stronger RD4/RD5, late-CCTL sampling, ATR prototype for the 400/800, on-screen and USB diagnostics, emulator-based tests. See docs/400-800-PORT.md.
* 28 Nov 2026 - The fork is named A8PicoCart Fu 9000.

## Credits

* Design, hardware and firmware by Robin Edwards (electrotrains at atariage)
* XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at atariage)
* Altirra LLE OS used with permision from Avery Lee (phaeron at atariage)
* A8PicoCart Fu 9000 (this fork: Atari 400/800 support, disk drives, printer, tests, docs) by grimmaceil, developed with Claude (Anthropic)
* Video player and its converter (tools/a8video) by grimmaceil, developed with Claude (Anthropic); the converter's sound clean-up comes from the author's own atari-diag-cassettes tools/mkhello.py (MIT). firmware/DEMO.A8V is original work of this project; firmware/SAMPLE.A8V is a short excerpt of a music video, credited in firmware/README.md (behind a spoiler) and removed on request
* Carts over 128K from flash (XL/XE; not tried on hardware yet): the method follows ziggystar12's flash-served carts in ascrnet's fork (https://github.com/ascrnet/A8PicoCart, PR #1), reimplemented from its description (that code is GPL-3.0; none of it is copied). How the cart types bank: the Atari800 emulator's `DOC/cart.txt` and Altirra's Hardware Reference Manual (behaviour only)

**Attribution list** (this fork; the full list with sources is in [docs/400-800-PORT.md](docs/400-800-PORT.md#credits)):

* Firmware libraries: [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1 (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT), [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence, BSD-style)
* Tools: [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the 6502 code), [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee (test emulator), Arm GNU Toolchain, CMake
* Test-only: [rp2040js](https://github.com/wokwi/rp2040js) by Uri Shaked / Wokwi (MIT, installed by npm); the RP2040 bootrom data (Raspberry Pi, BSD-3-Clause, downloaded at test time)
* References (behaviour only, no code): Altirra Hardware Reference Manual (Avery Lee); the atari800 emulator's and the MiSTer Atari 800 core's cartridge notes; the Atari 400/800 Service Manual and Field Service Manual; Peter Dell's (WUDSN) Atari 800 notes
* Test cartridges used on hardware (not in the repo): WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier (Chris Hutt)
* Video converter: its sound clean-up comes from the atari-diag-cassettes project's `tools/mkhello.py` (MIT, grimmaceil)

