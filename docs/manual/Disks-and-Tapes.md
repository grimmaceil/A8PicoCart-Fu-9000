# Disks and Tapes

## Disk images

The cart serves disk images as real disk drives, on **every Atari: the 400,
800, XL and XE**, with any amount of RAM. It catches the computer's own disk
routine (SIO) from the cartridge's $D5xx area, so it needs no Atari RAM and
no OS of its own: programs can use all the memory, the RAM under an XL/XE's
OS included.

- **`.ATR`**: single, enhanced and double density (128-, 256- and 512-byte
  sectors); double-density boot sectors in any of the usual layouts.
- **`.XFD`**: plain sector dumps.
- **`.ATX`**: protected disks. They load at a real 810's pace, because the
  timing is the protection, and are always read-only.

**What can't load from a cartridge**, on any Atari: programs with their own
disk routine (fast loaders, many copy protections, high-speed SIO). They
talk to the drive directly, past the OS. Use a real SIO device (SIO2PC,
FujiNet, SDrive) for those. Many games load fine: of 29 disks tried on an 800,
21 played (Alice in Wonderland's two disks with BASIC on); the [disk survey](https://github.com/grimmaceil/A8PicoCart-Fu-9000/blob/main/docs/atr-survey.md)
lists what does and doesn't, and why.

### One disk

Highlight a disk image and press RETURN: it boots as D1:. Drives D2: and up
are the real SIO bus (a real drive, if one is connected).

### The drive list: up to four drives and ten disks

![Three disks in the drive list](../../images/manual/menu-games.png)

1. Highlight a disk image and press **`>`** (or INSERT). Its place in the
   list shows left of its name: `D1:`. Do the same for the next disks:
   `D2:`, `D3:`, `D4:`, then ` 5:` to ` 0:`. The disks can be in different
   folders, and found by a search.
2. **`<`** (or CLEAR) takes the last disk off.
3. **RETURN** on any disk image boots the list: its first four disks are
   D1: to D4:. While the list isn't empty, RETURN on a disk image always
   boots the list.

Disks 5 to 10 never get a drive of their own: they are D1:'s later disks.
The list stays while you move through folders and searches, and after RESET
in the menu; the cart's button empties it; with Remember on it's kept over
power-off.

### Changing D1:'s disk

With two or more disks in the list, **D1: goes through them in turn**:
disk 1, 2, 3 ... then disk 1 again. D2:, D3: and D4: never change, so **a
save disk in D2: stays where it is.**

- **By hand: hold SELECT** while the program reads D1: (when it asks for the
  next disk, hold SELECT and press the key it asks for). One disk per
  press: let go and hold again for the next. SELECT held while the disk
  boots doesn't count.
- **By itself (auto-flip)**, when the program looks for something that
  isn't on the disk in D1::
  - on a disk with a DOS 2 directory: a file search that reads the whole
    directory and starts again;
  - on other disks: a short burst of reads, a pause of 1.5 seconds, then the
    same sector again (a program asking again for its next part);
  - after a pause: a read of a sector that is empty on this disk while a
    later disk in the list has data there.

### Writing to disks

Programs can write to `.ATR` and `.XFD` images, a DOS can format them (the
image is cleared; its size stays), and each sector goes to the cart's flash
at once. An image is **write-protected** if its ATR header says so, or if
the file is read-only on the PC (its "Read-only" property). `.ATX` images
are always read-only.

## BASIC

![BASIC switched on: BASIC in inverse on the bottom line](../../images/manual/menu-basic-on.png)

**BASIC is off** for disks unless you switch it on: **tap OPTION** in the
menu, and `BASIC` shows in inverse on the bottom line. A disk that needs
BASIC (a BASIC program, a DOS menu that returns to BASIC) needs it on; most
games need it off. The switch is kept until the cart's button (with
Remember on, over power-off too).

- **On an XL/XE** it is the computer's own built-in BASIC (all but the
  1200XL).
- **On a 400/800 or a 1200XL**, which have no BASIC built in (theirs was a
  cartridge), the cart shows an 8K BASIC image at the same time as the
  disk. Put one in the
  folder **`/BASIC-ROM`** on the cart's drive: an 8,192-byte `.ROM` or
  `.BIN`, or an 8,208-byte `.CAR`. The cart takes the first `.ROM` in the
  folder, else the first `.BIN`, else the first `.CAR`, and only then checks
  its size: **keep one image there**, as a wrong-sized `.ROM` means no BASIC
  even with a good `.BIN` beside it. Without a good image the disk boots
  without BASIC, with no message.
- XEX files and tapes always start with BASIC off.

## X=Boot: no cartridge

**`x`** in the menu starts the Atari as if no cartridge were there: it boots
from a real drive (D1: and up are the real SIO bus), or into BASIC, or the
memo pad / self-test. BASIC follows the switch (on an XL/XE too: switched
off unless you tap OPTION first). The cart's printer and, on a 400/800 or
a 1200XL, its BASIC image still work. (On a 400/800 with the printer
switched off and no BASIC to show, the cart switches itself off
completely.)

## Tapes (`.CAS`)

RETURN on a `.CAS` file loads the tape's boot program at once (no tape
timing, no wait for the leader) and runs it with BASIC off. A tape in **two parts** loads too: when the
program reads its second part through the computer's own tape routine, the cart answers from the file. A
program with a tape routine of its own can't load more parts. Turbo tapes are refused (`CAS file has turbo data`).

## Programs (`.XEX`)

RETURN on a `.XEX` file loads and runs it (Jonathan Halliday's XEX loader
from the original A8PicoCart), with BASIC off. Up to 4 MB (v0.3.14; up to v0.3.13 128K, 131,068 bytes).
