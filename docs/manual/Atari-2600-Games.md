# Atari 2600 Games

**In the source (v0.3.23), not released, and not on a real Atari yet:**
this page says what the simulations show. The cart's Pico runs a 2600 and
the Atari shows its picture and plays its sound; everything else in this
manual works as before.

## Games

- **Files:** cartridge files named `.A26`, copied to the drive like any
  other. RETURN or fire plays one. A `.BIN` stays an Atari 8-bit cartridge,
  whatever is in it, so rename copies of yours. In Windows PowerShell, in
  their folder:

```
Get-ChildItem *.bin | Rename-Item -NewName { $_.BaseName + '.a26' }
```

- **Cartridges:** 2K and 4K, F8, F6, F4 and EF (with the extra 128 bytes of
  RAM or without), FA, E0, E7, FE, 3F up to 512K, UA, 0840, CV and DPC
  (Pitfall II). The cart tells them apart by size and content.
- **The picture:** full colour. The Atari's GTIA has the 2600's own 128
  colours: four on a line, a new four on each. 224 lines on NTSC, 239 on
  PAL; a PAL game is known by its lines, and its colours are changed to the
  machine's. **The sound:** the 2600's two voices on POKEY.
- **Not there:** a fifth colour in one line (it shows as one of the four),
  the Supercharger, ARM cartridges, 3E, the keypads, the light gun. One
  2600 frame an Atari field: an NTSC game runs a sixth slow on a PAL Atari,
  a PAL game a fifth fast on an NTSC one.

## Controls

| 2600 | Atari |
|---|---|
| Joysticks | the sticks and triggers, ports 1 and 2 |
| A second button | a Joy2B+'s button 2; SHIFT (port 1), START (port 2) |
| A third button | a Joy2B+'s button 3 |
| Paddles | paddles, nothing to switch on |
| RESET (it starts most games) | OPTION |
| SELECT | SELECT |

| Key | What it does |
|---|---|
| `L` `R` | The left and the right difficulty switch: each press flips it (both start at B) |
| `C` | Colour, or black and white (it starts at colour) |
| `P` | Pause; `P` again goes on |
| `ESC` | Ends the game: the menu again (the cart's button does too) |

In Omega Race SHIFT or a Joy2B+ is the second button; CBS's Booster Grip
itself doesn't work.

## Messages

| Message | What it means |
|---|---|
| `Not a 2600 cartridge's size` | No 2600 cartridge has the file's size: another machine's file, or a damaged one |
| `A26: over 512K` | Too big for the cart |
