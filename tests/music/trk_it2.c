/* it2play for trk_check.py's tempo part: it2 TUNE SECONDS, 47,202 outputs a second, both sides as one, to stdout; its sound driver left out */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "it_music.h"
#include "it_d_rm.h"
void lockMixer(void) {} void unlockMixer(void) {} bool openMixer(int32_t rate, int32_t n) { return true; } void closeMixer(void) {}
int main(int argc, char **argv)
{
	static int16_t b[2 * 1024], m[1024];
	if (!Music_Init(47202, 1024, DRIVER_HQ) || Music_LoadFromFile(argv[1]) != LOAD_OK) return fprintf(stderr, "load fails\n"), 1;
	Music_PlaySong(0);
	for (int n = atoi(argv[2]) * 47202; n > 0; n -= 1024) {
		Music_FillAudioBuffer(b, 1024);
		for (int i = 0; i < 1024; i++) m[i] = (b[2 * i] + b[2 * i + 1]) / 2;
		fwrite(m, 2, 1024, stdout);
	}
	return 0;
}
