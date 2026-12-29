# A8PicoCart Fu 9000: the docs

The fork began by making the cart run on an Atari 400/800. **That was just the beginning:** it is a
cartridge, drive, tape, printer, video and music player for every Atari 8-bit computer now, and plays games of six
consoles besides.

**Start a session with [HANDOFF.md](HANDOFF.md):** the scope, where things stand, what is open, the
user's decisions. A fact has one home below; when an old design disagrees with the record, the record
wins.

## The project's record

| Doc | For |
|---|---|
| [HANDOFF.md](HANDOFF.md) | **Now:** the newest build, what to try, the one open list, the rules, where things are |
| [400-800-PORT.md](400-800-PORT.md) | the whole project's record, named after how it began: each feature's last result on the real machines, the standing decisions, the hardware findings, how each part works, the lessons; [what left it on 2026-12-28](history/400-800-PORT-to-2026-12-27.md) |
| [TEST-LOG.md](TEST-LOG.md) | every build made for the real machines from v0.3.36 on, newest first: what it changed, its suites, what the user saw; [the builds before](history/TEST-LOG-to-2026-12-25.md) |
| [HARDWARE-TEST.md](HARDWARE-TEST.md) | the list of things to try on the machines |
| [cart-survey.md](cart-survey.md) | every cartridge type, build by build, and the OS code behind the 800's faults |
| [atr-survey.md](atr-survey.md) | 29 disk images on the 800, the 800XL and in Altirra: what plays, what doesn't, why |
| [atr-400-800.md](atr-400-800.md) | the disk trap: drives, printer, auto-flip, X=Boot, RESET, the $D5xx window, the image formats |

## Building and testing

| Doc | For |
|---|---|
| [DEVELOPMENT.md](DEVELOPMENT.md) | tools, building, the suites, **the gates before a flash**, the bench, flashing, the consoles' code, the compatibility patches |
| [../tests/README.md](../tests/README.md) | what each test checks, suite by suite; [what changed by version, to v0.3.25](history/TESTS-README-to-2026-12-27.md) |
| [../tests/ghdl/README.md](../tests/ghdl/README.md) | the video player on the MiSTer core's logic in GHDL |
| [../tests/altirra/roms/README.md](../tests/altirra/roms/README.md) | the OS ROM dumps the Altirra tests need (not in the repository) |
| [../tools/a8video/README.md](../tools/a8video/README.md), [../video/README.md](../video/README.md) | the video converter; the `.A8V` file and the sample clip |

## For users

| Doc | For |
|---|---|
| [../README.md](../README.md) | what the cart does, what was tested, the known issues, how to use it, the changelog, credits; Robin Edwards' original README |
| [manual/](manual/README.md) | the manual, a page a chapter, the six consoles on one: [Console-Games.md](manual/Console-Games.md), the music player: [Music.md](manual/Music.md); [../A8PicoCart Manual.pdf](../A8PicoCart%20Manual.pdf) is made from it |
| [../firmware/README.md](../firmware/README.md) | the releases: UF2s, md5s, how to flash and upgrade |

## Designs and plans

As they were written, by date; each says what was built and what changed since.

| Feature | Design or notes | Plan |
|---|---|---|
| The menu: whole names, the drive list | [2026-11-28](superpowers/specs/2026-11-28-menu-names-drives-design.md) | |
| Disks chosen by name (looked into, not built) | [2026-11-28](superpowers/specs/2026-11-28-name-lookup-findings.md) | |
| Remember | [2026-11-28](superpowers/specs/2026-11-28-remember-design.md) | |
| Bank 3 RAM | [2026-11-29](superpowers/specs/2026-11-29-bank3-design.md) | |
| ATX disks and tapes | [2026-11-29](superpowers/specs/2026-11-29-formats-design.md); tapes in two parts [2026-12-24](superpowers/specs/2026-12-24-tape-loader-design.md) | |
| Print files and the text reader | [2026-11-29](superpowers/specs/2026-11-29-printer-reader-design.md) | |
| Videos | [2026-11-29](superpowers/specs/2026-11-29-video-player-design.md); [its RAM, 2026-12-19](superpowers/specs/2026-12-19-video-player-ram-design.md) | [the converter](superpowers/plans/2026-11-29-video-converter.md) |
| Cartridges over 128K | [2026-11-29](superpowers/specs/2026-11-29-bigcart1-design.md); [timing first, 2026-12-01](superpowers/specs/2026-12-01-timing-first-design.md) | |
| The cartridge engine at 214.3 MHz (v0.3.30) | [2026-12-24](superpowers/specs/2026-12-24-cartridge-engine-214-design.md) | |
| More cartridge types | [2026-12-07](superpowers/specs/2026-12-07-more-cart-types-design.md) | [2026-12-07](superpowers/plans/2026-12-07-more-cart-types.md) |
| One engine, one reserved space | [2026-12-07](superpowers/specs/2026-12-07-unified-space-design.md) | |
| Cartridge files by content, the type list | [2026-12-18](superpowers/specs/2026-12-18-cart-type-pick-design.md) | |
| sf2 on the 800XL (findings) | [2026-12-12](superpowers/specs/2026-12-12-sf2-800xl-findings.md) | |
| The bench | [2026-12-12](superpowers/specs/2026-12-12-bench-design.md) | [2026-12-12](superpowers/plans/2026-12-12-bench.md) |
| The Pico's RAM: the arena, XEX from flash | [2026-12-19](superpowers/specs/2026-12-19-cart-ram-shrink-design.md) | [2026-12-21](superpowers/plans/2026-12-21-ram-then-nes-cartridges.md) |
| NES games, the first build | [2026-12-19](superpowers/specs/2026-12-19-nes-grey-first-build-design.md); [the display conversion it started from](nes-display/NES-to-Atari-display-spec.md) | [2026-12-19](superpowers/plans/2026-12-19-nes-grey-first-build.md) |
| NES cartridges: cycles, boards | [cycles](superpowers/specs/2026-12-21-nes-cycle-budget-notes.md), [board notes](superpowers/specs/2026-12-21-nes-mapper-engine-notes.md), [design](superpowers/specs/2026-12-21-nes-mapper-engine-design.md) | [2026-12-21](superpowers/plans/2026-12-21-ram-then-nes-cartridges.md) |
| Game Boy and Atari 2600 games | [2026-12-23](superpowers/specs/2026-12-23-gb-2600-design.md) | [2026-12-23](superpowers/plans/2026-12-23-gb-2600.md) |
| Master System games | [2026-12-23](superpowers/specs/2026-12-23-sms-design.md) | [2026-12-23](superpowers/plans/2026-12-23-sms.md) |
| The drive through a power cut | [2026-12-24](superpowers/specs/2026-12-24-drive-power-cut-design.md) | |
| One clock for the whole cart; the low-voltage test (neither done) | [2026-12-24](superpowers/specs/2026-12-24-one-clock-design.md); [2026-12-24](superpowers/specs/2026-12-24-power-design.md) | |
| The music player | [2026-12-25](superpowers/specs/2026-12-25-music-player-design.md); [its controls](superpowers/specs/2026-12-29-music-controls-design.md) | |
| One screen, sound and input layer; the menu on it; plug-ins (not built) | [2026-12-29](superpowers/specs/2026-12-29-screen-layer-design.md) | |
| Atari 5200 games | [2026-12-26](superpowers/specs/2026-12-26-atari5200-design.md) | |
| A program that needs more RAM than there is (looked into, not built) | [2026-12-26](superpowers/specs/2026-12-26-ram-check-research.md) | |
| The review of v0.4.2 and its mends | [the brief](superpowers/specs/2026-12-27-review-brief.md), [the findings](superpowers/specs/2026-12-27-review-findings.md), [the mends](superpowers/specs/2026-12-27-review-mends-design.md) | [2026-12-27](superpowers/plans/2026-12-27-review-mends.md) |
| The NES's sound and its sharper picture | [2026-12-28](superpowers/specs/2026-12-28-nes-sound-picture-design.md) | |
| Saved games | [2026-12-28](superpowers/specs/2026-12-28-game-saves-design.md) | |
| The short log | [2026-12-28](superpowers/specs/2026-12-28-short-log-design.md) | |
| Atari 7800 games | [2026-12-28](superpowers/specs/2026-12-28-atari7800-design.md) | |

## Measurements

From the user's machines, as they came: the flash read test ([USB `M`](measurements/2026-11-29-flash-M.txt),
[`F` at 250 MHz](measurements/2026-12-03-flash-F-250.txt),
[`T`, cached](measurements/2026-12-12-flash-T-cached.txt)), [the Pico's margins of clock, voltage
and flash](measurements/2026-12-24-margin.txt) (`tests/margin`), the bus timing at every start of v0.2.x
([TIMING.TXT](measurements/2026-12-06-timing-v0.2.x.txt)) and
[v0.2.4's bus capture](measurements/2026-12-06-buslog-v0.2.4.txt).

## History

[history/](history/README.md): the hand-offs of 2026-12-05 to 2026-12-29, the record's old status, the test log to v0.3.35
and what left the tests' README and the record, as they were written.
