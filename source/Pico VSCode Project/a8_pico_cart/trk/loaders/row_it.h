/* one row (load_it_pattern's loop, to its end of row); q's mask, last and fxp go on from row to row */
void trk_row_it(struct module_data *m, struct trk_seq *q, struct xmp_event *ev, int new_fx)
{
	struct xmp_event dummy, *event;
	uint8 b;
	memset(&dummy, 0, sizeof dummy);
	while (q->pos < q->end && (b = trk_byte(q->pos++))) {
		int c = (b - 1) & 63, k;
		uint8 *l = q->last[c];
		if (b & 0x80) q->mask[c] = trk_byte(q->pos++);
		k = q->mask[c];
		event = c >= m->mod.chn ? &dummy : ev + c;
		if (k & 0x01) {
			b = trk_byte(q->pos++);
			l[0] = event->note = b == 0xff ? XMP_KEY_OFF : b == 0xfe ? XMP_KEY_CUT : b > 119 ? XMP_KEY_FADE : b + 1;
		}
		if (k & 0x02) l[1] = event->ins = trk_byte(q->pos++);
		if (k & 0x04) l[2] = event->vol = trk_byte(q->pos++), xlat_volfx(event);
		if (k & 0x08) {
			b = trk_byte(q->pos++);
			if (b >= ARRAY_SIZE(fx)) q->pos++;
			else event->fxt = b, event->fxp = trk_byte(q->pos++), xlat_fx(c, event, q->fxp, new_fx), l[3] = event->fxt, l[4] = event->fxp;
		}
		if (k & 0x10) event->note = l[0];
		if (k & 0x20) event->ins = l[1];
		if (k & 0x40) event->vol = l[2], xlat_volfx(event);
		if (k & 0x80) event->fxt = l[3], event->fxp = l[4];
	}
}
