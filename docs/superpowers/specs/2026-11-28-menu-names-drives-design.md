# Menu: whole file names, and drives D1:-D4:

Date: 2026-11-28. From the user's requests in the session that built step 2.

## Intent

- The menu cuts long file names, often losing the extension (the firmware
  keeps only the first 31 characters: `Alice in Wonderland - Disk 1.atr`
  arrives as `...Disk 1.at`). The user wants every line to keep its
  extension and the highlighted name to scroll to show the whole name. They
  chose this over a finer font or more columns.
- Disk images for drives D2:-D4: (and the disk swap key, later) need a way to
  pick them in the menu. The user's UI: `+` adds the highlighted ATR as the
  next drive, `-` removes the last; "Dn:" shows next to the ATR file itself.
  No drive-number/density convention: the Pico senses each image's density.

## Goals

1. **Every line keeps its extension.** Names over 31 characters are shortened
   in the middle by the Pico, e.g. `Alice in Wonderland - D~k 1.atr`
   (head + `~` + tail, the tail keeping the extension and the 3 characters
   before it; 31 characters in all: see "As built"). The 6502's list
   code still prints 31 characters from $D502.
2. **The highlighted line scrolls the whole name** when it's longer than 31
   characters: about a second still, then about 8 characters a second, a
   pause at the end, then back to the start; again while it stays
   highlighted. A new menu command returns the whole long name of entry n
   (up to the window's room, $D502-$D5DB: 217 characters, cut beyond that).
   Moving the highlight redraws the old line in its short form.
3. **Drives:** `+` on a highlighted ATR (or XFD) adds it as the next drive
   (D1:, D2:, D3:, D4:; ignored when four are set or it's already in the
   list, or on folders and other files); `-` removes the last drive. Lines
   of files in the list show `D1:`-`D4:` in the left margin (columns 0-2,
   where folders show `DIR`). RETURN on an ATR: if the list is empty, boots
   that ATR as D1: (as now); else boots the list, D1: first (whatever is
   highlighted). The list lives in the Pico (survives directory changes and
   searches; cleared at power-on); entries are full paths.
4. **Keys:** `-` no longer moves up (it removes a drive). Up/down stay on the
   arrow keys (CTRL), `=` (down) and the joystick. The help line on row 23
   mentions `+/-=Drive`. **Changed 2026-11-28 (the user, after testing): the
   drive keys are `>` and `<`, and `-` moves up again; see "As built".**
5. **Mounting:** MOUNT_ATR_400 mounts every drive of the list (D1: first)
   into `mountedATRs[0..3]` with `num_drives`; ATR mode (`atr400_run`) still
   serves D1: only until the trap passes D2:-D4: on (a separate change: the
   window's next version and the firmware's device dispatch).

## Non-goals

- No font change, no 80 columns.
- No change to the bus loops (`emulate_boot_rom` etc. stay instruction-
  identical to upstream: `tests/xl_identity.sh`).
- The SIO trap window and ATR-mode dispatch (D2:-D4:, printer, swap key) are
  not part of this change.

## Constraints

- The menu runs on 16K machines: no big RAM buffers on the Atari. The whole
  name stays in the cart's $D5xx window (Pico RAM); the 6502 keeps only a
  scroll offset, a timer and the name's length (zero page or the menu's own
  variables).
- The ROM is 8K; about 3.8K is free before the work-area table at $BD00.
- Menu commands go through the existing handshake (`wait_for_cart`,
  sequence numbers, re-sends); a re-sent command must not be run twice
  (that logic exists).
- `DIR_ENTRY` stays 256 bytes (255 entries in 64K of `cart_ram`); the whole
  name is fetched from the file system when asked for, not stored. (Not with
  f_stat, as first planned: FatFs's f_stat on an 8.3 path gives the 8.3 name
  back. The entry's folder is read until the entry with that 8.3 name.)

## Approaches considered

- A finer 8x8 font (40 columns): rejected by the user in favour of scrolling.
- 64/80 columns in a bitmap mode (or rendered by the Pico): RAM, redraw time
  and NTSC colour fringes; rejected.
- Storing whole names in `DIR_ENTRY`: doubles the entry size; fetching on
  demand is cheap. Chosen: fetch on demand.

## As built (2026-11-28, branch `menu-names`)

What was left to the builder, as decided:

**Commands** (through the usual handshake; the entry number n in $D500):

| Command | Answer |
|---|---|
| $02 GET_DIR_ENTRY n (changed) | $D501 = 1 for a folder; $D502: the name as listed, up to 31 characters and a NUL; **$D522: what goes left of the name**, up to 3 characters and a NUL: `DIR`, `D1:`-`D4:` for a file in the drive list, or nothing. The menu prints it in inverse in columns 0-2 (it no longer has a `DIR` text of its own). |
| $06 GET_LONG_NAME n | $D501 = the whole name's length; if that's over 31, the name from $D502 with a NUL after it (cut at 217 characters: $D502-$D5DA). The file system is only read if the listed name is exactly 31 characters (it may be a shortened one). 0 if it can't be read. |
| $07 ADD_DRIVE n | Entry n is the next drive if it's an ATR or XFD, not in the list yet, and the list has fewer than 4. $D501 = 1 if the list changed, $D502 = the number of drives. |
| $08 REMOVE_DRIVE | The last drive goes. $D501, $D502 as for $07. |
| $24 MOUNT_ATR_400 (changed) | After OPEN_ITEM on a disk image, as before. Mounts the drive list into `mountedATRs[0..3]` (D1: = index 0) and sets `num_drives`; with an empty list, the opened image as D1:. If a drive of the list can't be mounted none is, and the message names it (`D2: Can't open ATR file`). |

A re-sent $07 or $08 isn't run twice (the handshake's sequence number).

**The short name** (`menu_short_name`, `menu_names.c`): head + `~` + tail,
31 characters. The tail is the extension (the last dot, if it isn't the
name's first character and 1-4 characters follow it) and the 3 characters
before it, which is where "Disk 1", "(Side B)" and the like differ; the head
is the first 31 - 1 - tail characters (23 for a 3-letter extension). A name
with no such extension (folders, mostly) keeps its last 7 characters. The
directory is sorted by the listed names, as before.

**The drive list** (`drive_list_t`, `menu_names.c`) holds full paths, as the
firmware makes them (8.3 names), compared without case. Folders and files
other than ATR/XFD are refused by name.

**Scrolling** (`scroll_tick`, once a frame from the menu's main loop; 3 bytes
of zero page: `scroll_timer`, `scroll_pos`, `scroll_len`; the name itself
stays in the window): 56 frames after the highlight came to rest the menu
sends $06. If the name is longer than the line it then moves one character
every 7 frames (NTSC 8.6, PAL 7.1 characters a second; the rest is 0.93s
and 1.1s: one pair of constants for both), rests 56 frames with the name's
end on the line, then the line is drawn again in its short form
(GET_DIR_ENTRY) and it all starts over. The line isn't touched until the
first step, so a still name always shows its extension. When the highlight
moves, the old line is drawn again in its short form first if it was
scrolled. Every other command uses the window too, so each ends in
`draw_cursor` or `scroll_restore`, which start the wait again.

**Keys** (as changed on main, 2026-11-28; the branch had `+` and `-`): `>`,
or INSERT (SHIFT and `>`), adds the highlighted ATR/XFD as the next drive;
`<`, or CLEAR (SHIFT and `<`), removes the last. They list the page again
if the drive list changed (for the `Dn:` left of the names), else nothing
shows. `-` is cursor up again (with `=` for down, as upstream), and `+`
does nothing. Help line: `Ret=Sel </>=Drive B=Back X=Boot Esc=Find`.
A tap of OPTION switches BASIC on or off for the disk image chosen next
(command $09, "BASIC" at the top centre; docs/atr-400-800.md), and X=Boot
keeps the cart for the printer and BASIC (ATR mode with no drives).

**Cost:** 155 bytes of ROM, 3 bytes of zero page ($8D-$8F).

**Tests:** `tests/test_menu_names.c` (the short name rule, the whole name's
cut, the drive list; in `run_tests.sh`); the bus simulation's `drivetest`
(the real firmware and FatFs on a flash image with a long-named ATR: the
commands above, and `num_drives` and `mountedATRs` after mounting two
drives, one, and an empty list); Altirra's "menu names drives" run (the
real menu code: the name scrolls to its end and goes back, INSERT shows
`D1:`, CLEAR takes it away, `>` puts it back, RETURN boots the test disk;
the model answers $06-$08 and gives the margin at $D522).

**Not done on the branch** (see Non-goals): there, ATR mode served
`mountedATRs[0]` only.

**Merged into main** (2026-11-28, with the ATR trap window v2, `3b0bdaa`):
the drive list is what ATR mode serves. MOUNT_ATR_400 mounts the list
(`mount_drives`) into `mountedATRs[0..num_drives-1]`, and `atr400_run` makes
one disk per mounted image (each reads and writes its own `MountedATR`) and
patches the trap's number of drives (`pdrv`) to `num_drives`: D1: is the
list's first file, and so on. `DRIVE_LIST_MAX` must equal `ATR_MAX_DRIVES`
(a `_Static_assert` in `atari_cart.c`). In Altirra the model's menu
directory is its images (one or two), its ATR mode has the list's drives in
the list's order, and the "menu two drives" run checks it: `>` on the second
file (the test disk), `>` on the first (a data disk), RETURN on the first
(and on the way: `+` does nothing, `-` moves up, `<` removes a drive);
the test disk must boot as D1: and find the data disk in D2:, with `pdrv` 2.
