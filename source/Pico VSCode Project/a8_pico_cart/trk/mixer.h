/* In place of libxmp's: a voice as trk_mix.c plays it, the calls virtual.c and player.c make unchanged */
#ifndef LIBXMP_MIXER_H
#define LIBXMP_MIXER_H
#define C4_PERIOD	428.0
#define PAN_SURROUND	0x8000
#define SMIX_NUMVOC	128
#define ANTICLICK_SHIFT	3
#define FILTER_SHIFT	16
#define DSP_EFFECT_CUTOFF	0x02
#define DSP_EFFECT_RESONANCE	0x03
#define DSP_EFFECT_FILTER_A0	0xb0
#define DSP_EFFECT_FILTER_B0	0xb1
#define DSP_EFFECT_FILTER_B1	0xb2

enum { VOICE_RELEASE = 1, ANTICLICK = 2, SAMPLE_LOOP = 4, VOICE_REVERSE = 8, VOICE_BIDIR = 16, SAMPLE_QUEUED = 32, SAMPLE_PAUSED = 64, VOICE_ACTIVE = 128, VOICE_RUNS = 256 };

/* a packed sample's place: at = the next sample to unpack, s its running sum (IT 2.15: s2 the second one), IT's bit place and width */
struct trk_dec { int at; short s, s2; uint32 bit, next; short w; signed char last[2]; char kept; };	/* last: the two samples before at, as played, if kept */
struct mixer_voice {
	short chn, root, note, pan, ins, smp, queued, act, key;
	unsigned short flags;
	int vol, mv;		/* the player's volume; with the mix volume */
	float period;
	int pos, frac, step;	/* in the sample: whole, 16 bits of a sample; a step in 16.16 */
	int pos0, start, end;
	int a0, b1, y1, y2;	/* IT's filter */
	unsigned char cutoff, resonance;
	struct trk_dec d;
};

int	libxmp_mixer_on(struct context_data *, int, int, int);
void	libxmp_mixer_off(struct context_data *), libxmp_mixer_setvol(struct context_data *, int, int), libxmp_mixer_seteffect(struct context_data *, int, int, int),
	libxmp_mixer_setpan(struct context_data *, int, int), libxmp_mixer_softmixer(struct context_data *), libxmp_mixer_reset(struct context_data *),
	libxmp_mixer_setpatch(struct context_data *, int, int, int), libxmp_mixer_queuepatch(struct context_data *, int, int),
	libxmp_mixer_voicepos(struct context_data *, int, double, int), libxmp_mixer_setnote(struct context_data *, int, int),
	libxmp_mixer_setperiod(struct context_data *, int, double), libxmp_mixer_release(struct context_data *, int, int), libxmp_mixer_reverse(struct context_data *, int, int);
int	libxmp_mixer_numvoices(struct context_data *, int), libxmp_mixer_get_ticksize(int freq, double time_factor, double rrate, int bpm);
double	libxmp_mixer_getvoicepos(struct context_data *, int);
#endif
