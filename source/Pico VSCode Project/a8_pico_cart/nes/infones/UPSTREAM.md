# The InfoNES core, from pico-infonesPlus

InfoNES by Jay Kumogata (Jay's Factory), ported to the Raspberry Pi Pico by
Shuichi Takano (pico-infones), extended by Frank Hoedemakers and the
PicoPlus-devel project (pico-infonesPlus). The copies here are pinned to:

    https://github.com/PicoPlus-devel/pico-infonesPlus
    commit 9be9fbf3babef69373e4054bfe3d29edd8fc9c73 (2026-12-19)

Licences: `doc/GPL2` (InfoNES, GPL version 2), `LICENSE` (pico-infonesPlus,
GPL version 3: its top-level `LICENSE`).

## The files

From upstream's `infones/`, unchanged in the commit that imported them (only
the line ends are LF, by this repo's `.gitattributes`): `InfoNES.cpp`,
`InfoNES.h`, `InfoNES_System.h`, `InfoNES_Types.h`, `InfoNES_Mapper.h`,
`InfoNES_pAPU.cpp`, `InfoNES_pAPU.h`, `K6502.cpp`, `K6502.h`, `K6502_rw.h`,
`InfoNES_NSF.h`, `InfoNES_FDS.h`, `InfoNES_Region.h`,
`mapper/InfoNES_Mapper_000.cpp`, `doc/GPL2`. From upstream's top level:
`zapper.h`, `LICENSE`.

Not taken: the other mappers, `InfoNES_Mapper.cpp` (its table: ours is
`../nes_mapper0.cpp`, mapper 0 alone), `InfoNES_NSF.cpp`, `InfoNES_FDS.cpp`,
`InfoNES_Region.cpp`, `InfoNES_pAPU_Vrc7.cpp`, and all of upstream's SD card,
USB, DVI, menu and settings code. The three headers its submodules supply are
`../shim/`.

## Local edits

None yet.
