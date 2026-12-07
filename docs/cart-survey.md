# Cartridge images on the 400/800 and the XL/XE

The user's test set on the cart, `/CARTS` (copied 2026-12-07 from the
TrueNAS `ATARI800` folder): `TYPES`, 20 images of TheCart's unit tests (one
for each type the firmware runs up to 128K), and `GAMES`, four game ROMs.

## v0.2.14 (2026-12-07)

**The 800XL: all of them work.** **The 800: all work but** Rescue on
Fractalus and types 2 (Standard 16K), 12, 13, 14 (XEGS), 26, 27, 28, 29
(MegaCart) and 33, 34, 35 (Switchable XEGS) (the user). Every one of them
puts the cartridge at $8000-$BFFF (RD4 and RD5).

**Why, for the unit-test images: the 800's OS takes them for a right-slot
cartridge.** OS rev B's cold start, $F19B-$F1A9:

    LDX RAMSIZ ; CPX #$90 ; BCS skip     RAM top below $9000 (a 32K machine,
                                          or a 16K cart covering $8000)
    LDA $9FFC  ; BNE skip                 zero: a cartridge in the RIGHT slot
    INC $07    ; JSR $F23C               JMP ($9FFE): its init

Every TheCart unit-test image with a 16K window has $00 at $9FFC and
$0000 at $9FFE in the bank the cart shows at power-on, so the OS jumps to
$0000. A real 800 with these images on a real cartridge does the same.
An XL/XE has no right slot and no such check: they work there. A 16K
cartridge made for the 400/800 keeps $9FFC non-zero: Boulder Dash's ROM
has $90 there, and it runs on the 800. **Nothing for the firmware to do:
matching the real Atari.** (Blizzard 16K's image has the same zero, and
would be expected to fail the same way.)

**From v0.2.15 the cart makes them run on the 400/800** (the user: "If you
can simply detect and make these work automatically on the 800 then you
should"): `load_file` serves $FF at $9FFC on a 400/800 when the image has
0 there, for every type that shows $8000-$9FFF at power-on. The XL/XE get
the image unchanged. [DEVELOPMENT.md](DEVELOPMENT.md), "Compatibility
patches". To retest on the 800: types 2, 12-14, 26-29, 33-35 and Blizzard
16K.

**Rescue on Fractalus** (`GAMES`, a 64K raw ROM, served as XEGS 64K by its
size) has $20 at $9FFC, so not this. It is the XE cartridge release: to
check in Altirra's own cartridge emulation on an 800, with no firmware in
the way, whether it runs on a 400/800 at all.

## v0.2.15 (2026-12-07)

**"All the carts work now"** (the user, the 800): every image in `/CARTS`,
the 16K-window types with the $9FFC patch included.
