/* one row (s3m_load's loop, to its end of row) */
void trk_row_s3m(struct module_data *m, struct trk_seq *q, struct xmp_event *ev)
{
	struct xmp_event dummy, *event;
	int b, n;
	while (q->pos < q->end && (b = trk_byte(q->pos++)) != S3M_EOR) {
		int c = b & S3M_CH_MASK;
		event = c >= m->mod.chn ? &dummy : ev + c;
		if (b & S3M_NI_FOLLOW) {
			n = trk_byte(q->pos++);
			event->note = n == 255 ? 0 : n == 254 ? XMP_KEY_OFF : 13 + 12 * MSN(n) + LSN(n);
			event->ins = trk_byte(q->pos++);
		}
		if (b & S3M_VOL_FOLLOWS) event->vol = trk_byte(q->pos++) + 1;
		if (b & S3M_FX_FOLLOWS) event->fxt = trk_byte(q->pos++), event->fxp = trk_byte(q->pos++), xlat_fx(c, event);
	}
}
