# One reserved space, reused by every feature

The user, 2026-12-07: "THE 128KB BUFFER GOES AWAY! 16KB RAM BUFFER FOR ALL
CARTS!", "ONE UNIFIED RESERVED REUSED SPACE!"

`cart_ram`, 128K of the Pico's 264K, was sized for a 128K cartridge image
loaded whole. From v0.2.16 a 400/800 loads no cartridge image at all
(`bc800.S`, `bigcart.h`): the array is still there because other features
use it. This note is the plan to replace it with one reserved region,
defined in one place, that each feature uses in turn (only one runs at a
time), and what each must change to fit. **Built so far: the cartridges'
part on a 400/800 (v0.2.16) and on an XL/XE (v0.2.19: step 2 below).** One change a build, so a fault points at
one change.

## What uses `cart_ram` today (v0.2.16)

| User | When | Where in `cart_ram` | Bytes |
|---|---|---|---|
| The cartridges' engine (400/800) | a cartridge is ready or runs | from 0 | see below: 18.7K to 52K, and bank 3's 16K |
| Bank 3's RAM | a 32K 400/800 with K=48K: under disks, XEX, tapes, cartridges, X=Boot | 104K-120K | 16,384 |
| The menu's directory | the menu | 0-64K | 255 entries of 256 bytes: 65,280, sorted in place |
| The RAM probe's log | the menu's start (400/800) | 64K | 512 |
| An XEX, or a tape's boot file | the loader's feed | 0 up | the file: up to 131,068 (104K with bank 3) |
| ATR mode | disks | the top 8K; 64K up | BASIC's image 8,192; ATX: ten disks' state and one track (about 1.5K) |
| The text reader | a text file open | 64K up | its state, and a line index of up to 14K words (56K) |
| The video player | a video | 0 up | four 8K windows 32,768, four fields 42,048, the stream's state: about 76K |
| The reset sled | after the cart's button (400/800) | the top 8K | 8,192 |
| The printer's file numbers | a new print file | 0 | under 1K |
| USB: the flash test, /PRINTER.TXT's text | on USB | 0 | 4K and less |
| An XL/XE cartridge | the XL/XE | 0 up | until v0.2.18: the image whole (128K); over 128K: a table and hot sectors, all 128K. **From v0.2.19: the cartridges' engine, as the first row** (no bank 3 there) |

## What the cartridges' engine needs

| Part | Bytes |
|---|---|
| The buffer for the bank in sight | 16,384 |
| Core 1's own view | 256 |
| The switch table (256 words) | 1,024 |
| The views: one for each state of the type, 128 bytes (a row for $A000-$BFFF) or 256 (two rows: the type shows $8000-$9FFF, or bank 3 is on) | 8K: 256; XEGS 128K: 4,352; Atarimax 1 MB: 16,512 (with bank 3: 33,024); MegaCart 2 MB, XEGS 1 MB: 33,024; SIC! 512K: 32,768 |
| The flash setup's work area | 512 |
| The block of $FF | 512 |
| Pieces put together in RAM (512 bytes each) | none for most; $9FFC: 1; OSS: 2 to 4; Bounty Bob: 16: at most 9,216 |
| Bank 3's RAM, where it is on | 16,384 |
| Until the start only: where the file's sectors are (4 bytes each) | 2 MB: 16,388 |

So **the biggest simultaneous need is not 32K**. The buffer and bank 3's
RAM are 32K; the engine's own data is 1.8K more for any type, and the
views are 0.3K to 33K by type. A cartridge up to 128K with bank 3: about
41K. The worst, a 2 MB MegaCart or a 1 MB Atarimax with bank 3: 68.6K.

**The views can be half that.** A row uses 19 of its 32 words. Rows of 20
words (80 bytes: no instruction of the read loop changes its count, only
the constant between a view's two rows) make the worst views 20.6K and
the whole worst case 56K. That is the size proposed for the space:
**56K**, for every cartridge type with bank 3. The 72K it frees of the
128K stays free: no second buffer anywhere.

## The others: how each fits 56K

In the order proposed, one a build:

1. **The views' rows of 20 words** (v0.2.17): the engine's worst case to
   56K. No behaviour changes.
2. **The XL/XE on the same engine: DONE in v0.2.19**
   ([400-800-PORT.md's history](../../history/400-800-PORT-to-2026-12-27.md#the-xlxe-on-the-engine-v0219)):
   as planned here, with the sample point fixed at 53 cycles after the
   fall (the user's 800's place) and the wait for the rise in a second
   assembly of the bank side (`bc8_bankx`); upstream's cartridge loops,
   the hot sectors and the counters are gone; `xl_identity` checks the
   menu's loop and the XEX feed. The plan as it was: (the user: "xl too,
   one path for both machines"): pin S is PHI2 there, so core 1's cycle needs the XL's
   framing (the fall is the same edge; PHI2 is still low at the sample
   point, where RASTIME is high again: the polls for the fall must wait
   for the rise first), a sample point of its own (no scan there), and
   the MMU gates S4/S5 with RD4/RD5 already. Then upstream's cartridge
   loops, the hot sectors and the XL's counters go, and `xl_identity`
   checks only the loops that stay (the menu, the XEX feed, the disks).
3. **The menu's directory** from FatFs as the menu asks for it: the list
   keeps a sort key per entry (the short name and a directory index:
   about 20 bytes, 5K for 255) and reads an entry's long name and path
   when the menu's page asks for it. 64K to 5K.
4. **XEX and tape boot files streamed from flash** as the cartridges are:
   the loader's feed already asks for the file a 256-byte page at a time
   ($D500/$D501), so the page comes from the file's sector in flash
   through the same sector table (4 bytes a sector). Any size of XEX; no
   image in RAM. 128K to under 1K.
5. **The text reader's index** capped to what is left of the space (it
   already stops at a limit and says MAX).
6. **The video player** is the one that doesn't fit: about 76K. Two
   windows and two fields ready instead of four (38K) would; whether the
   player keeps its frame rate with two is to be measured before it is
   chosen. Until then it is the reason the space can't be 56K: with it as
   it is, 80K.
7. **`cart_ram` gone**: the space's one definition (its size, each user's
   offsets) in one header; ATR mode's BASIC image, the reset sled, bank
   3's RAM and the probe's log at fixed places in it.

Trivial and safe enough to come with v0.2.16: none. Each of these touches
a feature the user has tested as it is.
