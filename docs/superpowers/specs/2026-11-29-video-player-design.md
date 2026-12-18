# A8PicoCart Fu 9000: the video player (design)

Date: 2026-11-29. Branch `video` (from `main` 16302bb), worktree
`..\video-tools`. Status: design, not built.

## Intent

A fun one: a short video clip, with its sound, played on a real Atari 800
from the cartridge. The first clip is an 8.4 s sample clip the
user supplied (854x480,
25 fps, H.264 + AAC 44.1 kHz; the picture is 4:3 inside black side bars).

The user's principles from the Fu 9000 work hold: do the work on the
Pico's ARM, be as transparent to the Atari as possible.

**Success:** the user copies `SAMPLE.A8V` to the cart, picks it in the
menu, and Rick plays in colour with the song, looping, until a key, START,
SELECT, OPTION or fire returns to the menu; on the 800 (NTSC) and the
800XL.

## Goals, non-goals, anti-goals

Goals:
- A PC converter, `tools/a8video/`: any clip ffmpeg reads -> one `.A8V`
  file, plus a preview of what the Atari will show and play.
- Picture: APAC with a palette per line (the user's pick, "B+" in the
  previews, `previews/apac*.png`): 75x96 colour pixels.
- Sound: 8-bit samples in the file, one a scan line (15,699.8 Hz NTSC);
  played on POKEY's four voices in volume-only mode, added (61 levels).
- The menu lists `.A8V` files; RETURN or fire plays one.
- 400/800 (RASTIME on pin S) and XL/XE, through `cart_engines.h`'s two
  passes. No Atari RAM needed for playback (a 16K 400 is enough); the
  quit stub uses page 6.

Non-goals (this version):
- Decoding MP4 or any other format on the Pico (the user: "conversion on
  the PC is probably necessary").
- PAL (done after v0.3: `docs/400-800-PORT.md`, "The video player on PAL").
- Long clips. The cart's flash is ~15 MB, shared with the user's games;
  the whole 3.5-minute song would be ~12 MB of picture plus 3.3 MB of
  sound.
- Seeking, pause, the greys mode (A2), a palette per 8 lines, more than
  61 sound levels (POKEY pulse-width tricks), Remember for videos.

Anti-goals (failure even if it "works"):
- Any change to how carts, XEX files, ATRs, the menu or the bus timing
  behave. The reset path the user just confirmed on 16302bb stays as it
  is.
- Tearing: a picture change in the middle of a displayed frame.
- Clicks or a frame-rate buzz in the sound.
- A hung Atari or Pico when a key is pressed, at the clip's end, or on
  RESET.

## Constraints (facts found)

- **The bus.** Each engine is a loop framed by pin S, written once in
  `cart_engines.h` and compiled for XL/XE (PHI2) and 400/800 (RASTIME)
  timing; `CALL_ENGINE` picks one. The 400/800 ATR mode runs its engine
  on core 1 (`atr400_core1`, from RAM, SysTick set for that core, bus
  priority to core 1) while core 0 reads the flash file system and wakes
  on `__sev()` (`atr400_run`). The video player does the same.
- **The clock.** The Pico runs at 250 MHz: ~140 core cycles per Atari bus
  cycle. Work for a write is done after PHI2 falls (as `emulate_atr400`
  does).
- **ANTIC reads the cart like the 6502 does.** Display list and screen
  fetches are ordinary S5 reads with R/W high; the cart can tell them from
  the 6502's only by address. So the screen, the display list and the
  6502's code each have their own addresses.
- **Reads repeat.** The 6502 repeats a read while RDY is low (after a
  WSYNC write, and around ANTIC's DMA). The Pico must never change state
  on a read, only on a write: a write cycle happens exactly once.
- **APAC.** Each colour pixel is two scan lines: a luminance line in GTIA
  mode 9 (PRIOR $4x: the pixel is a luminance 0-15, the hue comes from
  COLBK) and a hue line in GTIA mode 11 (PRIOR $Cx: the pixel is a hue
  0-15, the luminance comes from COLBK). PRIOR and COLBK must be rewritten
  every line, at its end (as built they land on cycles 107-108 and 111-112:
  the right-hand overscan and the start of ANTIC's horizontal blank,
  cycles 111-16). After `STA WSYNC` the 6502 restarts at
  cycle 105 of 114, so with A, X and Y loaded before it, about four stores
  land before the next line's playfield.
- **Cycles.** A mode F line leaves ~60 CPU cycles (40 playfield, 9
  refresh, 1-3 display list).
- **NTSC.** 262 lines x 114 cycles at 1.7897725 MHz: 15,699.8 lines/s,
  59.923 fields/s. The clip's 25 fps -> each picture is shown for 2 or 3
  fields.
- **ANTIC's screen counter** wraps at 4K boundaries: an LMS at each 4K
  crossing. A display list must not cross a 1K boundary.
- **Memory.** Pico RAM 256K; `cart_ram` (128K) is free while a video
  plays (no cart is loaded; the menu's directory list is rebuilt when the
  menu comes back).
- **The menu's start path.** OPEN_ITEM answers in `$D501` (0 folder, 1
  cart loaded, 2 XEX, 3 ATR, 4 error), then the menu sends ACTIVATE ($FF)
  from a stub in page 6 and cold starts (`RebootToSelectedCartCode`); the
  ATR mode's stub first waits for its window's signature
  (`RebootToAtr400Code`). After ACTIVATE the firmware never comes back to
  its command loop today, but the loop's top serves the menu
  (`CALL_ENGINE(emulate_boot_rom, ...)`), so returning to it brings the
  menu back.
- **Sound.** POKEY volume-only mode (AUDCx bit 4) makes a voice's 4-bit
  volume a DAC; voices add. atari-diag-cassettes' `tools/mkhello.py` (the
  user's own, MIT) has a clean-up chain proven on hardware: 100 Hz
  high-pass, presence lift above 1.5 kHz, 2:1 compression, windowed-sinc
  low-pass at 0.45 x the rate, band-limited resampling, soft clip, no
  dither, 5 ms ramps from silence (level 0) so nothing clicks.
- **Tools on this PC.** Python 3.12 with numpy and opencv (cv2 reads the
  MP4's picture), no pytest (tests use `unittest`), no ffmpeg (needed for
  the sound: ask the user before installing it). MADS:
  `mads` (its path in `$MADS`). Firmware build
  and host C tests in WSL (`build.sh`, `tests/run_tests.sh`), bus
  simulation in Git Bash/node (`tests/sim/run_all.sh`), Altirra 4.40 with
  a scripted cart model (`tests/altirra/`).

## Approaches considered

**Picture** (previews of the clip: `previews/full*.png`, `colourd*.png`,
`apac*.png`):
- GTIA mode 9 greys, 80x96 with lines doubled (A2): cleanest, simplest,
  no colour.
- ANTIC E (GR.15), 160x192, 4 colours with a new palette every line or
  every 8 lines: the sharpest, but 4 colours a line can't shade a face
  (flat pink, banding), dithered or not.
- GTIA mode 10, 75x192, 9 colours per 8 lines: blocky, and 9 colour
  registers can't all change in one horizontal blank.
- APAC, fixed: 256 colours, faint stripes.
- **APAC with a palette per line (B+): chosen by the user.** Each row's
  luminance line gets a tint (COLBK's hue) and its hue line a brightness
  (COLBK's luminance), chosen per row by the converter: the most natural
  colour and shading of all, for two stores a line.

**Where decoding happens:** on the Pico from MP4 (no: H.264 is far beyond
one Cortex-M0+ core) or **a PC converter (chosen)**.

**Sound:** 4 bits on one voice (16 levels; the diag cassettes' words), 5
bits on two (31 levels; the diag cassettes' "hello"), **8-bit samples
stored, played on four voices (61 levels): chosen** (the user asked for 8
bit; four voices is my call, the most POKEY gives with plain stores), or
pulse-width tricks for 7-8 real bits (a later experiment).

**Compression** (measured on the clip, APAC, 210 pictures, 1,575K raw):
XOR with the previous picture and then deflate, **470K (3.3:1): chosen**;
the same with LZ4, 810K (1.9:1); skip/literal runs, ~2:1. Deflate needs
an inflater in the firmware: **written for this project** (raw deflate,
memory to memory, no allocation) and tested against Python's zlib, rather
than downloading a third-party one.

## The design

### Data flow

PC: clip -> `tools/a8video` -> `SAMPLE.A8V` (+ preview AVI/WAV/PNG) ->
copied to the cart over USB. Atari: the menu lists it; RETURN -> OPEN_ITEM
(the Pico opens the file and prepares the first picture and fields) ->
ACTIVATE (core 1 starts serving the player; core 0 streams) -> the 6502
cold starts into the player -> a key -> fade -> quit stub -> the menu.

### What the Atari sees (RD5 high, RD4 low, 8K at $A000)

| Address | What | Served from |
|---|---|---|
| $A000-$AFEF | screen lines 0-101 (40 bytes each) | the current picture window |
| $AFF0-$AFFF | unused | |
| $B000-$BE0F | screen lines 102-191 | the current picture window |
| $BE10-$BEFF | display list | template (same in both windows) |
| $BF00-$BFF9 | the player's 6502 code | template, with operand slots patched per line |
| $BFFA-$BFFF | cartridge header: CARTCS = start, $BFFC = 0, $BFFD = $04, CARTAD = an RTS | template |
| $D5xx | reads: `vid_d5xx` (signature "A8V" at $D5F8-$D5FA); writes: $D5F0 VID_CLOCK, $D5F1 VID_STOP, $D5F2 VID_START, $D5DF VID_QUIT | core 1 |

Screen line j (0-191) is scan line VID_FIRST + j (32 with three
8-blank lines first: to be checked in Altirra; `video.h`, on NTSC and PAL
alike since 2026-12-18). Line 2r is row r's
luminance line (mode 9), 2r+1 its hue line (mode 11); 40 bytes a line, two
pixels a byte, high nibble first; the picture is the middle 75 pixels of
80. Display list: 3 x $70, $4F $A000, 101 x $0F, $4F $B000, 89 x $0F, $41
$BE10 (202 bytes).

Players, quad width, GRAFPx = $FF and PCOLRx = 0, over the playfield
(PRIOR's low bits), cover the left and right borders and the picture's
margin columns (0-1 and 77-79): on hue lines COLBK holds a brightness, so
the border (which shows COLBK) and a hue-0 pixel would stripe. COLBK's
brightness uses even luminances only (0-14), as colour registers do. To
be checked in Altirra.

### The player (6502, `source/Atari Boot ROM/vplayer.asm`)

Assembled with MADS into `vplayer.h` (the template bytes for $BE10-$BFFF
and the addresses of its labels and operand slots), as `rom.h` is made
from the menu.

- **Start** (CARTCS; also after RESET, which warm starts into the cart
  again): SEI, NMIEN = 0, DMACTL = 0; the players over the borders; AUDCTL
  = 0, AUDC1-4 = $10 (volume only, level 0); DLISTL/H = $BE10, DMACTL =
  $22; wait for the right VCOUNT; STA VID_START; JMP LINE.
- **LINE**, one block a scan line:
  `LDA #prior / LDX #colbk / LDY #audc1 / STA WSYNC / STA PRIOR / STX
  COLBK / STY AUDC1 / LDA #audc2 / STA AUDC2 / LDA #audc3 / STA AUDC3 /
  LDA #audc4 / STA AUDC4 / STA VID_CLOCK / JMP target`. The eight `#`
  operands and the JMP's address are slots the Pico fills for the current
  line (~50 cycles a block). The JMP's address is fetched after
  VID_CLOCK, so it is the next line's slot: line 0's slot holds FRAME_END
  (or QUIT), every other line's holds LINE.
- **FRAME_END** (the JMP's target once a field, in vertical blank): if a
  key (SKSTAT bit 2), START/SELECT/OPTION (CONSOL bits 0-2) or fire
  (TRIG0) is down and an "armed" flag in zero page is set, STA VID_STOP;
  the flag is set once all of them are up (so the RETURN that started the
  video doesn't stop it). Then JMP LINE.
- **QUIT** (the JMP's target after the fade): AUDC1-4 = 0, DMACTL = 0,
  copy a stub to $0600 and run it: `LDA #$FF / STA $D5DF / JMP COLDSV`.

### The Pico, core 1 (`emulate_video` in `cart_engines.h`)

- S5 read: `vid_cur[addr & $1FFF]` (8K window; two windows in RAM).
- CCTL read: `vid_d5xx[addr & $FF]`.
- CCTL write, after PHI2 falls:
  - VID_CLOCK: line + 1; at 262, line 0 and the next field from the ring
    if core 0 has it ready (else the same field again, counted as an
    underrun); if that field starts a new picture, swap windows. Then copy
    the current field's eight operands for the line into the current
    window's slots.
  - VID_START: line 0, copy line 0's operands (no field change).
  - VID_STOP: set `vid_stop_req`, `__sev()`.
  - VID_QUIT: set `vid_quit`, `__sev()`, return.
- Nothing changes on a read.

### The Pico, core 0 (`video.c`: no SDK headers, host-tested; plus
`video_open`/`video_run` in `atari_cart.c`)

- OPEN_ITEM on an `.A8V`: check the header, decode the first picture into
  window 0, build the first fields; answer 6 (or 4 with a message).
- ACTIVATE: launch core 1, then loop: read field chunks, inflate pictures
  (into the window core 1 isn't showing, only once it has swapped away
  from it), build field records (ops per line: PRIOR $41/$C1 on the
  picture's lines, COLBK from the picture's 192 bytes, 0 elsewhere; the
  sound's four AUDC values; the JMP target), keep the ring (4 fields)
  ahead of core 1, sleep on `__wfe()`. At the file's end: back to its
  first field (always loop: the menu has no option for it).
- On `vid_stop_req`: one field fading the sound from its level to 0, then
  a field whose line 0 JMP goes to QUIT.
- On `vid_quit`: reset core 1, return to the command loop: the menu is
  served at once and the 6502 cold starts into it.
- Sound: an 8-bit sample s -> level L = round(s x 60 / 255); voice i (0-3)
  gets (L + i) / 4 (integer division), AUDC = $10 | v.
- RAM: two 8K windows, the ring, two picture buffers (7,872 bytes each:
  current and scratch), one read buffer (8,192): in `cart_ram`.

### The menu (`A8PicoCart.asm`)

- `.A8V` files are listed (`is_valid_file`).
- OPEN_ITEM answer 6: copy a reboot stub that sends ACTIVATE, waits for
  "A8V" at $D5F8 (like `RebootToAtr400Code` waits for its signature),
  then JMP COLDSV.
- Remember: a video isn't remembered (its record stays as it was).

### The file (`.A8V`, version 1, little-endian)

Header, 64 bytes: "A8V1"; u8 version 1; u8 standard 0 (NTSC); u8 mode 1
(APAC with a palette per line); u8 flags 0; u32 fields; u32 pictures; the
rest zero.

Then one chunk a field, in order: u16 `pic_len`; 262 bytes of sound (8-bit
unsigned, one a scan line, line 0 first; 0 = all voices off); `pic_len`
bytes of a raw deflate stream (0: the picture stays). Field 0 has a
picture; `pic_len` <= 8,192.

A picture is 7,872 bytes: the 7,680 screen bytes (192 lines x 40, as
ANTIC shows them) and 192 COLBK values (luminance lines: tint hue << 4,
luminance 0; hue lines: brightness, hue 0). It is stored XORed with the
previous picture (the first with zeros), then deflated.

### The converter (`tools/a8video/`, Python 3, numpy, opencv; ffmpeg for
the sound)

- Picture: crop black bars; scale to 75x96 by area averaging (bicubic only
  if it enlarges); per row, the tint t and brightness c (16 x 16) and per
  pixel the luminance l and hue h whose two lines, averaged in linear
  light, are closest to the source in Lab; a row keeps its last (t, c) if
  that is within 5% of the best (no colour flicker). Palette: an NTSC
  model by default, or Altirra's exported palette (`--palette`, 768
  bytes).
- Cadence: field f shows picture floor(f x fps / 59.923).
- Sound: mono; mkhello's chain (minus its word trimming and gate), to
  15,699.8 Hz, 8-bit; the clip starts and ends at 0 with 5 ms ramps to and
  from the middle (128).
- Previews: an AVI of what the Atari shows, a WAV of what it plays (61
  levels, sample and hold), a PNG sheet of a few frames.

### Testing

- Converter: `unittest` (format round trip, palette, picture, sound,
  cadence, end to end on a small synthetic clip).
- Host C (`tests/run_tests.sh`): the inflater against Python zlib
  vectors; `video.c`; the player run in a small 6502 against a model of
  core 1.
- Bus simulation (`tests/sim`): `emulate_video` on both buses, white box,
  plus controls that must fail.
- Altirra: a model of the video mode as a custom device: the line
  timing, the picture against the converter's preview, and back to the
  menu.
- The user's 800 and 800XL.

## Left to the builder

The exact cycle placement in LINE and the start's VCOUNT; the PRIOR low
bits; the player positions; the inflater's internals; the Altirra model's
details; the converter's speed (the whole clip in under 10 minutes on
this PC); names not fixed above.

## Open, for the user

- Exporting Altirra's NTSC palette (Configure System > ... > Adjust
  Colors > Export) for truer colours than the model.
- (Done: ffmpeg is installed with winget, and the converter finds it;
  `video` was merged into main after `printer-keys`, on 2026-11-29.)

## As built (a70e0fe, 2026-11-29)

What changed from the design above, all found on the user's 800 and 800XL:

- **The line swap is the one format.** Every other field each row's two
  lines trade places (the window's swapped copy, PRIOR and COLBK to
  match), so each scan line shows its row's luminance one field and its
  colour the next: no dark bands, a slight 30 Hz shimmer (the user: "SWAP
  ... plays better"). Four 8K windows: two pictures, each as is and
  swapped; core 0 picks each field's window. The header's flags byte stays
  0; there's no switch.
- **The 6502 makes every cart write from page 6 RAM** (`CLOCK_STUB`
  `$0600`, `FIELD_STUB` `$0606`, `START_STUB` `$060C`, `STOP_STUB`
  `$0612`, `QUIT_STUB` `$0618`), so the 6502's three bus cycles after each
  are RAM reads, not the cart's: core 1's work for a write can't make it
  late for the 6502's next `$D5xx` read (on a 400/800 the cart samples each
  cycle a fixed delay after RASTIME falls, and CCTL is decoded late on an
  800). Doing that work right after the write froze the 800. (ANTIC's
  cycles aren't the 6502's: on a display line it fetches the picture from
  the cart 1 and 3 cycles after a `VID_CLOCK` write; `tests/sim/video_sim.mjs`
  counts them since 2026-12-18.)
- **Blocks are 40 bytes** (`VID_STRIDE`) and end `JMP next` (the clock
  stub, FRAME_TOP after line 0, FRAME_END after line 261, QUIT after the
  fade). Core 1 doesn't count lines: the 6502 says when a field ends
  (`VID_REG_FIELD`, `$D5F4`), and core 0 gives each field its window and a
  link to the next.
- **It mends itself.** VCOUNT is checked in line 261 (130) and line 0 (0);
  a slip either way restarts the field (`resync`, then `VID_START`). Until
  `VID_START` reaches the cart, its `$D5xx` block is `JMP resync`. A clock
  never moves past a field's last block. Line 0 rewrites the display list
  pointer. (The 800XL needed RESET to start before this.)
- **Keys:** any key (SHIFT too), START, SELECT, OPTION or fire fade out and
  go back to the menu; the quit waits until they're all up (fire held as
  the menu starts would ask to reset the flash) and until the menu's ROM
  answers `$11` at `$D500` (the OS's cold start reads the cartridge at
  once).
- **The menu after a video keeps the bus sample point** (the Pico hasn't
  restarted, and its scan only moves the point later): `scan_keep`, "kept
  after a video" in the scan map.
- **The player's code** follows the display list from `$BEDA` (5 bytes
  free before the cartridge header).
- **Sound:** 8-bit samples in the file, 61 levels heard (four 4-bit voices
  added; POKEY's sum isn't quite linear).
- **Tests** (`afa28bc`, `1eb48c9`; see `tests/README.md`): in
  `tests/run_tests.sh`, the inflater against zlib's streams and hand-made
  bad ones, `video.c` against a made-up clip (`tests/video/mkclip.py`,
  written by the converter's `a8v.py`), and the player on a simulated
  Atari (`tests/video/vsim.c`: the real 6502 player, ANTIC's display list
  read from the cart, every line's bytes, PRIOR, COLBK and sound level
  checked against the clip, slips at any line mended within a frame, every
  key); the converter's `unittest`s in `tools/a8video/tests`. Each was
  checked by breaking the code it tests. They found one bug: the
  converter's `--end` took the frame that starts at the end.
- **Clips played:** Rick (25 fps, 8.4 s, 747 KB) and a 30 fps clip
  (27.7 s, 832 pictures, 1,558 KB): a new picture every two fields (once
  a loop every field), decoded in time on the Pico.
- **Not done yet:** the bus simulation of `emulate_video` (done since:
  `tests/sim/video_sim.mjs`, 2026-12-14) and the Altirra
  model (planned under Testing above), PAL (done since: v0.3.1,
  `docs/400-800-PORT.md`, "The video player on PAL"), the review's two experiments
  (core voltage for 250 MHz; video samples ~6 cycles later than the scan
  measured).
