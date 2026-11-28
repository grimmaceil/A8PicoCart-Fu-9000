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
   in the middle by the Pico, e.g. `Alice in Wonderland - Di~1.atr`
   (head + `~` + tail, the tail keeping at least the extension and the
   characters before it that fit; 31 characters in all). The 6502's list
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
   mentions `+/-=Drive`.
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
  name is fetched from the file system when asked for (f_stat on the entry's
  path and 8.3 name gives the long name), not stored.

## Approaches considered

- A finer 8x8 font (40 columns): rejected by the user in favour of scrolling.
- 64/80 columns in a bitmap mode (or rendered by the Pico): RAM, redraw time
  and NTSC colour fringes; rejected.
- Storing whole names in `DIR_ENTRY`: doubles the entry size; fetching on
  demand is cheap. Chosen: fetch on demand.

## Left to the builder

- Command numbers for "whole name of entry n", "add drive", "remove last
  drive", and how the list/drive numbers reach the menu (e.g. GET_DIR_ENTRY
  returns the drive number in a spare byte).
- The exact shortening rule's edge cases (names with no extension, very long
  extensions), the scroll timing in frames (NTSC/PAL), and how the menu
  restores the line.
- Tests: host tests for the shortening rule and the drive list (SDK-free C),
  the bus simulation's menu tests, Altirra menu runs (the model's menu mode
  answers commands: it needs the new ones).
