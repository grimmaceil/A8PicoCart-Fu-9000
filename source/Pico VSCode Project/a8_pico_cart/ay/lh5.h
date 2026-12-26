/**
 * LHA's -lh5- as a stream, for ym.c: what .YM and .VTX files are packed with. Canonical Huffman codes from each byte's top bit down, a window of 8K. Its state
 * lies in the core's ram while the file is opened (D). Written from the format's rules. A bad code ends the stream (over), and so does
 * the file's end: zeros then
 */
typedef struct { uint16_t count[17], sym[510]; } HUFF;
typedef struct {
	uint32_t pos, w, r, end;	// w, r: bytes made and read; end: the packed ones'
	uint8_t buf, left, over; uint16_t block;
	HUFF c, p;
	uint8_t len[510];			// lmore's: too large for the stack
	uint8_t win[8192];
} LH5;

static uint32_t lbits(LH5 *y, int n)
{
	uint32_t v = 0;
	while (n--) {
		if (!y->left)
			y->buf = y->pos < y->end ? *mu_at(y->pos) : (y->over |= y->pos > y->end + 4, 0), y->pos++, y->left = 8;
		v = v << 1 | (y->buf >> --y->left & 1);
	}
	return v;
}
static int lsym(LH5 *y, const HUFF *h)
{
	int code = 0, first = 0, at = 0;
	if (h->count[0])				// one symbol alone: no bits
		return h->count[0] - 1;
	for (int n = 1; n < 17; n++) {
		code |= lbits(y, 1);
		int c = h->count[n];
		if (code - c < first)
			return h->sym[at + code - first];
		at += c, first = (first + c) << 1, code <<= 1;
	}
	return y->over = 1, 0;
}
static void lbuild(HUFF *h, const uint8_t *len, int n)
{
	uint16_t to[18];
	int i;
	memset(h->count, 0, sizeof h->count);
	for (i = 0; i < n; i++)
		h->count[len[i]]++;
	for (to[1] = 0, i = 1; i < 17; i++)
		to[i + 1] = to[i] + h->count[i];
	for (i = 0; i < n; i++)
		if (len[i])
			h->sym[to[len[i]]++] = i;
	h->count[0] = 0;
}
static void lshort(LH5 *y, int most, int bits, int gap)		// a short table's lengths
{
	uint8_t len[36];
	int n = lbits(y, bits), i = 0, c;
	memset(len, 0, sizeof len);
	if (!n) {
		y->p.count[0] = lbits(y, bits) + 1;
		return;
	}
	while (i < n) {
		c = lbits(y, 3);
		if (c == 7)
			while (c < 16 && lbits(y, 1))
				c++;
		len[i++] = c;
		if (i == gap)
			i += lbits(y, 2);
	}
	lbuild(&y->p, len, most);
}
static void lmore(LH5 *y)
{
	if (!y->block) {
		int n, i = 0, c;
		y->block = lbits(y, 16), lshort(y, 19, 5, 3), n = lbits(y, 9);
		memset(y->len, 0, sizeof y->len);
		if (!n)
			y->c.count[0] = lbits(y, 9) + 1;
		else {
			while (i < n && i < 510) {
				c = lsym(y, &y->p);
				if (c > 2)
					y->len[i++] = c < 19 ? c - 2 : 0;		// (a table of one symbol may name up to 31)
				else
					i += c == 0 ? 1 : c == 1 ? lbits(y, 4) + 3 : lbits(y, 9) + 20;
			}
			lbuild(&y->c, y->len, 510);
		}
		lshort(y, 14, 4, -1);
	}
	y->block--;
	int s = lsym(y, &y->c);
	if (s < 256) {
		y->win[y->w++ & 8191] = s;
		return;
	}
	int p = lsym(y, &y->p) & 15;
	uint32_t w = y->w, f = w - 1 - (p ? (1 << (p - 1)) + lbits(y, p - 1) : 0);
	for (y->w += s - 253; w != y->w; )
		y->win[w++ & 8191] = y->win[f++ & 8191];
}
static uint32_t lget(LH5 *y)
{
	if (y->over)
		return 0;
	if (y->r == y->w)
		lmore(y);
	return y->win[y->r++ & 8191];
}
