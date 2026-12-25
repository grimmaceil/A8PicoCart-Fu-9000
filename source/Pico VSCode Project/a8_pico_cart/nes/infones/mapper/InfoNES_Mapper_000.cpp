/*===================================================================*/ // Modified for A8PicoCart Fu 9000, 2026: UPSTREAM.md
/*                                                                   */
/*                            Mapper 0                               */
/*                                                                   */
/*===================================================================*/

/*-------------------------------------------------------------------*/
/*  Initialize Mapper 0                                              */
/*-------------------------------------------------------------------*/
void Map0_Init()
{
  /* Initialize Mapper */
  MapperInit = Map0_Init;

  /* Write to SRAM */
  MapperSram = Map0_Sram;

  /* Write to APU */
  MapperApu = Map0_Apu;

  /* Read from APU */
  MapperReadApu = Map0_ReadApu;

  /* Callback at VSync */
  MapperVSync = Map0_VSync;

  /* Callback at HSync */
  /* A8PicoNES: MMC3's scan line counter (UPSTREAM.md edit 16), a counter of cycles (edit 19: with that the frame is as long as
     the chip's, a line 113 2/3 cycles: the count set in one line is to end in the right other; edit 21: mapper 71's
     too, whose games time their splits by the DMC's IRQ) */
  MapperHSync = nes_f & NES_MMC3 ? nes_hsync : nes_f & NES_CNT ? nes_cycles : Map0_HSync;
  if (nes_f & (NES_CNT | NES_LEN))
    SCANLINE_FRAC_NUM = 1, SCANLINE_FRAC_DEN = 3;

  /* Callback at PPU */
  MapperPPU = nes_f & NES_LAT ? nes_fetch : Map0_PPU;	/* A8PicoNES: MMC2's and MMC4's latches, the sprites' too (edit 20) */
  if (nes_f & NES_LAT)
    MapperSprPPU = nes_fetch;

  /* Callback at Rendering Screen ( 1:BG, 0:Sprite ) */
  MapperRenderScreen = Map0_RenderScreen;

  /* Set SRAM Banks */
  SRAMBANK = SRAM;

  /* ROM Banks and PPU Banks: none, the program ROM is read through nes_prg and the graphics through nes_chr (ROM in
     place or the cartridge's graphics RAM). Write to Mapper: the board's (A8PicoNES, UPSTREAM.md edits 14, 15, 17:
     nes_video.c's engine, every mapper of its through this init), after its power-on (nes_on: a latch's 0,
     MMC1's reset), which fills the views and sets the name tables where the board does (after
     InfoNES_SetupPPU's header mirroring); a latch below $8000: the writes to $6000-$7FFF and $4018-$5FFF too */
  MapperWrite = nes_on();
  if (nes_f & NES_LOW)
    MapperSram = MapperApu = MapperWrite;

  /* Set up wiring of the interrupt pin */
  K6502_Set_Int_Wiring(1, 1);
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 Write Function                                          */
/*-------------------------------------------------------------------*/
void Map0_Write(WORD wAddr, BYTE byData)
{
  /*
 *  Dummy Write to Mapper
 *
 */
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 Write to SRAM Function                                  */
/*-------------------------------------------------------------------*/
void Map0_Sram(WORD wAddr, BYTE byData)
{
  /*
 *  Dummy Write to Sram
 *
 */
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 Write to APU Function                                   */
/*-------------------------------------------------------------------*/
void Map0_Apu(WORD wAddr, BYTE byData)
{
  /*
 *  Dummy Write to Apu
 *
 */
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 Read from APU Function                                  */
/*-------------------------------------------------------------------*/
BYTE Map0_ReadApu(WORD wAddr)
{
  /*
 *  Dummy Read from Apu
 *
 */
  return (wAddr >> 8);
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 V-Sync Function                                         */
/*-------------------------------------------------------------------*/
void Map0_VSync()
{
  /*
 *  Dummy Callback at VSync
 *
 */
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 H-Sync Function                                         */
/*-------------------------------------------------------------------*/
void Map0_HSync()
{
/*
 *  Dummy Callback at HSync
 *
 */
#if 0 
  // Frame IRQ
  FrameStep += STEP_PER_SCANLINE;
  if ( FrameStep > STEP_PER_FRAME && FrameIRQ_Enable )
  {
    FrameStep %= STEP_PER_FRAME;
    IRQ_REQ;
    APU_Reg[ 0x4015 ] |= 0x40;
  }
#endif
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 PPU Function                                            */
/*-------------------------------------------------------------------*/
void Map0_PPU(WORD wAddr)
{
  /*
 *  Dummy Callback at PPU
 *
 */
}

/*-------------------------------------------------------------------*/
/*  Mapper 0 Rendering Screen Function                               */
/*-------------------------------------------------------------------*/
void Map0_RenderScreen(BYTE byMode)
{
  /*
 *  Dummy Callback at Rendering Screen
 *
 */
}
