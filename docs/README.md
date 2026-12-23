# A8PicoCart Fu 9000: the docs

**Corrected 2026-12-23:** start a session with
[SESSION-2026-12-23.md](SESSION-2026-12-23.md). Before it: the NES version's hand-off,
[SESSION-2026-12-21-NES.md](SESSION-2026-12-21-NES.md), and the cart's,
[SESSION-2026-12-21.md](SESSION-2026-12-21.md). The rest of this page is from 2026-12-13, with
rows added.

What each document is for. **Start a new session with
[SESSION-2026-12-13.md](SESSION-2026-12-13.md) and
[400-800-PORT.md](400-800-PORT.md), "Start here".**

## The project's record (current state first)

| Doc | For |
|---|---|
| [SESSION-2026-12-23.md](SESSION-2026-12-23.md) | **Start here.** The NES merged (v0.3.22), Game Boy and Atari 2600 next (v0.3.23): state, measurements, the user's decisions. |
| [SESSION-2026-12-21-NES.md](SESSION-2026-12-21-NES.md) | **A8PicoNES's hand-off** (kept current): where the NES builds stand, what is next, the licence question for the owner. |
| [SESSION-2026-12-21.md](SESSION-2026-12-21.md) | The cart's last hand-off (v0.3.19): XEX on the 800 not a fault, the trial merge with the NES version, the docs to clean up. |
| [SESSION-2026-12-20.md](SESSION-2026-12-20.md) | v0.3.13-v0.3.19: XEX from flash (the RAM design's step 3), the XEX fault on the 800 (closed by 12-21), the lockstep. |
| [SESSION-2026-12-19.md](SESSION-2026-12-19.md) | v0.3.3-v0.3.10, then the RAM design's steps 1 and 2 (v0.3.11, v0.3.13). |
| [SESSION-2026-12-18.md](SESSION-2026-12-18.md) | The video player on PAL, v0.3.1-v0.3.2. |
| [SESSION-2026-12-13.md](SESSION-2026-12-13.md) | **The latest hand-off** (until 2026-12-18): the release v0.3, the manual, the survey's correction, the upstream issue; the user's decisions; the prompt to start the next session with. |
| [SESSION-2026-12-12.md](SESSION-2026-12-12.md) | The hand-off of 2026-12-07 to 2026-12-13: the release candidate, the drive's fix, sf2 fixed on the 800XL, the speed fixes, and the release v0.3. |
| [SESSION-2026-12-05.md](SESSION-2026-12-05.md) | Session handoff: v0.2.2 publication, main merge, demo-file cleanup, local branch state, compatibility report, and photo. |
| [400-800-PORT.md](400-800-PORT.md) | **The current record.** Where things stand, the branch map with each branch's latest tested build, the status of every feature (the newest hardware result wins), the hardware findings, how each feature works, the user's standing decisions, lessons, and the open work in order. Credits and references. |
| [TEST-LOG.md](TEST-LOG.md) | Every build that went (or was made to go) on real hardware, newest first, with its commit, UF2 md5 and what the user saw; superseded builds marked. |
| [atr-400-800.md](atr-400-800.md) | The design of the SIO trap: disk images on every machine, the drives and the ten-disk list, the printer, the swap key, auto-flip, BASIC and X=Boot, RESET, the $D5xx window's layout, the image formats (ATR, XFD, ATX, tapes), and the OS's deadlines for a cartridge. |
| [SESSION-2026-12-07.md](SESSION-2026-12-07.md) | The hand-off of the 2026-12-07 session: what is where, what was found, what is running, and the prompt to start the next session with. |
| [cart-survey.md](cart-survey.md) | Every cartridge type on the 400/800 and the XL/XE, build by build: TheCart's type tests, the game ROMs, BIGRAND, the user's results, the OS code behind the 800's faults, and the test list of each build. |
| [HARDWARE-TEST.md](HARDWARE-TEST.md) | The standard list of tests on the real machines after a build. |
| [atr-survey.md](atr-survey.md) | The survey of 29 disk images on the 800, the 800XL and in Altirra: what plays, what doesn't, and why. |
| [measurements/2026-11-29-flash-M.txt](measurements/2026-11-29-flash-M.txt) | The full report of the flash read measurement (USB `M`) on the user's Pico. |
| [measurements/2026-12-06-timing-v0.2.x.txt](measurements/2026-12-06-timing-v0.2.x.txt) | /TIMING.TXT from the cart, v0.2.x builds: the bus timing at every menu start on the 800 and the 800XL. |
| [measurements/2026-12-06-buslog-v0.2.4.txt](measurements/2026-12-06-buslog-v0.2.4.txt) | v0.2.4's bus capture on the 800 (it never finished). |

## Building and testing

| Doc | For |
|---|---|
| [DEVELOPMENT.md](DEVELOPMENT.md) | The development environment, building the firmware and the menu ROM, every test suite and how to run it, flashing and diagnostics. |
| [../tests/README.md](../tests/README.md) | What each test checks, suite by suite, with the branches' tests marked. |
| [../tests/altirra/roms/README.md](../tests/altirra/roms/README.md) | The OS ROM dumps the Altirra tests need (not in the repo). |
| [../tools/a8video/README.md](../tools/a8video/README.md) | The video converter (`.A8V` files). |
| [../video/README.md](../video/README.md) | The sample clip and the `.A8V` file: version 2 (v0.3.1) and version 1 (v0.3), and how the cart plays either on NTSC and PAL. |
| [../tests/ghdl/README.md](../tests/ghdl/README.md) | The 6502 video player on the MiSTer core's logic in GHDL, NTSC and PAL. |

## For users

| Doc | For |
|---|---|
| [../README.md](../README.md) | The release v0.3 (and v0.3.1 in the source: videos on PAL), everything the fork adds to the original (the new cartridge types among it), what was tested, the known issues, how to use it; then Robin Edwards' original README; the attribution list. |
| [../A8PicoCart Manual.pdf](../A8PicoCart%20Manual.pdf) | The user manual for v0.3 and v0.3.1: every key and feature, the screens, the cartridge types, the messages. Made from the pages in [manual/](manual/README.md) by `tools/mkmanual.py` (Edge or Chrome prints it). |
| [manual/](manual/README.md) | The manual chapter by chapter: Quick Start, The Menu (every key), Cartridges (the 64 types), Disks and Tapes, Printer/Text/Videos, NES, Game Boy and Atari 2600 Games, The Atari 400 and 800, USB Drive and Firmware, Hardware, Troubleshooting (every message), Credits. |
| [../firmware/README.md](../firmware/README.md) | The release, v0.3 (and v0.2.2 before it): the UF2s and their md5s, what's new, the upgrade steps, how to flash. |
| [../CITATION.cff](../CITATION.cff) | How to cite the fork. |

## Design notes (history)

The designs as they were written, each with an "as built" or a pointer to
what changed. They are not the place for current facts: when they disagree
with [400-800-PORT.md](400-800-PORT.md), that file wins.

| Note | Feature | Where |
|---|---|---|
| [superpowers/specs/2026-11-28-menu-names-drives-design.md](superpowers/specs/2026-11-28-menu-names-drives-design.md) | whole names and the drive list in the menu | `main` |
| [superpowers/specs/2026-11-28-name-lookup-findings.md](superpowers/specs/2026-11-28-name-lookup-findings.md) | name-based disk choice (verified in Altirra, not built) | `main` |
| [superpowers/specs/2026-11-28-remember-design.md](superpowers/specs/2026-11-28-remember-design.md) | Remember | `main` |
| [superpowers/specs/2026-11-29-video-player-design.md](superpowers/specs/2026-11-29-video-player-design.md) | the video player, with "As built" | `main` |
| [superpowers/plans/2026-11-29-video-converter.md](superpowers/plans/2026-11-29-video-converter.md) | the video converter's plan | `main` |
| `superpowers/specs/2026-11-29-bigcart1-design.md` | carts over 128K, phase 1 | branch `bigcart1` |
| `superpowers/specs/2026-11-29-printer-reader-design.md` | print files and the text reader | branch `printer-reader` |
| `superpowers/specs/2026-11-29-formats-design.md` | ATX and tapes | branch `formats` |
| `superpowers/specs/2026-11-29-bank3-design.md` | bank 3 RAM | branch `bank3` |
| [superpowers/specs/2026-12-07-unified-space-design.md](superpowers/specs/2026-12-07-unified-space-design.md) | the unified reserved space (`cart_ram`'s users, one region reused in turn), the XL/XE on the engine (done: v0.2.19) | `bigcart-all` |
| [superpowers/specs/2026-12-19-cart-ram-shrink-design.md](superpowers/specs/2026-12-19-cart-ram-shrink-design.md) | the Pico's RAM: the arena, the shrinks, with "As built" | `video-pal`, `nes` |
| [superpowers/specs/2026-12-19-nes-grey-first-build-design.md](superpowers/specs/2026-12-19-nes-grey-first-build-design.md) and [its plan](superpowers/plans/2026-12-19-nes-grey-first-build.md) | NES games, the first build (v0.0.1-v0.0.3) | `nes` |
| [superpowers/specs/2026-12-21-nes-cycle-budget-notes.md](superpowers/specs/2026-12-21-nes-cycle-budget-notes.md) | the cycle budget of both cores and the 6502 (stages B, C) | `nes` |
| [superpowers/specs/2026-12-21-nes-mapper-engine-notes.md](superpowers/specs/2026-12-21-nes-mapper-engine-notes.md), [superpowers/specs/2026-12-21-nes-mapper-engine-design.md](superpowers/specs/2026-12-21-nes-mapper-engine-design.md) | NES cartridges from flash, the mappers (stage D), with an as-built pointer | `nes` |
| [superpowers/plans/2026-12-21-ram-then-nes-cartridges.md](superpowers/plans/2026-12-21-ram-then-nes-cartridges.md) | the RAM, then the NES cartridges, the inputs; a done note on each task | `nes` |
| [superpowers/specs/2026-12-23-gb-2600-design.md](superpowers/specs/2026-12-23-gb-2600-design.md) and [its plan](superpowers/plans/2026-12-23-gb-2600.md) | **the plan in force:** Game Boy and Atari 2600 games (v0.3.23), every measurement, the credits and licences | `gb-2600` |

The four branch notes come with their branches when they are merged.
