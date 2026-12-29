# The Atari 400 and 800

The original A8PicoCart works on the XL/XE only. This firmware runs on a
stock 400 and 800 too: it finds the right moment in each bus cycle for that
machine at every menu start (how: [Hardware](Hardware.md#pin-s-on-a-400800)).
Everything in this manual works on a 400/800 unless it says otherwise.

## 48K for a 32K machine

![An 800 with 32K: the K=48K mark](../../images/manual/menu-800-48k.png)

An 800 with two 16K RAM cards (or a 400 with 32K) has no RAM at
$8000-$BFFF. The cart can be that RAM ("bank 3"), making the machine 48K:

- **It's on by itself.** At every menu start the menu checks the machine's
  memory; on a 32K 400/800 the cart tests its RAM through the bus and, if
  the test passes, `K=48K` shows at the end of the bottom line with `48K` in
  inverse.
- **`k`** switches it off (`48K` in normal letters) and on again (after the
  test). With Remember on, "off" is kept over power-off.
- **What gets it:** disk images and X=Boot; any XEX file (up to 4 MB,
  served from the cart's flash: v0.3.14; up to 104K before) and tapes;
  and cartridges, wherever the cartridge shows nothing (an 8K cartridge
  leaves $8000-$9FFF free, so a program sees RAM there).
- **Not on** a 16K or 48K machine, an XL/XE, or with a cartridge in the
  800's right slot: the `K=48K` part of the line stays blank there.

The `?` diagnostics show why it is or isn't on ([below](#the-ram-line)).

## The least it needs: 16K, and a GTIA for some pictures

- **16K of RAM.** The menu comes up by itself with 16K from v0.4.2 on (tried on an 800). Up to v0.4.1 the
  Memo Pad came: press the cart's button, then RESET. With 8K the menu's screen stays black (seen in an emulator).
  What a program or a cartridge needs itself comes on top: most `.XEX` games want 48K.
- **An early Atari has a CTIA, not a GTIA.** The CTIA hasn't the GTIA's three extra
  modes, so videos, NES and Master System games, the music player's pictures and two 5200 games (Ballblazer, Rescue on Fractalus) can't
  look right there; the sound doesn't need them. Cartridges, disks, programs, Game Boy,
  7800 and 2600 games use none of them. Not tried on a real CTIA machine. To find
  out which yours has: in BASIC, `POKE 623,64`. The screen goes black: GTIA; it stays
  blue: CTIA.
- **A 400 or 800 brought to 48K** is a 48K machine for the cart if its upgrade switches the RAM off
  for a cartridge (the slot's RD4 and RD5). `?` twice shows it: `card d0` is right,
  `d16` means that RD4 doesn't switch it off.

## The right cartridge slot

**Never put this cart in the 800's right slot.** The right slot's pin A
carries the 800's 5V clock (Ø2), where a left-slot cartridge has RD4; the
cart's Pico drives RD4 from a 3.3V pin wired straight to the edge, so in the
right slot that pin meets a 5V clock: the Pico gets fried. Nothing would work
there anyway: the right slot has no $A000-$BFFF select (S5), so no menu.
(The 800's schematic: the right slot puts S4 and RD4 on pins 12 and 14,
where the left slot has S5 and RD5, and timing signals on pins 1 and A.)

**Keep the 800's right slot empty while the cart is in the left one.** A
right-slot cartridge ties RD4 to +5V, and the Pico's pin on that line is a
3.3V pin wired straight to the cartridge edge: it can be damaged (on the
original board as well). If the cart sees one there at power-on, it refuses
cartridge images that need $8000-$9FFF, and Atari 5200 and 7800 games
(`Cart needs right slot empty`), and gives no 48K.

Right-slot cartridge images (CAR types 21 and 59) run from the cart's left
slot on a 400/800, as the OS finds them; an XL/XE can't start them.

## Cartridges on a 400/800

- **Games written for an XL/XE's memory don't run on a 400/800**, from any
  cartridge: Flicky and Street Fighter II switch the OS ROM out for the RAM
  under it, which a 400/800 doesn't have. Prince of Persia needs 128K (a
  130XE), so it doesn't run on a 64K XL either.
- Two small fixes are applied only where a 400/800's OS would refuse an
  image: [Cartridges](Cartridges.md#on-an-atari-400-or-800).

## The cart's button

On a 400/800 the button usually brings the menu back by itself (the cart
leads the 6502 back into the menu); if not, press RESET on the Atari, once.
RESET there is only a request to the 6502: if it does nothing, the 6502 has
stopped, and only switching off and on helps; after a lock-up it can take
that (seen on a real Atari, 2026-12-27).

**On a 400/800 with less than 48K** (an 800 with its third RAM card out, as
for the 48K feature, or a 16K machine) **a cartridge game, a 5200 or 7800 game, or a
disk program that uses the cart's 16K, usually locks up at the button and
needs the Atari switched off and on** (leave a 5200 or 7800 game with `ESC`). While the button is held the Pico is off, and
nothing answers where the cartridge (or the cart's RAM) was; the 6502 runs
into whatever the empty bus gives it. With 48K of the machine's own RAM it
keeps going until the menu is back. Keep the press short, or switch off and
on instead.

## The RAM line

`?` twice in the menu shows the memory check on row 6, for example
`RAM 16+16+0 S80 free d0 W16+16 r0 t16/16` on a 32K 800, or `RAM 16+16+16 SA0 card d0 W16+16 r0` on a 48K one:

| Part | Meaning |
|---|---|
| `16+16+0` | What answered in the RAM card slots: 16 = a whole card, 8 = half, 0 = none, `?` = partly |
| `S80` | The OS's RAM size (hex: 80 = 32K) |
| `free` | The verdict: `free` = a 32K machine, the cart can add 16K; `card` = RAM is there already; `16K`, `odd`, `right` (a cartridge in the right slot), `?` |
| `d`, `W`, `r` | Bus checks: `r1` means RD4 was high at power-on (a right-slot cartridge) |
| `t16/16` | The cart's RAM test passed (16 of 16); `t9/16` failed, `t0/16` never finished |
| `s61>57` | The bus sample point is too late for the 48K RAM on this machine |

On an XL/XE: `RAM: XL/XE, no bank 3 RAM`.
