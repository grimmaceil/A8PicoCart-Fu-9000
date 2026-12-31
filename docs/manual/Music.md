# Music

RETURN on a music file plays it, on any Atari from the 400 to the XE, NTSC or
PAL, with a picture that moves to it. The cart plays the tune and draws the
picture; the Atari shows them, and the sound comes from its own TV or monitor.

At a tune's end the file's next tune starts, where it has more than one;
after its last the next file in the folder, and after the last file the
first: a folder of tunes is a playlist, and [a playlist](#playlists) of your own picks them from all over the drive. With **Loop** on, the tune
goes round instead.

## The controls

![The player: the picture, what plays, and the controls, EQ in hand](../../images/manual/music-controls.png)

Under the picture: the file's name, the tune's title and author, its kind and time, then the controls. **Up and down pick one, left and right change
it:** the stick, or the cursor keys with or without CONTROL. The one in hand is inverse; at the start it is the file's name.

| Control | Left and right |
|---|---|
| The file's name | The previous and next file of the folder or the playlist |
| The time | 10 seconds back and on; held, on and on. Back plays the tune from its start, unheard, so late in a long tune it takes a while |
| Loop | On: this tune again and again |
| Tune | The file's previous and next tune. Only there when it has more than one |
| Phosphor saver | How long the [screen saver](#the-screen-saver)'s picture stands still before it rolls: 5, 10, 15, 20, 30, 45 or 60 minutes (`5m` to `60m`; `10m` at the start). Off: it never rolls |
| EQ | [The equalizer](#the-equalizer-and-the-filters) off, on. **Fire opens its sliders** |
| High pass | Takes away the low tones: off, or from 40 to 500 Hz |
| Low pass | Takes away the high tones: off, or from 6 kHz down to 1 |
| Picture, Colors | The previous and next one |

| Key | What it does |
|---|---|
| fire, SPACE, RETURN | The next picture; on EQ the sliders |
| `C` | The next colours |
| `P` | Pause, and on again |
| `Esc` | [The folder's list](#the-list), the music goes on. `Esc` there: the menu |

### The equalizer and the filters

![The equalizer's sliders over the tune's spectrum](../../images/manual/music-equalizer.png)

Seven bands from 62 Hz to 4 kHz over the tune's own spectrum. **Left and right pick a band, up and down raise or lower it,** by up to 12 dB; fire or `Esc`
goes back.

**They work on every kind of tune, and in [NES, Master System and Game Boy games](Console-Games.md#the-settings-menu):** one setting for all. Not on videos, nor
2600, 7800 and 5200 games.

### The screen saver

It comes 10 seconds after the last key: the picture alone, on the whole screen, the border always black.

- **Fire** goes on to the next picture. **Any other key or stick,** `Esc` too, brings the controls back and does nothing else.
- **After ten more minutes** the picture rolls slowly upwards, so that nothing burns in. **Phosphor saver** sets the time, 5 to 60 minutes, or switches it off. Deep space, the flying
  toasters and the spectrum move by themselves and don't roll.

**Kept with the power off:** the phosphor saver, the equalizer, the filters and the loop, in `SETTINGS.SAV` in the drive's first folder. It is written when you leave
for the menu; switched off at the Atari or with the cart's button before that, a change is lost.

## The list

![The folder's list, the music going on](../../images/manual/music-list.png)

`Esc` in the player shows the folder, as the menu does, **and the music goes on**; what plays is at the bottom.

| Key | What it does |
|---|---|
| the stick, the cursor keys | As in the menu |
| RETURN, fire | A tune plays at once, in the player. A text (`.TXT`) opens over the music; `Esc` or `B` closes it. Anything else ends the music and starts as from the menu |
| `B` | Up a folder |
| `P` | Pause, and on again |
| `Esc` | Ends the music: the menu |

After a minute without a key one of the pictures comes as a screen saver. The next key or stick only takes it away.

RESET and the cart's button do what they do in a [console's game](Console-Games.md#keys-in-every-game). Remember doesn't keep a tune.

## Playlists

**On the Atari:** `>` on a tune in the menu adds it to `PLAYLIST.M3U` in the drive's first folder, `<` takes the last one off again; `#3` beside
the name says how many it has now. RETURN on `PLAYLIST.M3U` plays them in that order, then from the first again. For more than one,
rename the file on a PC; the next `>` begins a new one.

**From a PC:** any `.M3U` or `.M3U8`, a text file with a tune's name on each line. A name counts from the playlist's folder, or, with `\` or `/`
(or a drive's letter) in front, from the drive's first folder. Lines that begin with `#` are notes. A tune that isn't there or can't be played is passed over.

`Esc` in the player shows the playlist's folder. A tune started from there leaves the playlist.

## The pictures

Eighteen, in order: an **equalizer**, **flowing colour**, **flying toasters**, a **scope** for each voice, **diamonds** after
the Atari Video Music of 1977, one to find out for yourself, **warp**, **fireworks**, a **lava lamp**, **deep space** (slow,
and mostly empty: wait for it), a **cracktro** with the tune's own words, the **snow** of a dead TV channel, a
**dance floor**, **fine scopes**, a **spectrum**, **mountains**, a **heat map** and **nothing** at all, the screen saver that saves the most.

**The dance floor:** the Claude Code mascot, an orange asterisk and a cartoon of Dario Amodei dance to the tune's beat: twelve real
people's dances, from the twist and the Charleston to ballet, a polka and the moonwalk, each on a stage of its own. The next comes after
32 beats; `C` brings it at once.

**Fine scopes:** the voices again, in 160 dots a line where the others have 80, in one colour that slowly goes round.

**The spectrum, the mountains and the heat map** show the tune's tones as they go by, the low ones on the left:

- **Spectrum:** from above, in 160 dots, the newest line on top. The louder, the brighter; every line takes the next of the colours, the rainbow's at first.
- **Mountains:** from the front, in 160 dots, the newest ridge nearest, lit from the left. The louder, the higher.
- **Heat map:** from a corner. The louder, the higher and the hotter: blue, violet, red, orange, yellow. It keeps the heat colours until you press `C`.

![The eighteen pictures, the sixth left to you](../../images/manual/music.png)

Eight sets of colours: Atari, rainbow, fire, ice, C64, glow, grey and heat. They
change by themselves after 64 beats; `C` changes them at once.

## The files

| From | Files |
|---|---|
| Atari 400 to XE | `.SAP`, and the trackers' own files: `.CMC`, `.CM3`, `.CMR`, `.CMS`, `.DMC`, `.DLT`, `.FC`, `.MPT`, `.MPD`, `.MD1`, `.MD2`, `.RMT`, `.TMC`, `.TM8`, `.TM2` |
| Commodore 64 | `.SID`, `.PSID`, `.RSID` |
| Amiga | `.MOD` (4 to 16 channels), `.NST`, `.MED`, `.MMD`, `.MMD0` to `.MMD3`, `.AHX`, `.THX`, `.HVL` |
| Atari ST | `.VGZ`, `.VGM`, `.YM` (`.SNDH`: [made into `.VGZ` on a PC first](#atari-st-tunes-sndh)) |
| Spectrum, Amstrad CPC | `.PT3`, `.AY`, `.VTX` |
| PC | `.S3M`, `.XM`, `.IT` |
| NES | `.NSF`, `.NSFE` |
| Game Boy | `.GBS` |
| Super Nintendo | `.SPC` |
| Mega Drive, Master System | `.VGM`, `.VGZ` |
| Any | `.MP3` |

- `.MED` files are played from those of MED 2.10 on.
- An Amiga's tunes are played as an Amiga plays them, each sample held until the next, a PC's with a line drawn between
  two samples; both are mixed at twice the Atari's rate, then filtered down to it.
- An Amiga's names work too: `mod.name`, `med.name`, `ahx.name`, `thx.name`, `hvl.name`.
- A file may have up to 2 MB, an `.MP3` up to 8 MB. Over 2 MB an `.MP3` needs a drive with clusters of 2K or more:
  the drive as the cart makes it has them, one formatted on a PC may not (`Music: over 2 MB`).
- **Not played:** packed Amiga modules (PowerPacker and the like: unpack them
  on a PC first), and of the `.MED` files those of MED 2 and 3 (`Not a module`)
  and songs whose samples are files of their own (`The module is broken`). In an `.S3M` the AdLib instruments are silent.
  `.NSF` files for a cartridge with a sound chip of its own, and C64 tunes in
  BASIC. Of a tune for two or three SIDs only the first is heard. A `.PT3` for
  three chips, `.YM` files with samples (Digimix, YM Tracker), and a
  `.VGM` or `.VGZ` for two chips of a kind.
  MP2, and MP3 in the rare "free format". A Mega Drive's `.VGZ` with sampled
  drums or voices: unpack it on a PC first (it is a gzip file) and name it `.VGM`.
- An `.MD1` or `.MD2` takes its samples from the `.D15` or `.D8` of the same
  name beside it; without that file it plays without them.
- A file the cart can't play is passed over when it is the next in the folder or the playlist;
  picked in the menu, it says why ([Messages](Troubleshooting.md#messages)).

Whose work the players are, with links: [Credits](Credits.md#the-music-player).

A tune with no known length plays for 3 minutes; 3 seconds of silence end one
too.

## Atari ST tunes (SNDH)

An `.SNDH` file is a program for the ST's 68000, which the cart doesn't have.
`tools/sndh2vgz` runs it once on a Windows PC and writes down what reaches the
ST's sound chip: drop `.sndh` files, or a folder of them, on `sndh2vgz.exe`,
and copy the `.vgz` files that come beside them, one for each subtune, to the
cart. How to make the program, and more: `tools/sndh2vgz/README.md`.

## The sound

As in the videos: 60 loudness levels at 15,700 a second (NTSC) or 15,557
(PAL), made from POKEY's four volume registers. Quiet tunes are made louder by
themselves. Stereo is mixed into one.
