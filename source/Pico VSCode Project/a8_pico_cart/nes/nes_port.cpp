// GPL version 3, as the emulator it serves (infones/LICENSE). The emulator's platform side (InfoNES_System.h's callbacks) on nes_video.h's C interface: the firmware's
// (session.c) or the host test's (tests/nes/nes_host.cpp) nes_alloc, nes_line, nes_sound and nes_frame
#include <string.h>
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "nes_video.h"
#include "vpad.h"

WORD NesPalette[64];		// the NES colours' grey levels: nes_start copies nes_grey in (WORD: InfoNES_System.h's type)

static WORD buf[256] __attribute__((aligned(4)));	// the line InfoNES_DrawLine draws, then nes_line takes (nes_pack reads words)
static uint8_t drawn;		// a picture was finished since the last pad read (InfoNES_LoadFrame)

// a drawn line's two ends and the sound's per line calls: in the picture, sound and line set (nes_video.h's NES_RAM), as
// their callers, so no line leaves RAM through a veneer for them
void NES_RAM(InfoNES_PreDrawLine)(int) { InfoNES_SetLineBuffer(buf, 256); }
void NES_RAM(InfoNES_PostDrawLine)(int line) { nes_line(line, buf); }
int InfoNES_LoadFrame() { drawn = 1; return 0; }

// Arkanoid's knob (nes_f's NES_KNOB, by the game's CRC; NESdev's Arkanoid controller page) from the Atari's paddles, either port's: its pots the
// places, its stick's left and right their buttons. knob: bits 0, 1 a pot of port 1, 2 between a Joy2B+'s 1 and an empty plug's 228 in the
// last frame; 2, 3 the port with two such frames running, last (one alone: a Joy2B+'s button let go while the pots are read), for the session
static uint8_t knob;

// a paddle as the port's reads shift it out (K6502_rw.h): bits 8-15 its place, the highest bit first, inverted: 228, all the way left, $62 (Arkanoid II
// $4D), 1, right, $F2: the ship's last places in both (the knob itself turns on to $102); bits 16-23 its button, in every read
static uint32_t paddle(int pot, int fire)
{
	int l = nes_f & NES_KNOB_2 ? 0x4D : 0x62, v = ~(l + (VPAD_POT_OPEN - pot) * (0xF2 - l) / 227);
	uint32_t r = fire ? 0xFF0000 : 0;
	for (int i = 0; i < 8; i++)
		r |= (v >> (7 - i) & 1) << (8 + i);
	return r;
}

// once a NES frame, at the start of vertical blank: the frame's end for the firmware
void InfoNES_PadState(DWORD *p1, DWORD *p2, DWORD *sys)
{
	uint8_t pad[2];
	*sys = nes_frame(pad, drawn) ? PAD_SYS_QUIT : 0;
	*p1 = pad[0];
	*p2 = pad[1];
	drawn = 0;
	if (!(nes_f & (NES_KNOB | NES_KNOB_FC)))
		return;
	int now = 0;
	for (int i = 0; i < 4; i++)
		now |= ((uint8_t)(nes_pot[i] - 8) < VPAD_POT_OPEN - 8) << (i >> 1);
	int both = now & knob;
	knob = now | (both & 1 ? 4 : both ? 8 : knob & 12);
	if (!(knob & 12))
		return;
	int q = knob >> 3;
	uint32_t a = paddle(nes_pot[2 * q], pad[q] & 0x40), b = paddle(nes_pot[2 * q + 1], pad[q] & 0x80);
	*(q ? p2 : p1) &= 15;				// (no pad's left and right)
	if (nes_f & NES_KNOB)				// one knob, for whose turn it is ($19: 1 player 2's): each player a paddle
		*p2 |= RAM[0x19] & 1 ? b : a;
	else								// two chained, as Arkanoid II's two players have them at once
		*p1 |= a >> 8 & 0xFF00, *p2 |= b | a << 16;
}

// a sample a scan line (ApuQual[2]): the five voices by the chip's mixer, NESdev's linear form (APU Mixer: a step of a
// pulse 0.00752, the triangle 0.00851, noise 0.00494, DPCM 0.00335), x 20,000: w1-w3 hold 17 a step, w4 16.5 (each a
// mean over the line, InfoNES_pAPU.cpp: the noise's needs the room; to v0.4.2.1 its volume, x 99), w5 half DPCM's 7
// bits. (To v0.0.24 upstream's left channel, 6 3 5 51 80: pulse 2 at half pulse 1's.) w6, expansion sound, is a
// mapper's: none here has it
void NES_RAM(InfoNES_SoundOutput)(int samples, BYTE *w1, BYTE *w2, BYTE *w3, BYTE *w4, BYTE *w5, BYTE *)
{
	while (samples--)
		nes_sound(*w1++ * 9 + *w2++ * 9 + *w3++ * 10 + *w4++ * 6 + *w5++ * 134);
}

void InfoNES_SoundInit() {}
int InfoNES_SoundOpen(int, int) { return 1; }
void InfoNES_SoundClose() {}
int NES_RAM(InfoNES_GetSoundBufferSize)() { return 8; }	// APU_MAX_SAMPLES_PER_SYNC (InfoNES_pAPUHsync's, a line)
void InfoNES_MessageBox(const char *, ...) {}
void InfoNES_Error(const char *, ...) {}
void InfoNES_DebugPrint(const char *) {}
void InfoNES_ReleaseRom() {}
int InfoNES_Menu() { return 0; }
int InfoNES_ReadRom(const char *) { return -1; }

int nes_start(const uint8_t hdr[16], const uint16_t *list, uintptr_t base)
{
	knob = 0;
	for (int i = 0; i < 64; i++)
		NesPalette[i] = nes_grey[i];	// the game's palette writes ($3F00-$3F1F, K6502_rw.h) go through it
	InfoNES_SetRegion(INFONES_REGION_NTSC);
	InfoNES_Init();						// RAM, SRAM, PPURAM, SPRRAM: nes_alloc (the reset below takes the sound's 40 bytes)
	memcpy(&NesHeader, hdr, 16);
	NesHeader.byInfo1 &= 15, NesHeader.byInfo2 = 0;	// mapper 0 for InfoNES_Reset: nes_map alone reads the number (nes_type's rules)
	// the cartridge (nes_video.c): its type and list for the views, the program in place, the graphics in place or, a
	// board with graphics RAM, PPURAM's first 8K (InfoNES_SetupPPU's pattern tables, cleared by the reset below); the
	// views filled by the reset's mapper init (Map0_Init: nes_on, the board's power-on: a latch's 0, MMC1's reset), before
	// the 6502's reset vector
	nes_map(hdr, list, base, (uintptr_t)PPURAM);
	ROM = NULL;							// nothing reads through ROM or VROM (NULL): nes_prg and nes_chr do
	InfoNES_MemorySet(SRAM, 0, SRAM_SIZE);
	if (InfoNES_Reset() < 0)
		return 1;
	FrameSkip = 1;						// a picture every other frame (after the reset: it zeroes FrameSkip)
	return 0;
}

void nes_main(void) { InfoNES_Cycle(); }	// returns when nes_frame said quit (PAD_SYS_QUIT)
