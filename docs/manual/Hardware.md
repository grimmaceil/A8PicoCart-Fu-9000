# Hardware

A8PicoCart Fu 9000 is firmware only: the same PCBs, case and purple Pico
clone as the original A8PicoCart. How to build one (the KiCad files, the
3D-printed case, the parts): the
[README](https://github.com/grimmaceil/A8PicoCart-Fu-9000#a8picocart-unocart-on-a-raspberry-pi-pico-clone)
and Robin Edwards' original project, https://github.com/robinhedwards/A8PicoCart.

## The purple Pico clone

The cart needs the **purple Raspberry Pi Pico clone** with a USB-C socket,
16 MB of flash and one button (BOOTSEL). It has every GPIO pin of its
processor on its headers; the official green Pico has too few, has other
pin functions, and **must not be used**: it can damage the Pico and the
Atari. These clones come with different flash chips (Winbond, the slower
Z-bit, Boya among them); the firmware sets a flash clock that suits the
slower ones.

**Always take the cart out of the Atari before plugging in a USB cable.**
The newest XL/XE PCB makes it impossible to connect USB while the cart is in
an Atari.

## Inserting the cartridge

Depending on which PCB you have, the Pico may be on the front or the back.
Insert the cartridge with the "S..A" side of the edge (not the "1..15" side)
facing upwards (XE) or towards you (XL, and the 400/800's left slot).

**WARNING, Atari 800: never put this cart in the 800's RIGHT slot.** The right slot puts the 800's 5V clock (Ø2) on the pin where the cart's Pico drives RD4, a 3.3V pin wired straight to the cartridge edge: the Pico gets fried. (Nothing works there anyway: the right slot has no $A000-$BFFF select, so no menu.) Use the LEFT slot only, and keep the right slot empty: a cartridge there ties RD4 to +5V, which can damage the Pico too.

## How the cartridge port is wired

For anyone who wants to develop their own firmware: how the cartridge port
is connected to the Pico's GPIO pins (from the original manual).

| GPIO | Cartridge port | Function |
|---|---|---|
| 0-12 | A0...A12 | Input: address bus |
| 13-20 | D0...D7 | Input/output: data bus |
| 21 | /CCTL | Input: cartridge control area access ($D5xx) |
| 22 | PHI2 (pin S) | Input: the 6502 clock on an XL/XE; RASTIME on a stock 400/800 (below) |
| 23 | R/W | Input: 6502 read/write |
| 24 | /S4 | Input: cartridge select ($8000-$9FFF) |
| 25 | /S5 | Input: cartridge select ($A000-$BFFF) |
| 26 (A0) | RD4 | Output: cartridge present signal (driven at 12 mA) |
| 27 (A1) | RD5 | Output: cartridge present signal (driven at 12 mA) |
| 28 (A2), 29 (A3) | | Not connected (kept free for buttons the firmware could read) |
| RUN | | The reset button pulls it low to reset the Pico |

## Pin S on a 400/800

On an XL/XE, cartridge pin S is PHI2, the clock the cart times every bus
cycle from. On a stock 400 or 800, pin S carries **RASTIME** instead (400:
Z104C on the motherboard; 800: the personality board): NAND(PHI1, PHI2
delayed ~100 ns by an LC delay line). It falls when PHI2 falls, is low for
only ~100 ns, and high for the rest of the cycle. The original firmware took
its rise for "PHI2 high" and read the bus before it had settled: the garbled
menu, freezes and crashes seen on 400/800s.

The fork measures pin S at start-up (PHI2 is low for half the cycle, RASTIME
for under a third). On a 400/800 it times each cycle from pin S's fall and,
at every menu start, scans for the moment in the cycle at which the bus
reads clean on that machine, and samples in the middle of it (on the
author's 800: 53 of the Pico's cycles, 212 ns after PHI2's fall). It also
drives RD4/RD5 at 12 mA against the 800's 680-ohm pull-downs (R108/R109),
and starts serving the menu sooner after power-on: a 400/800 looks for a
cartridge ~30-40 ms after power-on.

A 400 or 800 with the "PHI2 on pin S" modification (or an Incognito or
RAMROM board that provides PHI2) is detected as an XL and works as one.
