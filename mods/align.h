/* Frame alignment for long exposures (ALIGN). Pure integer code, no firmware calls, so it is
 * tested on a desktop with tools/raw/test_align.c.
 *
 * Each frame gets a green-channel thumbnail at Bayer-cell resolution (640 x 360, 8-bit) and a
 * 4x4-averaged coarse one (160 x 90). The shift against the first frame is found by a coarse
 * search (+-4 coarse cells around the previous shift, up to +-14) and a fine search (+-3 cells),
 * both by sum of absolute differences over the middle of the frame. Shifts are whole Bayer cells
 * (2 sensor pixels), so the colour pattern stays in place. Rotation is not corrected. */

#define AF_W 640
#define AF_H 360
#define AC_W 160
#define AC_H 90
#define A_MAXC 14             /* coarse cells */
#define A_MAXF 60             /* fine cells = 120 sensor pixels */

static void unpack_row(const volatile unsigned char *p, unsigned short *o)
{
    for (int i = 0; i < 1600; i += 5, o += 4) {
        unsigned b0 = p[i], b1 = p[i + 1], b2 = p[i + 2], b3 = p[i + 3], b4 = p[i + 4];
        o[0] = b0 | ((b1 & 3) << 8);
        o[1] = (b1 >> 2) | ((b2 & 15) << 6);
        o[2] = (b2 >> 4) | ((b3 & 63) << 4);
        o[3] = (b3 >> 6) | (b4 << 2);
    }
}

static void build_thumbs(const volatile unsigned char *frame, unsigned char *fine,
                         unsigned char *coarse, unsigned short *r0, unsigned short *r1)
{
    for (int cy = 0; cy < AF_H; cy++) {
        unpack_row(frame + (2 * cy) * 1600, r0);           /* B G B G */
        unpack_row(frame + (2 * cy + 1) * 1600, r1);       /* G R G R */
        unsigned char *f = fine + cy * AF_W;
        for (int cx = 0; cx < AF_W; cx++) f[cx] = (r0[2 * cx + 1] + r1[2 * cx]) >> 3;
    }
    for (int y = 0; y < AC_H; y++)
        for (int x = 0; x < AC_W; x++) {
            unsigned s = 0;
            for (int j = 0; j < 4; j++) {
                const unsigned char *f = fine + (4 * y + j) * AF_W + 4 * x;
                s += f[0] + f[1] + f[2] + f[3];
            }
            coarse[y * AC_W + x] = s >> 4;
        }
}

static unsigned sad(const unsigned char *r, const unsigned char *c, int w, int x0, int x1,
                    int y0, int y1, int step, int dx, int dy, unsigned best)
{
    unsigned s = 0;
    for (int y = y0; y < y1; y += step) {
        const unsigned char *a = r + y * w, *b = c + (y + dy) * w + dx;
        for (int x = x0; x < x1; x += step) {
            int d = a[x] - b[x];
            s += d < 0 ? -d : d;
        }
        if (s >= best) return s;
    }
    return s;
}

static int clampi_a(int v, int m) { return v < -m ? -m : v > m ? m : v; }

/* *dx, *dy: previous shift in fine cells on entry (tried first, to cut the search short),
   new shift on exit. The coarse search covers the whole +-A_MAXC range. */
static void find_shift(const unsigned char *rf, const unsigned char *rc,
                       const unsigned char *cf, const unsigned char *cc, int *dx, int *dy)
{
    int bx = clampi_a(*dx / 4, A_MAXC), by = clampi_a(*dy / 4, A_MAXC);
    unsigned best = sad(rc, cc, AC_W, 16, AC_W - 16, 16, AC_H - 16, 2, bx, by, ~0u);
    for (int y = -A_MAXC; y <= A_MAXC; y++)
        for (int x = -A_MAXC; x <= A_MAXC; x++) {
            unsigned s = sad(rc, cc, AC_W, 16, AC_W - 16, 16, AC_H - 16, 2, x, y, best);
            if (s < best) { best = s; bx = x; by = y; }
        }
    int fx0 = bx * 4, fy0 = by * 4;
    bx = fx0; by = fy0;
    best = ~0u;
    for (int y = fy0 - 3; y <= fy0 + 3; y++)
        for (int x = fx0 - 3; x <= fx0 + 3; x++) {
            if (x < -A_MAXF || x > A_MAXF || y < -A_MAXF || y > A_MAXF) continue;
            unsigned s = sad(rf, cf, AF_W, 64, AF_W - 64, 64, AF_H - 64, 2, x, y, best);
            if (s < best) { best = s; bx = x; by = y; }
        }
    *dx = bx;
    *dy = by;
}

/* acc(p) += frame(p + d), d in sensor pixels (even). Edges repeat the nearest pixel. */
static void accumulate(const volatile unsigned char *frame, unsigned short *acc, int dx, int dy,
                       int trail, unsigned short *row)
{
    for (int y = 0; y < 720; y++) {
        int sy = y + dy;
        sy = sy < 0 ? 0 : sy > 719 ? 719 : sy;
        unpack_row(frame + sy * 1600, row);
        unsigned short *o = acc + y * 1280;
        for (int x = 0; x < 1280; x++) {
            int sx = x + dx;
            unsigned v = row[sx < 0 ? (x & 1) : sx > 1279 ? 1278 + (x & 1) : sx];
            if (!trail) o[x] += v;
            else if (v > o[x]) o[x] = v;
        }
    }
}
