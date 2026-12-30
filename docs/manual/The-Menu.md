# The Menu

![The menu inside a folder, with three disks in the drive list](../../images/manual/menu-games.png)

## The screen

| Rows | What's there |
|---|---|
| 0-4 | The banner, with the firmware's version (`V0.4.2`) at its top left |
| 5-21 | The files: 17 to a page, folders first, then by name ([the type list](#the-type-list): its header on row 5, the types from row 6) |
| 22 | The help line: `Ret=Run < >=Drive B=Back X=Boot Esc=Find` (`[Search results]` at its right after a search, `X=Boot Esc=Back` in [the type list](#the-type-list)) |
| 23 | The switch line: `Option=BASIC P=PRINTER R=REMEMBER K=48K` |

- **Left of each name**, in inverse: `DIR` for a folder, `D1:` to `D4:` for
  the disks in the drive list's first four places, ` 5:` to ` 0:` for its
  places 5 to 10 (disks D1: changes to later). Other files have nothing.
- **Long names** (over 36 characters) are shortened with a `~` before the
  extension; the highlighted one scrolls after about a second.
- **The switch line:** each word is in inverse while its switch is on:
  BASIC (`OPTION`), PRINTER (`p`), REMEMBER (`r`), and `48K` (`k`; the `K=48K` part shows only on a
  400/800 with 32K: [The Atari 400 and 800](Atari-400-and-800.md)).

  ![All four switches on, on an 800 with 32K: BASIC, PRINTER, REMEMBER and 48K in inverse](../../images/manual/menu-options.png)

- **Which files are listed:** folders and `.CAR`, `.ROM`, `.BIN`, `.XEX`,
  `.ATR`, `.XFD`, `.ATX`, `.CAS`, `.TXT` and `.A8V` files, [music files](Music.md#the-files), and the
  consoles' `.A78`, `.A52`, `.A26`, `.NES`, `.GB`, `.GBC` and `.SMS`, in any letter
  case. Not `.COM` files, `.SAV` or `.LOG` files, not hidden or system files. Up to 255 entries
  a folder.

## Keys in the file list

**Letter keys work unshifted only**: `b` goes up a folder, SHIFT+B does
nothing. CAPS doesn't matter.

| Key | What it does |
|---|---|
| RETURN | Start the highlighted file, or open the folder ([what each file does](#what-return-does)) |
| cursor up, `-` | Up one (at a page's top: the previous page) |
| cursor down, `=` | Down one (past a page's bottom: the next page) |
| `*`, cursor right | A page on (on the last page: the last file) |
| `+`, cursor left | A page back (on the first page: the first file) |
| `b` | Up one folder (from search results or the type list: back to the folder) |
| `Esc` | Search ([below](#search)); in the type list: back to the folder |
| `x` | X=Boot: start the Atari with no cartridge image ([Disks and Tapes](Disks-and-Tapes.md#xboot-no-cartridge)) |
| `>` (or INSERT) | Add the highlighted disk image to the drive list; a tune to [the playlist](Music.md#playlists) |
| `<` (or CLEAR) | Take the last disk off the drive list; on a tune, the playlist's last |
| OPTION (a tap) | BASIC on/off |
| `p` | The printer on/off |
| `r` | Remember on/off |
| `k` | 48K on/off (a 32K 400/800 only) |
| `?` | The diagnostics, not shown on the help line: once, twice, a third time hides them ([below](#diagnostics)) |

The cursor keys work with or without CTRL. START and SELECT do nothing in the
menu, and OPTION held down while the menu starts isn't a tap.

## The joystick

A joystick in **port 1 or port 2** works the same (on a 400/800, ports 3
and 4 aren't read).

| Stick | What it does |
|---|---|
| up / down | Up or down one; held, it repeats |
| right / left | A page on / back |
| left on a list's first entry, first page | In a folder, a search's results or the type list: as `b` (back) |
| fire | As RETURN (on the press) |
| A trak-ball (CX22, CX80), switched to trak-ball | The stick, a line at a time; it is known from its first roll up or left (not tried yet) |

Back in the menu, the highlight is on the file opened last, and out of a folder on that folder. (Not in the release, v0.4.2.)

## The screen saver

After two minutes without a key or the stick, one of the [music's pictures](Music.md#the-pictures) comes by chance, without a sound. Any key, the
stick or fire only ends it: the menu starts again, the highlight where it was. Not over a search's results or the type list. (Not in the release.)

## What RETURN does

| File | What happens |
|---|---|
| folder | Opens it |
| `.CAR` `.ROM` `.BIN` | Starts the cartridge as its CAR header says, whatever the file's name. A console game's header counts too (a CAR header of an Atari 5200 type, a 7800's, NES, Game Boy or Master System game's): it plays. Without a header [the type list](#the-type-list) first: the types of its size that run on this Atari, and `Atari 2600`; 4 MB, a size of one type, starts at once ([Cartridges](Cartridges.md#car-rom-and-bin-files)) |
| `.XEX` | Loads and runs the program, BASIC off (up to 4 MB) |
| `.ATR` `.XFD` `.ATX` | Boots the disk as D1:. **If the drive list isn't empty, it boots the drive list instead**, whichever disk image is highlighted |
| `.CAS` | Loads the tape's boot program, BASIC off |
| `.TXT` | Opens the text reader ([Printer, Text and Videos](Printer-Text-and-Videos.md#the-text-reader)) |
| `.A8V` | Plays the video ([Printer, Text and Videos](Printer-Text-and-Videos.md#videos)) |
| `.SAP` `.SID` `.MOD` `.MP3` and the other music files | Plays the tune, then the file's other tunes and the folder's next; `Esc` there shows this list with the music going on ([Music](Music.md#the-list)) |
| `.M3U` `.M3U8` | Plays the tunes of [the playlist](Music.md#playlists) |
| `.A78` `.A52` `.A26` `.NES` `.GB` `.GBC` `.SMS` | Plays the Atari 7800, Atari 5200, Atari 2600, NES, Game Boy or Master System game ([Games of Other Consoles](Console-Games.md)) |

## Search

![The search box](../../images/manual/menu-search.png)

`Esc` opens the search box. Type up to 14 characters (BACK S deletes one)
and press RETURN; `Esc`, or RETURN with nothing typed, cancels. The search
finds every listed file in **this folder and all its folders** whose name
(extension included) contains the text anywhere, in any letter case: up to
255, those whose name starts with the text first. Folders aren't found.

![Search results](../../images/manual/menu-search-results.png)

The results are a list like any other (the help line shows
`[Search results]`): RETURN starts a file, `>` adds a disk to the drive
list, `b` goes back to the folder. `Esc` again searches the folder, not the
results.

## The type list

![A 16K file without a header: its types, the likeliest first and highlighted](../../images/manual/menu-type-list.png)

RETURN or fire on a cartridge file without a CAR header shows the
types of its size that run on this Atari in the file
list's place: the header `Select ROM/BIN type` in inverse on row 5, then a
line for each type from row 6, its name and its CAR number (`MegaCart 64K
(28)`), the cart's guess first and highlighted ([how it guesses](Cartridges.md#car-rom-and-bin-files)),
then the most common types first. Types that run alike are one
choice: their lines follow each other and one
highlight covers them all (one of a 64K's is three lines: `XEGS 64K
(13)`, `Switchable XEGS 64K (34)`, `XEGS 64K banks 8-15 (67)`).
Every size's list: [Cartridges](Cartridges.md#the-sizes-and-their-lists).

| Key | What it does |
|---|---|
| RETURN, fire | Start the file as the highlighted choice (as its fullest type) |
| cursor up/down, `-`, `=`, the stick | Move a choice at a time |
| the page keys | The first or the last choice |
| `Esc`, `b`, the stick left on the first row | Back to the folder, read again, the highlight on its first entry (after a search: the folder searched from, not the results) |
| `>` | Nothing |

The switches (OPTION, `p`, `r`, `k`), `x`, `<` and `?` work as in a
folder. With Remember on, the file is remembered with the type picked:
after a power-on it starts as that type, with no list.

### Atari 2600 games in the list

![A 4K file that is no Atari computer's cartridge: Atari 2600 leads the list](../../images/manual/menu-type-list-2600.png)

For a file of a size that 2600 cartridges have (2K to 512K) one
line is `Atari 2600`: the first when the file has no Atari computer's start block (most 2600
games), else the last. RETURN or fire
on that line plays the game; the cart finds out by itself which 2600 cartridge it is.
An `.A26` file, and a file of a
size that only the 2600 has, plays at once: [Games of Other Consoles](Console-Games.md#atari-2600-cartridges).
Remember doesn't keep a console's game: what it had stays.

## Messages

![RETURN on `Dig Dug (bad header).rom`: the file has a CAR header that doesn't fit it](../../images/manual/menu-error.png)

- **An error** shows in a box: `Error:`, the message, and `Press a key`.
  **Press a key on the keyboard, or fire**; the menu then
  shows the folder again from its top. What the messages mean:
  [Troubleshooting](Troubleshooting.md#messages).
- **`No valid files to display`**: the folder has no files the menu lists.
  `b`, `Esc` and `x` still work.
- **`Starting <name>`** (row 5, picture below) after a power-on with Remember on: the cart
  starts what was started last. No key stops it; to skip it once, hold fire
  on joystick 1 while switching on and then press any key but `R` at the
  prompt below.

![Remember starting a cartridge after power-on](../../images/manual/menu-remember.png)

## The flash reset prompt

![The flash reset prompt](../../images/manual/menu-flash-reset.png)

**Holding fire on joystick 1 while the menu starts** (at power-on, or at any
menu start) shows `Reset flash memory?` and `Press R to reset`.

- **`R` (unshifted)** erases the cart's drive: every file goes, the drive is
  made new with `WELCOME.TXT`, `/BASIC-ROM` and `/PRINTER`, Remember is
  forgotten, BASIC goes off and the printer on. It can take a while; the box
  stays until it's done.
- **Any other key** (`Y`, SHIFT+R, RETURN ...) cancels, and the cart skips
  Remember's start this once.
- If fire is still held after you cancel, the menu takes it as a press and
  opens the first file: let go of fire first.

## Diagnostics

![The diagnostics after ?](../../images/manual/menu-diagnostics.png)

`?` (SHIFT+`/`) shows two lines over the list's top rows; a second `?`
changes the second line; a third hides them. They are for finding faults,
and they show the menu's start, not what happens later.

- **Row 5, the cart's line.** After a power-on or the cart's button, the bus
  measurement: `R` (a 400/800) or `X` (an XL/XE), pin S's low time (average,
  lowest-highest) and its period in the Pico's 4 ns cycles, `e` the first
  steady low time, `t` the milliseconds until the menu was served. After
  RESET in the menu, the commands instead: low time, `s` the sample point,
  `n` the commands since power-on, `r` the re-sent ones, `d` those of them
  that had already run, and the last command.
- **Row 6 after one `?`: the bus scan's map.** One character per sample
  point the menu tried: `#` clean, `+` almost always right, `-` sometimes
  right, `.` wrong or too few answers, `*` the one chosen (on a 400/800; on an XL/XE the map
  is a measurement only). `kept after a video` after a video, a console's game or a tune on a 400/800.
- **Row 6 after `?` twice: the RAM line** (a 400/800's memory and the 48K
  switch: [The Atari 400 and 800](Atari-400-and-800.md#the-ram-line)). On an
  XL/XE: `RAM: XL/XE, no bank 3 RAM`.

## The cart's reset button

The button on the cart (on the Pico's RUN pin) restarts the Pico; until you
let go the Atari runs without its cartridge. Press it short, with no key
and no fire button held, and let go.

- **XL/XE:** then press RESET, once: the menu comes after about two
  seconds.
- **400/800:** the menu often comes back by itself; if it hasn't after two
  seconds, press RESET, once. If RESET does nothing, the 6502 has stopped,
  and its RESET key is only a request to the 6502: switch the Atari off
  and on.
- A game of another console, a tune and a video bring the menu by
  themselves on both (not a 5200 or 7800 game on a 400/800 with less than 48K: below); `ESC` ends them cleaner.

RESET pressed before the button is let go finds no cartridge (Memo Pad,
BASIC or the self test): press it again.

The button also **forgets Remember** (at once, whatever happens next),
switches BASIC off, empties the drive list and goes back to the root
folder. The printer switch is kept. On a 400/800 with less than 48K a
cartridge game or a 5200 or 7800 game usually locks up at the button until the
Atari is switched off and on: [The Atari 400 and 800](Atari-400-and-800.md#the-carts-button).
