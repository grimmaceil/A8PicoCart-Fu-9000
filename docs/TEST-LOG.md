# A8PicoCart Fu 9000: real-hardware test log

Every build that was made to go on real hardware, **newest first**, with what the user saw;
superseded builds included. "The 800" is the user's 800 (late revision, OS rev. B NTSC; 48K, or 32K for
the bank 3 work), "the 800XL" the user's 800XL; results are the 800's unless the row says otherwise.
Each feature's current state: [400-800-PORT.md](400-800-PORT.md#status), "Status".

This page has **v0.3.36 on**. v0.3.35 down to v0.3.23, the NES version's own v0.0.x (2026-12-19 to 2026-12-23),
the cart's v0.3.21 and before, and what each branch build was to try, as they were written:
[history/TEST-LOG-to-2026-12-25.md](history/TEST-LOG-to-2026-12-25.md).

- **Build** is the commit, the UF2's md5 (its first eight hex digits; a
  build of the same commit on another day differs by one byte, the build
  date) and what it adds to the build it came from. "Branch `x`" means not
  merged into `main` when it was tried.
- **Superseded** marks a build that is not to be flashed any more, and
  names the one that replaced it.
- "Suites" are those of [DEVELOPMENT.md](DEVELOPMENT.md#the-gates-before-a-build-goes-on-the-cart)
  ("runs, 0 unexpected": the bus simulation, `sim`, and the simulated sessions, `video`; "cases, 0 failures": Altirra);
  [../tests/README.md](../tests/README.md) says what each checks.

## v0.7: the release, v0.6.2 but for the number

The user, 2026-12-31, of v0.6.2: "looks good, push"; asked whether it should be published: "Yes no doc updates for screen scavers but update nes". So the manual's Music.md stays, and the NES pages have what was played and what the whole set showed.
Firmware commit `5e1bd87`, md5 `615220c20473480fea466378d9f86452`, `firmware/a8_pico_cart-v0.7-615220c2.uf2`; 31 bytes other than v0.6.2's. **On cart 3** since 2026-12-31 10:13 (the user: "flash the cart now"), 443 files, the same after it; v0.6.1 before. Not reported yet. Published the same day, and a second time for its documents alone: the firmware file is the same.
- **Suites, on this UF2:** the bus simulation 534 runs, 0 unexpected; the players' 155 runs, 0 unexpected; Altirra 0 failures in 6 parts; `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` rc 0; Klax in eight ways, Zelda, Battletoads, Contra and Punch-Out as whole sessions, picture and sound the PC core's byte for byte, 0 underruns (Contra and Punch-Out at their first picture that isn't blank, 120 and 208: v0.6 had only their sound compared). The ELF's gates pass: the timed loops, no flash from RAM code, the stack.

## v0.6.2: the spectrum in fine dots, mountains, an isometric heat map; the phosphor saver's minutes

**On cart 2** since 2026-12-31 00:08 (the user: "then flash attached cart", "flash"), 360 files, the same after it; v0.5.2 before. Commit `62aff7c`, md5 `a49335ab65b13e65bb263fae9265beb4`. **The user, 2026-12-31: "looks good, push".**
- **The user on v0.6.1:** "the water fall is underwhelming and it has nothing to do with water, the 3d should be isometric and like heat map colors where loudness is hot. Both should scroll twice as fast. 2d version in hires where bright is
  louder and cycle the rainbow or other palletes"; then "your 3d waterfall is cool but should use more of the screens and at the very least more contrast .. the old look that is", "hires could do mountains well". So three pictures:
- **Spectrum** (`spec`): mode E's 160 dots, a line's own colour, bright on the odd lines and dim on the even, with black, white and a dither: 25 steps of light. 4 lines in 3 fields (v0.6.1: 2).
- **Mountains** (`land`): the old view from the front in the same 160 dots and 192 lines, black, grey, the line's colour and white. The front ridge is as wide as the screen, the last one three quarters of it (v0.6.1: 30%).
- **Heat map** (`iso`): isometric, 40 notes by 16 ridges, straight between them; the height has the colour. It stands still, so it rolls. Both landscapes use one store of 16 ridges of 40 heights, a ridge every 3 fields: front to back in 0.8 s (v0.6.1: 1.5).
- **The phosphor saver:** off, 5, 10, 15, 20, 30, 45 or 60 minutes (the user's list), in the byte that was its switch: 0 is still ten minutes, 1 off.
- **Time** on the simulated Pico at worst: 1.4, 3.9 and 2.9 ms a field. The mountains took 5.2 before their inner loop had a table.
- **Suites:** the music's 37 sessions on this UF2, 0 unexpected, all three pictures among them; the players' 155 and `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` on `4605795`, the same but for the mountains' loop: 0 unexpected, rc 0; `test_vis` again on this one, all 19 parts. The cartridges' engine is v0.6.1's line for line; stack and RAM checks pass.

## v0.6.1: two waterfall pictures, the toasters without bars

**On cart 3** since 2026-12-30 23:41 (the user: "is cart flashed? flash"), 443 files, the same after it. Commit `96579c7`, md5 `43b0dbbf5dd3dbc4fb38ec0b14c50d01`. **The user:** the flat one "underwhelming", the 3D one "cool"; both made anew in v0.6.2.
- **A waterfall, flat and in 3D,** the user's idea ("2d and 3d with heat colors for the loudness"): the spectrum in 80 columns, 60 Hz to 6.5 kHz, a step every three fields. The flat one keeps no past of its own: each of the
  player's three buffers has it. The 3D one holds 30 ridges of 40 heights, which fills the pictures' 2,064 bytes. Heat is the eighth set of colours.
- **An afterglow** of 2 of 16 levels a step: without it a tune with fast cuts scrolled by as 6.5 flashes a second (`test_vis`, `flash_limit`: 3 at most); 1.0 with it.
- **The flying toasters** have all lines, no bars, and don't roll (the user's wish). Their round is 286 lines, from 262: floating bread and metal share a line in none of 189,280 places looked at.
- **Time** on the simulated Pico: 1.2 ms a field flat, 3.0 in 3D (the dance floor: 3.2 at most).
- **Suites:** the players' 155 runs, 0 unexpected, both new pictures among them; `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` rc 0; the cartridges' engine v0.6's line for line, so no bus simulation nor Altirra; stack and RAM checks pass.

## v0.6: the release, v0.5.2 under its name

**On cart 3** from 2026-12-30 23:21 to 23:41 (the user: "flash"), 443 files, the same after it. The user, 2026-12-30, asked whether to build v0.6, test it whole and publish it: "yes". Commit `078ef9d`, md5 `5b4be37186667f653e5e02d2a7090e57`: 31 bytes other than v0.5.2, the version and the build's id.
- **Suites, on this UF2:** the bus simulation 534 runs, 0 unexpected; the players' 155 runs, 0 unexpected; Altirra 0 failures in 6 parts; `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` rc 0; Klax in eight ways, Zelda and Battletoads as whole sessions, picture and sound the PC core's (Contra and Punch-Out the sound only: blank at the frame looked at), 0 underruns. The ELF's gates: every timed loop as in v0.5.2, `ram_only` PASS, the stacks have room.

## v0.5.2: Klax's samples and voices together

**On cart 3** since 2026-12-30 22:27 with Klax (442 files, the same after it), **on cart 2** since 22:37 (360 files, the same); released as v0.6. **The user, 2026-12-30: "zelda kept my name and klax sounds better"** (Zelda on cart 2, v0.5.1: the first NES save on an Atari); **"Punch out sounds better than before"**, a game that plays its samples through `$4011`. Settled. Commit `0b07f4c`, md5 `d214ba860bb18a0e403864a108b3e55b`. The user on v0.5.1: "klax is bit banging all the audio, can you clean that up can you manage both synth and bitbang if done together on nes? all the rest sound fine".
- **The cause:** before every hit Klax writes 0 to `$4011`, the sample channel's level, from 122: 80 of the player's levels at once, which has 60. The sound stood at the stop and the voices beside it were gone.
- **The mend:** a `$4011` write that stands alone (none in the 2,000 cycles before it) moves the samples' zero and makes no step; a stream of them is a sample played by hand (Punch-Out, Battletoads) and is heard as before. Klax in play: what is cut off 1.8 levels rms to 0.5, of a signal of 6.
- **Beside v0.5.1's core:** 826 games of the NAS, 1,200 frames: every picture the same, 675 the same sound to the byte, none quieter by 5%; cut off less in 30 (Jackal, Teenage Mutant Ninja Turtles, Gun Nac, Batman). Contra's drums changed a little and are worth an ear. The time a frame as before.
- **Suites:** the ELF's gates, the unit tests; Klax in eight ways and Zelda, Battletoads as whole sessions on this UF2, picture and sound the PC core's byte for byte, 0 underruns (Contra and Punch-Out the sound only: blank at the frame looked at). The bus and Altirra not again: the engine is v0.5.1's. On the bench: the players' 155 runs, 0 unexpected; `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` rc 0.

## v0.5.1: a NES core of our own

**On cart 3** since 2026-12-30 21:12 (442 files, the same after it). **The user, 2026-12-30: "everything you had me test works"**: Super Mario Bros / Duck Hunt, Arkanoid by paddle, Millipede and Marble Madness by trak-ball. Settled. **On cart 2** since 21:37 (379 files, the same after it) with six more NES games, "to be sure": Legend of Zelda (its save), Battletoads, Mega Man 2, Klax, Alien Syndrome, Batman - Return of the Joker. On the simulated Pico 6.3 to 7.0 ms a frame in the mean, the slowest 11.1; no word yet. Commit `de08c17`, md5 `96774722f4508f7a1f95f2a18fd767e5`. The user, 2026-12-30: "start the new nes build". InfoNES is out; the NES runs on this fork's own core, MIT, written from NESdev's pages
([the design](superpowers/specs/2026-12-30-nes-core-design.md)). Nothing else changed but the version: the 5200's and 7800's code the same to the byte, all 36 timed bus loops as in v0.5.
- **On cart 2 (v0.5.1):** "all the rest sound fine", and Zelda keeps its save. A line lower than in v0.5: Super Mario Bros 3, Fire Hawk. Other than in v0.5: Klax without its wrong line, Alien Syndrome with its walls and scores, Kickle Cubicle starts. Stadium Events, a damaged dump, is black (World Class Track Meet is the same game).
- **Measured** on a simulated Pico, the twelve games of the cart, 1,500 frames each: 6.2 to 7.3 ms a frame in the mean (v0.5: about 9), the slowest frame 12.6, none late with 10% on top. The firmware is 33K smaller; the NES's code in RAM 28,232 bytes (11.6K, the rest ran from the flash).
- **Beside v0.5's core on the PC:** 857 NES files, 4,000 frames each on the same pads: 826 run, 31 are refused by both; two fail that ran in v0.5, Stadium Events and the Pro Action Replay (a cheat device that wants its own hardware).
- **Suites:** the players' 155 runs, 0 unexpected; `run_tests`, `run_gb`, `run_vcs`, `run_zex`, `run_sms` rc 0; thirteen whole sessions of real NES games on this UF2 (Pac-Man, Galaga, Contra, Duck Hunt, Tetris, Super Mario Bros 3), picture and sound the PC core's byte for byte, 0 underruns, but Contra's picture, blank at the frame looked at.
  The bus simulation (534 runs, 0 unexpected) and Altirra (0 failures in 6 parts) on `650c6c1`, the same but for one starting value in `nes.c`: there the odd frames were drawn, a frame later than in v0.5, found by those sessions.

## v0.5: the release, v0.4.2.34 under its name

**Released 2026-12-30; on cart 3 since that evening** (442 files the same after it). Commit `51045da`, md5 `a48add877553a87a9bcb74dfb9ffa427`; the user, 2026-12-30: "Make it v0.5". The one line that differs from v0.4.2.34 is the version's; it is in the menu's banner whole again (a test build's last digits didn't fit).
Its suites, all of them on this UF2: `run_tests` rc 0; the bus simulation 534 runs, 0 unexpected; videos, music and console games 155 runs, 0 unexpected; Altirra, 0 failures in its 6 parts.

## v0.4.2.34: paddles on the Master System and the 7800; deep space whole, in pixel art

**On carts 2 and 3** since 2026-12-30 (371 and 426 files, the same after it; then the two paddle tests on both, Master System paddle games, six and five, and on cart 3 trak-ball games, "(trak-ball)" in their names). Commit `cac4f11`, md5 `d9a1f433c363e370717d13ee9f3e2b90`.
- **Master System:** Sega's paddle from the Atari's, in seven games (Woody Pop, Galactic Protector for two, Megumi Rescue, BMX Trial, OutRun, OutRun 3-D, Super Racing: this one wants them in port 1, or `S`). The user on v0.4.2.33: "ok this works. What about sms?" A game starts four fields later, as the paddle is read first.
- **7800:** `INPT0-3` read paddles. No game for them is at hand ("I need a paddle game for 7800"), so [our own](../tests/pads/): `\7800\0 PADDLE TEST.A78` shows each paddle's place, lowest and highest, a star for its button, and a bat with a ball; `SELECT` starts the counts again. To see: end to end about 1 to 380, and it plays.
  **The user, 2026-12-30: "Paddles check out every thing works as it should."** And of the trak-ball on the NES and Master System: "Yes as regular setting marble madness works."
- **2600, nothing changed:** "2600 is only using 30% of the range", "Hold 2600 fix until I have a result". The result comes from `\2600\0 PADDLE TEST.A26`, a bar for each paddle: over the whole turn from empty to the picture's height = the reading is right and the games use a part of it; short of that = our number is wrong.
  **The user, 2026-12-30: "Pad seems fine in 2600 folder".** So the reading stays as it is.
- "Is there test games for an unmolested cx22 and paddles for every console?" Games only, no code: a trak-ball set to joystick is a stick. New on cart 3: Millipede and Marble Madness (NES; no Centipede or Missile Command there), Arcade Smash Hits (Centipede, Missile Command, Breakout) and Marble Madness (Master System),
  Centipede and Missile Command (Game Boy, and the Atari's own in `\GAMES`); the 2600, 5200 and 7800 had theirs. The console ones ran in the PC's builds of the cores; the Atari's two weren't tried. No paddle game for the Game Boy, and for the 7800 only the test.
  **The user, 2026-12-30, with the CX22: the 2600's Centipede "was great", Missile Command "slow", "as long as it isn't anything you are doing it should pass".** It passes: the game moves its cross one pixel a frame the stick is held and misses no frame of it (the PC's build: 24 of 24, 12 of 12, 6 of 6); Centipede gathers speed to about 2.5. 4.8 ms a frame on the simulated Pico, none late.
- **The user on the Master System's paddles: "only one issue with the sms was outrun, do I need two buttons, none made the car go".** The other games: settled. OutRun looks for a paddle once, at its start; both knobs at an end then (228 or under 8) are no paddle to the Atari, and the game stays with the stick, its gas button 2 (SHIFT). Found, the button held is the gas. **The user: "outrun works if I center the controller first and press fire. It all works!"** Settled; a line in the manual, no code.
- The NES's and the 5200's paddles are "calibrated well/fine already", and "I'm not experiencing jitter": settled, no averaging.
- **Deep space:** "asteroids and nebula are appearing in and out of rectangle windows": boxes too small for what they hold, two left before the picture's edge. Now whole, square pixels in five shades, nebulas that fade out. And no roll there ("the phosphor save rolling! that one doesn't need it"): what left at the top came in again below.

**Suites:** `run_tests` rc 0, all seven games among them (on `5b5ad75`: the roll is the one change since; its test is `test_vis`, passed). The simulated Atari's players: 155 runs, 1 unexpected (the first build): the test's first presses came before the game looks, now four fields later; corrected. That one and the 37 that draw the player's pictures again on this build: 38 runs, 0 unexpected.
The bus simulation and Altirra not again: the menu's program and the bus loops are v0.4.2.25's but for the version.

## v0.4.2.33: the dancer has shoulders; Atari paddles in the NES's Arkanoid

**On carts 2 and 3** since 2026-12-30 (369 and 406 files, the same after it; `Arkanoid (U).nes` put on cart 2; on cart 3 nineteen more 2600 games for paddles, "(paddle)" in their names, and the 5200's Gorf). Commit `f0207d8`, md5 `e63b250158d15dcd896ed665d8110364`. The user, 2026-12-30: "arms sometimes detach at the shoulders in the music screen saver. The arms are in the right place. A couple shoulder nubs." The shirt goes from shoulder to shoulder, under both arms.
"Use tennis paddles. two players per port if applicable" (v0.4.2.32, `f415b01`, never flashed): Arkanoid is known by its CRC, the paddles by their pots, in either port: the first is player 1's, the second player 2's, each with its button.
Arkanoid and Arkanoid II of Japan too (II's two players at once). Out of the NES's and Master System's menu, keys and code: trak-ball, driving controller and their speeds ("this is not asked for").
**The user, 2026-12-30: "this works", "dario is good too".** Settled.
**Suites:** the simulated Atari's players 155 runs, 0 unexpected; `run_tests` rc 0. (v0.4.2.32's first player suite had 2 of 155 unexpected: the simulator still expected the menu's port lines; corrected, both passed.) The bus simulation and Altirra not again: the menu's program and the bus loops are v0.4.2.25's but for the version.

## v0.4.2.31: P pauses, M is the menu

**On carts 2 and 3** since 2026-12-30 (369 and 406 files, the same after it). Commit `4cc31ba`, md5 `0340560d7376cf9f3a81f60933a80374`. The user, 2026-12-30: "Pause should pause and leave the game up with 'p' use 'm' for your menu", and "Show the whole osd at once don't scroll it in the middle"
(that was v0.4.2.30, never flashed). In every console `P` stops the game with its picture up, silent; `M` opens the menu, from the game or a pause; either key goes on. Every line of the menu shows, nine scan lines each for ten, the equalizer's bands too while it is off: 20 lines on the NES
and Master System, 16 on the Game Boy, 8 on the 2600, 7 on the 7800, 3 on the 5200. To see on a TV: the first and the last line, both in the picture; and the picture in a pause: as steady as in the game.
**Suites:** the simulated Atari's players 155 runs, 0 unexpected, `P` and `M` on each; `run_tests` rc 0 (on `41deefa`: one planted fault's expected message corrected, the build the same). The bus simulation and Altirra not again: the menu's program and the engine are v0.4.2.25's, byte for byte but the version.

## v0.4.2.29: Save prefs; no trak-ball code

**On cart 3** since 2026-12-30 (406 files the same after it). Commit `f6ca27c`, md5 `fc25a7c158fbb34de61da43536c3d5e3`: v0.4.2.25 and two changes. The pause's menu has **Save prefs** (answers Done, Failed) for Save now; and it takes the joystick whatever the port is set to (the user: "as soon as it is selected you lose control"): a condition less.
**v0.4.2.27** (`45d3b12`, on cart 2 since 2026-12-29) and **.28** (`400d25e`, never flashed) had code for a trak-ball in the menus, the player and the games: **out again**. The user, 2026-12-30: "NO NO TRACKBALL CODE, TRACKBALL SUCKS IN THE MENU"; "it works
fine on the 7800 2600 5200 and a8 already. It's like a joystick and doesn't need any special care. The paddles work already too. I just haven't tested the encoder style driving paddle successfully, mine might be bad."
**Suites:** the simulated Atari's players 152 runs, 0 unexpected; `run_tests` rc 0. The bus simulation and Altirra not again: the menu's program and the engine are v0.4.2.25's, byte for byte but the version.

## v0.4.2.26: the dance floor's pictures two fields each (a trial, not merged)

**Not flashed.** Branch `dance-pairs`, commit `0c7030b`, md5 `e2852ef6426a44861a4337876a2f9bc3`. The user: "I think I see tearing in the dance screen saver." No picture is ever shown half drawn; what moves has a comb's edges, a field's
luminance lines beside the next one's. Each pose for two fields: cleaner within the pair, 30 poses a second for 60. Which is better, only the TV says; first the user's word: a comb, or one line across?

## v0.4.2.25: a memory card, Save now, the pause's menu on the 7800 and 5200

**On cart 3 since 2026-12-29** (404 files the same after). Commit `ee883d5`, md5 `0c287f08d369822bd62a7e6df9f9c7ce`. The user: "we do want to support memory cards, add osd controls for it". A SaveKey on port 2 for 2600 and 7800 games (`/SAVEKEY.SAV`, one card for all), Out and In in the menu;
**Save now** for every save; `P` has its menu in every console. All that core 1 runs in a session is in RAM: `ram_only` holds it (a jump table of the XL/XE's loop wasn't, in every build before).
**Suites:** `run_tests`, all of it, for v0.4.2.22 to .25; the simulated Atari's players 152 runs, 0 unexpected, Save now in both loops and the card's file among them; the menu's field in Altirra, an XL and an 800, 262 lines each time. The firmware with a simulated 800 and XL and a made-up 7800 game that writes a byte to the card: `P`, Save now, "Done", on again, the byte in `/SAVEKEY.SAV`; 81 flash calls, no flash read by core 1 meanwhile.
To try: `P` in a 7800 and a 5200 game (Picture, Ports, Go on, End the game); a 2600 or 7800 game that knows the SaveKey: a high score, `ESC`, power off, still there; Save now in a Game Boy or NES game, power off, still there.

## v0.4.2.24: the equalizer and the filters in console games

**In v0.4.2.25, on cart 3.** Commit `b686538`, md5 `3972a1e3cae7706efd05adcfd6647254`. The user: "Sound would also be part of consoles, it could then save state for all the settings". NES, Master System, Game Boy: the player's equalizer, high
pass and low pass, in the pause's menu, one set of settings for all. No filter on: the sound as before, to the bit. All nine: 0.78 ms a frame. To try: `P`, Equalizer, its bands, High pass, Go on; kept after power off.
**Suites:** the simulated Atari's players 149 runs, 0 unexpected, controls that must fail among them; `run_tests`, for v0.4.2.22 to .25 together, with v0.4.2.25 (here it stopped at `test_power_cut`, which didn't link: the test's fault).

## v0.4.2.23: a menu in a console game's pause

**In v0.4.2.25, on cart 3.** Commit `347d9b2`, md5 `357ef19d134df8c102e86373984cb060`. The user: "add osd controls for it, use text only mode across the middle of the screen". `P` in a NES, Master System, Game Boy or 2600 game
([design](superpowers/specs/2026-12-29-console-menu-design.md)); all settings in `/SETTINGS.SAV` (`/PLAYER.SAV` is gone). To try: `P`, stick, fire, Go on, End the game; the settings after power off.

## v0.4.2.22: trackers at twice the rate

**In v0.4.2.25, on cart 3.** Commit `891fbcf`, md5 `61e9c8a0f1d6616348deb81b9d777154`. The user: "Can the pico oversample to gain fidelity?" Voices at twice the field's rate, then a half-band filter: false tones 50 dB down, 18 before.
MOD, MED, AHX and Hively hold a sample until the next, as an Amiga: brighter. The heaviest tune 2.3 ms of a field's 8.6. To try: March of Wonders and other Amiga tunes.

## v0.4.2.21: the phosphor saver's switch

**Not flashed yet.** Commit `ecc91ed`, md5 `cf48acfe448c9398a258ceb9370fe385`. The user: "An option to turn off the roll ... and save state for it". The player's panel has "Phosphor saver"; off, the picture never rolls, in the
menu's saver too; `/PLAYER.SAV` keeps it. To try: off, `Esc`, power off, still off. Suites: `run_tests` with the player's logic (1,143 + 122 + 220 runs), the simulated Atari's players 115 runs, 0
unexpected. Altirra and the other simulated runs as v0.4.2.20's: the 6502 side changed in its version text alone.

## v0.4.2.20: videos on the shared player

**Not flashed yet.** Commit `5962e21`, md5 `a18d312a9bda26f4621cfe5cd5bf9b6f`. The user: "should have a shared HAL for audio video on the atari and inputs". A video is a session of the player music uses; its own 6502 player
(`vplayer.asm`) and loop are gone, the firmware is 180 bytes smaller. New: `P` pauses a video. To try: `SAMPLE.A8V` and `SAMPLE GREY.A8V`, for a while each: picture, sound, `P`, a key, RESET, the cart's button.
The clips on the simulated Atari: 46 runs, 0 unexpected, 22 of them controls that must fail. The player on the MiSTer core's logic: NTSC and PAL pass, the picture lines' margins as the old player's. Suites: 534 simulated runs, 114 of the players', Altirra, `run_tests`: 0 unexpected.

## v0.4.2.19: the cartoon's hips

**On cart 2 since 2026-12-29 14:52** (v0.4.2.15 before), 369 files before and after, none different. Commit `731ace6`, md5 `f2060bf6e273e2e21df2aff71aa1b799`; v0.4.2.17 and .18 are in it. The user on v0.4.2.16: his "legs get wider than his blue torso and looks like a big butt"; "it does accent the butt moves so be careful"; "maybe raise the
shirt". The legs start a third of the way out to the hip joints, the trousers are as wide as the shirt, and its hem is over the hips, whose moves show. `test_vis`: `hips`, failing before. The picture tests, the engine's
identity, stack and RAM checks pass.

## v0.4.2.18: the Russian dances' feet on the floor

**Never flashed: v0.4.2.19 has it.** Commit `d3e3ac2`, md5 `2b1f4b8a6abb22c43540c507e1252acb`; v0.4.2.17 is in it. The user on v0.4.2.16: "in the crossed arms dance with Russian scenery none of the characters' feet ever touch the
ground/shadow." In both squat dances (snow, tent) the captured ankles stay a sixth of the dancer's height up. The lower foot is on the floor now, or in the deepest squat the seat; the boots are red in the snow, where
white ones can't be seen. `test_vis`: `feet`, failing before. 3.1 ms a field at most. The picture tests, the engine's identity, stack and RAM checks pass.

## v0.4.2.17: the static is static alone

**Never flashed: v0.4.2.19 has it.** Commit `7572477`, md5 `72564682a05fe8847eb9fe1d9043954f`. The user on v0.4.2.16: "we need to simplify the tv static, just static, no rolling thing." The band that rolled through it is out;
`test_vis` wants every 8 lines of every field equally dense. The picture tests, the engine's identity, stack and RAM checks pass; nothing else changed.

## v0.4.2.16: the crack intro and the dancers

**On cart 3 since 2026-12-29 14:28** (v0.4.2.12 before), 404 files before and after, none different. Commit `3d7d5e4`, md5 `faa26f480f15c3a3ade9e2e56181549a`. The user on v0.4.2.15's pictures: the small scroller
"runs backwards", the large one's arch "is supposed to be motion", the cartoon's head up by half its height, the asterisk up 25% "or more", "or arms down". "Think that's all that's wrong on all of it."

- **The large text:** its arch went along with it at almost its own speed, so no letter changed its height. The arch stands now; each letter, whole, climbs and falls over it. The small one goes left too.
- **The dancers:** the head sits on the neck in all twelve dances; the star is up a good quarter of its height, clear of its arms, its legs run into it.
- `test_vis`: `crack` and `head`, both failing on v0.4.2.15's pictures. 3.2 ms a field at most on the simulated Pico. The engine's identity, stack and RAM checks pass; the other suites are v0.4.2.15's, only pictures changed.

## v0.4.2.15: the menu's screen saver, playlists

**On cart 2 since 2026-12-29 13:53**, 283 files before and after, none different. Commit `3d396a9`, md5 `9c46cbdfe707e55b59f5d8a210e79422`. v0.4.2.14 and two more of the user's wishes of 2026-12-29: "Incorporate screen saver into menu, just randomly pick one, non audio if nothing is playing and exit on
first input without acting on it"; "A big request would be playlists."

- **The menu's screen saver:** the OS's own idle count (ATRACT, 28 steps: 119 s on NTSC, 143 on PAL) starts a music session without a tune, one of nine pictures that need no sound. Its end is a session's:
  the menu starts again. Nothing is written, no line in `/CART.LOG`.
- **The bar** comes back to the file opened last and, out of a folder, to that folder: the cart says where (`$D504` of READ_CUR_DIR).
- **Playlists:** `>` and `<` on a tune write `/PLAYLIST.M3U`; `.M3U` and `.M3U8` from a PC play (`test_music`: paths of every kind, both ways round, what is missing or refused passed over).
- **Whole sessions** on the firmware: the saver on NTSC and PAL, 0 underruns, every line as the PC's harness has it; after it the bar, and a playlist written and taken away in the simulated flash.
- **Suites** (2026-12-29): the unit suites and the 40 NES sessions, all passed; `video` 113 runs, 0 unexpected; `sim` 534 runs, 2 unexpected (`searchtest`: the bench had an old drive image without `\ARCADE`; with the
  right one both pass); `altirra` 14 failures, all of the type list: the suite's model of the cart didn't send the bar's place (`$D504`) with that list, as the firmware does. The model mended, the 14 and their
  two controls pass. The firmware needed nothing.

## v0.4.2.14: the list with the music going on, the dance floor

**Never flashed: v0.4.2.15 has it.** Commit `d066a61`, md5 `f7cf0f48a06459ccfbae65cfd06d5d63`. v0.4.2.13 and three more of the user's wishes of 2026-12-29: "continue to play music and exit back to the menu with music still playing until any other file is
selected, besides txt"; the mascot, the asterisk and Dario on "disco dance floor lights , country dance floor , spinning in a field", from "real rotoscoped dancers"; "a one color cycling but hi-res" scope.

- **The list** ([design](superpowers/specs/2026-12-29-screen-layer-design.md)): drawn by the Pico, the menu's order and keys, in slices of 64 entries a field, so that no field of music is late.
- **The dance floor:** twelve dances of 13 points as sums of 6 to 14 sines, 9,984 bytes in all, on average within 2% of the dancer's height of the recording. 2.9 ms a field, 3.1 at most.
- **The fine scopes** are ANTIC's mode E, the first lines of another mode in the player: the Pico changes the display list's byte for each line, the 6502 writes one colour register more in the blank lines. 1.7 ms.
- **Suites** (2026-12-29): the unit suites and the 40 NES sessions, all passed; `sim` 534 runs, 0 unexpected; `video` 111 runs, 0 unexpected; `altirra` 212 cases, 0 failures.

## v0.4.2.13: the music player's controls

**Never flashed: v0.4.2.15 has it.** Commit `60eef0c`, md5 `2afd4eeda5956176fe2c9a997313451e`. v0.4.2.12 and what the user asked for on 2026-12-29 ("build new controls. Like an eq", "advance and rewind", high and low pass, "add screen saver mode", "slowly roll the screen",
"make it more colorful", a loop, the file's name): [the design](superpowers/specs/2026-12-29-music-controls-design.md), [the keys](manual/Music.md#the-controls).

- **The sound with everything off** is v0.4.2.12's, level for level (`test_music`). The filters are at most 0.8 dB off their curves.
- **Seeking:** what a tune sounds like after a skip against the same tune played through, every kind: loudness within 1.5 dB, all notes right; MOD, AHX and MP3 to the sample.
- **Pictures:** 13, at 128 and 192 lines, in every set of colours, NTSC and PAL: no more than 3 flashes a second in any (2.0 the most, the scopes).
- **Time** (a simulated Pico; of a field's 16.7 ms a tune's core has 8.6 at most): a picture 0.8 to 2.6 ms, deep space 3.2 while something large is near, all nine filters 1.0, the panel 0.4.
- **Whole sessions** on the firmware with the new keys: every line as the PC's harness has it, 0 underruns.
- **Suites** (2026-12-29): the unit suites and the 40 NES sessions, all passed; `sim` 534 runs, 0 unexpected; `video` 109 runs, 0 unexpected but one, whose fault was the bench's (it had renamed the game, and
  looked for the save under the old name); `altirra` 212 cases, 0 failures. Two tests were mended on the way, the firmware not: commits `c71d97c`, `15f232c`.

## v0.4.2.12: MED 4 tunes

**A test build, on cart 3 since 2026-12-29 08:47** (the user: "flash"), 404 files the same after it. Commit `21299f4`, md5 `4ede4ccced9392afef6b355baf065254`: v0.4.2.11 and a music player that plays MED 4 (the user, of `march of wonders.med` and `Synth-a-sysmic.med`, which said `Not a module`: "yes add the older format", 2026-12-29).

- **How:** libxmp's loader for it, the patterns read row by row from flash as every tune's (`trk/loaders/row_med4.h`). MED 2 and 3 are still refused, and a MED 4 whose samples are files of their own.
- **Beside libxmp** (its 93 MED files, tick by tick): 32 the same, 3 but for places within a sample, 3 differ. Both copies of Synth-a-sysmic by 2.25 samples after 87 ticks in a loop: rounding. March of Wonders by 66 samples a pass of one loop: libxmp's fault (it copies a name of 32 bytes and an end into 32, over the loop start's low byte); with that mended it is the same as ours.
- **Command E** (a jump in a synth sound's list of waveforms; Synth-a-sysmic has 531) is played as MED's own player has it; libxmp leaves it out. A made-up tune checks it (`run_trk.sh`'s `med4`: failed before, passes now). In MMD0 to MMD3 files it is left out as before.
- **Damaged files:** the 93 cut short and changed 40 ways each under the sanitizers: 1,235 played, the others refused, no fault.
- **Time** (a simulated Pico, 900 fields): 0.55 and 0.73 ms a field on average, 0.98 and 1.14 the longest.
- **Whole sessions** of both tunes on the firmware, NTSC and PAL: every line as the PC's harness has it.
- **Static**, against v0.4.2.11: 35 `same`, 1 `literals`, no DIFF of 36. **The suites on the network's machines**: (2026-12-29) the unit tests pass, all of the music's among them, `sim` 534 runs and `video` 105, 0 unexpected, Altirra 0 failures in its 6 parts.
- **On the user's Atari** (2026-12-29): "ok. A little quiet for the med sound". Measured on the levels the cart sends, 78 of cart 3's tunes: MED is not quieter as a format. Plain level: both are among the loudest. By ear (A-weighted, a small speaker's cut under 200 Hz, a middle second): Synth-a-sysmic -18.0 dB, the median -17.7; March of Wonders -21.2, 75 % of its energy is under 200 Hz. The peaks already fill POKEY's 60 levels (`mus_level`). Tried on the PC, nothing built: a higher bass cut (39, 78 Hz) gives March 0.3 and 1.1 dB; more gain for quiet tunes alone doesn't reach these two; more gain for every tune with the peaks pressed gives them about 2 dB (gain 1.5) or 4 (gain 2). The user is asked what they are quiet against.

## v0.4.2.11: the Atari 7800's picture

**A test build, on cart 3 since 2026-12-29 08:00** (the user: "flash attached cart"), 404 files the same after it. Commit `83066f7`, md5 `63942e43ed09eadcc39ce782dbed5d38`: v0.4.2.10 with a better choice of colours in a 7800's line. The user on v0.4.2.10: "One on One looks bad and the grey didn't fix it like I had hoped", "Commando title screen after copyright screen".

- **320 pixels** (One-on-One, Tower Toppler): a small figure of whole cells is a player's and the floor's two colours stay as they are; no hue under thin ink (the dark boxes are gone); thick letters of two colours on black are shown in 160 pixels, with both.
- **160 pixels** (Commando's logo): a register is given away for what it gains against what its colour loses until there is time to give it back, no longer to the farthest next use alone.
- **59 games, 400 pictures each, against the 7800's:** colour error 0.708 to 0.505, wrong pixels 1.55 to 1.16 %. One-on-One 4.80 to 3.48, in grey 1.88 to 0.37. Slightly worse: Crossbow (0.11 to 0.19), Xevious (0.00 to 0.02). What is left in One-on-One: the scoreboard's red digits are grey, a few single red lines on the floor; in Commando's logo some streaks.
- **Time** (a simulated Pico, fields 590-593): 12.2 ms a picture on average (11.0), 11 games over a field instead of 5: the heaviest, Impossible Mission and One-on-One, 30 ms (23): a picture every second field, as before.
- **Checks:** four new lines in `test_a78` (each failed on the old planner), 2.4 million random lines under the sanitizers, one fault found by them and mended; fields of One-on-One and Commando in Altirra: every pixel its window shows as the model's.
- **Static**, against v0.4.2.10: 35 `same`, 1 `literals`, no DIFF of 36; the rest as before. What runs once at a game's start is in flash now (`.at_start`): the 7800's overlay has 40 bytes left. **The suites on the network's machines**: (2026-12-29) the unit tests pass, `sim` 534 runs and `video` 105, 0 unexpected, Altirra 0 failures in its 6 parts.
- **On the user's Atari** (2026-12-29): "it's better Tower Toppler is better in color". **A battery save works both ways:** "Apparently Mario 3 save worked because I'm past the first stage": by `/CART.LOG` it was Super Mario Land 2 (Game Boy), 13,999 fields on the 800XL, its `.SAV` of v0.4.2.8 read, and written again at `ESC`: settled. Not reported: Commando's title; Xevious and Impossible Mission: is the movement as smooth as before?

## v0.4.2.10: the Atari 7800's sound without gaps

**A test build, on cart 3 since 2026-12-28 23:55** (the user: "flash v0.4.2.10"), 402 files the same after it. Commit `34eabdd`, md5 `b8748338c0f510f348c55442e14e3535`: v0.4.2.9 with the 7800's sound going on in every line of a field (three of 262 stood still, a false tone as loud as the true one).

- **Held tones** on the model of POKEY: false tones 45 to 56 dB under the true one, buzzes 27 to 44 (before: up to 40 dB over it).
- **Robotron, the whole cart with the real firmware on a simulated 800:** started by START and by the fire button, the first wave comes in and plays. On the PC 14 games of 10,000 fields with random presses: none stops. The Pico's code after START, 240 fields: every byte as the PC's; a field of play in Altirra: every write and pixel as the model.
- **Static**, against v0.4.2.9: 35 `same`, 1 `literals`, no DIFF of 36; `critical_path`, `ram_only`, `stack_room` as before. **The suites on the network's machines**: the unit tests pass, `sim` 534 runs and `video` 105, 0 unexpected; Altirra's was not run (v0.4.2.11 took its place).
- **On the user's Atari:** "robotron works" (2026-12-29): settled. One-on-One "looks bad and the grey didn't fix it like I had hoped", Commando's title screen: v0.4.2.11.

## v0.4.2.9: `G` for grey, the Game Boy one step darker

**A test build, on cart 3 from 2026-12-28 23:28 to 23:55** (the user: "flash"), 402 files the same after it. **It started no game there** (`/CART.LOG` as before its flash). Commit `0359181`, md5 `2063a49d75ca81b0242b4e7272caed17`: v0.4.2.8 with what the user's report on that asked for, but for the sound. ("robotron didn't work", said after its flash, is v0.4.2.8's Robotron.)

- **`G`** in a 7800 game: the colours' brightness alone, as on a black and white TV, and back. **A Game Boy game starts one step under the brightest.**
- **The 7800's blank a line earlier, and 7 cycles of a line for the 6502 before MARIA takes the bus** (as MAME and ProSystem have both): on the PC Robotron plays (96 of 96 plays with random presses) and Xenophobe goes on after START; all 58 games do.
- **Static**, against v0.4.2.8: 35 `same`, 1 `literals`, no DIFF of 36; `critical_path`, `ram_only`, `stack_room` as before. The unit tests of the two sessions and the Game Boy's made-up games pass. **The suites on the network's machines were not run** (the user was waiting with the cart).

## v0.4.2.8: Atari 7800 games

**A test build, on cart 3 from 2026-12-28 21:57 to 23:28.** The user on it, the same evening: "gb brightness should default down one, looks good! **NES sounds good.** 7800 sound is rough. the color is good on most games but smears when it's too much. Hit g for grey would help for some games to allow them to be played. robotron doesn't work." So the NES's sound and the Game Boy's white are settled: no retest. Commit `d5aafad`, md5 `4dc66b7b6559e74dfc28b142aae10c34`: v0.4.2.7 (below, on no cart by itself) with [Atari 7800 games](superpowers/specs/2026-12-28-atari7800-design.md), a `.A78` played in place from the flash and shown as the 5200's games are.

- **Static**, against v0.4.2.7: 28 `same` and 8 `literals` of 36, no DIFF; `critical_path` as before (`emulate_a52` 37, `emulate_a52_ras` 77); `ram_only`, `stack_room` (7,712 bytes of 7,936), `check_private` pass.
- **The machine:** 58 games as on Pi7800, 3,000 frames each. **The pictures,** 600 of each game: 1.55 % of the pixels have another colour than on the 7800.
- **Altirra,** ten recorded fields: every write in the cycle meant, every pixel as the model has it.
- **Time,** on a simulated M0+: 11.3 ms a field in the mean, of 16.7; 5 to 9 of the 58 games are over it at a given moment, and leave pictures out (Fatal Run, Planet Smashers, Impossible Mission).
- **Mended on the way,** each with a test that failed first: a sprite moved inside a line showed its new shape at its old place too; a black background took a colour and kept it (Jinks, Xenophobe); Karateka's title lost four letters, a girder in Donkey Kong its colour.
- **The whole cart with the real firmware, in step with a simulated Atari** (debianai): on the 800 Ms. Pac-Man, Xevious, Commando, Desert Falcon, One-on-One and Fatal Run, on the 800XL Ms. Pac-Man, Xevious and One-on-One, each to its first 25 to 65 fields: 262 lines a field, what ANTIC and the 6502 read the PC's own fields. The two heavy games leave pictures out: with the same ones left out on the PC, every byte is the same (One-on-One 20 of 20 pictures, Fatal Run 22 of 22), and Xevious on the XL, 10 of 10, with the registers all written once more when the player is ready. An XL takes 1.2 s from RETURN to the first picture, as with a 5200 game.
- **`ESC`** in Ms. Pac-Man, the whole cart simulated on the 800: the menu starts again 0.6 s later, with the same commands as at power-on.
- **The suites,** on the network's machines (2026-12-28): the unit suites and the other consoles' sessions, 0 failures, 0 underruns; the bus simulation, 534 runs, 0 unexpected; the video simulation, 105 runs, 0 unexpected; Altirra, 0 failures in 6 parts.


## v0.4.2.7: battery saves, a softer Game Boy white, a short log

**A test build, on no cart by itself: v0.4.2.8 holds it.** Commit `247561a`, md5 `3f1277cc59dedccfdd968e97c6a691b4`. It holds v0.4.2.4 to v0.4.2.6, which went on no cart: one round of the gates for all four.

| Build | md5 | What is new |
|---|---|---|
| v0.4.2.4, `31f8761` | `78328052` | the Game Boy's `-` `=` tone the white down, black stays; its sound round the middle; key `H` out (the user's answers on v0.4.2.2) |
| v0.4.2.5, `65a3682` | `ea40e5f6` | [battery saves](superpowers/specs/2026-12-28-game-saves-design.md) for the NES, the Game Boy and the Master System |
| v0.4.2.6, `1b11efe` | `ca93c708` | [the short log](superpowers/specs/2026-12-28-short-log-design.md), `/CART.LOG` |
| v0.4.2.7, `247561a` | `3f1277cc` | a reviewer's five finds mended |

- **Static**, each build against the one before: 35 `same` and 1 `literals` (`emulate_video`) of 36, no DIFF; `critical_path` as before (`emulate_a52` 37, `emulate_a52_ras` 77); `ram_only`, `stack_room` (core 0's deepest path is still the flash reset's, 7,712 bytes of 7,936), `check_private` pass.
- **A save through a power cut** (`test_power_cut`): 562 places to cut on a used drive, 1,074 in a journal record, 272 in the repair: the drive whole at each, 24 other files untouched, the save's every sector the old or the new.
- **A reviewer on the whole diff** found five faults, each mended with a test that failed first: a game whose name has a character outside code page 437 could overwrite another game's save (its short name); a read-only `.SAV` said `Drive full`; the log counted a console's fields twice, gave a 5200 game the session's before, and mostly lost the menu's own fault. Clean: the flash writes' moments, the battery table, the brightness, the sound.
- **Unit suites and the consoles' sessions on v0.4.2.5 and v0.4.2.6** (debianai): all seven suites rc 0, 40 of 40 sessions as expected, 0 underruns, in both.
- **On v0.4.2.7** (2026-12-28), on the network's machines: the unit suites and the consoles' sessions, 0 failures (one test, `test_power_cut`, still read `save_close`'s old answer: mended, then the whole `run_tests.sh` again, rc 0); the bus simulation, 534 runs, 10 unexpected, all ten the simulator's own limit of 4,000 polls for `OPEN_ITEM`'s answer, which now comes after the log's line (a real Atari waits without one): mended in `bus_sim.mjs`, the ten pass and their six controls still fail as they should; the video simulation, 105 runs, 0 unexpected; Altirra, 0 failures in 6 parts.
- **On the user's Atari, in the builds after it:** the Game Boy's white "looks good!", saves work both ways. Not reported: how long the screen stays black at `ESC` after a save; the wait at RETURN on a file (the log's write, about 0.1 s, INFERRED).

## v0.4.2.3: the NES's halted triangle

**A test build, on cart 2 since 2026-12-28 16:00** (the user: "Flash attached"; its 283 files the same after it). Commit `121f9cb`, md5 `1c9600ddc51034cc5f78a12913105d08`. It is v0.4.2.2 with one change in the firmware (`de9645a`): at a note's end the NES's triangle holds the step it stopped at, as the chip does (NESdev, APU), where every build so far gave 0, a drop of 13.2 levels of 60 at the mean, now 0.27; at periods 0 and 1 it gives the wave's mean. 24 bytes more of flash. The video suite compares a NES game's sound since `2ce701d`.

| Build | md5 | What the user saw |
|---|---|---|
| v0.4.2.3, `121f9cb` | `1c9600dd` | on cart 2 since 2026-12-28; its sound judged on v0.4.2.8: "NES sounds good" |

- **The change was proven before, on a build that differs from this one in one byte of the UF2, the version's digit** (compared): no line of 1,556,018 off the chip's; Super Mario Bros 3 9.33 -> 9.31 ms a frame; five games' pictures byte for byte as before.
- **Static**, against v0.4.2.2's ELF: 35 `same` and 1 `literals` (`emulate_video`) of 36, no DIFF; `critical_path` as before (`emulate_a52` 37, `emulate_a52_ras` 77); `ram_only`, `stack_room`, `check_private` pass. The six generated headers match: no Altirra.
- **Unit suites** (debianai, the user's games deleted there after): every suite rc 0; the SKIP lines are v0.4.2.2's.
- **The NES on the UF2** (24 runs of the suite's new list: six NES programs, a video, a Master System, a Game Boy game, a tune): all as expected, 0 underruns, each NES run's sound the PC core's line for line (11,004 lines, 13,104 on PAL) but in the run that crashes core 1 on purpose; the seven controls fail as they must, the new `nessnd` among them.
- **Bench:** `sim` 534 runs, `video` 117 runs, 0 unexpected in both.


## v0.4.2.2: clearer sound, a sharper NES picture on a key

**A test build, 2026-12-28, on carts 2 and 3** (the user: "flash the cart", "flash the attached cart"; cart 2's 283 files and cart 3's 376 the same before and after). Commit `65affdf`, md5 `d4e0ece1c22b0b7209766c233149d6da`. It is v0.4.2.1 with [the design's six changes](superpowers/specs/2026-12-28-nes-sound-picture-design.md): POKEY's level table (ASAP's measured sums; 88 bytes), the NES voices' mean over a scan line with NESdev's pitch and the noise's two shortest periods, the narrow picture on `X` and the 156 Hz high-pass on `H` in NES and Master System games, USB serial `F` at the cartridges' clock. 468 bytes more than v0.4.2.1.

| Build | md5 | What the user saw |
|---|---|---|
| v0.4.2.2, `65affdf` | `d4e0ece1` | 2026-12-28, on a TV: **"nes sounds better"**; `H` "sounds no different on a tv"; `X`: "sharp is good for some games and smooth is better for scrolling"; the Game Boy's softer sound not noticed, "gb looks great on the tv compared to a gb!". On cart 3; on cart 2 until v0.4.2.3 |

- **Static**, against v0.4.2.1's ELF: 35 `same` and 1 `literals` (`emulate_video`) of 36, no DIFF; `critical_path` as before (`emulate_a52` 37, `emulate_a52_ras` 77); `ram_only`, `stack_room`, `check_private` pass. Nothing on the 6502 side changed (the six generated headers match), so Altirra was not run.
- **Unit suites** (debianai, five of the user's NES games and a Master System game, deleted there after): every suite rc 0; in them the new `test_mean` (1,277,250 comparisons: a sample within 0.62 of 255 of the chip's mean, the pitch within 0.002 cents), `test_nes` with the narrow packer (3,328 cases; byte for byte the study's model on 256,592 lines), `test_video`'s table check (1,221,870 cases), the five X/H controls that must fail. The SKIP lines are v0.4.2.1's.
- **Bench:** `sim` 534 runs, 0 unexpected (serial `F`'s line: `214.3 MHz / 2 (flash 107.14 MHz), delay 2 (the cartridges')`); `video` 117 runs, 0 unexpected. On top, on the UF2: 18 runs with real games (five NES games, a Master System game, a free Game Boy game): 13 pass, the 5 controls fail as they must, 0 underruns.
- **The NES on the simulated Pico, all changes together**, ms a frame at 250 MHz, mean (slowest), v0.4.2.1 -> today's view / with `X` / with `H`: Super Mario Bros 3 9.17 (15.28) -> 9.33 (15.50) / 8.82 / 9.33; Contra 9.17 -> 9.40 / 8.89 / 9.40; Tetris 8.76 -> 8.88 / 8.37 / 8.88. No field late in all twelve; 0 underruns in 1,500 frames of three games with five X/H scripts. With `X` the picture is the PC's narrow one byte for byte on five games.
- **Across the patches:** Contra on the UF2, 78,600 lines: the four AUDC values are the table's total of the PC core's level in every line (53 levels, 37 totals); the controls differ (v0.4.2.1's levels in 4,769 lines, no table in 78,546). Two free Game Boy games: 0 underruns.
- **A reviewer on the whole diff:** no fault in the five commits (200,000 frames of random writes to the sound registers: every sounding line within 0.57 of 255 of its exact mean). Found beside them, older than this build: **the halted triangle gives 0 where the chip holds its step** (a drop of 13 levels of 60 at a note's end at the mean): for v0.4.2.3. Known and left: with the table the Game Boy is about 9 dB softer than the NES and a volume-1 note can vanish; the video suite did not compare the NES's sound (for v0.4.2.3 too).
- **Only the machines can show:** whether the user's POKEYs follow the table's curve, the flicker of `X`, bass against room on `H`.

## v0.4.2.1: the review's nine mends, what can go

**A test build, 2026-12-28, on cart 2 for some hours that day** (the user: "flash the cart"), then v0.4.2.2. Everything below is counting and simulation, made before the flash. Commit `57a9c7f` (the commits after it change documents, tests' texts and one comment line of the firmware), md5 `ae045467a9908c7b771ced77290d6e74`. It is v0.4.2 with [the review's nine faults mended](superpowers/specs/2026-12-27-review-mends-design.md#1-the-mends) (176 bytes) and [what nothing reaches taken out](superpowers/specs/2026-12-27-review-mends-design.md#2-what-goes-what-stays): the firmware's removals 01 to 04 and 06 to 11 (7,480 bytes of flash, 40 of RAM; the image ends 7,304 bytes below v0.4.2's), K1 to K8 in the tools, the tests and the 6502 sources (the menu's ROM and every player image byte for byte: `mkrom.py --check`, `mkbanner.py --check`). The choices were the session's, on the user's word ("Use your best judgement all the work is laid out", 2026-12-27). Every raw output: `.superpowers/mend042/v0421/` (git-ignored).

| Build | md5 | What the user saw |
|---|---|---|
| v0.4.2.1, `57a9c7f` | `ae045467` | **"reset on computer works fine, game comes right back"** (RESET in a 5200 game; 2026-12-28). The cart's button brings the menu only with 48K, as every build: "will never work on a machine with less ram". **Superseded** by v0.4.2.2 |

- **Static:** `engine_identity` against v0.4.2's own ELF (md5 `1ae210ba`): 31 `same` and 5 `literals` of 36, no DIFF (`emulate_video`, `emulate_bank3`, `bc8_preflight`, `emulate_atr400_b3`, `bank3_selftest_loop`: a pool word moved). `critical_path`: `emulate_a52` 37 cycles and `emulate_a52_ras` 77, every loop's worst as before. `ram_only`, `stack_room`, `check_private` pass.
- **Unit suites** (debianai, with five of the user's NES games and one Master System game, deleted there after): every suite rc 0, `test_a52` with the mends' checks among them. **Ten SKIP lines, each read:** the folders of the user's Game Boy, 2600 and Master System games (3); the free Game Boy test ROMs and the free games (2); libvgm and the fm study (3); the GBS compare (1); `check_private`, which has no git there and passes here. `test_reset_sled` is a standing opt-in. The cores those would have run changed in message texts only (1.6).
- **Bench:** `sim` 534 runs, 0 unexpected; Altirra 6 parts on hal9000, 212 PASS, 0 failures; `video` 117 runs, 0 unexpected.
- **The scan of the 71 5200 games** (852 runs of 20,000 fields, debianai; 1.5's constant put back, offset `$1FFC` out of the hash): **655 runs byte for byte v0.4.2's, 197 changed. The plan expected 656 and 196, and the gate ended 1 on the one run.** 196 are named by v0.4.2's own counters (1.1: 179, 1.7: 6, 1.8: 11). The other is Joust, run `26.O.2.77777`, field 1,481: 1.1's mend loads the values another way (`LDA #` where v0.4.2 had `LDY #`) in a field where v0.4.2 was not wrong: the same values to the same registers in the same cycles; the window, the RAM and the game's 6502 the same in all 20,000 fields (`diag26/`). A write that went out as 0 (`hit_f`): 6,682 fields -> 0. A 0 at `$9FFC` at a hand-over: 1,060,930 -> 0. **1.2's mend puts a dot on the screen** (dark grey on black, one scan line): Castle Crisis in 101,945 of 240,000 fields, Zaxxon in 18, no third game.
- **The lockstep** (the real firmware on both cores beside the real OS; hal9000, 26 runs: the runbook's 23, game-ESC-game, the same with a RESET, the right slot with `X.CAR`), all as wanted:
  - RESET in a 5200 game on an 800 with 48K, on one with 16K and on an XL: the game goes on.
  - RESET 9.2 s into Congo Bongo: `$9FFC` reads `$01`, the game goes on (v0.4.2: a jam).
  - RESET in the old fill window: the game goes on (v0.4.2: MEMO PAD). The start's own fill (110 ms) stays open: MEMO PAD there, as the design says.
  - RESET, then the cart's button: the menu by itself, on the 800 and the XL. Game, ESC, game, RESET: the game goes on.
  - The right slot with `GAME.A52` and with `X.CAR`: refused (`Cart needs right slot empty`), D0-D7 driven in 0 reads with S4 low (v0.4.2: 263,538).
  - A plain run's fields are v0.4.2's to the cycle but for one `$D01C` write more in a field that sends every register (1.5).
- **The one open point, looked into: harmless, nothing reverted.** Before the game the bus is not v0.4.2's to the cycle: the menu polls the cart 633 to 635 times for 627 to 628, and the XL's scan line reads `X69/60-72` for `X69/53-72`. A bisect (36 lockstep runs: 12 builds on three machines, `lockstep-bisect/`) names three commits: the version's eight characters for six in the banner (`b7389f4`), printf without `%f %e %g` (`673d3bc`), no stdio on the UART (`f8759f1`). Each moves core 0 by microseconds or less against the bus; none changes what the start or the bus scan decides: every bus record through the OS's cartridge check is v0.4.2's, and the 800's scan echoes, map and sample point 52 are equal in all 12 builds. The lockstep's counts are one sample a build: on a machine that phase is new at every power-on, in v0.4.2 too.
- **Only the machines can show** ([the design, 6](superpowers/specs/2026-12-27-review-mends-design.md#6-only-the-machines-can-show-when-a-flash-is-allowed)): RESET a few seconds into Congo Bongo on the 800; RESET, then the cart's button; how much the dot shows; Mr. Do!'s Castle's music, Mountain King's colours. 1.3 is not to be tried.

## v0.4.2: Atari 5200 games, a start with 16K

**The release, 2026-12-27:** commit `55f266f`, md5 `b8a1849274ac7b50867f17c13af701df`, v0.4.1.5 but for its name (the maps: 2,588 of 2,589 input sections the same size, the other is the name). Gates: `stack_room` and `ram_only` rc 0; `engine_identity` against v0.4.1 rc 1: one DIFF, `emulate_atr400_ras` (three stack slots changed places, 272 lines and 61 cycles as before), and `literals` in `emulate_video` and `ram_probe_loop`; `critical_path`: `emulate_a52` 37 cycles to the byte, `emulate_a52_ras` 77. Six simulated power-ons pass.
Its suites: Altirra 212 cases on hal9000, 0 failures (on v0.4.1.5's tree: the same menu ROM and tests); simulator 534 runs, 0 unexpected; unit suite rc 0. **`video` was left out before the release** (gate 5: the consoles' games, the music and the clips share `session.c` with the 5200); run on the published UF2 2026-12-27 (13:41, after the release): v0.4.1's 117 runs, 0 unexpected: `.superpowers/fw042/video.txt`. **The review of v0.4.2, the same day: [nine faults](superpowers/specs/2026-12-27-review-findings.md), mended in test build v0.4.2.1 (above), not in v0.4.2.** On carts 2 and 3 since 2026-12-27; **the user, the same day: "v0.4.2 is good", "All 5200 games work"** (the 25 on cart 3, cart 2's twelve among them), on the 800 with 16K and the 800XL.

| Build | md5 | What the user saw |
|---|---|---|
| v0.4.1.1, `9194afa` | `b3eae546` | cart 2: Centipede, Kaboom! play, joystick, paddle, CX22; Galaxian "very playable", its bottom text flashes; Missile Command's cursor goes to the edge. Superseded |
| v0.4.1.2 | | on no cart |
| v0.4.1.3 | `431c07bc` | cart 2: "The 5200 games work", both faults solved. An 800 with 16K: the Memo Pad; the button, then RESET, brings the menu |
| v0.4.1.4 | `b0e0c76a` | on no cart |
| v0.4.1.5, `fd8f83b` | `c7511bbb` | cart 3: the 800 with 16K: "it works with only 16kb now" |

### The 5200 games

**Atari 5200 games, passthru** (the user, 2026-12-25: "the same as the a8 but they remapped the memory"; "emulate it passthru"): **the Pico runs the game's 6502; the Atari's own 6502 does each
GTIA, ANTIC and POKEY write at the game's cycle from a stream at $BE00, and ANTIC fetches from a window at $8000.** [The design](superpowers/specs/2026-12-26-atari5200-design.md), five steps; the study:
`.superpowers/sdd/2026-12-25-a5200/`.

**Written, built and flashed, 2026-12-26 (steps 2 to 5): v0.4.1.1 (commit `9194afa`, md5 `b3eae5464a7843cef87c7c76c9a35b43`) on cart 2, on the user's word.** **The user, 2026-12-26, on a real Atari: Centipede and Kaboom! work, with paddle, joystick and CX22; Galaxian "very playable"; two faults, cured in v0.4.1.3 (below).** `.A52` and the 5200's `.CAR` types start from the menu. START, SELECT = PAUSE, OPTION = RESET, 0-9, `*`, `#` as
`+` or SHIFT-3; the second button SHIFT or a Joy2B+'s; ESC = menu. **Since v0.4.1.2 (never on a cart)** `P` pauses, `S` changes the ports over and SPACE is player 2's second button, as in the other consoles. Files: `a8_pico_cart/a5200/` (core, opening, controllers), `a5player.asm`, `cart_engines.h` `emulate_a52`, `session.c`. Proof so far:

- **Against atari800,** all 71 of the user's games, two player scripts of 9,000 fields: 99.71 and 99.67 % of the fields the same (Montezuma's Revenge 81-84 %, `68` 98 %, all others over 99 %); all 71 open
  with atari800's memory; as M0+ code the PC's bytes in all 71, a mean of 3.4 ms a field, Bounty Bob's worst 13.7 of 16.7.
- **The whole cart in the simulator** (the real OS, both Pico cores, `.superpowers/a5200-build/ls.sh`), 800 and 800XL: every field 262 lines, every byte ANTIC and the 6502 took the PC's; ESC brings the
  menu back. It found one fault, cured: a 400/800's S4 and S5 come with RD4/RD5 low too, and core 1 answered them while the player fills the RAM under the window.
- `tests/test_a52.c`, a made-up game, is in the suite. **Not run in the simulator: RESET and the cart's button in a game** (it presses neither).
- **`P`, 2026-12-26, all 71 games:** after 14 pauses each the RAM and the pc of every field are those of a run without one (`pq.sh`); the held field, shown three times in atari800's 800, is the same picture each time and
  silent (`hold.sh`; Dreadnaught Factor: once 28 pixels between the first show and the rest). In the simulator, 800 and 800XL, Montezuma's Revenge: 18 fields the same, volumes 15/14 to 0 and back, all 262 lines (`hz.py`).
- **v0.4.1.3, on cart 2:** `.superpowers/a5200-build/run/v0413.uf2`, md5 `431c07bc4815c34e66c9eebacff6a8f3`. The user's two faults:
  - **Missile Command, the cursor at the edge at once:** the cart answered as a trak-ball (the pots' power, CONSOL bit 2), and the game takes the pot as a place. Now a stick, and it walks (3 counts a field);
    Super Breakout likewise (4). Centipede with a joystick is slower than on v0.4.1.1: a 5200 stick's own speed.
  - **Galaxian, the bottom text flashes every few hundred fields:** waits placed 0-1 cycles before WSYNC's deadline lost lines, and the second lost line cost a whole field. **Shown in Altirra 4.40** with a model of
    core 1 that plays the recorded stream (`.superpowers/a5200-build/alt/alt52.py`, `altgen.sh`), 2,400 fields as an 800: the old core 4 fields and 8 lines lost, the new one none. **Both solved on the user's Atari, 2026-12-26.**
  - All 71 games on two scripts: as many fields the same as before (141,566 and 176,770; before 141,577 and 176,757), fewer other pixels, no late starts. A sound register written in the last line now goes out in
    the next field's line 1. The `hold.sh` check depends on the clock (the reference seeds its random numbers from it).
  - The suite: rc 0 (`unit-0413`). In the simulator Galaxian and Missile Command start on an 800 and an 800XL, every field 262 lines after the first: only the first second of each, not the play.

### 16K: the start and the loader's screen

**A 16K 800 went to the Memo Pad at power-on** (the user, 2026-12-26, with two of three cards out; in every version so far): the OS looks for a cartridge right after clearing the RAM, 135 ms after its 6502 starts
with 16K (265 with 32K, 329 with 48K), so ~173 ms after power-on; the menu came at 208, as the cart measured the bus until 200. **Now 100 (`MEASURE_SETTLE_MS`), menu at ~108**: v0.4.1.4, `.superpowers/a5200-build/run/v0414.uf2`,
md5 `b0e0c76a7b607742b8f88265bbeb80cd`, on no cart: it went on as v0.4.1.5. In every power-on on record (71 on the 800, 38 on an XL/XE, those within 1 cycle) the first measurement, at 13 ms, was already the last one's. Seen in an emulated 800 too, and that RESET at the Memo Pad brings the menu (a warm start looks again).
**Proven in the lockstep, by two Fable agents, one trying to refute it** (real firmware, OS B and A): 16K, v0.4.1.3: the OS reads `$BFFC` at 169.7 ms, the menu is served at 202.9: Memo Pad; v0.4.1.4: served at 102.9: the menu's list, also with the 6502 started
at 0.5-50 ms (32 ms of room at the least); 32K, 48K, an XL and a 6502 that starts after the menu is served: as before. Unit suite rc 0; simulator suite 534 runs, 4 not as expected, the same on v0.4.1.3 (`disktest`: this PC's old `flashfs-m.img`, PASS with a new one; `bannertest`: the test build's name, PASS when told it). Not measured: the 6502's start against the firmware's on the real 800.
**The user's 800 with 16K, before the fix (2026-12-27): the cart's button, then RESET, and the menu comes** ("but it is preferable to start at power on"): so the menu runs there and only came too late.
**Settled: v0.4.1.5 starts by itself on the user's 800 with 16K** (2026-12-27: "it works with only 16kb now").
The 800XL starts with it too (the user, 2026-12-27). Still to look at: an 800 with 48K, several cold starts. So the 400 of the report, where the menu came, has more than 16K or its user pressed RESET.

**v0.4.1.5 = that + the loader's screen** (`.superpowers/a5200-build/run/v0415.uf2`, md5 `c7511bbbc457b9d3118f0ae1de7cc806`; **on cart 3 since 2026-12-27**, the user's look at 32K and 48K to come (16K: above; the 800XL: as v0.4.2); unit suite rc 0, simulator suite 532 of 534, the two `bannertest` = the build's name): the XEX and tape loader set RAMTOP to `$C0` on every machine (`BASICOff`), so with 16K, or 32K and K off,
a program's OS screen, E: and MEMTOP were at `$BC00-$BFFF`, where nothing is: it ran, the screen stayed black. Now the OS's own count stays there (`$40`, `$80`); 48K, an XL/XE and 32K with K on keep `$C0`. +11 bytes in the loader. Tests `remember xex 16K` / `32K` / `32K K off` in
`tests/altirra/run_all.py` (`--out` needs a full path); in the lockstep with the real firmware at 16K, 32K (K on and off) and 48K. Works on 16K in emulation: the menu, `?`, plain 8K and 16K cartridges, a boot disk, the text reader; a video and a 5200 game run, their pictures not looked at. Not run: NES, GB, 2600, SMS, music.

## v0.4.1: no logs, Mr. Robot without the prompt, a music player

**On the user's cart since 2026-12-26, 01:10: the third build below, `c4e33068`,** with 83 tunes in `\MUSIC` (85 files there, by that night's hand-off: [history/SESSION-2026-12-26.md](history/SESSION-2026-12-26.md)); the user, the same night: "the player in v0.4.1 is really cool. seems to work fine" (which machine: not said). The base, commit `8a6fef6`, md5 `b05c3f4f` (the logs, the trace, the RETURN prompt and the clock line out): `run_tests`, the Game Boy, 2600 and Master System
suites rc 0, `ram_only`, `stack_room`, `engine_identity` pass; bench: Altirra 209 cases, 190 on hal9000 and the 19 whose wall clock ran out there on this PC, all pass; `sim` 532 runs,
4 of them again here for files the bench tree lacked, `video` 106 runs, 0 unexpected.

With the player and the trackers, commit `804ac3a`, md5 `ced052c0`: the same suites pass, `engine_identity` 28 of 28 against the base. Its simulated sessions found the cart's sound a
level off the PC's here and there: `-ffast-math` in the trackers' build, taken out (0.03 ms a field); then all 16 as they must be.

With SID, SAP, NSF and the Atari trackers' files (`mos/`), md5 `c4e33068`: `run_mos` and `run_mod6` on debianai: 92 checks, 142 runs and 212 songs bit for bit the references', 2,484
spoiled copies without a fault; `ram_only`, `stack_room`, `engine_identity` pass; bench `video` 106 runs, 0 unexpected. Found on the way: a PAL Atari's first tune would have run 0.9%
slow (the core's numbers worked out before the standard is known); a test for it fails on the old code.

With GBS (`gbs/`: the Game Boy core's processor and sound a second time), md5 `77bffd8a`, **not flashed:** 80 tunes ripped from free Game Boy games against Game_Music_Emu with two faults of its own
mended: 69 write the same to the sound's registers, call by call; 10 are bad rips, silent or stopped in both; one takes its notes from address 0, where the two differ. At most 2.21 ms a field on NTSC, 2.62 on PAL (made up:
3.90, 4.74). The Game Boy's own objects are byte for byte as before; `engine_identity`, `ram_only`, `stack_room` pass; bench `video` 108 runs, 0 unexpected.

With the AY and the YM2149 (`vgm/`, `ay/`: VGZ, VGM, YM, VTX, PT3, AY), md5 `dc9ebe5d`, **not flashed:** 211 checks on made-up files; 38 VGZs, 27 YMs and 13 VTXs bit for bit the references';
15 PT3s and the same tunes as AY with Bulba's own Z80 player: every write Game_Music_Emu's; 25,756 cut or spoiled copies without a fault (one found first: a spoiled -lh5- table wrote past
an array). At most 4.88 ms a field on NTSC, 5.73 on PAL. KSS is built in but has no name: no real file of it was at hand. Bench `video` 111 runs, 0 unexpected.
`tools/sndh2vgz` writes the texts before the music since (a file opens at once): its test, 39 real tunes, 104 files, the same music as before.

With MP3 (`mp3/`, MPEG 1, 2, 2.5 Layer III, files to 8 MB), md5 `261e2828`, **not flashed:** 262 files beside minimp3's float output, on NTSC's and PAL's rate: no 65 ms more than -63.8 dB
apart, but for a band at the low-pass's edge and places over twice full scale, which are not compared; 44 checks of texts, cuts and joined files; 4,532 cut or spoiled copies without a fault.
At 320 kbit at most 3.65 ms a field on NTSC, 3.75 on PAL; the worst made-up file 6.52 and 6.64. Encoders tried: LAME, and minimp3's test vectors.

With SPC (`spc/`), **not flashed:** seven real tunes (from GitHub, `emu-rs/snes-apu` and `Optiroc/libSFX`; not in the repository) and the made-up ones, 48 runs, beside snes_spc's accurate DSP:
every field within 0.39 dB. The real ones: at most 7.01 ms a field on NTSC, 8.47 on PAL (600 fields each; the limits 8.6 and 10.8), opened in 9 ms.

**A fault in the build on the user's cart (93220e3), cured since:** the menu opens a tune by its 8.3 name, and the player took the kind and the title from that: `.psid`, `.rsid`, `mod.x` and
`thx.x` were not known for what they are, a long name without a title in the file showed as `ANOTHE~1.MOD`. Now by the folder's entry (`mus_entry`, music.c); `tests/test_music.c` by_alias: 4 of 6 names wrong before, none after.

The build with both and that cure (md5 36a33dcd): 115 simulated video and music sessions on the three bench machines, 0 unexpected (4 min 39 s); ram_only, stack_room and the PC suite pass.
The PC suite runs its independent parts side by side now: 285 s for 829. A rare hang of it is cured too: node 24.14 sometimes never ends while its helper threads compile (57 of 3,000 runs at 48 at
once; with `--single-threaded` 0 of 3,000).

With the Sega chips (`vgm/fm.c`: the YM2612; the SN76489), **not flashed:** 9.6 million FM samples and 106,680 of the study's the same as MAME's; 15 whole files beside libvgm. One real Mega Drive
tune, 89.6 s, whole: at most 4.58 ms a field on NTSC, 5.53 on PAL; the heaviest made up 6.92 and 7.54 (limits 8.6 and 10.8). It sounds like libvgm's to .977 (1: the same), less from 44.8 s on, where
it uses the envelopes' SSG-EG shapes, which aren't in. No real Master System tune was at hand.

**Master System games' hi-hats, in v0.4 too, cured:** the noise clocked by a third tone of period 0 or 1 stood still, now it runs at its fastest (`sms/sms_core.c`; `mksms.py` hihat). All other
made-up games' sound and pictures as before.

The build with both: 117 simulated video and music sessions on the three bench machines, 0 unexpected (6 min 43 s); ram_only, stack_room and the PC suite pass (289 s).
That build is commit `2977881`, md5 `9227d75b`, **on the user's cart since the morning of 2026-12-26**, all its files the same after the flash. **The user, the same day: "Everything seems to work fine"** (which machine: not said; no `.MP3` or `.AY` was on the cart). It is the release's build. Bench `sim`: 532 runs, 2 unexpected, both `nestest`, which didn't know that the menu lists a `.NSF` now; put right (4d0b221), its four
runs as they must be. `altirra`: 18 cases ran out of wall clock on hal9000 (its known hang at the start), the same 18 on this PC all pass, the rest pass there.
On cart 2 (volume 56217749) too since the same afternoon, on the user's word: one tune of each type, 34 and two sample files, all 269 files read back the same. Each of the 34 starts in the PC's copy of the
player; MED 2 to 4 files are refused there (`Not a module`), as designed: two such are on cart 3. **`.MP3` and `.AY`: not tried on an Atari yet**, both on cart 2 now. **Published 2026-12-26, tag `v0.4.1`.**

## v0.4: the release, v0.3.36 under its name

**Commit `5374042`, md5 `e487c1ae`; on two carts 2026-12-25 (the user's yes; 255 files the same on each; by `firmware/flash.bat`). Passed by the user the same day on
the 800 and the 800XL:** the menu's V0.4, Mr. Robot, a cartridge, a console's game, a video ("I have tested everything in your list with success on both
machines and a two stage cassette"); `S` with a paddle game: "it worked great, that way there is no need to keep plugging and unplugging controllers".

Only `version.inc` differs from v0.3.36: all 1,327 symbols have the same sizes, `engine_identity` 33 of 33. `run_tests` rc 0; the A8_LOG=0 build, `ram_only`,
`stack_room` pass; Altirra 210 of 210 on this PC; bench `sim` 536 runs, `video` with the consoles 64 runs, 0 unexpected.

## v0.3.36: a program gets its deferred VBI during a disk load; SPACE and S

**Commit `2fbb64c`, md5 `3b869bda`; on two carts 2026-12-25 (their yes). The user: Mr. Robot 3 of 3 on the 800XL (1 in 5 before), Summer Games works,
"everything is working"; BIGRAND108 over $50 passes on the 800, $A0 on the 800XL, no errors.** The trap's exit waits for the VBI in every 8th frame
([finding 22](400-800-PORT.md#hardware-findings)). In the consoles' games SPACE is player 2's button 2 (OPTION before) and `S` swaps the joystick ports.

`run_tests` rc 0, `engine_identity` 33 of 33; `sim` 536 runs, `video` 64 runs, 0 unexpected. **Altirra on hal9000 is void, twice:** 12, then 16 cases timed out with nothing run,
2 of them the same; the same suite on this PC: 210 of 210 (v0.4). Fable's reviews: the wait, nothing important; the keys, one important finding, mended.

