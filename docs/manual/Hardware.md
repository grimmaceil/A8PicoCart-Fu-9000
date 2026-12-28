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

## The purple board's header pins, and why not a green Pico

The PCB's two 20-pin rows (J7, J8), counted from the USB end; "official pin"
is the Raspberry Pi Pico's pin at the same place. From the KiCad files (both
PCBs are the same, pad for pad) and the purple board's own markings (0-4, G,
5-12, G, 13-17 on one row; RUN, A3, A2, A1, A0, AG, 25-18 on the other).

| Pad | Cartridge port | Purple board | Official pin: function |
|---|---|---|---|
| J7 1-2 | A0, A1 | GPIO 0, 1 | 1-2: GP0, GP1 |
| J7 3 | A2 | GPIO 2 | 3: **GND** |
| J7 4-5 | A3, A4 | GPIO 3, 4 | 4-5: GP2, GP3 |
| J7 6 | not connected | GND | 6: GP4 |
| J7 7 | A5 | GPIO 5 | 7: GP5 |
| J7 8 | A6 | GPIO 6 | 8: **GND** |
| J7 9-12 | A7...A10 | GPIO 7-10 | 9-12: GP6...GP9 |
| J7 13 | A11 | GPIO 11 | 13: **GND** |
| J7 14 | A12 | GPIO 12 | 14: GP10 |
| J7 15 | not connected | GND | 15: GP11 |
| J7 16-17 | D0, D1 | GPIO 13, 14 | 16-17: GP12, GP13 |
| J7 18 | D2 | GPIO 15 | 18: **GND** |
| J7 19-20 | D3, D4 | GPIO 16, 17 | 19-20: GP14, GP15 |
| J8 1 | not connected | unconfirmed | 40: VBUS |
| J8 2 | +5V | 5V in | 39: VSYS |
| J8 3 | GND | GND | 38: GND |
| J8 4-6 | not connected | unconfirmed | 37-35: 3V3_EN, 3V3, ADC_VREF |
| J8 7 | reset button | RUN | 34: GP28 |
| J8 8-9 | not connected | GPIO 29 (A3), 28 (A2) | 33-32: AGND, GP27 |
| J8 10 | RD5 | GPIO 27 (A1) | 31: GP26 |
| J8 11 | RD4 | GPIO 26 (A0) | 30: **RUN** |
| J8 12 | not connected | AG (analogue ground) | 29: GP22 |
| J8 13 | /S5 | GPIO 25 | 28: **GND** |
| J8 14-17 | /S4, R/W, PHI2, /CCTL | GPIO 24, 23, 22, 21 | 27-24: GP21...GP18 |
| J8 18 | D7 | GPIO 20 | 23: **GND** |
| J8 19-20 | D6, D5 | GPIO 19, 18 | 22-21: GP17, GP16 |

The purple board has GPIO 23, 24, 25 and 29 on its rows (the official Pico
has none of them: 26 GPIO, and the cart needs 28), its grounds in other
places (the official Pico has eight), and RUN four places nearer the USB end.

**A green Pico on this PCB** ties A2, A6, A11, D2, D7 and /S5 to ground
against whatever drives them, puts RD4 on its RUN (reset) pin, and has every
other signal but A0, A1 and A5 on the wrong GPIO: the firmware's data-bus
pins 18-20 land on /CCTL, PHI2 and R/W. The power pins (+5V, GND) are the
only ones that agree.

Unconfirmed: what the purple board has on J8 pads 1 and 4-6 (the PCB leaves
them unconnected), and how its 5V pin is connected to the USB socket's power.
Other "16 MB USB-C" clones (a black one, WeAct's) follow the official
pin-out more closely and are not this board: check for the markings above.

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
reads clean on that machine, and samples in the middle of it, 53 of the
Pico's cycles (212 ns after PHI2's fall) at the latest: the author's 800 is
at that 53. It also
drives RD4/RD5 at 12 mA against the 800's 680-ohm pull-downs (R108/R109),
and is there sooner after power-on: a 400/800's 6502 starts ~35-40 ms after
power-on and sizes its RAM at once (RD5 is high by then); its OS looks for
the cartridge 135 ms later with 16K, 329 with 48K, and the menu is served at
~110 ms.

A 400 or 800 with the "PHI2 on pin S" modification (or an Incognito or
RAMROM board that provides PHI2) is detected as an XL and works as one.
