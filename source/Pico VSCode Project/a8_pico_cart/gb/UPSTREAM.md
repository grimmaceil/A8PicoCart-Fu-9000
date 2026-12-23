# The Game Boy core: where its code comes from

All of it is under the MIT License: `LICENSE` has every project's notice.
The design: `docs/superpowers/specs/2026-12-23-gb-2600-design.md`, section 4.

| Project | Author, as its notice says | Repository, pin | What is here |
|---|---|---|---|
| Peanut-GB | Mahyar Koshkouei, 2018-2023 | https://github.com/deltabeard/Peanut-GB `d0bcca7` | `peanut_gb.h`: the processor, the memory controllers, the timers, the LCD's modes |
| SameBoy | Lior Halphon, 2015-2019 | https://github.com/LIJI32/SameBoy | parts inside Peanut-GB |
| pico-gameboy | Ilya Maslennikov, 2023 | https://github.com/xrip/pico-gameboy `ef43fce` | `gb_apu.c`, `gb_apu.h`: its `ext/minigb_apu` |
| minigb_apu / MiniGBS | Alex Baines, 2017; Mahyar Koshkouei, 2019 | https://github.com/baines/MiniGBS | where that sound code comes from |
| CrankBoy | its contributors, 2024-2025; Risolvi Productions, 2023-2024; Paul Sorensen, 2023 | https://github.com/CrankBoyHQ/crankboy-app `ca3a78e` | ideas named below; none of its assembly (a Cortex-M7's) |

## The files

Unchanged in the commit that imported them, but for the line ends (LF, by this
repository's `.gitattributes`) and two names, so `git diff <import>.. -- .`
shows every edit:

- `peanut_gb.h`: Peanut-GB's `peanut_gb.h`.
- `gb_apu.c`, `gb_apu.h`: pico-gameboy's `ext/minigb_apu/minigb_apu.c`, `.h`.
- `LICENSE`: ours, the five projects' notices over the one licence text. The
  two e-mail addresses in minigb_apu's have `at` for the sign, as
  `tests/check_private.py` lets no address into the repository.
