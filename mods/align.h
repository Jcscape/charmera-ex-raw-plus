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
#define AV_W 40
#define AV_H 22
#define A_MAXV 4              /* very coarse cells */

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

/* One green pixel per Bayer cell (the one on the odd row), then 4x4 and 16x16 averages. */
static void build_thumbs(const volatile unsigned char *frame, unsigned char *fine,
                         unsigned char *coarse, unsigned char *vc, unsigned short *r1)
{
    for (int cy = 0; cy < AF_H; cy++) {
        unpack_row(frame + (2 * cy + 1) * 1600, r1);       /* G R G R */
        unsigned char *f = fine + cy * AF_W;
        for (int cx = 0; cx < AF_W; cx++) f[cx] = r1[2 * cx] >> 2;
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
    for (int y = 0; y < AV_H; y++)
        for (int x = 0; x < AV_W; x++) {
            unsigned s = 0;
            for (int j = 0; j < 4; j++) {
                const unsigned char *c = coarse + (4 * y + j) * AC_W + 4 * x;
                s += c[0] + c[1] + c[2] + c[3];
            }
            vc[y * AV_W + x] = s >> 4;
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

static void search(const unsigned char *r, const unsigned char *c, int w, int h, int m,
                   int step, int cx, int cy, int range, int lim, int *bx, int *by)
{
    unsigned best = ~0u;
    *bx = cx; *by = cy;
    for (int y = cy - range; y <= cy + range; y++)
        for (int x = cx - range; x <= cx + range; x++) {
            if (x < -lim || x > lim || y < -lim || y > lim) continue;
            unsigned s = sad(r, c, w, m, w - m, m, h - m, step, x, y, best);
            if (s < best) { best = s; *bx = x; *by = y; }
        }
}

/* Very coarse (16 cells) over the whole range, then coarse (4 cells) +-3, then fine +-3.
   rv/cv are the 40 x 22 maps. */
static void find_shift(const unsigned char *rf, const unsigned char *rc, const unsigned char *rv,
                       const unsigned char *cf, const unsigned char *cc, const unsigned char *cv,
                       int *dx, int *dy)
{
    int x, y;
    search(rv, cv, AV_W, AV_H, 5, 1, 0, 0, A_MAXV, A_MAXV, &x, &y);
    search(rc, cc, AC_W, AC_H, 16, 2, 4 * x, 4 * y, 3, A_MAXC, &x, &y);
    int fx = 4 * x, fy = 4 * y;
    unsigned best = ~0u;
    *dx = fx; *dy = fy;
    for (y = fy - 3; y <= fy + 3; y++)
        for (x = fx - 3; x <= fx + 3; x++) {
            if (x < -A_MAXF || x > A_MAXF || y < -A_MAXF || y > A_MAXF) continue;
            unsigned s = 0;
            for (int yy = 64; yy < AF_H - 64 && s < best; yy += 2) {
                const unsigned char *a = rf + yy * AF_W, *b = cf + (yy + y) * AF_W + x;
                for (int xx = 64; xx < AF_W - 64; xx += 4) {
                    int d = a[xx] - b[xx];
                    s += d < 0 ? -d : d;
                }
            }
            if (s < best) { best = s; *dx = x; *dy = y; }
        }
}

/* acc(p) += frame(p + d), d in sensor pixels (even). Edges repeat the nearest pixel of the
   same colour. */
static void accumulate(const volatile unsigned char *frame, unsigned short *acc, int dx, int dy,
                       int trail, unsigned short *row)
{
    int x0 = dx < 0 ? -dx : 0, x1 = dx > 0 ? 1280 - dx : 1280;
    for (int y = 0; y < 720; y++) {
        int sy = y + dy;
        sy = sy < 0 ? (y & 1) : sy > 719 ? 718 + (y & 1) : sy;
        unpack_row(frame + sy * 1600, row);
        unsigned short *o = acc + y * 1280;
        const unsigned short *src = row + dx;
        int x;
        if (!trail) {
            for (x = x0; x < x1; x++) o[x] += src[x];
            for (x = 0; x < x0; x++) o[x] += row[x & 1];
            for (x = x1; x < 1280; x++) o[x] += row[1278 + (x & 1)];
        } else {
            for (x = x0; x < x1; x++) if (src[x] > o[x]) o[x] = src[x];
            for (x = 0; x < x0; x++) if (row[x & 1] > o[x]) o[x] = row[x & 1];
            for (x = x1; x < 1280; x++) if (row[1278 + (x & 1)] > o[x]) o[x] = row[1278 + (x & 1)];
        }
    }
}
