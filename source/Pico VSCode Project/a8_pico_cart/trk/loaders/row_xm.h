/* one row (load_xm_pattern's loop; its events are upstream's text) */
void trk_row_xm(struct module_data *m, struct trk_seq *q, struct xmp_event *ev)
{
	struct xmp_event *event = ev;
	uint8 b;
	for (int k = 0; k < m->mod.chn && q->pos < q->end; k++, event++) {
		b = trk_byte(q->pos++);
		if (!(b & XM_EVENT_PACKING)) event->note = b, b = 0x1e;
		if (b & XM_EVENT_NOTE_FOLLOWS) event->note = trk_byte(q->pos++);
		if (b & XM_EVENT_INSTRUMENT_FOLLOWS) event->ins = trk_byte(q->pos++);
		if (b & XM_EVENT_VOLUME_FOLLOWS) event->vol = trk_byte(q->pos++);
		if (b & XM_EVENT_FXTYPE_FOLLOWS) event->fxt = trk_byte(q->pos++);
		if (b & XM_EVENT_FXPARM_FOLLOWS) event->fxp = trk_byte(q->pos++);
			/* Sanity check */
			switch (event->fxt) {
			case 18:
			case 19:
			case 22:
			case 23:
			case 24:
			case 26:
			case 28:
			case 30:
			case 31:
			case 32:
				event->fxt = 0;
			}
			if (event->fxt > 34) {
				event->fxt = 0;
			}

			if (event->note == 0x61) {
				event->note = XMP_KEY_OFF;
			} else if (event->note > 0) {
				event->note += 12;
			}

			if (event->fxt == 0x0e) {
				if (MSN(event->fxp) == EX_FINETUNE) {
					unsigned char val = (LSN(event->fxp) - 8) & 0xf;
					event->fxp = (EX_FINETUNE << 4) | val;
				}
				switch (event->fxp) {
				case 0x43:
				case 0x73:
					event->fxp--;
					break;
				}
			}
			if (event->fxt == FX_XF_PORTA && MSN(event->fxp) == 0x09) {
				/* Translate MPT hacks */
				switch (LSN(event->fxp)) {
				case 0x0:	/* Surround off */
				case 0x1:	/* Surround on */
					event->fxt = FX_SURROUND;
					event->fxp = LSN(event->fxp);
					break;
				case 0xe:	/* Play forward */
				case 0xf:	/* Play reverse */
					event->fxt = FX_REVERSE;
					event->fxp = LSN(event->fxp) - 0xe;
				}
			}

			if (!event->vol) {
				continue;
			}

			/* Volume set */
			if ((event->vol >= 0x10) && (event->vol <= 0x50)) {
				event->vol -= 0x0f;
				continue;
			}

			/* Volume column effects */
			switch (event->vol >> 4) {
			case 0x06:	/* Volume slide down */
				event->f2t = FX_VOLSLIDE_2;
				event->f2p = event->vol - 0x60;
				break;
			case 0x07:	/* Volume slide up */
				event->f2t = FX_VOLSLIDE_2;
				event->f2p = (event->vol - 0x70) << 4;
				break;
			case 0x08:	/* Fine volume slide down */
				event->f2t = FX_EXTENDED;
				event->f2p =
				(EX_F_VSLIDE_DN << 4) | (event->vol - 0x80);
				break;
			case 0x09:	/* Fine volume slide up */
				event->f2t = FX_EXTENDED;
				event->f2p =
				(EX_F_VSLIDE_UP << 4) | (event->vol - 0x90);
				break;
			case 0x0a:	/* Set vibrato speed */
				event->f2t = FX_VIBRATO;
				event->f2p = (event->vol - 0xa0) << 4;
				break;
			case 0x0b:	/* Vibrato */
				event->f2t = FX_VIBRATO;
				event->f2p = event->vol - 0xb0;
				break;
			case 0x0c:	/* Set panning */
				event->f2t = FX_SETPAN;
				event->f2p = (event->vol - 0xc0) << 4;
				break;
			case 0x0d:	/* Pan slide left */
				event->f2t = FX_PANSL_NOMEM;
				event->f2p = (event->vol - 0xd0) << 4;
				break;
			case 0x0e:	/* Pan slide right */
				event->f2t = FX_PANSL_NOMEM;
				event->f2p = event->vol - 0xe0;
				break;
			case 0x0f:	/* Tone portamento */
				event->f2t = FX_TONEPORTA;
				event->f2p = (event->vol - 0xf0) << 4;
				break;
			}
			event->vol = 0;
	}
}
/* the samples of all instruments: their headers stand behind each instrument's, the sounds behind those (up to 1.03 behind the patterns) */
static int xm_samples(uint32 p, int ins, int version)
{
#define RD4(p) (trk_byte(p) | trk_byte((p) + 1) << 8 | trk_byte((p) + 2) << 16 | (uint32)trk_byte((p) + 3) << 24)
	int all = 0, n;
	for (; ins-- && p < mu.size; all += n) {
		uint32 len = 0, h = p + RD4(p);
		n = trk_byte(p + 27) | trk_byte(p + 28) << 8;
		if (n > 32) break;
		for (p = h; p < h + n * 40; p += 40) if (version > 0x103) len += trk_byte(p + 17) == 0xad ? 16 + ((RD4(p) + 1) >> 1) : RD4(p);
		p += len;
	}
	return all ? all : 1;
}
