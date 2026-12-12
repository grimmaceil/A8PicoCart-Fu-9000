# A8PicoCart Fu 9000

![A8PicoCart hardware installed in an Atari 800XL](images/atari-800xl-a8picocart.jpg)

> **A8PicoCart Fu 9000 is a fork of Robin Edwards'
> [A8PicoCart](https://github.com/robinhedwards/A8PicoCart)** (repository
> `robinhedwards/A8PicoCart`; this one is
> [`grimmaceil/A8PicoCart-Fu-9000`](https://github.com/grimmaceil/A8PicoCart-Fu-9000)). The
> hardware, the firmware it builds on and the menu are his; his README
> follows below. The fork adds:
> - **the Atari 400 and 800** (the original works on the XL/XE only);
> - **disk images (ATR, XFD, protected ATX) on every machine**, through the
>   computer's own disk routine: up to four drives (D1:-D4:) chosen in the
>   menu, up to ten disks in the list for drive 1 to go through, and disk
>   changes for multi-disk programs (a key, or by the cart itself);
> - **a printer**: what a program prints to P: goes to text files on the
>   cart, and **a reader** for text files in the menu;
> - **BASIC as a switch in the menu** for disk images, on a 400/800 from a
>   BASIC image on the cart;
> - **48K for a 32K 400/800**: the cart is the missing RAM;
> - **cartridges over 128K** (up to 4 MB) on every machine, and **video clips**.
>
> How to use them: [Using the Fu 9000 firmware](#using-the-fu-9000-firmware).
> The release candidate is v0.2.25: [what's new since v0.2.2, the upgrade
> steps and the known issues](#release-candidate-v0225). The released UF2
> is still v0.2.2 ([firmware/README.md](firmware/README.md)).
>
> **Work in progress:** on a real 800 the menu and 8K carts start every
> time, and 19 of the 29 ATR disks tested play, multi-part loads included;
> disks work the same on the 800XL. Status, hardware findings, next steps and
> credits: **[docs/400-800-PORT.md](docs/400-800-PORT.md)**; every build's
> results on hardware: [docs/TEST-LOG.md](docs/TEST-LOG.md); all the docs:
> [docs/README.md](docs/README.md).
>
> Same PCB and Pico clone as the original; only the firmware changes.
> **To flash:** cart out of the Atari, hold the Pico's BOOTSEL button while
> plugging it into a PC by USB, and copy the release's UF2,
> `firmware/a8_pico_cart-<release>.uf2`, to the `RPI-RP2` drive that
> appears. Until the release candidate is released, the current release is
> [`firmware/a8_pico_cart-v0.2.2-bc800c-nobuf-a750d0f1.uf2`](firmware/a8_pico_cart-v0.2.2-bc800c-nobuf-a750d0f1.uf2).
> (`firmware/a8_pico_cart.uf2` is an old build (2026-11-28): don't flash
> it.) The cart comes back as `A8-PICOCART`: copy your
> `.CAR`/`.ROM`/`.XEX`/`.ATR` files there and eject it before unplugging.
> Going from a build before v0.2.23 (v0.2.2 included) to v0.2.23 or later,
> take the [upgrade steps](#release-candidate-v0225) instead: the drive is
> made again before the files go back. Full steps and the md5:
> [firmware/README.md](firmware/README.md); how to use it: [Using the Fu
> 9000 firmware](#using-the-fu-9000-firmware).
>
> **On an XL/XE**, since v0.2.19, the cartridges run on the same engine as
> on a 400/800 (`bc800.S`), with the sample point fixed at 53 cycles
> (212 ns) after PHI2's fall; upstream's cartridge loops are gone. Only the
> menu's bus loop and the XEX loader's are upstream's, instruction for
> instruction (`tests/xl_identity.sh` checks those two).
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
>   those). BASIC is off for disk images unless it is switched on in the
>   menu (tap OPTION). See
>   [docs/atr-400-800.md](docs/atr-400-800.md).
>
> **Atari 800: keep the right cartridge slot empty.** With A8PicoCart in
> the left slot, never put a cartridge in the 800's right slot at the same
> time: a right-slot cartridge ties RD4 to +5V, and the Pico's pin on that
> line is a 3.3V input/output wired straight to the cartridge edge, so it
> can be damaged. (On upstream's board as well: no part of the PCB
> protects that pin.)
>
> **Latest hardware report (2026-12-12).** On the user's 800 and 800XL, test build v0.2.22: every cartridge on the cart that the machine can run works, but one game's text on the 800XL ([Known issues](#release-candidate-v0225)); v0.2.23, the same with the drive's fix, is on the cart now (flashed 2026-12-12; on the 800XL that game “looks better now ... but still corrupt text”). The report of 2026-12-05, on v0.2.2: everything appears to work on Atari 400, 800, XL and XE, “as far as I can tell.” Cassette emulation works too.
>
> **Limits.** ATR only through the OS's SIO (above). A 400 or 800 with the
> "PHI2 on pin S" modification (or an Incognito/RAMROM board that provides
> PHI2) is detected as an XL and works as before. Cartridges over 128K
> run on a 400/800 since v0.2.2; a game written for the XL/XE's memory
> doesn't ([Known issues](#release-candidate-v0225)). See
> [docs/400-800-PORT.md](docs/400-800-PORT.md).
>
> **Testing.** By building; by comparing the menu's and the XEX loader's
> bus loops instruction by instruction with the original's; by running the
> firmware in an RP2040 emulator against simulated XL/XE and 400/800 buses
> ([tests/README.md](tests/README.md)); the ATR mode also in Altirra with the
> real 400/800 OS ROMs; on real machines, by the user: the reports of
> 2026-12-12 (test builds v0.2.22 and v0.2.23) are from the user's 800 and
> 800XL; the report of 2026-12-05 on v0.2.2 covered the Atari 400, 800, XL
> and XE ([docs/TEST-LOG.md](docs/TEST-LOG.md)).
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

## Using the Fu 9000 firmware

What the fork's firmware adds to the menu and the cartridge. This is the
state of the release candidate v0.2.25 (2026-12-12), which is newer than
the released UF2 in [firmware/](firmware/README.md); what has been tried on
real hardware, build by build, is in [docs/TEST-LOG.md](docs/TEST-LOG.md).

### Release candidate v0.2.25

Test build v0.2.23, the one on the user's cart, merged with the v0.2.2
release, and one fix after it (a displayed bank stays in the cart's RAM
buffer while a game switches away from it for a moment): the last of the test builds v0.2.16 to v0.2.23, tried on the 800
and the 800XL as they came ([docs/TEST-LOG.md](docs/TEST-LOG.md)). The
released UF2 in [firmware/](firmware/README.md) is still v0.2.2.

**What was tested.** The release candidate is tried on the user's 800 and
800XL only: the test builds it comes from were tried there, and the
candidate itself goes on those two machines before the release. The
engine that runs every cartridge (on a 400/800 since v0.2.16, on an XL/XE
since v0.2.19) hasn't been tried on a 400 or an XE. The printer, the text
reader and Remember haven't been tried since 2026-12-01.

**What's new since v0.2.2:**

- **One cartridge engine for both machines.** Every cartridge image, 2K to
  4 MB, is served from the cart's flash by the same code on a 400/800 and
  on an XL/XE; the machines differ only in the bus timing.
- **Bank 3 RAM under cartridges.** A 32K 400/800 gets the cart's RAM at
  $8000-$BFFF wherever the cartridge shows nothing there (an 8K cartridge
  leaves $8000-$9FFF).
- **More cartridge types:** XEGS and switchable XEGS 256K to 1 MB, SIC!
  256K and 512K, J(atari)Cart 8K to 1 MB, aDawliah, XEGS 64K banks 8-15,
  Right slot 8K and 4K, Low bank 8K, and Flash MegaCart 4 MB (the list with
  its CAR types is below).
- **The USB drive no longer damages files.** Upstream's flash layer gave
  the drive 116 sectors more than the flash has room for; on a much-used,
  nearly full drive a write could land on another file's sector, without
  an error. The drive is now 30,600 sectors (58 KB smaller), and a write
  that finds no room fails with a write error on the PC.
- **The menu:** a banner, both joystick ports, the stick's left as a page
  back and then `B`, and a steadier start on the 400/800 (the bus timing
  scan picks the same sample point at every start).

**Upgrading from v0.2.2, or from any build before v0.2.23** (upstream's
own firmware included: its drive has the same 30,716 sectors). The drive's
size changed, so the drive must be made again once:

1. **Copy everything off the cart's drive** to the PC. (A file the old
   drive already damaged stays damaged in the copy: take a file you doubt
   from its original.)
2. **Flash** the new UF2 ([firmware/README.md](firmware/README.md),
   "Flashing", steps 1-3; copy no files yet).
3. **The flash reset:** with the cart in the Atari, hold fire on joystick 1
   while switching the Atari on, then press `R` at `Reset flash memory?`.
   This erases the cart's drive.
4. **Copy everything back** (the cart on USB again).

**Known issues:**

- **sf2 (Street Fighter II, Flash MegaCart 4 MB) showed corrupt text on
  the 800XL** up to v0.2.24; the rest of it was right. v0.2.25 has a fix
  (the game switches to its music's bank once a frame; the screen's bank
  now stays in the cart's RAM buffer meanwhile). It passes in the bus
  simulation; **not tried on the 800XL yet.**
- **Flicky and sf2 are XL/XE-only games:** they don't start on a 400/800,
  on this cart or any other (both switch the OS ROM out for the RAM under
  it, which a 400/800 doesn't have).
- Everything else that is open:
  [docs/400-800-PORT.md](docs/400-800-PORT.md), "Open problems".

- **The menu.** RETURN or the fire button starts the highlighted file. Up
  and down: the arrow keys, `-` and `=`, or the stick (a joystick in port 1
  or 2). A page on and back (17 files): `*` and `+`, the cursor right and
  left keys, or the stick right and left; on the first page's first entry
  of a folder or a search's list the stick's left goes back, as `B`. `B` goes up a folder, `Esc` searches, `X` boots the
  Atari with no cartridge image (the printer and BASIC below still work).
  The three switches on the bottom line show their word in inverse while
  they are on.
- **BASIC: tap OPTION in the menu.** For disk images and `X`. Off when the
  cart starts, so games that need BASIC off just run (no need to hold
  OPTION). On an XL/XE it is the built-in BASIC. On a 400/800, whose BASIC
  was a cartridge, put an 8K BASIC image in the folder `/BASIC-ROM` on the
  cart's drive (the first `*.rom`, else `*.bin`, else `*.car`; the folder
  is made when the cart is on USB) and the cart shows it to the Atari.
- **Disks: `>` and `<` make the drive list.** `>` (or INSERT) adds the
  highlighted `.ATR`, `.XFD` or `.ATX` image to the list, `<` (or CLEAR)
  takes the last one off; the list's place shows left of each name. Up to
  ten disks: the first four are D1: to D4:, and **D1: goes through all of
  them in turn** (the others, ` 5:` to ` 0:`, are D1:'s later disks).
  RETURN boots D1:; with an empty list, the highlighted image alone.
  To change the disk in D1: for a program that asks for the next one,
  **hold SELECT** while it reads the disk again. For many programs the
  cart **flips by itself** when the program looks for something that isn't
  on the disk (a DOS 2 file search that reaches the directory's end, a
  read that is repeated after a pause, an empty sector that another disk
  has). A save disk in D2: stays where it is. Disk images work through the
  computer's own disk routine (SIO): programs with their own disk loader
  can't be reached from the cartridge port.
- **Protected disks (`.ATX`)** are listed and started like ATRs, read-only,
  and load at a real drive's speed, because the timing is the protection.
- **Cassette images (`.CAS`):** supported boot files load on real machines; the cart loads them like an XEX. A tape in two parts has no loader yet.
- **Printer: key P.** With PRINTER on (the default) what a program prints
  to P: goes to the cart, **a file per print**: `/PRINTER/TEXTFILE0001.TXT`,
  `TEXTFILE0002.TXT`, ... A new file starts with the first print after a
  program is started, and after 10 seconds without printing. With PRINTER
  off, P: goes to the Atari's own SIO bus (a real printer). The switch is
  kept until the power goes off.
- **Text files (`.TXT`)** open in the menu: RETURN or fire opens, `-` and
  `=` or the stick move a line, `+` and `*` or the stick left and right a
  page, `Esc` or fire goes back to the list. The print files are text
  files, so a print can be read on the Atari.
- **Videos (`.A8V`)**: see [Videos](#videos) below.
- **Remember: key R.** With REMEMBER on, the cart starts by itself, after
  a power-on, what was started last, with the same drive list and
  switches. The cart's button forgets it.
- **Cartridges over 128K** run on every machine (on the 800 with the
  right slot empty): Atarimax 1 MB, MegaCart 256K to 2 MB, MegaMax 2 MB
  (CAR types 30, 31, 32, 42, 61, 64, 75), XEGS and switchable XEGS 256K to
  1 MB (23-25, 36-38), SIC! 256K and 512K (55, 56), J(atari)Cart 8K to
  1 MB (104-111), aDawliah (69, 70), XEGS 64K banks 8-15 (67) and Flash
  MegaCart 4 MB (63); also Right slot 8K and 4K and Low bank 8K (21, 59,
  53; the right-slot ones on a 400/800 only). Not every type has been on a
  real machine yet: [docs/cart-survey.md](docs/cart-survey.md).
- **The drive** is 30,600 sectors from v0.2.23 (the fix for upstream's
  flash layer): after flashing over an older build it must be made again
  once, by the [upgrade steps](#release-candidate-v0225). Until then a
  write that finds no room fails (a write error on the PC) and never lands
  on another file.
- **A 400/800 with 32K gets 48K by itself.** If the menu finds no RAM at
  $8000-$BFFF (an 800 with two 16K cards, for example), the cart is that
  RAM for disk images, XEX files and `X`, and under a cartridge wherever
  the cartridge shows nothing: "K=48K" shows in the logo's top
  line, in inverse while it is on. **K** switches it off (the mark in
  normal video) and on again; if it can't come on the mark stays normal,
  and `?` twice shows why. A 48K machine and the XL/XE show nothing and are
  not changed.
- **Atari 800: the right cartridge slot must stay empty** while this cart
  is in the left one (see the note above: the cart's pin on RD4 can be
  damaged).
- **The cart's button** (see [Reset button](#reset-button)) brings the menu
  back from a running program: press it, and if the menu doesn't come by
  itself, press RESET on the Atari. It also switches Remember, BASIC and
  the drive list back to their defaults; the printer switch stays.
  **On a 400/800 with less than 48K** (an 800 with its third RAM card out,
  which is how bank 3 RAM is used, or a 16K 400/800) **a cartridge game,
  and a disk program that uses bank 3's RAM, usually lock up at the button
  and need a power cycle.** The button switches the whole Pico off until
  ~20 ms after it is let go: for that time nothing answers at $8000-$BFFF,
  where the cartridge (or bank 3's RAM) was, and the 6502 runs whatever the
  empty bus gives it until it meets an opcode that stops it. With 48K the
  RAM there keeps it going until the menu is back. Keep the press short; on
  a 32K 800, prefer power off/on to the button for cartridge games. The
  cartridge slot has no reset line, and the button is on the Pico's RUN
  pin, so the firmware can't change this (only a button on a spare pin
  could: GPIO 28 and 29 are free). The cart's own menu runs from the
  cart's ROM too, so on such a machine the button there can also need a
  power cycle. **Two spare pins, GPIO 28 and 29, are kept free for soft
  buttons** that the firmware would read (a button to GND, the internal
  pull-up): not fitted, no hardware changes for now.

What these build on: the cartridge, its menu and the XEX loader are Robin
Edwards' and Jonathan Halliday's (below); the big carts follow
ziggystar12's method in ascrnet's fork; ATX is Jorge Cwik's VAPI format
and CAS is Ernest R. Schreurs' cassette format, both read from their
public descriptions, with Altirra (Avery Lee) as the reference our tests
compare with. The full list is under [Credits](#credits).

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

The cart plays short video clips with sound on an Atari with an NTSC picture. Copy an `.A8V` file to the cart's drive like any other file: the menu lists it, RETURN plays it, and any key, START, SELECT, OPTION or the fire button of either joystick goes back to the menu. (PAL machines aren't supported.)

- **Try it:** [video/SAMPLE.A8V](video/SAMPLE.A8V), the sample clip retained in the repository.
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

On an Atari 400/800 with less than 48K (an 800 with its third RAM card out,
as for bank 3 RAM) a cartridge game usually locks up at the button and needs
a power cycle: while the Pico is reset, nothing answers in the cartridge's
addresses. See "The cart's button" above.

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
* 1 Dec 2026 - (Fu 9000, branch `merge-all`) The tested branches in one build: the ten-disk menu, print files and the text reader, the video tools, ATX images, carts over 128K on the XL/XE, 48K on a 32K 400/800. See "Using the Fu 9000 firmware" above.

## Credits

* Design, hardware and firmware by Robin Edwards (electrotrains at atariage)
* XEX loader and OS modifications by Jonathan Halliday (flashjazzcat at atariage)
* Altirra LLE OS used with permision from Avery Lee (phaeron at atariage)
* A8PicoCart Fu 9000 (this fork: Atari 400/800 support, disk drives, printer, tests, docs) by grimmaceil, developed with Claude (Anthropic)
* Video player and its converter (tools/a8video) by grimmaceil, developed with Claude (Anthropic); the converter's sound clean-up comes from the author's own atari-diag-cassettes tools/mkhello.py (MIT). video/SAMPLE.A8V is the retained sample clip, credited in video/README.md (behind a spoiler)
* Carts over 128K from flash (XL/XE): the method follows ziggystar12's flash-served carts in ascrnet's fork (https://github.com/ascrnet/A8PicoCart, PR #1), reimplemented from its description (that code is GPL-3.0; none of it is copied). How the cart types bank: the Atari800 emulator's `DOC/cart.txt` and Altirra's Hardware Reference Manual (behaviour only)

**Attribution list** (this fork; the full list with sources is in [docs/400-800-PORT.md](docs/400-800-PORT.md#credits)):

* Firmware libraries: [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 1.5.1 (BSD-3-Clause), [TinyUSB](https://github.com/hathach/tinyusb) (MIT), [FatFs](http://elm-chan.org/fsw/ff/) R0.15 by ChaN (FatFs licence, BSD-style)
* Tools: [MADS](https://github.com/tebe6502/Mad-Assembler) by Tomasz Biela (the 6502 code), [Altirra](https://www.virtualdub.org/altirra.html) by Avery Lee (test emulator), Arm GNU Toolchain, CMake
* Test-only: [rp2040js](https://github.com/wokwi/rp2040js) by Uri Shaked / Wokwi (MIT; 1.4.3 with a second core, kept in `tests/sim/vendor/rp2040js` with its LICENSE); the RP2040 B1 boot ROM data (Raspberry Pi, BSD-3-Clause; rp2040js's copy, in the same folder)
* References (behaviour only, no code): Altirra Hardware Reference Manual (Avery Lee); the atari800 emulator's and the MiSTer Atari 800 core's cartridge notes; the Atari 400/800 Service Manual and Field Service Manual; Peter Dell's (WUDSN) Atari 800 notes
* Disk and tape image formats (behaviour only, no code): ATX is Jorge Cwik's (ijor) VAPI format, read from its public description and Altirra's Hardware Reference Manual on how an 810 reads, steps and retries; CAS is Ernest R. Schreurs' cassette format, read from its description in the atari800 emulator's documentation and A8CAS (Tomasz Krasuski). Altirra's own 810 and recorder are what our tests compare with
* Test cartridges used on hardware (not in the repo): WUDSN's The!Cart Studio unit tests (Peter Dell), menu4car (GienekP), Time Wizard Deluxe (Krzysztof "Amarok" Piotrowski, Adam Gilmore), Space Harrier (Chris Hutt)
* Video converter: its sound clean-up comes from the atari-diag-cassettes project's `tools/mkhello.py` (MIT, grimmaceil)

