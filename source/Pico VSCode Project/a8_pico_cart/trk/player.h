#ifndef LIBXMP_PLAYER_H
#define LIBXMP_PLAYER_H

#include "lfo.h"

/* Quirk control */
#define HAS_QUIRK(x)	(m->quirk & (x))

/* Channel flag control */
#define SET(f)		SET_FLAG(xc->flags,(f))
#define RESET(f) 	RESET_FLAG(xc->flags,(f))
#define TEST(f)		TEST_FLAG(xc->flags,(f))

/* Persistent effect flag control */
#define SET_PER(f)	SET_FLAG(xc->per_flags,(f))
#define RESET_PER(f)	RESET_FLAG(xc->per_flags,(f))
#define TEST_PER(f)	TEST_FLAG(xc->per_flags,(f))

/* Note flag control */
#define SET_NOTE(f)	SET_FLAG(xc->note_flags,(f))
#define RESET_NOTE(f)	RESET_FLAG(xc->note_flags,(f))
#define TEST_NOTE(f)	TEST_FLAG(xc->note_flags,(f))

struct retrig_control {
	int s;
	int m;
	int d;
};

/* The following macros are used to set the flags for each channel */
#define VOL_SLIDE	(1 << 0)
#define PAN_SLIDE	(1 << 1)
#define TONEPORTA	(1 << 2)
#define PITCHBEND	(1 << 3)
#define VIBRATO		(1 << 4)
#define TREMOLO		(1 << 5)
#define FINE_VOLS	(1 << 6)
#define FINE_BEND	(1 << 7)
#define OFFSET		(1 << 8)
#define TRK_VSLIDE	(1 << 9)
#define TRK_FVSLIDE	(1 << 10)
#define NEW_INS		(1 << 11)
#define NEW_VOL		(1 << 12)
#define VOL_SLIDE_2	(1 << 13)
#define NOTE_SLIDE	(1 << 14)
#define FINE_NSLIDE	(1 << 15)
#define NEW_NOTE	(1 << 16)
#define FINE_TPORTA	(1 << 17)
#define RETRIG		(1 << 18)
#define PANBRELLO	(1 << 19)
#define GVOL_SLIDE	(1 << 20)
#define TEMPO_SLIDE	(1 << 21)
#define VENV_PAUSE	(1 << 22)
#define PENV_PAUSE	(1 << 23)
#define FENV_PAUSE	(1 << 24)
#define FINE_VOLS_2	(1 << 25)
#define KEY_OFF		(1 << 26)	/* for IT release on envloop end */
#define TREMOR		(1 << 27)	/* for XM tremor */
#define MIDI_MACRO	(1 << 28)	/* IT midi macro */
#define NEW_LIST	(1 << 29)	/* MED: FX_MED_LIST in this row */

#define NOTE_FADEOUT	(1 << 0)
#define NOTE_ENV_RELEASE (1 << 1)	/* envelope sustain loop release */
#define NOTE_END	(1 << 2)
#define NOTE_CUT	(1 << 3)
#define NOTE_ENV_END	(1 << 4)
#define NOTE_SAMPLE_END	(1 << 5)
#define NOTE_SET	(1 << 6)	/* for IT portamento after keyoff */
#define NOTE_SUSEXIT	(1 << 7)	/* for delayed envelope release */
#define NOTE_KEY_CUT	(1 << 8)	/* note cut with XMP_KEY_CUT event */
#define NOTE_GLISSANDO	(1 << 9)
#define NOTE_SAMPLE_RELEASE (1 << 10)	/* sample sustain loop release */

/* Most of the time, these should be set/reset together. */
#define NOTE_RELEASE	(NOTE_ENV_RELEASE | NOTE_SAMPLE_RELEASE)

/* Note: checking the data pointer for samples should be good enough to filter
 * broken samples, since libxmp_load_sample will always allocate it for valid
 * samples of >0 length and bound the loop values for these samples. */
#define IS_VALID_INSTRUMENT(x) ((uint32)(x) < mod->ins && mod->xxi[(x)].nsm > 0)
#define IS_VALID_INSTRUMENT_OR_SFX(x) (((uint32)(x) < mod->ins && mod->xxi[(x)].nsm > 0) || (smix->ins > 0 && (uint32)(x) < mod->ins + smix->ins))
#define IS_VALID_SAMPLE(x) ((uint32)(x) < mod->smp && mod->xxs[(x)].data)
#define IS_VALID_NOTE(x) ((uint32)(x) < XMP_MAX_KEYS)

struct instrument_vibrato {
	int phase;
	short sweep;
};

struct channel_data {
	int flags;		/* Channel flags */
	int per_flags;		/* Persistent effect channel flags */
	short note_flags;		/* Note release, fadeout or end */
	short note;		/* Note number */
	short key;		/* Key number */
	double period;		/* Amiga or linear period */
	double per_adj;		/* MED period/pitch adjustment factor hack */
	short finetune;		/* Guess what */
	short ins;		/* Instrument number */
	short old_ins;		/* Last instrument */
	short smp;		/* Sample number */
	short mastervol;		/* Master vol -- for IT track vol effect */
	short delay;		/* Note delay in frames */
	short keyoff;		/* Key off counter */
	int fadeout;		/* Current fadeout (release) value */
	int ins_fade;		/* Instrument fadeout value */
	short volume;		/* Current volume */
	short gvl;		/* Global volume for instrument for IT */

	short rvv;		/* Random volume variation */
	short rpv;		/* Random pan variation */

	uint8 split;		/* Split channel */
	uint8 pair;		/* Split channel pair */

	short v_idx;		/* Volume envelope index */
	short p_idx;		/* Pan envelope index */
	short f_idx;		/* Freq envelope index */

	short key_porta;		/* Key number for portamento target
				 * -- needed to handle IT portamento xpo */
	struct {
		struct lfo lfo;
		short memory;
	} vibrato;

	struct {
		struct lfo lfo;
		short memory;
	} tremolo;

#ifndef LIBXMP_CORE_DISABLE_IT
	struct {
		struct lfo lfo;
		short memory;
	} panbrello;
#endif

	struct {
        	int8 val[16];	/* 16 for Smaksak MegaArps */
		short size;
		short count;
		short memory;
	} arpeggio;

	struct {
		struct lfo lfo;
		short sweep;
	} insvib;

	struct {
		int val;
		int val2;	/* For fx9 bug emulation */
		short memory;
	} offset;

	struct {
		int val;	/* Retrig value */
		short count;	/* Retrig counter */
		short type;	/* Retrig type */
		short limit;	/* Number of retrigs */
	} retrig;

	struct {
#define TREMOR_SUPPRESS	0x40	/* Ignore tremor state until next update (FT2) */
#define TREMOR_ON	0x80
		uint8 up,down;	/* Tremor value */
		uint8 count;	/* Tremor counter */
		uint8 memory;	/* Tremor memory */
	} tremor;

	struct {
		short slide;	/* Volume slide value */
		short fslide;	/* Fine volume slide value */
		short slide2;	/* Volume slide value */
		short memory;	/* Volume slide effect memory */
#ifndef LIBXMP_CORE_DISABLE_IT
		short fslide2;
		short memory2;	/* Volume slide effect memory */
#endif
#ifndef LIBXMP_CORE_PLAYER
		short target;	/* Target for persistent volslide */
#endif
	} vol;

	struct {
		short up_memory;	/* Fine volume slide up memory (XM) */
		short down_memory;/* Fine volume slide up memory (XM) */
	} fine_vol;

	struct {
		short slide;	/* Global volume slide value */
		short fslide;	/* Fine global volume slide value */
		short memory;	/* Global volume memory is saved per channel */
	} gvol;

	struct {
		short slide;	/* Track volume slide value */
		short fslide;	/* Track fine volume slide value */
		short memory;	/* Track volume slide effect memory */
	} trackvol;

	struct {
		short slide;	/* Frequency slide value */
		double fslide;	/* Fine frequency slide value */
		short memory;	/* Portamento effect memory */
		short down_memory;/* Portamento down effect memory (XM) */
	} freq;

	struct {
		double target;	/* Target period for tone portamento */
		short dir;	/* Tone portamento up/down direction */
		short slide;	/* Delta for tone portamento */
		short memory;	/* Tone portamento effect memory */
		short note_memory;/* Tone portamento note memory (ULT) */
	} porta;

	struct {
		short up_memory;	/* FT2 has separate memories for these */
		short down_memory;/* cases (see Porta-LinkMem.xm) */
		short xf_up_memory;
		short xf_down_memory;
	} fine_porta;

	struct {
		int val;	/* Current pan value */
		short slide;	/* Pan slide value */
		short fslide;	/* Pan fine slide value */
		short memory;	/* Pan slide effect memory */
		short surround;	/* Surround channel flag */
	} pan;

	struct {
		short speed;
		short count;
		int pos;
	} invloop;

#ifndef LIBXMP_CORE_DISABLE_IT
	struct {
		short slide;	/* IT tempo slide */
	} tempo;

	struct {
		short cutoff;	/* IT filter cutoff frequency */
		short resonance;	/* IT filter resonance */
		short envelope;	/* IT filter envelope */
		short can_disable;/* IT hack: allow disabling for cutoff 127 */
	} filter;

	struct {
		float val;	/* Current macro effect (use float for slides) */
		float target;	/* Current macro target (smooth macro) */
		float slide;	/* Current macro slide (smooth macro) */
		short active;	/* Current active parameterized macro */
		short finalvol;	/* Previous tick calculated volume (0-0x400) */
		short notepan;	/* Previous tick note panning (0x80 center) */
	} macro;
#endif

#ifndef LIBXMP_CORE_PLAYER
	struct {
		short slide;	/* PTM note slide amount */
		short fslide;	/* OKT fine note slide amount */
		short speed;	/* PTM note slide speed */
		short count;	/* PTM note slide counter */
	} noteslide;

	void *extra;
#endif

	struct xmp_event delayed_event;
	short delayed_ins;	/* IT save instrument emulation */
	short key_memory;		/* Previous key (XM) */

	short info_period;	/* Period */
	short info_pitchbend;	/* Linear pitchbend */
	short info_position;	/* Position before mixing */
	short info_finalvol;	/* Final volume including envelopes */
	short info_finalpan;	/* Final pan including envelopes */
};

LIBXMP_BEGIN_DECLS

void	libxmp_process_fx	(struct context_data *, struct channel_data *,
				 int, const struct xmp_event *, int);
void	libxmp_filter_setup	(int, int, int, int*, int*, int *);
int	libxmp_read_event	(struct context_data *, const struct xmp_event *, int);

void	libxmp_process_pattern_loop	(struct context_data *,
	struct flow_control *f, int, int, int);
void	libxmp_process_pattern_jump	(struct context_data *,
	struct flow_control *f, int);
void	libxmp_process_pattern_break	(struct context_data *,
	struct flow_control *f, int);
void	libxmp_process_line_jump	(struct context_data *,
	struct flow_control *f, int, int);

/* For virt_pastnote() */
void	libxmp_player_set_release	(struct context_data *, int);
void	libxmp_player_set_fadeout	(struct context_data *, int);

LIBXMP_END_DECLS

#endif /* LIBXMP_PLAYER_H */
