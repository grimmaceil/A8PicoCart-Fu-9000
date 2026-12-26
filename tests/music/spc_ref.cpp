/* snes_spc with its accurate DSP (ec8ee2b, MUS_DIR), for spc_host.c's r and x: the file loaded as the core loads it, samples run at 32,000 Hz; its
 * processor's memory and registers. run_spc.sh gives its DSP the core's one rule of its own (a pair of volumes with two signs is turned back) */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define private public
static int edge;		/* the processor was where snes_spc leaves the real one: X over $FF after (X)+, the stack over its page's end, code at the 64K's; or it had the
							console's ROM on, which the core leaves out, or read what a voice is doing (ENVX, OUTX, ENDX), which the two DSPs change at other clocks of a sample */
#define SPC_DSP_READ_HOOK(time, r, value) edge |= ((r) & 14) == 8 || (r) == 0x7C
static unsigned char used[256];
#define SPC_CPU_OPCODE_HOOK(pc, op) used[op] = 1, edge |= m.rom_enabled || x > 255 || (unsigned)(GET_SP() - 3) > 0xF9 || (pc) > 0xFFFB
#include "SNES_SPC.cpp"
static SNES_SPC s;
extern "C" void ref_load(const void *d, long n) { edge = 0, memset(used, 0, sizeof used), s.init(); if (s.load_spc(d, n)) abort(); s.clear_echo(); }
extern "C" void ref_run(int samples, short *out) { s.play(samples * 2, out); }
extern "C" int ref_cpu(uint8_t **ram, int *g, uint8_t **ops)
{
	*ram = s.m.ram.ram, *ops = used;
	int v[7] = {s.m.cpu_regs.pc, s.m.cpu_regs.a, s.m.cpu_regs.x, s.m.cpu_regs.y, s.m.cpu_regs.sp, s.m.cpu_regs.psw, (int)s.m.spc_time};
	memcpy(g, v, sizeof v);
	return edge;
}
extern "C" int ref_endx(void) { return s.dsp.read(0x7C); }
