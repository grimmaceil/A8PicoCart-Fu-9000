#!/usr/bin/env python3
"""mk.py LIBXMP HIVELYTRACKER [OUT]: the files of this folder that are upstream's (UPSTREAM.md), from clean clones at the two commits; OUT: this folder.
Every change to them is a line here, never an edit by hand: a replacement whose count is off (upstream moved) stops the script. tests/music/run_trk.sh
runs it again and compares."""
import re, os, sys
UP, HV, OUT = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else os.path.dirname(os.path.abspath(__file__))
FILES = """player.c read_event.c effects.c virtual.c lfo.c period.c flow.c filter.c med_extras.c rng.c scan.c load_helpers.c
	common.h effects.h extras.h lfo.h med_extras.h period.h player.h rng.h virtual.h""".split()
LOAD = 'mod_load.c st_load.c xm_load.c s3m_load.c it_load.c mmd_common.c mmd1_load.c mmd3_load.c med4_load.c common.c it.h loader.h med.h mod.h s3m.h xm.h'.split()
os.makedirs(OUT + '/loaders', exist_ok=True)
# LF line ends; an e-mail address has 'at' for its sign: tests/check_private.py lets none into the repository
rd = lambda f: re.sub(r'(?<=[\w.])@(?=[\w-]+\.)', ' at ', open(f, encoding='latin-1', newline='').read().replace('\r', ''))
def wr(f, s): open(f'{OUT}/{f}', 'w', encoding='latin-1', newline='').write(s)
for f in FILES: wr(f, rd(f'{UP}/src/{f}'))
for f in LOAD: wr(f'loaders/{f}', rd(f'{UP}/src/loaders/{f}'))
wr('xmp.h', rd(UP + '/include/xmp.h')); wr('LICENSE', rd(UP + '/docs/COPYING')); wr('LICENSE.hively', rd(HV + '/LICENSE'))
def ed(f, *subs):
    s = rd(f'{OUT}/{f}')
    for old, new, *n in subs:
        n = n[0] if n else 1
        if isinstance(old, re.Pattern): s, c = old.subn(new, s)
        else: c = s.count(old); s = s.replace(old, new)
        if c != n and n >= 0: sys.exit(f'{f}: {c} of {n}: {old if isinstance(old, str) else old.pattern}')
    wr(f, s)
R = lambda p, f=re.S | re.M: re.compile(p, f)
cut = lambda a, b, w='': (R(re.escape(a) + r'.*?(?=' + re.escape(b) + ')'), w)

# --- the structures: names out, bytes and shorts, positions in the file in place of memory
ed('xmp.h',
  (R(r'struct xmp_pattern \{.*?\};'), 'struct xmp_pattern { unsigned pos; unsigned short rows; unsigned char fmt, head; };	/* where it is in the file; 0: empty. head: XM, its fixed header */'),
  (R(r'struct xmp_track \{.*?\};'), ''),
  ('struct xmp_pattern **xxp;', 'struct xmp_pattern *xxp;'), ('	struct xmp_track **xxt;		/* Tracks */\n', ''),
  (R(r'^struct xmp_envelope \{.*?^\};'), lambda k: k.group(0).replace('\tint ', '\tshort ')),
  ('short data[XMP_MAX_ENV_POINTS * 2];', 'short *data;'),
  (R(r'\tint (vol|gvl|pan|xpo|fin|vsw|sid);(\s+/\* (?:Default v|Global volume \*/\n#define|Pan|Trans|Finetune|Vibrato|Sample number))'), r'	short \1;\2', 7),
  (R(r'\tint (vwf|vde|vra|nna|dct|dca|ifc|ifr);'), r'	unsigned char \1;', 8),
  ('	int rvv;			/* Random', '	unsigned short rvv;		/* Random'),
  ('	char name[32];			/* Instrument name */\n	int vol;			/* Instrument volume */\n	int nsm;', '	short vol;\n	short nsm;'),
  (R(r'struct \{\n\tunsigned char ins;.*?\} map\[XMP_MAX_KEYS\];'.replace('\\n\\t', '\\n\\t\\t')), 'struct xmp_map *map;'),
  ('struct xmp_instrument {', 'struct xmp_map { unsigned char ins; signed char xpo; };	/* a key: which of the samples, its transpose */\nstruct xmp_instrument {'),
  ('	char name[32];			/* Sample name */\n', ''),
  ('	int flg;			/* Flags */\n	unsigned char *data;		/* Sample data */', '	unsigned short flg;		/* Flags */\n	unsigned char kind;		/* trk.h, TRK_ */\n	unsigned data;			/* where it is in the file; 0: none */\n	void *ck;			/* trk_mix.c: restart points of a packed one */'),
  ('#define XMP_NAME_SIZE		64', '#define XMP_NAME_SIZE		32'))
ed('common.h',
  ('#define LIBXMP_PAULA_SIMULATOR', ''), (R(r'^#define TRACK_NUM.*?\n#define EVENT.*?\n'), '#define EVENT(a,c,r)	(*trk_event(m, (a), (c), (r)))\n'),
  ('	double c5spd;\n', '	float c5spd;\n'), ('#define MAX_SEQUENCES		255', '#define MAX_SEQUENCES		32'), ('	int compare_vblank;\n};', '	int compare_vblank;\n	int trk[5];	/* MED: transpose, bpm on, its length, 8 channels, hex volumes */\n};'),
  (R(r'struct ord_data \{.*?\};'), 'struct ord_data { float time; short speed, bpm, gvl, start_row; int st26_speed; };'))
ed('player.h', (R(r'^struct channel_data \{.*?^\};'), lambda m: re.sub(r'\bint (note|key|finetune|ins|old_ins|smp|mastervol|delay|keyoff|volume|gvl|rvv|rpv|v_idx|p_idx|f_idx|key_porta|memory|size|count|sweep|type|limit|slide2?|fslide2?|memory2|target|up_memory|down_memory|xf_up_memory|xf_down_memory|dir|note_memory|surround|speed|cutoff|resonance|envelope|can_disable|active|finalvol|notepan|delayed_ins|key_memory|note_flags|info_\w+);', r'short \1;', m.group(0))),
  (R(r'\tint phase;\n\tint sweep;'), '	int phase;\n	short sweep;'), ('mod->xxs[(x)].data != NULL', 'mod->xxs[(x)].data'))
ed('period.h', ('libxmp_c2spd_to_note	(int, int *, int *);', 'libxmp_c2spd_to_note	(int, short *, short *);'))
ed('period.c', ('libxmp_c2spd_to_note(int c2spd, int *n, int *f)', 'libxmp_c2spd_to_note(int c2spd, short *n, short *f)'))
ed('lfo.h', (R(r'\tint (type|rate|depth|phase);'), r'	short \1;', 4))

# --- the player: rows through trk_event, nothing written into a sample (EFx)
# MED's command E, which libxmp leaves out: a synth sound's waveform list goes on from that line, a new note's too (its own player, proplayer.a, f_0e)
ed('effects.h', ('#define FX_MED_HOLD', '#define FX_MED_LIST	0x94	/* the waveform list\'s next line */\n#define FX_MED_HOLD'))
ed('player.h', ('#define MIDI_MACRO	(1 << 28)	/* IT midi macro */\n', '#define MIDI_MACRO	(1 << 28)	/* IT midi macro */\n#define NEW_LIST	(1 << 29)	/* MED: FX_MED_LIST in this row */\n'))
ed('med_extras.c', ('			ce->wp = ce->wc = ce->ww = 0;', '			if (!TEST(NEW_LIST)) ce->wp = 0;\n			ce->wc = ce->ww = 0;'),
  ('	switch (fxt) {\n', '	switch (fxt) {\n	case FX_MED_LIST:\n		MED_CHANNEL_EXTRAS(*xc)->wp = fxp, SET(NEW_LIST);\n		break;\n'), ('mod->xxt[TRACK_NUM(pat, chn)]->rows', 'mod->xxp[pat].rows'), ('(int8)xxs->data[ce->env_idx]', '(int8)trk_byte(xxs->data + ce->env_idx)'))
ed('player.c', ('mod->xxt[TRACK_NUM(pat, chn)]->rows', 'mod->xxp[pat].rows'), (R(r'mod->xxp\[(mod->xxo\[p->ord\]|info->pattern)\]->rows'), r'mod->xxp[\1].rows', 3),
  ('xxs->data == NULL', '!xxs->data'), ('xxs->data[lps + xc->invloop.pos] ^= 0xff;', ''),
  (R(r'\nint xmp_play_buffer\(.*'), '\n'))
ed('scan.c', ('#include "far_extras.h"\n', ''), (R(r'->xxp\[pat\]->rows'), '->xxp[pat].rows', 5), ('tracks[chn] = mod->xxt[TRACK_NUM(pat, chn)];', ''), ('if (row >= tracks[chn]->rows)\n		    continue;', ''),
  ('event = &tracks[chn]->event[row];', 'event = &EVENT(pat, chn, row);'), (R(r'^\s*(const )?struct xmp_track \*tracks\[.*?\n'), '\n'),
  ('    if (HAS_FAR_MODULE_EXTRAS(ctx->m)) {', '#if 0\n    if (HAS_FAR_MODULE_EXTRAS(ctx->m)) {'), ('				   &far_tempo_fine, &speed, &bpm);\n    }', '				   &far_tempo_fine, &speed, &bpm);\n    }\n#endif'),
  ('		if (f1 == FX_FAR_TEMPO || f1 == FX_FAR_F_TEMPO) {', '#if 0\n		if (f1 == FX_FAR_TEMPO || f1 == FX_FAR_F_TEMPO) {'), ('		/* ULT tempo processing */', '#endif\n		/* ULT tempo processing */'))
ed('load_helpers.c', (cut('/*\n * Handle special "module quirks"', '#endif /* LIBXMP_CORE_PLAYER */')), ('	module_quirks(ctx);\n', ''),
  ('mod->xxp == NULL || mod->xxt == NULL', 'mod->xxp == NULL'), (cut('		if (pat_idx < mod->pat && !mod->xxp[pat_idx]) {', '		pat = pat_idx')), ('NULL : mod->xxp[pat_idx]', 'NULL : &mod->xxp[pat_idx]'))
ed('virtual.c', (R(r'^\tanticlick_[lr] = vi->s\w+;\n'), '', 2), (R(r'^\tvi->s(left|right) = anticlick_[lr];\n'), '', 2), (R(r'^\tint anticlick_l.*?\n'), '', -1))

# --- the loaders: note where rows and samples are, unpack nothing
ed('loaders/loader.h', ('#include "../format.h"\n', ''), (R(r'^void\s+libxmp_schism_tracker_string.*?\n'), ''), (R(r'^void\s+libxmp_set_type.*?\n'), ''), (R(r'^char\s+\*libxmp_instrument_name.*?\n'), '#define libxmp_instrument_name(m, i, r, n) ((void)0)\n'),
  (R(r'^int\s+libxmp_alloc_track\w*\s*\(.*?;\n'), '', 2))
ed('loaders/common.c', ('->xxt = (struct xmp_track **) calloc(mod->trk, sizeof(struct xmp_track *));\n	if (mod->xxt == NULL)\n		return -1;', '->xxp = 0;'),
  ('(struct xmp_pattern **) calloc(mod->pat, sizeof(struct xmp_pattern *))', '(struct xmp_pattern *) calloc(mod->pat, sizeof(struct xmp_pattern))'),
  (R(r'mod->xxp\[num\] != NULL\)\n\t\treturn -1;.*?return -1;'), '0)\n		return -1;'), (cut('int libxmp_alloc_track(', 'int libxmp_alloc_pattern_tracks(')),
  ('mod->xxp[num]->rows', 'mod->xxp[num].rows', 2), (R(r'\tif \(libxmp_alloc_tracks_in_pattern\(mod, num\) < 0\)\n\t\treturn -1;\n'), '', 2),
  (R(r'^char \*libxmp_instrument_name.*?^\}\n'), ''), (R(r'^#ifndef LIBXMP_CORE_PLAYER\n/\* libxmp_check_filename_case.*?(?=^void libxmp_apply_mpt_preamp)'), ''), (R(r'(^\tm->mvol = \(m->mvol \* 96\).*?;\n).*'), r'\1}\n'),
  (R(r'^#include (<(dirent|sys/types)\.h>|"(\.\./path|xmp)\.h")\n'), '', 4),
  ('	if (mod->smp > 0) {\n		int i;', '	for (int i = 0; i < mod->ins; i++) mod->xxi[i].map = (struct xmp_map *)trk_nomap, mod->xxi[i].aei.data = mod->xxi[i].pei.data = mod->xxi[i].fei.data = (short *)trk_nomap;\n	if (mod->smp > 0) {\n		int i;'))
ed('loaders/mod_load.c', ('#include "../path.h"\n', ''), (R(r'\tif \(libxmp_alloc_pattern_tracks\(mod, i, 64\) < 0\)'), '	mod->xxp[i].pos = hio_tell(f);\n	if (libxmp_alloc_pattern_tracks(mod, i, 64) < 0)'),
  (R(r'^\tmod_event = patbuf;\n\tfor \(j = 0; j < 64; j\+\+\) \{\n\t    for \(k = 0; k < mod->chn; k\+\+\) \{\n\t\tevent = &EVENT.*?^\t\}\n'), '	mod->xxp[i].fmt = tracker_id == TRACKER_PROBABLY_NOISETRACKER || tracker_id == TRACKER_NOISETRACKER ? TRKP_NT : TRKP_PT;\n'),
  (R(r'\tif \(ptsong\) \{\n\t    HIO.*?\n\t\} else \{\n'), '	if (ptsong) return -1;	/* (its samples are other files) */\n	{\n'))
ed('loaders/st_load.c', ('		if (libxmp_alloc_pattern_tracks(mod, i, 64) < 0)', '		mod->xxp[i].pos = hio_tell(f), mod->xxp[i].fmt = TRKP_PT;\n		if (libxmp_alloc_pattern_tracks(mod, i, 64) < 0)'),
  ('event = &EVENT(i, j % 4, j / 4);\n			libxmp', 'event = &ev;\n			libxmp'), ('	struct xmp_event *event;\n', '	struct xmp_event *event, ev;\n'),
  (R(r'\t\t\tfor \(j = 0; j < \(64 \* 4\); j\+\+\) \{\n\t\t\t\tevent = &EVENT.*?^\t\t\t\}\n'), '			mod->xxp[i].fmt = TRKP_UST;\n'), ('strncpy((char *)xxi->name, (char *)mh.ins[i].name, 22);', ''))
ed('loaders/xm_load.c',
  (R(r'^static int load_xm_pattern\(.*?(?=\txph\.length)'), 'static int load_xm_pattern(struct module_data *m, int num, int version, HIO_HANDLE *f)\n{\n	const int headsize = version > 0x0102 ? 9 : 8;\n	struct xmp_module *mod = &m->mod;\n	struct xm_pattern_header xph;\n	int r;\n\n'),
  (R(r'\tsize = xph\.datasize;\n.*?(?=^err:)'), '	mod->xxp[num].pos = hio_tell(f) - xph.length, mod->xxp[num].head = headsize, mod->xxp[num].fmt = TRKP_XM;\n	hio_seek(f, xph.datasize, SEEK_CUR);\n	return 0;\n}\n#include "row_xm.h"\n#if 0\n'),
  (R(r'^err:\n\treturn -1;\n\}\n\nstatic int load_patterns'), 'err:\n#endif\n\nstatic int load_patterns'), (R(r'goto err;'), 'return -1;', -1),
  (R(r'\tif \(\(patbuf = .*?\n\t\}\n'), ''), ('version, patbuf, f)', 'version, f)'), ('	uint8 *patbuf;\n	int i, j;', '	int i;'),
  (R(r'\t\/\* Alloc one extra pattern \*\/\n\t\{.*?\n\t\}\n\n\tfree\(patbuf\);\n\treturn 0;\n\nerr:\n\tfree\(patbuf\);\n\treturn -1;'), '	mod->xxp[i].rows = 64;	/* the extra one */\n	return 0;'),
  (R(r'^#ifndef LIBXMP_CORE_PLAYER\n#define MAGIC_OGGS.*?(?=^static int load_instruments)'), ''), (R(r'^#ifndef LIBXMP_CORE_PLAYER\n\t+if \(is_ogg_sample.*?^#endif\n'), ''), ('#include "vorbis.h"', ''),
  (R(r'\t\t\t\tmemcpy\(xxi->([ap])ei\.data, xi\.([vp])_env, xxi->[ap]ei\.npt \* 4\);'), r'				xxi->\1ei.data = malloc(xxi->\1ei.npt * 4), memcpy(xxi->\1ei.data, xi.\2_env, xxi->\1ei.npt * 4);', 2),
  ('			for (j = 12; j < 108; j++) {', '			trk_newmap(xxi);\n			for (j = 12; j < 108; j++) {'), ('					xxi->map[j].ins = 0xff;\n			}\n', '					xxi->map[j].ins = 0xff;\n			}\n			trk_sharemap(mod, i);\n'),
  ('libxmp_copy_adjust(xxs->name, xsh[j].name, 22);', ''), ('mod->smp = MAX_SAMPLES;', 'mod->smp = xm_samples(hio_tell(f), mod->ins, version);'), ('mod->smp * 3 / 2', 'mod->smp + 16'),
  ('snprintf(tracker_name, 21, "%-20.20s", xfh.tracker);', 'memcpy(tracker_name, xfh.tracker, 20), tracker_name[20] = 0;'))
ed('loaders/s3m_load.c', (R(r'\t\tr = 0;\n\t\tpat_len = hio_read16l\(f\) - 2;\n.*?(?=\n\tD_\(D_INFO "Stereo enabled)'), '		mod->xxp[i].pos = hio_tell(f), mod->xxp[i].fmt = TRKP_S3M;\n	}\n'),
  ('static int s3m_load(struct module_data *m, HIO_HANDLE * f, const int start)\n{', '#include "row_s3m.h"\nstatic int s3m_load(struct module_data *m, HIO_HANDLE * f, const int start)\n{'))
ed('loaders/it_load.c',
  (R(r'^static int load_it_pattern\(.*?^\}\n'), '#include "row_it.h"\n'), ('			ei->data[i * 2] = env->node[i].x;', '			if (!i) ei->data = malloc(ei->npt * 4);\n			ei->data[i * 2] = env->node[i].x;'),
  ('	for (xxi->aei.npt = k; k--;) {', '	if (k) xxi->aei.data = malloc(k * 4);\n	for (xxi->aei.npt = k; k--;) {'), ('j < env.num; j++)', 'j < env.num && env.num <= 25; j++)', 2),
  (R(r'\tfor \(k = j = 0; j < (XMP_MAX_KEYS|120); j\+\+\) \{'), r'	trk_newmap(xxi);\n	for (k = j = 0; j < \1; j++) {', 2), (R(r'libxmp_copy_adjust\(xx[is]->name, .*?\);'), '', 3), (R(r'(load_(old|new)_it_instrument\(xxi, f\) < 0\) \{.*?\n\t+\}\n)'), r'\1		trk_sharemap(mod, i);\n', 2),
  (R(r'^static void \*unpack_it_sample.*?^\}\n'), ''), (R(r'\t\t\tdecbuf = unpack_it_sample.*?\t\t\tfree\(decbuf\);\n(?=\t\t\} else)'), '			if (libxmp_load_sample(m, f, cvt | (ish.convert & IT_CVT_DIFF ? TRK_LOAD_215 : TRK_LOAD_214), &mod->xxs[i], NULL) < 0)\n				return -1;\n'),
  ('			void *decbuf;\n			int samples = xxs->len;\n			int ret;', '			int samples = xxs->len;'),
  (R(r'\t/\* This buffer should be able.*?(?=\tfor \(i = 0; i < mod->smp)'), ''), (R(r'\t\tif \(hio_read\(patbuf, 1, pat_len, f\).*?\t\tend = patbuf \+ pat_len;'), '		pos = hio_tell(f), end = pos + pat_len;'),
  ('	uint8 *pos;\n	uint8 *end;\n	int new_fx', '	uint32 pos, end;\n	int new_fx'), ('int b = *(pos++);', 'int b = trk_byte(pos++);'), ('mask[c] = *(pos++) & 0x0f;', 'mask[c] = trk_byte(pos++) & 0x0f;'),
  (R(r'\t\tif \(libxmp_alloc_pattern\(mod, i\) < 0\) \{\n\t\t\tgoto err4;\n\t\t\}\n\n'), ''),
  (R(r'\t\t\tmod->xxp\[i\]->rows = 64;.*?\t\t\tcontinue;'), '			mod->xxp[i].rows = 64;\n			continue;'),
  (R(r'\t\tif \(load_it_pattern\(.*?\n\t\t\}\n'), '		mod->xxp[i].rows = (hio_read16l(f), hio_read16l(f)), mod->xxp[i].pos = start + pp_pat[i], mod->xxp[i].fmt = new_fx ? TRKP_ITN : TRKP_IT;\n'),
  (R(r'\tif \(sample_mode\) \{\n\t\tmod->xxi\[i\]\.sub = '), '	if (sample_mode) {\n		mod->xxi[i].sub = '))
mmd = lambda v: [('	if ((patbuf = (uint8 *)malloc(mod->chn * max_lines * 4)) == NULL) {\n		goto err_cleanup;\n	}\n', '	m->trk[0] = song.playtransp, m->trk[1] = bpm_on, m->trk[2] = bpmlen, m->trk[3] = med_8ch, m->trk[4] = hexvol;\n'),
  (R(r'\t\tif \(libxmp_alloc_pattern_tracks_long'), '		mod->xxp[i].pos = start + blockarr[i], mod->xxp[i].fmt = ' + v + ';\n		if (libxmp_alloc_pattern_tracks_long'),
  (R(r'\t\tpos = patbuf;.*?(?=\tfree\(patbuf\);\n\tpatbuf = NULL;)'), '	}\n'), ('		uint8 *pos;\n', ''), (R(r'\t\tsize = block\.numtracks.*?(?=\t\tmod->xxp\[i\]\.pos)'), ''), ('		size_t size;\n', '')]
ed('loaders/mmd1_load.c', *mmd('ver ? TRKP_MMD1 : TRKP_MMD0'), ('		mmdc = 1;', '		return -1;	/* (MMDC: no) */'))
ed('loaders/mmd3_load.c', *mmd('TRKP_MMD1'))
ed('loaders/med4_load.c', ('#include "../path.h"\n', ''), (R(r'^#ifdef MED4_DEBUG\n.*?^#endif\n'), '', 7), ('	case 0x0f:	/* tempo/break */', '	case 0x0e:	/* synth JMP */\n		event->fxt = FX_MED_LIST;\n		break;\n	case 0x0f:	/* tempo/break */'),
  cut('struct stream {', 'struct temp_inst {', '#include "row_med4.h"\n\n'),
  ('	char name[32];\n	int loop_start;', '	int loop_start;'), ('	/* Limit range', '	trk_newmap(xxi);\n	/* Limit range'), (R(r'^static int med4_load_external_instrument.*?^\}\n'), ''),
  ('	int i, j, k, y;', '	int i, j;'), ('trkvol[16], buf[1024];\n	struct xmp_event *event;\n	int flags, hexvol = 0;', 'trkvol[16], b[12];\n	int flags;'),		# (a kilobyte less of stack)
  (R(r'\t\thio_seek\(f, -1024, SEEK_CUR\);.*?memcmp\(buf \+ i, '), '		for (i = 0; i < 1013; i++) {\n			hio_seek(f, i - 1024, SEEK_END), hio_read(b, 1, 12, f);\n			if (!memcmp(b, '), ('*(buf + i + 10)', 'b[10]'), ('*(buf + i + 11)', 'b[11]'),
  (R(r'^\tsnprintf\(mod->type.*?\n'), ''), ('uint8 c, size;', 'uint8 c;'), (R(r'\t\tsize = hio_read8\(f\);\n\t\tfor \(j = 0.*?buf\[j\] = 0;\n'), '		j = hio_read8(f), hio_seek(f, j, SEEK_CUR);\n'),
  (R(r'\n\t\tlibxmp_copy_adjust\(temp_inst.*?\n'), ''), ('		hexvol = 1;', '		m->trk[4] = 1;'), ('uint8 ctl[4], chn;', 'uint8 chn;'), (R(r'\t\tunsigned chmsk;\n.*?struct stream stream;\n'), ''),
  cut('		/* read control byte */', '		if (libxmp_alloc_pattern_tracks(', '		mod->xxp[i].pos = pos - 1, mod->xxp[i].fmt = TRKP_MED4;\n'), cut('		/* initialize masks */', '		hio_seek(f, pos + size + plen'),
  (R(r'\tif \(~flags & FLAG_INSTRSATT\) \{\n.*?(?=\t/\* Internal samples)'), '	if (~flags & FLAG_INSTRSATT) return -1;	/* (a song: its samples are other files) */\n\n'), ('parse_iff:\n', ''), (R(r'^\t\tstrncpy\(\(char \*\)xxi->name.*?xxi->name\[31\].*?\n'), ''),
  ('		    &smp_idx, temp_inst) < 0) {\n			return -1;\n		}\n', '		    &smp_idx, temp_inst) < 0) {\n			return -1;\n		}\n		trk_sharemap(mod, i);\n'),
  ('int32 id, size, s2, ver;', 'int32 id, size, ver;'), (R(r'\t\t\t/\* annotation \*/\n.*?(?=\t\t\tbreak;)'), ''))
ed('loaders/mmd_common.c', ('#include "../path.h"\n', ''), (R(r'^int med_load_external_instrument.*?^\}\n'), ''), (R(r'\tif \(ver >= 3\) \{\n\t\tint note = MMD3_DEFAULT_NOTE;'), '	if (ver >= 3) {\n		int note = MMD3_DEFAULT_NOTE;\n		trk_newmap(xxi);'),
  ('		for (j = 0; j < 9; j++) {\n			for (k = 0; k < 12; k++) {\n				int xpo = 0;', '		trk_newmap(xxi);\n		for (j = 0; j < 9; j++) {\n			for (k = 0; k < 12; k++) {\n				int xpo = 0;'),
  ('	/* instrument mapping */\n', '	trk_newmap(xxi);\n'), ('int mmd_load_instrument(', 'static int mmd_load_i(HIO_HANDLE *f, struct module_data *m, int i, int smp_idx, struct MMD0exp *expdata, struct InstrExt *exp_smp, struct MMD0sample *sample, int ver);\nint mmd_load_instrument(HIO_HANDLE *f, struct module_data *m, int i, int smp_idx, struct MMD0exp *expdata, struct InstrExt *exp_smp, struct MMD0sample *sample, int ver)\n{\n	int r = mmd_load_i(f, m, i, smp_idx, expdata, exp_smp, sample, ver);\n	trk_sharemap(&m->mod, i);\n	return r;\n}\nstatic int mmd_load_i('),
  (R(r'^void mmd_info_text.*?^\}\n'), 'void mmd_info_text(HIO_HANDLE *f, struct module_data *m, int offset) {}\n#include "row_mmd.h"\n'))

# --- the trackers' names and the modules' types: every statement that makes one is out, whole, and the buffers with them (with snprintf alone a no-op,
# strncat ran over what lay on the stack). What the versions decide stays: flow_mode, is_mpt_116, the quirks. A use left over doesn't build
for f in 'mod st xm s3m it'.split():
    ed(f'loaders/{f}_load.c', (R(r'^\t*if \(ifh->rsvd != MAGIC_OMPT\)\n\t*strncat\([^;]*;\n'), '', f == 'it'), ('strcpy(tracker_name, "unknown tracker");', '*tracker_name = 0;', f == 'xm'),
      (R(r'^[ \t]*(strcpy|snprintf|libxmp_schism_tracker_string|libxmp_set_type)\((tracker_name|mod->type|m),[^;]*;[^\n]*\n'), '', dict(mod=3, st=1, xm=5, s3m=18, it=17)[f]),
      (R(r'^\tchar tracker_name\[40\];\n|^[ \t]*const char \*(tracker|modtype)( = "")?;\n'), '', f != 'xm'), (R(r'^\t+(tracker|modtype) = "[^"]*";[^\n]*\n'), '', dict(mod=15, st=4).get(f, 0)))
ed('loaders/it_load.c', ('default:\n\t\t}', 'default:;\n\t\t}'))
ed('loaders/mmd_common.c', cut("	if (mmdc) {\n		mmdch = 'C';", '	return medver;'))

# --- every loader by its name (trk.c's trk_open), no table of pointers
for n in 'mod st xm s3m it mmd1 mmd3 med4'.split():
    ed(f'loaders/{n}_load.c', (R(r'^static int \w+ ?\((HIO_HANDLE|struct module_data) \*, [^\n]*\);\n'), '', -1), (R(r'^const struct format_loader .*?^\};\n'), ''),
      (R(rf'^static int ({n}_(test|load))\('), r'int \1(', 2))

# --- what every tick runs goes into the core's overlay (trk.h, TRK_RAM): each function's definition, never a declaration
for f in 'player virtual lfo period filter'.split():
    ed(f + '.c', (R(r'^((?:static |const |struct |inline )*\w+ \**\w+\([^;{}]*?\)\n\{)'), r'TRK_RAM \1', -1))

# --- Hively Tracker's replayer: hvl_core.h (structures), hvl_core.c (its row, effect and frame routines, only their reading changed) and hvl_filter.h (its
# table of filter states); hvl.c is ours
h, c, t = (rd(f'{HV}/Replayer_Windows/hvl_{f}') for f in ('replay.h', 'replay.c', 'tables.c'))
def r(s, a, b, n=1):
    assert s.count(a) == n, (s.count(a), a); return s.replace(a, b)
h = h[h.index('struct hvl_envelope'):h.index('void hvl_DecodeFrame')]
h = re.sub(r'.*(vc_Pan|vc_SetPan|vc_PanMult|ht_defpan|ht_defstereo|ht_mixgain|ht_Freq|_Name|ht_WaveformTab|vc_SquareTempBuffer|ht_Stereo|vc_SquareReverse|pos_T).*\n', '', h)
h = r(h, 'struct hvl_position\n{\n};\n', ''); h = r(h, 'struct hvl_position   *ht_Positions;', 'uint32 ht_Positions;'); h = r(h, 'struct hvl_step        ht_Tracks[256][64];', 'uint32 ht_Track[256]; uint8 ht_Hvl; uint8 ht_Blank;')
h = r(h, 'struct hvl_plsentry *pls_Entries;', 'uint32 pls_At;'); h = r(h, 'uint16                *ht_Subsongs;', 'uint32 ht_Subsongs;')
h = r(h, 'vc_VoiceBuffer[0x282*4]', 'vc_VoiceBuffer[0x281], vc_CurRow; uint8 vc_CurTrack, vc_SquareX; uint16 vc_NoiseAt; uint32 vc_CurAt'); h = r(h, 'vc_RingVoiceBuffer[0x282*4]', 'vc_RingVoiceBuffer[0x281]')
h = r(h, 'const int8            *vc_RingAudioSource;', 'uint8                  vc_RingAudioSource;'); h = r(h, 'const int8            *vc_AudioPointer;', ''); h = r(h, 'const int8            *vc_AudioSource;', '')
h = r(h, 'uint32                 ht_PlayingTime;', '')
wr('hvl_core.h', '/* from hvl_replay.h (Hively Tracker, BSD-3): made by mk.py */\n' + h)
i = c.index('void hvl_process_stepfx_1'); j = c.index('void hvl_set_audio'); s = c[i:j]
s = re.sub(r'.*(vc_Pan|vc_SetPan|vc_SquareReverse).*\n', '', s)
s = r(s, '  const struct hvl_step *Step;', '  struct hvl_step st; const struct hvl_step *Step = &st;')
s = r(s, '  Step = &ht->ht_Tracks[ht->ht_Positions[ht->ht_PosNr].pos_Track[voice->vc_VoiceNum]][ht->ht_NoteNr];', '  step_at( ht, voice, track( ht, ht->ht_PosNr, voice->vc_VoiceNum ), ht->ht_NoteNr, &st );')
s = r(s, '    int32 nextinst;\n', '    int32 nextinst; struct hvl_step st;\n')
s = r(s, 'nextinst = ht->ht_Tracks[voice->vc_Track][ht->ht_NoteNr+1].stp_Instrument;', 'nextinst = step_at( ht, voice, voice->vc_Track, ht->ht_NoteNr+1, &st );')
s = r(s, 'nextinst = ht->ht_Tracks[voice->vc_NextTrack][0].stp_Instrument;', 'nextinst = step_at( ht, 0, voice->vc_NextTrack, 0, &st );')
s = r(s, '        cur = voice->vc_PerfCurrent++;\n', '        cur = voice->vc_PerfCurrent++;\n        struct hvl_plsentry e; entry_at( ht, voice->vc_PerfList->pls_At, cur, &e );\n')
s, n = re.subn(r'voice->vc_PerfList->pls_Entries\[cur\]\.', 'e.', s); assert n == 7
a = s.index('    // CalcSquare'); b = s.index('    voice->vc_NewWaveform = 1;\n    voice->vc_Waveform    = 3-1;')
s = s[:a] + '    int32 X = voice->vc_SquarePos << (5 - voice->vc_WaveLength);\n    if( X > 0x20 ) X = 0x40 - X;\n    voice->vc_SquareX = X > 0 ? X : 1;\n' + s[b:]
a = s.index('    const int8 *rasrc;'); b = s.index('    voice->vc_RingAudioSource = rasrc;'); s = s[:a] + s[b:].replace('vc_RingAudioSource = rasrc;', 'vc_RingAudioSource = 1;', 1)
a = s.index('  if( voice->vc_NewWaveform )\n  {\n    const int8 *AudioSource;'); b = s.index('      // GoOnRandom'); s = s[:a] + '  if( voice->vc_NewWaveform && voice->vc_Waveform == 4-1 )\n    {\n      voice->vc_NoiseAt = voice->vc_WNRandom & (2*0x280-1) & ~1;\n' + s[b:]
s = r(s, '    voice->vc_AudioSource = AudioSource;\n  }\n', '')
s = r(s, '  static const uint8 Offsets[] = {0x00,0x04,0x04+0x08,0x04+0x08+0x10,0x04+0x08+0x10+0x20,0x04+0x08+0x10+0x20+0x40};\n', '')
s = r(s, 'RingAudioSource = NULL', 'RingAudioSource = 0', 2)
s = re.sub(r'^void hvl_', 'static void hvl_', s, flags=re.M)
i = c.index('void hvl_play_irq'); j = c.index('void hvl_mixchunk'); p = c[i:j]
p = r(p, 'ht->ht_Positions[ht->ht_PosNr].pos_Track[i]', 'track( ht, ht->ht_PosNr, i )'); p = r(p, 'ht->ht_Positions[ht->ht_PosNr].pos_Transpose[i]', 'trans( ht, ht->ht_PosNr, i )')
p = r(p, 'ht->ht_Positions[nextpos].pos_Track[i]', 'track( ht, nextpos, i )'); p = r(p, 'ht->ht_Positions[nextpos].pos_Transpose[i]', 'trans( ht, nextpos, i )')
p = r(p, 'hvl_set_audio( &ht->ht_Voices[i], ht->ht_Frequency )', 'set_audio( ht, &ht->ht_Voices[i] )'); p = r(p, '  ht->ht_PlayingTime++;\n', ''); p = r(p, 'if( ht->ht_PosNr == ht->ht_PositionNr )', 'if( ht->ht_PosNr >= ht->ht_PositionNr )	/* (a jump past it too) */')
k = t.index('const int16 vib_tab'); tabs = t[k:t.index('const int32 stereopan_left')]
g = t[t.index('void hvl_GenSawtooth'):t.index('void hvl_GenSquare')] + t[t.index('static inline int32 clipshifted8'):t.index('void hvl_GenFilterWaves')] + t[t.index('void hvl_GenWhiteNoise'):t.index('void hvl_GenTables')]
g = re.sub(r'^void hvl_', 'static void hvl_', g, flags=re.M)
wr('hvl_core.c', '/* from hvl_replay.c and hvl_tables.c (Hively Tracker, BSD-3): made by mk.py */\n' + tabs.replace('const ', 'static const ') + g + 'static void set_audio( struct hvl_tune *ht, struct hvl_voice *voice );\n' + s + 'static ' + p)
f = t[t.index('const int16 filter_thing'):]; f = f[:f.index('};') + 3]
wr('hvl_filter.h', 'static ' + f)
