/* The second player for run_ay.sh: an .AY or .KSS in Game_Music_Emu (libgme, LGPL-2.1+; its sources in MUS_DIR, two of them given the hooks below by
 * run_ay.sh), what it writes to the chips: a line a write, "frame register value", registers $80 on the SCC's; a frame is a call of the interrupt.
 *   gme FILE TRACK FRAMES */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Ay_Emu.h"
#include "Kss_Emu.h"
int frame_no;
void hook(int r, int v) { printf("%d %02x %02x\n", frame_no, r, v & 255); }
int main(int, char **v)
{
	Ay_Emu a; Kss_Emu k; const char *e;
	FILE *f = fopen(v[1], "rb"); char m[4]; fread(m, 1, 4, f), fclose(f);
	Music_Emu *p = m[0] == 'Z' ? (Music_Emu *)&a : &k;
	p->set_sample_rate(44100), p->ignore_silence();
	if ((e = p->load_file(v[1])) || (e = p->start_track(atoi(v[2])))) return printf("%s\n", e), 1;
	for (static short b[882]; frame_no < atoi(v[3]); ) p->play(882, b);
	return 0;
}
