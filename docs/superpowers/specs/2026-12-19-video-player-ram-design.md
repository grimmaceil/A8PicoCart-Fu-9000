# The video player in the Atari's RAM: the cart's button can't lock the 6502

2026-12-19, branch `video-pal`, firmware v0.3.8. The user: "it would be nice
to not hang the computer if the cart reset is pressed in our own software";
"just fix reset with ram code"; "we are only concerned about not locking the
6502" (ANTIC is a separate chip: the display list and the picture stay in
the cart); "mute POKEY when the marker goes missing"; "just leave a click";
"don't bench".

## Why

During a video the 6502 executes each scan line's code from the cart
(40-byte blocks at $D5xx). The cart's button takes the Pico off the bus: the
6502 executes a floating bus and jams; only a power cycle brings it back
(v0.3.7's trace on the 800XL: RESET during a video works, the button doesn't).

## Design (measured in a spike, `vsim2`, 2026-12-19)

- **The 6502 runs from RAM**, $0600-$07FF (487 bytes) and zero page $80-$84.
  `start` (in the cart, 52 bytes) copies a 31-byte loader to $0100, which
  loads the image's two pages through $D5xx: a write to **VID_IMG ($D5F0,
  VID_CLOCK's old address)** with page n makes the cart serve page n of the
  image at $D500-$D5FF. Page 0 is also the sign-in page (byte 7 WAIT: the
  player tries VID_START again a field later), with 'A8PC' at $D5FC for the
  menu's reboot stub.
- **Per line the 6502 reads data, never code**: records of 8 bytes at
  $D500-$D507: +0 PRIOR k, +1 COLBK k, +2 AUDC1 k (read before WSYNC),
  +3..+5 AUDC2-4 of line k-1 (read after the advance), +7 the marker $A8. The
  Pico does all the work (pictures, colour maps, the sound's split into the
  four voices); the 6502 copies bytes. PRIOR, COLBK and AUDC1 land on the old
  cycles; AUDC2-4 2-8 cycles later, still one sample a line.
- **The cart advances at the 6502's WSYNC write** (a write, A0-A12 $140A, no
  S4/S5/CCTL: core 1 sees every bus cycle), so no VID_CLOCK write a line.
- **The loop**, unrolled two lines: line A checks the marker (`LDA $D507 /
  CMP #$A8 / BNE gone`), line B counts (`DEC CNT / BNE`): 60 cycles each,
  against 64 free on a picture line, 62 on the two LMS lines (2 spare: the
  thinnest point; checked on the MiSTer core in GHDL before hardware). The
  field's last lines (`step()` on blank lines): the keys, VID_STOP, the
  marker, the VCOUNT check, VID_FIELD, then line 0 the DMA and the display
  list. The 6502 counts its own lines (LASTV - 1 pairs).
- **gone** (any missing marker): AUDC1-4 = $10 at once (a click; no fade),
  DMA, PRIOR, the players off, every key up; then until the menu is served:
  write a 4-byte token to $D5EB-$D5EE, wait a field, check $11 at $D500 and
  the token; else write $0D to $D5DF (ends the 400/800's reset sled, or the
  video as VID_QUIT, or is the menu's READER_CLOSE). Both there: JMP COLDSV:
  the menu comes back by itself. The first miss acts (a spurious one just
  ends the video into the menu). The fade field's last record has no
  marker: the normal exit is the same path.
- **The cart**: core 1 serves `lp[addr & 0xFF]`, advances 8 bytes at the
  WSYNC write (never past the field's last record), VID_IMG pages the
  image; core 0 builds 8-byte records (a field 2,752 bytes, was 12,504).
  `vid_block`, `vid_sig_block`, `vid_jumps_t` go. The menu and the sled are
  unchanged. The `.A8V` format is unchanged.
- **The video trace** (v0.3.7, A8_LOG builds) stays, its events adapted.

## Left as it is

The 52 start bytes and the OS's cold start still read the cart (~0.25 ms at
each start or RESET). A spurious advance needs a 6502 write whose low 13 bits
are $140A; the player makes none.

## Tests (local only: no bench)

The C model (`tests/video/vsim.c` becomes the RAM player's, with the
floating-bus test `float=`), `test_video` (the records), the real firmware
in rp2040js (`tests/sim/video_sim.mjs`: the new protocol, RESET, the cart's
button mid-video with a floating bus), the MiSTer core in GHDL on this PC
(every WSYNC on time on the LMS lines), `stack_room`, `ram_only`.
