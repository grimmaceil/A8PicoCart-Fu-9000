/* AHX and Hively tunes: the original's player (hvl_core.c, made by mk.py) over a file that stays in flash. The original keeps every wave at
 * every filter position ready, 412,808 bytes; here a voice's wave is made when it is needed, from the table of the filter's states at each
 * wave's start (filter_thing): up to 128 values, 25 cycles each. Filtered noise, 1,920 values, is kept for as many positions as the arena holds. */
#include "common.h"

#define TEXT char
#define MAX_CHANNELS 16
#include "hvl_core.h"
#include "hvl_filter.h"
#define NOISE	1920
#define OPEN	32					/* the filter position that filters nothing */
#define ROOM	30					/* slots at most: what the 74K left by music.h can hold */
static struct hvl_tune *T;
static int8 *base, *slots;				/* triangles of 4 to 128, saws of 4 to 128, noise; the filtered noises */
static uint8 slot[64], nslots, slot_pos[ROOM + 1], next; static uint32 stamp[ROOM + 1], irq;
static uint32 left, tick, amiga;		/* outputs to the next tick and a tick, 16.16; the Amiga's clock over the rate */

static int track(const struct hvl_tune *ht, int pos, int ch) { return trk_byte(ht->ht_Positions + (pos * ht->ht_Channels + ch) * 2); }
static int trans(const struct hvl_tune *ht, int pos, int ch) { return (int8_t)trk_byte(ht->ht_Positions + (pos * ht->ht_Channels + ch) * 2 + 1); }
/* a track's step; Hively's are 1 or 5 bytes long: counted from the voice's last step on, or from the track's start. Its instrument back */
static int step_at(const struct hvl_tune *ht, struct hvl_voice *v, int t, int row, struct hvl_step *s)
{
	uint32 p = ht->ht_Track[t]; int k = 0;
	memset(s, 0, sizeof *s);
	if (!t && ht->ht_Blank) return 0;
	if (!ht->ht_Hvl) {
		p += row * 3, k = trk_byte(p + 1);
		s->stp_Note = MIN(trk_byte(p) >> 2 & 63, 60), s->stp_FX = k & 15, s->stp_FXParam = trk_byte(p + 2);
		return s->stp_Instrument = (trk_byte(p) & 3) << 4 | k >> 4;
	}
	if (v && v->vc_CurTrack == t && v->vc_CurAt && v->vc_CurRow <= row) p = v->vc_CurAt, k = v->vc_CurRow;
	for (; k < row; k++) p += trk_byte(p) == 0x3f ? 1 : 5;
	if (v) v->vc_CurTrack = t, v->vc_CurAt = p, v->vc_CurRow = row;
	if (trk_byte(p) == 0x3f) return 0;
	k = trk_byte(p + 2), s->stp_Note = MIN(trk_byte(p), 60), s->stp_FX = k >> 4, s->stp_FXb = k & 15, s->stp_FXParam = trk_byte(p + 3), s->stp_FXbParam = trk_byte(p + 4);
	return s->stp_Instrument = trk_byte(p + 1);
}
/* a performance list's entry; an old AHX file's filter toggles are left out, as AHX does */
static void entry_at(const struct hvl_tune *ht, uint32 p, int i, struct hvl_plsentry *e)
{
	int a, b, k;
	p += i * (ht->ht_Hvl ? 5 : 4), a = trk_byte(p), b = trk_byte(p + 1);
	if (ht->ht_Hvl) e->ple_FX[0] = a & 15, e->ple_FX[1] = b >> 3 & 15, e->ple_Waveform = b & 7, b = trk_byte(p + 2), p += 3;
	else {
		k = a >> 2 & 7, e->ple_FX[0] = k == 6 ? 12 : k == 7 ? 15 : k, k = a >> 5, e->ple_FX[1] = k == 6 ? 12 : k == 7 ? 15 : k;
		e->ple_Waveform = (a << 1 & 6) | b >> 7, p += 2;
	}
	e->ple_Fixed = b >> 6 & 1, e->ple_Note = b & 63;
	for (k = 0; k < 2; k++) {
		e->ple_FXParam[k] = trk_byte(p + k);
		if (!ht->ht_Hvl && !ht->ht_Version && e->ple_FX[k] == 4) e->ple_FXParam[k] &= 15;
	}
}
#include "hvl_core.c"

/* n values of a wave through the filter, each every-th of them kept: below OPEN its low pass, above its high pass; wv the wave's number in the table */
static RAMFUNC void filtered(const int8 *in, int8 *o, int n, int every, int pos, int wv)
{
	const int i = pos < OPEN ? pos - 1 : pos - OPEN - 1, freq = 25 + 9 * i;
	int mid = filter_thing[i * 45 + wv] << 8, low = filter_thing[1395 + i * 45 + wv] << 8, high, k = 1;
#define CLIP(x) if ((x) >> 16 > 127) x = 127 << 16; else if ((x) >> 16 < -128) x = -(128 << 16)
	for (; n--;) {
		high = (*in++ << 16) - mid - low; CLIP(high);
		mid += (high >> 8) * freq; CLIP(mid);
		low += (mid >> 8) * freq; CLIP(low);
		if (!--k) *o++ = (pos < OPEN ? low : high) >> 16, k = every;
	}
}
/* noise at a filter position: made once and kept, in the slot next in turn that no voice took in this tick */
static const int8 *noise(int pos)
{
	int s = slot[pos];
	if (pos == OPEN) return base + 504;
	if (!s) {
		do next = next % nslots + 1; while (stamp[next] == irq);
		s = next, slot[slot_pos[s]] = 0, slot_pos[s] = pos, slot[pos] = s;
		filtered(base + 504, slots + (s - 1) * NOISE, NOISE, 1, pos, 44);
	}
	stamp[s] = irq;
	return slots + (s - 1) * NOISE;
}
/* a wave of 4 << l values over and over: the mixer reads 640 of them, and one more to draw the line to */
static void repeat(int8 *o, int l)
{
	for (int k = 4 << l; k < 0x280; k *= 2) memcpy(o + k, o, MIN(k, 0x280 - k));
	o[0x280] = o[0];
}
static void set_audio(struct hvl_tune *ht, struct hvl_voice *v)
{
	const int l = v->vc_WaveLength, off = (4 << l) - 4;
	v->vc_VoiceVolume = v->vc_AudioVolume;
	if (v->vc_PlantPeriod) v->vc_PlantPeriod = 0, v->vc_Delta = amiga / v->vc_AudioPeriod;
	if (v->vc_NewWaveform) {
		const int8 *in = base + off + (v->vc_Waveform == 1 ? 252 : 0);
		int8 *o = v->vc_VoiceBuffer, sq[128];
		int n = 4 << l, every = 1, wv = l + (v->vc_Waveform == 1 ? 6 : 0);
		if (v->vc_Waveform == 3) v->vc_MixSource = noise(v->vc_FilterPos) + v->vc_NoiseAt;
		else {
			v->vc_MixSource = o;
			if (v->vc_Waveform == 2) memset(sq, 0x80, 128), memset(sq + 128 - v->vc_SquareX * 2, 0x7f, v->vc_SquareX * 2), in = sq, n = 128, every = 32 >> l, wv = 11 + v->vc_SquareX;
			if (v->vc_FilterPos != OPEN) filtered(in, o, n, every, v->vc_FilterPos, wv); else for (; n > 0; n -= every, in += every) *o++ = *in;
			repeat(v->vc_VoiceBuffer, l);
		}
	}
	if (v->vc_RingPlantPeriod) v->vc_RingPlantPeriod = 0, v->vc_RingDelta = amiga / v->vc_RingAudioPeriod;
	if (v->vc_RingNewWaveform) memcpy(v->vc_RingVoiceBuffer, base + off + (v->vc_RingWaveform ? 252 : 0), 4 << l), repeat(v->vc_RingVoiceBuffer, l), v->vc_RingMixSource = v->vc_RingVoiceBuffer;
}
#define ROUND	(0x280u << 16)
static RAMFUNC void mix(struct hvl_voice *v, int32_t *o, int n)
{
	const int vol = v->vc_VoiceVolume * 16;
	uint32 p = v->vc_SamplePos, d = v->vc_Delta, r = v->vc_RingSamplePos, e = v->vc_RingDelta;
	const int8 *s = v->vc_MixSource, *q = v->vc_RingMixSource;
	for (int k; n; n -= k, o += k) {
		if (p >= ROUND) p -= ROUND;
		k = MIN((ROUND - p - 1) / d + 1, n);
		if (!q) { if (!vol) ; else if (d < 65536) trk_steps((const uint8_t *)s, p, d, vol, o, k, 0xffffffffu / d); else trk_loop((const uint8_t *)s, p, d, vol, o, k, 0); p += d * k; continue; }
		if (r >= ROUND) r -= ROUND;
		k = MIN((ROUND - r - 1) / e + 1, k);
		for (int i = 0; i < k; i++, p += d, r += e) o[i] += (s[p >> 16] * q[r >> 16] >> 7) * vol;
	}
	v->vc_SamplePos = p, v->vc_RingSamplePos = r;
}
void hvl_play(int32_t *out, int n)
{
	int i, k, c;
	int32_t *o = trk_two + TRK_PAST;
	memset(o, 0, n * 8), memset(mu.wave, 0, sizeof mu.wave), mu.beat = MU_BEATS;
	for (i = 0; i < n * 2; i += k, left -= (uint32)k << 16) {
		if (left < 65536) {
			if (!(T->ht_StepWaitFrames | (T->ht_NoteNr & 3))) mu.beat |= MU_BEAT;
			irq++, hvl_play_irq(T), left += tick, mu.end |= T->ht_SongEndReached;	/* (its end, a jump back, or the stop command) */
		}
		k = MIN(n * 2 - i, (int)(left >> 16)), memset(trk_was, 0, sizeof trk_was);
		for (c = 0; c < T->ht_Channels && !mu.skip; c++) {
			mix(&T->ht_Voices[c], o + i, k);
			if (c < MU_V) trk_wave(c, o + i, i, k);
		}
	}
	if (!mu.skip) trk_half(out, n);
	for (c = 0; c < mu.voices; c++) {	/* a wave is 4 to 128 values long; noise has no pitch */
		const struct hvl_voice *v = &T->ht_Voices[c];
		mu.note[c] = v->vc_VoiceVolume && v->vc_Waveform != 3 ? mu_note((v->vc_Delta >> 3) * mu.rate >> (10 + v->vc_WaveLength)) : 0;
	}
}
/* song: 0, or one of the file's others (T->ht_SubsongNr of them) */
void hvl_song(int song)
{
	int i;
	amiga = 3546895ull * 32768 / mu.rate, tick = mu.rate * 131072u / 50 / T->ht_SpeedMultiplier;		/* (at twice the rate) */
	memset(trk_two, 0, TRK_PAST * 4);
	T->ht_PosNr = song ? trk_byte(T->ht_Subsongs + song * 2 - 2) << 8 | trk_byte(T->ht_Subsongs + song * 2 - 1) : 0;
	if ((uint16)T->ht_PosNr >= T->ht_PositionNr) T->ht_PosNr = 0;
	T->ht_PosJump = T->ht_PatternBreak = T->ht_NoteNr = T->ht_PosJumpNote = T->ht_StepWaitFrames = T->ht_SongEndReached = 0, T->ht_Tempo = 6, T->ht_GetNewPosition = 1, left = 0;
	memset(T->ht_Voices, 0, sizeof T->ht_Voices);
	for (i = 0; i < MAX_CHANNELS; i++) {
		struct hvl_voice *v = &T->ht_Voices[i];
		v->vc_Delta = v->vc_TrackOn = 1, v->vc_OverrideTranspose = 1000, v->vc_WNRandom = 0x280, v->vc_VoiceNum = i, v->vc_TrackMasterVolume = 0x40, v->vc_MixSource = v->vc_VoiceBuffer, v->vc_FilterPos = OPEN;
	}
	mu.end = 0, mu.len = 0xffff;		/* (the file doesn't say it: mu.end does) */
}
/* ram: the tune, its instruments, the waves, the filtered noises */
const char *hvl_open(uint8_t *ram, uint32_t n)
{
	struct hvl_tune *ht = T = (struct hvl_tune *)ram;
	int i, k, room, hvl = trk_byte(0) == 'H', trkl = trk_byte(10);
	uint32 p = hvl ? 16 : 14;
	if (hvl ? trk_byte(1) != 'V' || trk_byte(2) != 'L' : trk_byte(0) != 'T' || trk_byte(1) != 'H' || trk_byte(2) != 'X') return "Not an AHX or Hively tune";
	memset(ram, 0, sizeof *T + 65 * sizeof(struct hvl_instrument));
	ht->ht_Hvl = hvl, ht->ht_Version = trk_byte(3), ht->ht_Channels = hvl ? (trk_byte(8) >> 2) + 4 : 4, ht->ht_Restart = (trk_byte(8) & (hvl ? 3 : 255)) << 8 | trk_byte(9);
	ht->ht_PositionNr = (trk_byte(6) & 15) << 8 | trk_byte(7), ht->ht_SpeedMultiplier = (trk_byte(6) >> 5 & 3) + 1, ht->ht_Blank = trk_byte(6) >> 7;
	ht->ht_TrackLength = trkl, ht->ht_TrackNr = trk_byte(11), ht->ht_InstrumentNr = trk_byte(12), ht->ht_SubsongNr = trk_byte(13);
	if (ht->ht_Version > (hvl ? 1 : 2) || ht->ht_PositionNr - 1 > 999u || trkl - 1 > 63u || ht->ht_InstrumentNr > 64 || ht->ht_Channels > MAX_CHANNELS) return "The tune is broken";
	if (ht->ht_Restart >= ht->ht_PositionNr) ht->ht_Restart = ht->ht_PositionNr - 1;
	ht->ht_Subsongs = p, p += ht->ht_SubsongNr * 2, ht->ht_Positions = p, p += ht->ht_PositionNr * ht->ht_Channels * 2;
	for (i = ht->ht_Blank; i <= ht->ht_TrackNr; i++) {
		ht->ht_Track[i] = p;
		if (hvl) for (k = trkl; k--;) p += trk_byte(p) == 0x3f ? 1 : 5; else p += trkl * 3;
	}
	ht->ht_Instruments = (struct hvl_instrument *)(ht + 1);
	for (i = 1; i <= ht->ht_InstrumentNr; i++) {
		struct hvl_instrument *s = &ht->ht_Instruments[i];
		uint8 b[22];
		for (k = 0; k < 22; k++) b[k] = trk_byte(p + k);
		s->ins_Volume = b[0], s->ins_FilterSpeed = (b[1] >> 3) | (b[12] >> 2 & 0x20), s->ins_WaveLength = MIN(b[1] & 7, 5);
		s->ins_Envelope = (struct hvl_envelope){ b[2], b[3], b[4], b[5], b[6], b[7], b[8] };
		s->ins_FilterLowerLimit = b[12] & 0x7f, s->ins_VibratoDelay = b[13], s->ins_HardCutReleaseFrames = b[14] >> 4 & 7, s->ins_HardCutRelease = b[14] >> 7, s->ins_VibratoDepth = b[14] & 15;
		s->ins_VibratoSpeed = b[15], s->ins_SquareLowerLimit = b[16], s->ins_SquareUpperLimit = b[17], s->ins_SquareSpeed = b[18], s->ins_FilterUpperLimit = b[19] & 0x3f;
		s->ins_PList.pls_Speed = b[20], s->ins_PList.pls_Length = b[21], s->ins_PList.pls_At = p + 22, p += 22 + b[21] * (hvl ? 5 : 4);
	}
	base = (int8 *)(ht->ht_Instruments + ht->ht_InstrumentNr + 1), slots = base + 504 + NOISE;
	for (i = 0; i < 6; i++) hvl_GenTriangle(base + (4 << i) - 4, 4 << i), hvl_GenSawtooth(base + 252 + (4 << i) - 4, 4 << i);
	hvl_GenWhiteNoise(base + 504, NOISE);
	room = ((int8 *)ram + n - slots) / NOISE;
	if (room <= ht->ht_Channels) return "Too big for the cart's memory";	/* (a slot more than the voices, or noise() finds none) */
	nslots = MIN(room, ROOM);
	p = trk_byte(4) << 8 | trk_byte(5);		/* the names: the tune's first */
	for (i = 0; i < (int)sizeof mu.title - 1 && (mu.title[i] = trk_byte(p + i)); i++) ;
	mu.title[i] = mu.author[0] = 0, trk_kind(hvl ? "HVL" : "AHX", ht->ht_Channels);
	mu.songs = MIN(ht->ht_SubsongNr + 1, 255), mu.song = 0, mu.voices = MIN(ht->ht_Channels, MU_V);
	return 0;
}
