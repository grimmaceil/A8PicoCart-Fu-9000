// The mapper table with mapper 0 alone (upstream's InfoNES_Mapper.cpp has them all), mapper 0's code, and a
// definition of each symbol the linker found missing from the units not taken: each null, false or empty, so
// the code behind them never runs (the list is the linker's: --gc-sections drops InfoNES_Fin, whose names
// it then doesn't ask for)
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_Mapper.h"
#include "InfoNES_pAPU.h"
#include "InfoNES_NSF.h"
#include "InfoNES_FDS.h"
#include "InfoNES_Region.h"
#include "K6502.h"
#include "settings.h"

const struct MapperTable_tag MapperTable[] = {{0, Map0_Init}, {-1, NULL}};

BYTE *DRAM;	// the Disk System's RAM (upstream's InfoNES_Mapper.cpp has it)

#include "infones/mapper/InfoNES_Mapper_000.cpp"

// the other mappers' (InfoNES_Reset asks two only for mapper 16 or 268; InfoNES_DrawLine reads MMC5's state)
BYTE *Map5_Ex_Vram;
BYTE Map5_Gfx_Mode;
BYTE *Map5_Ex_Chr_Bank[64];
WORD Map16_Remap() { return 16; }	// no remap, as upstream for a plain mapper 16 board: the reset then refuses it
bool Map268_Fits() { return false; }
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
