# The Master System core: whose work it stands on

The files are A8PicoCart's own; no file of another project is here as it was. Two were written after others' code and go under its licence:

| File | Licence | Because |
|---|---|---|
| `sms_z80.c`, `sms.h` | MIT: `LICENSE`, A8Pico-CPM's, unchanged | the Z80 is in the shape of its `engine/z80.c` |
| `sms_core.c` | GNU GPL v3.0 (its text: `../vcs/LICENSE`) | written after reading PiSMS and Gearsystem |

The design: `docs/superpowers/specs/2026-12-23-sms-design.md`; its section 10 is this table, but for z80emu and the exercisers:

| Project | Author, licence | Repository, pin | What is used |
|---|---|---|---|
| A8Pico-CPM | Juergen Leber, 2026, MIT | https://github.com/JuergenLeber/A8Pico-CPM `5b93664` | the Z80's shape; notice kept |
| PiSMS | Ivan Vettori, GPL-3.0 | https://github.com/ivanvddr/PiSMS `e4e6f8a` | the tile table's idea |
| Gearsystem | Ignacio Sanchez, GPL-3.0-or-later | https://github.com/drhelius/Gearsystem `113f02e` | read: the order of a line, RESET, PAUSE |
| MAME | its developers, BSD-3 | https://github.com/mamedev/mame | read: VDP, mappers |
| TotalSMS | ITotalJustice, MIT | https://github.com/ITotalJustice/TotalSMS `05bbb8b` | a check of behaviour |
| z80 | Nicolas Allemand (superzazu), MIT | https://github.com/superzazu/z80 `d64fe10` | a check of every opcode; zexdoc and zexall came with it; tests only |
| z80emu | Lin Ke-Fong, "do whatever you want with it" | https://github.com/anotherlin/z80emu `1c418fa` | zexdoc's clocks, by superzazu's `z80_tests.c`; tests only |
| zexdoc, zexall | Frank D. Cringle, 1994; J.G. Harston, 2002; GPL-2.0-or-later | in superzazu's `roms` | tests only, not in this repository |
| smsbioses; SMS Power! | Maxim; its authors | https://github.com/maxim-zhao/smsbioses `c273af6`, https://www.smspower.org/Development/ | facts: the start state, the PSG, headers, mappers |
| VDP document, display timing | Charles MacDonald (asks for credit) | https://www.smspower.org/forums/8161-SMSDisplayTiming | facts |

## The Z80

From A8Pico-CPM's `engine/z80.c`: the register pairs in a union, the names of F's bits, the rotations (`rot`), DAA, the block opcodes and their flags.
What differs, and why, is in `sms_z80.c`'s head: the original decodes opcodes by groups, so that little code runs from flash; here all of it is in RAM,
and speed is what counts. The original has no interrupts.

Checked 2026-12-24, on the PC (`tests/sms/run_zex.sh` repeats the first two):

- zexdoc: 67 of 67 groups, in 46,734,978,649 clocks, z80emu's number to the clock.
- zexall: 62 of 67. The other five are the undocumented bits 3 and 5 of F, after CP and after BIT n,(HL).
- Each opcode of all seven tables (CB, ED, DD, FD, DD CB, FD CB), 5,000 times from random states, beside superzazu's z80: registers, memory, ports, PC and
  clocks are the same. What isn't: R; bits 3 and 5 of F after CP, BIT n,(HL) and the opcodes where superzazu's leaves them; OTDR repeated (21 clocks here, 16
  there); the flags of INI, OUTI and their kin, which superzazu's leaves mostly alone; and RETI, which here takes IFF1 from IFF2 as RETN
  does (both as in A8Pico-CPM). EI is not in it, it runs one opcode more: `tests/sms/zex.c` has it.
