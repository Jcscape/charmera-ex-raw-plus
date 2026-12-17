/* Extras (test bundle): hidden firmware features and per-photo effects.
 *
 * Settings in HACK.INI (all default to off / camera behavior):
 *   stamp = on|off        photo date stamp: the firmware's own code (capture finish draws it when
 *                         settings byte +0x52 is set; +0x53 is the date format 0..2). The clock is
 *                         not set here, so it shows whatever the camera's clock says.
 *   stamp_format = 0..2   date order for the stamp
 *   burst = on|off        the firmware's burst shot (settings byte +0x14): after each capture photo
 *                         mode re-fires the shutter, up to 5 photos per press, card required
 *   lottery = 0..3        color lottery: every photo gets a new random color interpretation
 *                         (a gradient map from brightness to a random 3-5 color palette, a random
 *                         tone curve, and some of the original color, rotated). 1 subtle, 2 medium,
 *                         3 wild. The next palette is drawn right after each photo and shown on the
 *                         live view; the border shows its code (e.g. L2-7F3A)
 *   grain = 0..64         film grain strength on saved photos
 *   timing_log = on|off   write C:\HACKTIME.TXT with the ticks each capture spent in the mods
 *                         (ticks are about 1/100 s), written from photo mode's message loop
 *
 * Like language.c, the settings bytes are only set in RAM; nothing marks them for saving.
 */
#include "fw.h"
#include "mods.h"
#define fw_free ((void (*)(void *))FW_FREE)

#define fw_ticks ((u32 (*)(void))FW_TICKS)
#define SET(off) (*(volatile unsigned char *)(FW_SETTINGS + (off)))

typedef unsigned char u8;

static int lottery, grain, timing, bloom;
enum { BLOOM_T = 170 };   /* luma above this glows */
static u32 seed;

static u8 clamp_tab[768];

/* 127 * sin(2 pi i / 256) */
static const signed char SIN[256] = {
       0,    3,    6,    9,   12,   16,   19,   22,   25,   28,   31,   34,   37,   40,   43,   46,
      49,   51,   54,   57,   60,   63,   65,   68,   71,   73,   76,   78,   81,   83,   85,   88,
      90,   92,   94,   96,   98,  100,  102,  104,  106,  107,  109,  111,  112,  113,  115,  116,
     117,  118,  120,  121,  122,  122,  123,  124,  125,  125,  126,  126,  126,  127,  127,  127,
     127,  127,  127,  127,  126,  126,  126,  125,  125,  124,  123,  122,  122,  121,  120,  118,
     117,  116,  115,  113,  112,  111,  109,  107,  106,  104,  102,  100,   98,   96,   94,   92,
      90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,   60,   57,   54,   51,
      49,   46,   43,   40,   37,   34,   31,   28,   25,   22,   19,   16,   12,    9,    6,    3,
       0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,  -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
     -49,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,  -81,  -83,  -85,  -88,
     -90,  -92,  -94,  -96,  -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100,  -98,  -96,  -94,  -92,
     -90,  -88,  -85,  -83,  -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
     -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3,
};
#define COS(a) SIN[((a) + 64) & 255]

/* One color interpretation: tables for luma and for the chroma of a 2x2 block, indexed by
   brightness, plus how much of the original chroma is kept (cc, ss: scale and rotation, 1/128). */
struct palette {
    u8 ly[256];
    short lu[256], lv[256];       /* chroma offsets around neutral (JPEG Cb/Cr units) */
    unsigned short rgb[256];      /* RGB565 at neutral kept chroma, for the live view */
    int cc, ss;
    u32 id;
    int level;
};
static struct palette *pals;   /* 3.6 KB, allocated the first time LOTTERY is used */
static volatile int cur;          /* palette for the next photo and the live view */
static void palette_next(void);

/* Timing of the last captures, flushed to the card from photo mode's message loop. */
static char tlog[256];
static int tlen, tpending, tcount;
static u32 t_fx;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static u32 rnd(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed;
}

u32 extras_ticks(void)
{
    return fw_ticks();
}

void extras_apply(void)
{
    int v, i;

    v = cfg_int("stamp", -1);
    if (v >= 0) {
        SET(0x52) = v ? 1 : 0;
        log_printf("extras: date stamp %s\r\n", v ? (u32)"on" : (u32)"off");
    }
    v = cfg_int("stamp_format", -1);
    if (v >= 0 && v <= 2) SET(0x53) = (u8)v;
    v = cfg_int("burst", -1);
    if (v >= 0) {
        SET(0x14) = v ? 1 : 0;
        log_printf("extras: burst %s\r\n", v ? (u32)"on" : (u32)"off");
    }
    lottery = clampi(cfg_int("lottery", 0), 0, 3);
    grain = clampi(cfg_int("grain", 0), 0, 64);
    timing = cfg_int("timing_log", 0);
    for (i = 0; i < 768; i++) clamp_tab[i] = (u8)clampi(i - 256, 0, 255);
    seed = fw_ticks() ^ 0x5DEECE66u;
    palette_next();
    if (lottery) log_printf("extras: color lottery level %d\r\n", lottery);
    if (grain) log_printf("extras: grain %d\r\n", grain);
    bloom = clampi(cfg_int("bloom", 0), 0, 64);
    if (bloom) log_printf("extras: bloom %d\r\n", bloom);
    if (timing) log_printf("extras: timing log to HACKTIME.TXT\r\n");
}

/* Random integer in lo..hi from the palette's own generator. */
static u32 pseed;
static int prand(int lo, int hi)
{
    pseed = pseed * 1103515245u + 12345u;
    return lo + (int)((pseed >> 16) % (u32)(hi - lo + 1));
}

/* Draws a new color interpretation into p. level 1 subtle, 2 medium, 3 wild. */
static void palette_make(struct palette *p, int level, u32 id)
{
    /* per level: stops, saturation range, wobble chance (of 8) and amplitude, kept color (1/128),
       tone curve strength, lift */
    static const short cfg[3][11] = {
        /* nmin nmax smin smax wob8 amin amax kmin kmax tone lift */
        { 3, 3, 30,  60, 2, 15, 30, 64, 90, 32, 12 },
        { 3, 4, 45,  90, 4, 20, 45, 20, 64, 64, 24 },
        { 4, 5, 60, 110, 6, 30, 55,  0, 38, 96, 32 },
    };
    const short *c = cfg[level - 1];
    int n, i, k, pos[5], su[5], sv[5], wob = 0, amp = 0, phase = 0, tone, lift, white, keep, th;

    pseed = id;
    p->id = id;
    p->level = level;
    n = prand(c[0], c[1]);
    pos[0] = 0;
    pos[n - 1] = 255;
    for (i = 1; i < n - 1; i++) pos[i] = prand(40, 215);
    for (i = 1; i < n - 1; i++)               /* sort the inner stops */
        for (k = i + 1; k < n - 1; k++)
            if (pos[k] < pos[i]) { int t = pos[i]; pos[i] = pos[k]; pos[k] = t; }
    for (i = 0; i < n; i++) {
        int hue = prand(0, 255), sat = prand(c[2], c[3]);
        int env = SIN[clampi(pos[i], 40, 215) / 2];     /* less color in deep shadows and highlights */
        sat = sat * env / 127;
        su[i] = sat * COS(hue) / 127;
        sv[i] = sat * SIN[hue] / 127;
    }
    if (prand(0, 7) < c[4]) {
        wob = prand(16, 48);                            /* 1..3 hue cycles, in 1/16 */
        amp = prand(c[5], c[6]);
        phase = prand(0, 255);
    }
    tone = prand(-c[9], c[9]);
    lift = prand(0, c[10]);
    white = 255 - prand(0, 20);
    keep = prand(c[7], c[8]);
    th = prand(0, 255);
    p->cc = keep * COS(th) / 127;
    p->ss = keep * SIN[th] / 127;

    for (i = 0, k = 0; i < 256; i++) {
        int t, sm, u, v, f, y, r, g, b;
        while (k < n - 2 && i > pos[k + 1]) k++;
        t = (i - pos[k]) * 256 / (pos[k + 1] - pos[k] ? pos[k + 1] - pos[k] : 1);
        sm = t * t * (768 - 2 * t) >> 16;               /* smoothstep, 0..256 */
        u = su[k] + ((su[k + 1] - su[k]) * sm >> 8);
        v = sv[k] + ((sv[k + 1] - sv[k]) * sm >> 8);
        if (wob) {
            int m = SIN[i / 2], a = (phase + (wob * i >> 4)) & 255;
            u += amp * m * COS(a) / (127 * 127);
            v += amp * m * SIN[a] / (127 * 127);
        }
        f = i + tone * (i * i / 255 - i) / 128;         /* monotonic contrast curve */
        y = lift + (white - lift) * f / 255;
        p->ly[i] = (u8)clampi(y, 0, 255);
        p->lu[i] = (short)u;
        p->lv[i] = (short)v;
        y = p->ly[i];
        r = clampi(y + (359 * v >> 8), 0, 255);
        g = clampi(y - ((88 * u + 183 * v) >> 8), 0, 255);
        b = clampi(y + (454 * u >> 8), 0, 255);
        p->rgb[i] = (unsigned short)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
}

/* Draws the palette for the next photo (and the live view). */
static void palette_next(void)
{
    int other = cur ^ 1;
    if (!lottery) return;
    if (!pals) {
        pals = fw_malloc(2 * sizeof *pals);
        if (!pals) return;
        for (unsigned i = 0; i < 2 * sizeof *pals; i++) ((u8 *)pals)[i] = 0;
    }
    palette_make(&pals[other], lottery, rnd() ^ fw_ticks());
    cur = other;
}

/* Live view (called from film_overlay with the 160x80 RGB565 preview): brightness through the
   next photo's palette. Kept original color is left out here; the photo has it. */
void extras_preview(unsigned short *frame)
{
    const unsigned short *rgb;
    int y, x;
    if (!lottery || !pals) return;
    rgb = pals[cur].rgb;
    for (y = 0; y < 80; y++) {
        unsigned short *row = frame + y * 160;
        for (x = 24; x < 136; x++) {
            unsigned p = row[x];
            int r = (p >> 8) & 0xF8, g = (p >> 3) & 0xFC, b = (p << 3) & 0xF8;
            row[x] = rgb[(77 * r + 150 * g + 29 * b) >> 8];
        }
    }
}

/* Applies palette p to the GP420 photo. */
static void palette_apply(const struct palette *p, u8 *buf, int w, int h)
{
    const u8 *cl = clamp_tab + 256, *ly = p->ly;
    const short *lu = p->lu, *lv = p->lv;
    int cc = p->cc, ss = p->ss, pair, x;
    for (pair = 0; pair < h / 2; pair++) {
        u8 *ye = buf + pair * 3 * w, *c = ye + w, *yo = c + w;
        for (x = 0; x < w; x += 2) {
            int yb = (ye[x] + ye[x + 1] + yo[x] + yo[x + 1]) >> 2;
            int u = c[x] - 128, v = c[x + 1] - 128;
            c[x]     = cl[128 + lu[yb] + ((cc * u - ss * v) >> 7)];
            c[x + 1] = cl[128 + lv[yb] + ((ss * u + cc * v) >> 7)];
            ye[x] = ly[ye[x]];
            ye[x + 1] = ly[ye[x + 1]];
            yo[x] = ly[yo[x]];
            yo[x + 1] = ly[yo[x + 1]];
        }
    }
}

/* Highlight bloom on the luma: average the light above BLOOM_T in 8x8 blocks, blur that small
   map (three box passes each way, about 40 px of spread at full size), and add it back with
   bilinear upsampling. Chroma is left alone, so the glow is neutral. Memory comes from the heap
   for this photo only. */
static void bloom_apply(u8 *buf, int w, int h)
{
    int gw = w / 8, gh = h / 8, x, y, i, pass;
    const u8 *cl = clamp_tab + 256;
    if (gw < 8 || gh < 8) return;
    unsigned short *a = fw_malloc(gw * gh * 4 + gw * 2);
    if (!a) return;
    unsigned short *b = a + gw * gh, *line = b + gw * gh;
    for (y = 0; y < gh; y++)
        for (x = 0; x < gw; x++) {
            u32 sum = 0;
            for (i = 0; i < 8; i += 2) {
                int py = y * 8 + i;
                const u8 *row = buf + (py >> 1) * 3 * w + ((py & 1) ? 2 * w : 0) + x * 8;
                for (int k = 0; k < 8; k += 2) { int v = row[k] - BLOOM_T; if (v > 0) sum += v; }
            }
            a[y * gw + x] = sum;               /* 16 samples: up to 1360 */
        }
    for (pass = 0; pass < 3; pass++) {
        for (y = 0; y < gh; y++)
            for (x = 0; x < gw; x++) {
                u32 sum = 0;
                for (i = -2; i <= 2; i++) { int xx = x + i; xx = xx < 0 ? 0 : xx >= gw ? gw - 1 : xx; sum += a[y * gw + xx]; }
                b[y * gw + x] = sum / 5;
            }
        for (y = 0; y < gh; y++)
            for (x = 0; x < gw; x++) {
                u32 sum = 0;
                for (i = -2; i <= 2; i++) { int yy = y + i; yy = yy < 0 ? 0 : yy >= gh ? gh - 1 : yy; sum += b[yy * gw + x]; }
                a[y * gw + x] = sum / 5;
            }
    }
    for (y = 0; y < h; y++) {
        int fy = y - 4, gy = fy < 0 ? 0 : fy >> 3, ty = fy < 0 ? 0 : fy & 7;
        int gy1 = gy + 1 < gh ? gy + 1 : gh - 1;
        if (gy >= gh) { gy = gy1 = gh - 1; ty = 0; }
        for (x = 0; x < gw; x++)
            line[x] = (a[gy * gw + x] * (8 - ty) + a[gy1 * gw + x] * ty) >> 3;
        u8 *row = buf + (y >> 1) * 3 * w + ((y & 1) ? 2 * w : 0);
        for (x = 0; x < w; x++) {
            int fx = x - 4, gx = fx < 0 ? 0 : fx >> 3, tx = fx < 0 ? 0 : fx & 7;
            int gx1 = gx + 1 < gw ? gx + 1 : gw - 1;
            if (gx >= gw) { gx = gx1 = gw - 1; tx = 0; }
            int g = (line[gx] * (8 - tx) + line[gx1] * tx) >> 3;
            if (g) row[x] = cl[row[x] + ((g * bloom) >> 10)];
        }
    }
    fw_free(a);
}

/* Called from film_capture() with the full-size GP420 photo (3*w bytes per 2 lines:
   even luma, chroma, odd luma) before the border is drawn. note gets text for the border. */
void extras_capture(u8 *buf, int w, int h, char *note)
{
    int pair, x;
    const u8 *cl = clamp_tab + 256;
    int used = cur;

    t_fx = 0;
    if (lottery && pals && pals[used].level) {
        palette_apply(&pals[used], buf, w, h);
        fw_sprintf(note, "L%d-%04X", pals[used].level, pals[used].id & 0xFFFF);
        t_fx = 1;
    }
    if (bloom) {
        t_fx = 1;
        bloom_apply(buf, w, h);
    }
    if (grain) {
        t_fx = 1;
        for (pair = 0; pair < h / 2; pair++) {
            u8 *ye = buf + pair * 3 * w, *yo = ye + 2 * w;
            for (x = 0; x < w; x += 2) {
                u32 s = rnd();
                ye[x]     = cl[ye[x]     + (((int)(s & 0xFF) - 128) * grain >> 7)];
                ye[x + 1] = cl[ye[x + 1] + (((int)((s >> 8) & 0xFF) - 128) * grain >> 7)];
                yo[x]     = cl[yo[x]     + (((int)((s >> 16) & 0xFF) - 128) * grain >> 7)];
                yo[x + 1] = cl[yo[x + 1] + (((int)(s >> 24) - 128) * grain >> 7)];
            }
        }
    }
    palette_next();                  /* a new interpretation for the next photo */
}

/* Called at the end of film_capture() with the ticks at its start. */
void extras_capture_done(u32 t0)
{
    u32 t1 = fw_ticks();
    if (!timing || tlen > (int)sizeof(tlog) - 96) return;
    tlen += fw_sprintf(tlog + tlen, "%3d  capture hook %d ticks  effects %s  stamp font 0x%08x\r\n",
                       tcount++, t1 - t0, t_fx ? (u32)"on" : (u32)"off", RAM32(FW_STAMP_FONT_PTR));
    tpending = 1;
}

/* Called from photo mode's message loop (mods/keys.c), outside the capture path. */
void extras_idle(void)
{
    int fd;
    if (!tpending) return;
    tpending = 0;
    fd = fw_open("C:\\HACKTIME.TXT", O_CREATE_TRUNC_RW);
    if (fd < 0) return;
    fw_write(fd, tlog, tlen);
    fw_delay(5);
    fw_close(fd);
}

int extras_active(void)
{
    return timing;
}

/* Getters and setters for the PLAY menu (mods/film.c). Changes apply to the next photo; the
   menu writes them to HACK.INI when it closes. */
int extras_burst(void) { return SET(0x14) != 0; }
void extras_set_burst(int on) { SET(0x14) = on ? 1 : 0; }
int extras_lottery(void) { return lottery; }
void extras_set_lottery(int level)
{
    lottery = clampi(level, 0, 3);
    palette_next();
}
int extras_grain(void) { return grain; }
void extras_set_grain(int strength) { grain = clampi(strength, 0, 64); }
int extras_bloom(void) { return bloom; }
void extras_set_bloom(int strength) { bloom = clampi(strength, 0, 64); }
