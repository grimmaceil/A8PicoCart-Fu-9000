# Music player with pictures (v0.4.1): design

2026-12-25. Approved by the user the same day ("Yes add all the formats including Amiga and Atari formats. Popular 8 an 16 bit era"). The studies and the checks
behind it (git-ignored): `.superpowers/sdd/2026-12-25-music/research-*.md`, `check-*.md`. Labels as there: **MEASURED**, **READ**, **INFERRED**. 

**What became of it:** built, released in v0.4.1 (2026-12-26) and played on the user's Atari ("really cool. seems to work fine"); no `.MP3` or `.AY`
has been on a real one yet. Below, the page as it was written before anything had run there.

## 1. What and why

The user: "a sid music file player, med mod music player and visualizations, like chroma and flying toasters and equalizer visuals and surprise me! ... All on pico piped
through like our video but work on some color pallets and changing color pallets to match the Atari a8 modes. The music is the same 6-bit 60 levels stream."

- A music file in the menu starts like a game; ESC comes back. The tune plays, a picture moves to it, the text says what it is.
- **The computers' formats first; a console's only if the firmware doesn't grow much** (the user).
- **No 68000 on the cart** (the user: "only emulate the sound chip"): SNDH is converted on the PC.
- Not wanted: anything that makes the menu ask; changes to the 2600; a flash or a push without the user's yes.

## 2. Approaches

| | |
|---|---|
| **One more console session (chosen)** | A core fills a picture and one level a scan line; `session.h`, core 1's engine and the 6502's loop are there and proven. No new timed loop |
| A player of its own beside `video.c` | The video's way streams a finished file; music has keys, tunes and pictures made as it plays |
| Registers to the real POKEY | Costs a second sound path; right only for Atari tunes with one call a field, wrong on the other TV standard |

## 3. The parts

| Part | What | From |
|---|---|---|
| Inputs, logs | the logs, the trace and `A8_LOG` out; core 1 pushes only the input writes, core 0's handler takes them | patch ready, MEASURED on simulated buses |
| Player | `cplayer.asm` a third time (`MUS=1`): PRIOR, COLBK, AUDC1-4 a line over ANTIC mode F; latest WSYNC at 102 of 103 | own |
| Session | machine `CV_MUS`: the folder's next and previous tune, the keys, the text, the level stage | own |
| Pictures | six, seven palettes, a spectrum, a beat; run from flash | own |
| Cores | a format family each, one loaded at a time (`.ov_*`) | section 4 |

**The screen.** 192 lines (scan lines 32-223), an 8K window a picture, three in turn, both views the same window. Lines 0-159 the picture, 80 pixels: each line GTIA 9 (16 shades
of a hue), GTIA 11 (16 hues) or, two in turn, 256 colours. Lines 160-191 three rows of sharp text (GTIA off). `ns_frame` leaves out `cv_dlist` for `CV_MUS` and **keeps `vid_cur`'s step**.

**The pictures**, fire's order: equalizer, flowing colour, TOAST (flying toasters of our own: silver, wings smaller than the prototype's), a scope a voice, DIAMONDS (after the
Atari Video Music of 1977), and the surprise, which the user is not told. Drawn for 200 lines in the study: to be fitted to 160. Never over 3 whole-screen flashes a second.
A tracker gives its rows as the beat; the detector (right on 6 of 11 tunes) is for the others.

**The palettes:** Atari, Rainbow, Fire, Ice, C64, Glow, Grey; by `C`, and by themselves after 64 beats; NTSC and PAL hues.

**The keys.** Right/left the folder's next/previous tune, up/down the file's, fire, SPACE or RETURN the picture, `C` the palette, `P` pause, ESC the menu. A tune's end, known length, 3 s of
silence or, with no length known, 3 minutes: on to the next. A file that is refused is skipped.

## 4. The formats

| Step | Core | Formats | Base (licence) | Worst field, ms | Flash |
|---|---|---|---|---|---|
| 1 | trackers | MOD 4-16 channels, MED/OctaMED (MMD0-3), S3M, XM, IT | libxmp 5c63c2f7 (MIT) | 6.3 | 88K with the next |
| 1 | | AHX, Hively | hivelytracker f393ca7c (BSD-3) | 1.2 | |
| 2 | mos | SID (PSID, RSID) | cRSID's rules and tables (WTFPL) | 7.0 | 26K |
| 2 | | SAP B C D S R; RMT, CMC, MPT, TMC, DLT and their kin | ASAP 466f966 (GPL-2+) | 7.7 | 35K |
| 2 | | NSF, NSFe | own 2A03 | 3.5 | in mos |
| 3 | ay | YM (packed too), VTX, PT3, Spectrum/CPC AY, MSX KSS | AtariAudio, pt3player (MIT), the cart's Z80 | 1.4 to 3, INFERRED | about 50K |
| 3 | ay | Atari ST: SNDH, converted on the PC to a packed VGM (.VGZ), a file a song | own YM2149 with AtariAudio's mix table (MIT) | 6.2, the next 3.7 | 6.2K + a 6K table, YM's too |
| 4 | consoles | GBS, VGM/VGZ (Master System, Mega Drive), SPC | the cart's cores; MAME's FM (GPL-2+); snes_spc (LGPL) | 4 to 7.9 | about 63K |

Without the 68000 and the VGZ drum scratch all of it is about 265K; 538K are free after the logs (READ, link map). **A format counts as in only when a real file of it has played** against
another player: step 4 and, but for the ST's YM and SNDH, step 3 have had none yet.

**The Atari ST** (`research-sndh.md`, MEASURED on the PC): the converter runs the tune's 68000 once and writes down what reaches the sound chip; 39 tunes played by the cart's code are 0.991 alike or better
against AtariAudio, 31 YM files at least 99.9% of the lines the same. Plain tunes take 2-12K a minute, those with SID voices up to 214K, with samples up to 714K. The converter comes as an .exe with the PC tools.
A write must land on its exact chip tick: rounded to a 65536th of a line two tunes sounded different.

**Said on the screen, not played:** packed Amiga modules (PowerPacker, ProWizard's), a VGZ with drum samples (unpack it to .VGM), NSF with expansion chips, RSIDs in BASIC, Startrekker's AM.
**Silent for now:** AdLib instruments in an S3M. **Later:** AdLib/OPL2 formats, TFMX, Future Composer, STM and Oktalyzer (cheap: libxmp's loaders), PC Engine HES. MIDI: out (needs an instrument bank).

## 5. The rules every core keeps to

- **Interface:** `x_open`, `x_song(n)`, `x_play(int32_t *out, int n)`: n outputs a field, 262 at 15,700 Hz or 312 at 15,557. The rate is a variable, never a constant. `mu_at`, `mu_read` read the file in
  place through its sector list; no file stays open. It fills title, author, kind, songs, voices, and a voice's `vol`, `hit`, `note`, `wave` (up to 8; a tracker's: the mix after a voice less the mix before).
- **One level stage for all** (`mus_level`): a 10 Hz high-pass, then the loudest output so far, sinking by 1/1024 a field, scaled to 30 levels either side of 30; no error carried on (it adds 3 dB of noise).
- **One filter for the chips:** four steps a line, 32 taps, as in mos. A plain mean of a line leaves 14 to 31 dB more false tones (MEASURED): not for AY or PSG.
- **Tempo by carrying the remainder**: the trackers' ticks too (without it up to 0.6% fast).
- **Time:** at most **8.6 ms** a field in the simulator on NTSC, **10.8** on PAL, the cache emptied before each field, beside the worst picture (2.8) and the session (0.4); the 800 is up to 10% slower than the simulator.
- **RAM:** code and constants in the overlay slot (37,088 bytes less the stack). State in `mu_ram`: about 77.9K in one piece (79,188 bytes less the mix), the core's static variables included, by a NOLOAD section there that
  `x_open` clears: in the common `.bss` they would break the 2600's overlay (3,884 bytes left). Plan a tracker's arena with 73,968, aligned to 8.
- **The start:** wait for `vid_mstd`, then `cv.mach`, `mu.lines`, `mu.rate`, then the pictures and the tune: otherwise a PAL machine gets a wrong first field and NTSC hues.
- **No flash write in a session.** The next tune is opened while core 1 serves.

## 6. What comes with it

- **Mr. Robot without the prompt:** three bytes of the game's sector 462 changed as it is read, so it polls the OS's CH, not KBCODE (Altirra, OS-B and 800XL). One dump of the game is known; the user's machine decides.
- **The clock line** before a cartridge is out.
- Game saves: v0.4.2. The Atari 5200: a study of its own, after this.

## 7. How it is proved

1. The project's gates for every build (DEVELOPMENT.md), the PAL run of the XL/XE's menu scan among them: that scan has no cycle to spare.
2. The third player on core 1's own machine code in `video_sim`: 400/800 and XL, NTSC and PAL, RESET (an even and an odd slot), the button, ESC, a change of tune. **Before any flash.** A RESET on an odd slot
   gives two or three wrong fields and mends itself, in v0.4 too: not a regression.
3. A core with a picture and the session in one simulated Pico: the time rule above.
4. A core's sound against another player's by number, RSID timing against libsidplayfp; WAV pairs for the user's ears.
5. The user's 800 and 800XL, after each step, with their yes for each flash.

## 8. Credits

`NOTICE`, the README and the manual name each with its link: libxmp, Hively Tracker, cRSID (Hermit), ASAP (Piotr Fusik), AtariAudio (Arnaud Carre), pt3player (Volutar, after Bulba), MAME's FM (Jarek Burczynski,
Tatsuyuki Satoh), snes_spc (Shay Green), font8x8 (Daniel Hepper). **Nothing from Genesis Plus GX** (non-commercial): MAME's tables are the same, number for number.
No tune in the repository; a CRC only.
