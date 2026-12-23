// The mapper table (upstream's InfoNES_Mapper.cpp has them all): the boards nes_video.c's engine plays (its
// nes_types, which nes_check holds a file to), each with mapper 0's init (its hooks, the board's power-on and write,
// nes_on: UPSTREAM.md edits 14-16), mapper 0's code, and a definition of each symbol the linker found missing
// from the units not taken: each null, false or empty, so the code behind them never runs (the list is the
// linker's: the host's, which has no --gc-sections to drop InfoNES_Fin, asks for that one's names too)
#include "nes_video.h"
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_Mapper.h"
#include "InfoNES_pAPU.h"
#include "InfoNES_NSF.h"
#include "InfoNES_FDS.h"
#include "InfoNES_Region.h"
#include "K6502.h"
#include "settings.h"

const struct MapperTable_tag MapperTable[] = {{0, Map0_Init}, {1, Map0_Init}, {2, Map0_Init}, {3, Map0_Init}, {4, Map0_Init}, {7, Map0_Init}, {66, Map0_Init}, {-1, NULL}};

BYTE *DRAM;	// the Disk System's RAM (upstream's InfoNES_Mapper.cpp has it)

#include "infones/mapper/InfoNES_Mapper_000.cpp"

// the other mappers' (InfoNES_Reset asks two only for mapper 16 or 268; InfoNES_DrawLine reads MMC5's state)
BYTE *Map5_Ex_Vram;
BYTE Map5_Gfx_Mode;
BYTE *Map5_Ex_Chr_Bank[64];
WORD Map16_Remap() { return 16; }	// no remap, as upstream for a plain mapper 16 board: the reset then refuses it
bool Map268_Fits() { return false; }
// ... and those InfoNES_Fin clears (it never runs; the firmware's --gc-sections drops it and these with it)
BYTE *Map5_Wram, *Map5_Ex_Nam, *Map4_Chr_Ram, *Map85_Chr_Ram, *Map30_Chr_Ram, *Map13_Chr_Ram, *Map96_Chr_Ram,
	*Map111_Chr_Ram, *Map19_Chr_Ram, *Map185_Dummy_Chr_Rom, *Map188_Dummy, *Map16_Eeprom, *Map555_Ram;
void SstFlash_Release() {}
BYTE (*mmc5_wave_buffers)[APU_MAX_SAMPLES_PER_SYNC];
BYTE (*vrc6_wave_buffers)[APU_MAX_SAMPLES_PER_SYNC];
BYTE (*s5b_wave_buffers)[APU_MAX_SAMPLES_PER_SYNC];
// NSF's, the Disk System's, the region table's (the CRC of the game: 0, none of the region's lists)
bool IsNSF;
bool NsfIsPlaying;
void nsfSetupCpuState() {}
BYTE ApuFdsEnable;
BYTE *fds_wave_buffer;
void fdsRenderAudio(unsigned int) {}
uint32_t InfoNES_RomCrc;
// the settings: all 0
const settings_t settings = {};
