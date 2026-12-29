/* one row (med4_load's loops): a stream of half bytes, a row's notes, then its effects: which voices have one, and three half bytes for each. Which
 * rows have any stands before the stream, 32 rows a word, or as two bits for all and none: q->mask, four bytes notes, four effects. q->fxp[0]: voices */
static unsigned nib(struct trk_seq *q, int n) { unsigned v = 0; for (; n--; q->pos++) v = v << 4 | (trk_byte(q->pos >> 1) >> (~q->pos & 1) * 4 & 15); return v; }
void trk_row_med4(struct module_data *m, struct trk_seq *q, struct xmp_event *ev)
{
	int i, k, r = q->row, n, w;
	if (!r) {		/* the head: its size, voices, rows - 1, the stream's size, two bits a word, the words */
		uint32_t p = q->pos, at = p + 5 + (trk_byte(p + 2) + 64) / 64;
		q->fxp[0] = trk_byte(p + 1), q->pos = (p + 1 + trk_byte(p)) * 2;		/* (in half bytes from here) */
		for (i = 0; (i >> 1) * 32 <= trk_byte(p + 2); i++) {
			w = trk_byte(p + 5 + (i >> 2)) >> (6 - 2 * (i & 3));
			for (k = 0; k < 4; k++) q->mask[i * 4 + k] = w & 2 ? 0xff : w & 1 ? 0 : trk_byte(at++);
		}
	}
	n = q->fxp[0], w = n > 4 ? (n + 3) / 4 : 1;
	for (i = 0; i < 2; i++) if (q->mask[(r >> 5) * 8 + i * 4 + (r >> 3 & 3)] << (r & 7) & 0x80) {
		unsigned c = nib(q, w) << (16 - 4 * w), x;
		for (k = 0; k < n; k++, c <<= 1) if (c & 0x8000) {
			x = nib(q, 3);
			if (i) ev[k].fxt = x >> 8, ev[k].fxp = x, fix_effect(ev + k, m->trk[4]);
			else ev[k].note = x >> 4, ev[k].note += ev[k].note ? 48 : 0, ev[k].ins = x & 15;
		}
	}
}
