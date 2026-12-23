# Game Boy Games

**In the source (v0.3.23), not released, and not on a real Atari yet:**
this page says what the simulations show. The cart's Pico runs a Game Boy
and the Atari shows its picture and plays its sound; everything else in
this manual works as before.

## Games

- **Files:** `.GB`, and `.GBC` files that also run on a plain Game Boy (they
  play in grey), up to 2 MB, copied to the drive like any other. RETURN or
  fire plays one.
- **Mappers:** none, MBC1, MBC2, MBC3 (its clock runs while the game does)
  and MBC5, with up to 32K of RAM in the cartridge. Any other gets a
  message and nothing starts.
- **The picture:** all 160 pixels across, four greys on a line, a new
  picture every field. The normal view fills 216 lines: each two Game Boy
  lines are three on the Atari, the made-up one a mix of its neighbours, in
  greys of its own with a little dither. `Z` shows the 144 lines as they
  are, in the middle of a black screen. **The sound:** POKEY, one level a
  line.
- **Not there:** saves (a game's battery RAM is lost at `ESC`), Game Boy
  Color, the link cable, changes a game makes inside a line. One Game Boy
  frame an Atari field: right on NTSC, a sixth slow on PAL.

## Controls

One player, port 1.

| Game Boy | Atari |
|---|---|
| d-pad | the stick |
| A | the trigger |
| B | SHIFT; a Joy2B+'s button 2 |
| Select | SELECT |
| Start | OPTION |

| Key | What it does |
|---|---|
| `Z` | The other view, and back; each game starts in the normal one |
| `-` `=` | Darker, brighter: five steps; each game starts at the middle one |
| `P` | Pause; `P` again goes on, and shows what `Z`, `-` or `=` did in between |
| `ESC` | Ends the game: the menu again (the cart's button does too) |

## Messages

| Message | What it means |
|---|---|
| `GB: file too short`, `GB: bad header checksum`, `GB: size not as its header says` | Not a Game Boy cartridge's file, or a damaged one |
| `GB: for Game Boy Color only` | The game doesn't run on a plain Game Boy |
| `GB: cartridge not supported` | A mapper that isn't in the list above |
| `GB: over 2 MB`, `GB: over 32K of cartridge RAM` | Too big for the cart |
