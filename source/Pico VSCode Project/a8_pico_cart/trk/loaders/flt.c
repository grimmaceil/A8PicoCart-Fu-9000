/* Startrekker's FLT4 and FLT8 (EXO4, EXO8): flt_load.c without the analogue sounds, which are a second file (.nt) */
#include "loader.h"
#include "mod.h"
int flt_test(HIO_HANDLE *f, char *t, const int start)
{
	char b[4];
	hio_seek(f, start + 1080, SEEK_SET);
	if (hio_read(b, 1, 4, f) < 4 || (memcmp(b, "FLT", 3) && memcmp(b, "EXO", 3)) || (b[3] != '4' && b[3] != '8')) return -1;
	return 0;
}
int flt_load(struct module_data *m, HIO_HANDLE *f, const int start)
{
	struct xmp_module *mod = &m->mod;
	int i;
	hio_seek(f, start + 1083, SEEK_SET), mod->chn = hio_read8(f) & 15;
	mod->ins = mod->smp = 31;
	hio_seek(f, start + 950, SEEK_SET), mod->len = hio_read8(f), mod->rst = hio_read8(f);
	hio_read(mod->xxo, 1, 128, f);
	for (i = 0; i < 128; i++) { if (mod->chn > 4) mod->xxo[i] >>= 1; if (mod->xxo[i] > mod->pat) mod->pat = mod->xxo[i]; }
	mod->pat++;
	if (libxmp_init_instrument(m) < 0 || libxmp_init_pattern(mod) < 0) return -1;
	hio_seek(f, start + 20, SEEK_SET);
	for (i = 0; i < 31; i++) {
		struct xmp_sample *x = &mod->xxs[i];
		struct xmp_subinstrument *sub;
		int n;
		libxmp_alloc_subinstrument(mod, i, 1), sub = mod->xxi[i].sub;
		hio_seek(f, 22, SEEK_CUR), x->len = 2 * hio_read16b(f), sub->fin = (int8)(hio_read8(f) << 4), sub->vol = hio_read8(f);
		x->lps = 2 * hio_read16b(f), n = hio_read16b(f), x->lpe = x->lps + 2 * n, x->flg = n > 1 ? XMP_SAMPLE_LOOP : 0;
		sub->pan = XMP_INST_NO_DEFAULT_PAN, sub->sid = i, mod->xxi[i].rls = 0xfff, mod->xxi[i].nsm = x->len > 0;
	}
	for (i = 0; i < mod->pat; i++) mod->xxp[i].pos = start + 1084 + i * 256 * mod->chn, mod->xxp[i].rows = 64, mod->xxp[i].fmt = mod->chn > 4 ? TRKP_FLT8 : TRKP_NT;
	hio_seek(f, start + 1084 + mod->pat * 256 * mod->chn, SEEK_SET);
	for (i = 0; i < 31; i++) libxmp_load_sample(m, f, SAMPLE_FLAG_FULLREP, &mod->xxs[i], NULL);
	return 0;
}
