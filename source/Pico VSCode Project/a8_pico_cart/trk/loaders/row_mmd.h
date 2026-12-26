/* one row of a block at pos (mmd1_load's and mmd3_load's loops) */
void trk_row_mmd(struct module_data *m, uint32_t pos, int row, struct xmp_event *ev, int v1)
{
	int n = trk_byte(pos++);
	if (v1) n = n << 8 | trk_byte(pos), pos += 7;
	else pos++;
	pos += row * n * (3 + v1);
	for (int k = 0; k < n; k++, ev++, pos += 3 + v1) {
		int a = trk_byte(pos), b = trk_byte(pos + 1);
		ev->note = a & (v1 ? 0x7f : 0x3f);
		if (ev->note) ev->note += 12 + m->trk[0];
		if (ev->note >= XMP_MAX_KEYS) ev->note = 0;
		ev->ins = v1 ? b & 0x3f : b >> 4 | (a & 0x80) >> 3 | (a & 0x40) >> 1;
		ev->fxt = v1 ? trk_byte(pos + 2) : b & 0x0f;
		ev->fxp = trk_byte(pos + 2 + v1);
		mmd_xlat_fx(ev, m->trk[1], m->trk[2], m->trk[3], m->trk[4]);
	}
}
