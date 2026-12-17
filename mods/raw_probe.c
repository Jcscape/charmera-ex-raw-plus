/* RAW + JPEG pairs (v008, experimental).
 *
 * Each shutter press first takes one 1280 x 720 ten-bit sensor frame through the native
 * RAW request, puts the image processor back on the normal photo route, and then lets the
 * stock shutter queue the normal filtered JPEG (the next exposure, a few frames later).
 * When the JPEG has been saved, the RAW is checked and written as C:\RAW\PICTnnnn.DNG
 * (or C:\PICTnnnn.DNG without a RAW folder), with the JPEG's number, and its memory freed.
 *
 * rawj.2: only the checks that must happen before the JPEG stay on the shutter path. The
 * buffer is filled word by word, and the slow integrity checks (late-write sample, guards,
 * untouched windows, checksum) run after the JPEG is saved. With capture blink on, the
 * preview stays black from the press until the JPEG frame is taken. RAWPAIR.TXT records
 * timings, allocator state and the photo driver state, also when the gallery is opened.
 *
 * Enabled by "raw_pair = on" in HACK.INI.
 */
#include "fw.h"
#include "mods.h"

#define fw_shutter ((int (*)(void))FW_PHOTO_SHUTTER)
#define fw_free    ((void (*)(void *))FW_FREE)
#define fw_ticks   ((u32 (*)(void))FW_TICKS)
#define fw_mkdir   ((int (*)(const char *))FW_MKDIR)

static int enabled, raw_on = 1;
int raw_probe_hooked(void) { return enabled; }            /* shutter hook installed (raw_pair) */
int raw_probe_enabled(void) { return enabled && raw_on; } /* RAW taken on this press */
void raw_probe_set(int on) { raw_on = on != 0; }

#if FW_ID_WORD == 0x000DA8E5u
#define V008_OFFLINE
#include "one/pair.c"
#define PAUSE_ONE() fw_delay(1)
#include "one/once.h"
#ifndef FW_MAIN_POOL
#define FW_MAIN_POOL 0x10B094u
#endif
#include "scan.h"

#define irq_off     ((U (*)(void))0xEFA10)   /* returns the old CPSR with IRQ and FIQ masked */
#define irq_restore ((void (*)(U))0xEFA30)
#define SET_WORD(a, v) (*(volatile U *)(a) = (v))
#define CARD_ABSENT (*(volatile unsigned char *)(FW_CARD_STATE + 4) == 0xFF)
#define CTX FW_EDGE_CTX_PTR

enum { STALE_TICKS = 1500, LOG_LINES = 12, LINE = 72, SAMPLE_STRIDE = 1024 };

static Shot shot;
static void *raw_alloc;
static volatile B *raw_block;
static U raw_sample, t_press, t_raw, t_jpeg;
static int pending, quarantined, long_secs;
static unsigned short *acc;
static int align_on = 1;
int raw_align_get(void) { return align_on; }
void raw_align_set(int on) { align_on = on != 0; }          /* long exposure: summed 10-bit samples */
static U acc_frames;
int raw_long_get(void) { return long_secs; }
void raw_long_set(int s) { long_secs = s; }
static U shots, pairs, skips;
static char lines[LOG_LINES][LINE];
static int line_next, line_count;

static void note(const char *fmt, U a, U b, U c, U d)
{
    fw_sprintf(lines[line_next], fmt, a, b, c, d);
    line_next = (line_next + 1) % LOG_LINES;
    if (line_count < LOG_LINES) line_count++;
}

/* Photo driver and allocator state, for the gallery question. */
static void state(const char *label)
{
    u32 nodes = 0; U gap = largest_gap(&nodes);
    U rec = 0;
    for (U i = 0; i < 24; i += 4) rec |= WORD(0x149338 + i);
    fw_sprintf(lines[line_next], "%s b%d r%x m%08x cb%x o%x gap%07x n%d\r\n", (U)label,
               BYTE(0x11033a), rec, RAM32(CTX + 0x10), RAM32(CTX + 0x28), RAM32(CTX + 0x2c),
               gap, nodes);
    line_next = (line_next + 1) % LOG_LINES;
    if (line_count < LOG_LINES) line_count++;
}

static void write_log(void)
{
    char text[160];
    int fd = fw_open("C:\\RAWPAIR.TXT", O_CREATE_TRUNC_RW);
    if (fd < 0) return;
    int n = fw_sprintf(text, "Charmera EX %s (%s) RAW+JPEG\r\nshots=%d pairs=%d skipped=%d%s\r\n",
                       (u32)CEX_VERSION, (u32)FW_BUILD_NAME, shots, pairs, skips,
                       (u32)(quarantined ? " RAW OFF (see below)" : ""));
    fw_write(fd, text, n);
    for (int i = 0; i < line_count; i++) {
        const char *s = lines[(line_next - line_count + i + LOG_LINES) % LOG_LINES];
        int len = 0;
        while (s[len]) len++;
        fw_write(fd, s, len);
    }
    fw_delay(5);
    fw_close(fd);
}

static U pattern(U i) { return (i * 0x9E3779B1u) ^ 0x5A5AA5A5u; }

static U sample_hash(void)
{
    U h = 2166136261u;
    for (U i = GUARD; i < GUARD + SIZE; i += SAMPLE_STRIDE)
        h = (h ^ *(volatile U *)(raw_block + i)) * 16777619u;
    return h;
}

static void release(void)
{
    if (raw_alloc && !quarantined) fw_free(raw_alloc);
    raw_alloc = 0;
    raw_block = 0;
    pending = 0;
}

static int clear_record(void)
{
    int ok = 0;
    U cpsr = irq_off();
    if (finished_once(&shot)) {
        for (U i = 0; i < 24; i += 4) SET_WORD(0x149338 + i, 0);
        ok = 1;
    }
    irq_restore(cpsr);
    return ok && unused_record();
}

/* The one-shot sequence with only what must precede the JPEG. Codes match once.h. */
static U fast_once(void)
{
    if (!ready_once()) return 1;
    if (!wait_frames(1, 60) || !ready_once()) return 2;   /* also lets the preview go black */
    if (!dma_prepare(shot.block, NEED)) return 3;
    if (!ready_once()) return 4;
    U clamp = REG(0x208), threshold = REG(0x230);
    if ((clamp & 0x1fff) != 0x1320 || (threshold & 0x9ff) != 0x8a0) return 14;
    shot.state = HELD;
    SET_MODE(0x50000);
    if (WORD(0x1492ec) != 0x50000) return 5;
    ISSUE(&shot);
    U tries = 200;
    while (tries-- && !finished_once(&shot)) PAUSE_ONE();
    if (!finished_once(&shot)) return 6;
    if (!photo_quiet() || !restore_and_check()) return 7;
    if (!finished_once(&shot) || !normal_route() || REG(0x208) != clamp ||
        REG(0x230) != threshold || REG(0x308) != PARK || REG(0x324) != 0 || !calibration_ok())
        return 8;
    if (!sync_cpu(shot.block, NEED)) return 9;
    raw_sample = sample_hash();
    return 0;
}

/* Returns 1 to go on with the JPEG, 0 to skip it. */
static int take_raw(void)
{
    if (quarantined) { skips++; return 1; }
    if (pending) {
        if (fw_ticks() - t_press < STALE_TICKS) {
            note("shot %d: previous RAW still waiting, JPEG only\r\n", shots, 0, 0, 0);
            skips++;
            return 1;
        }
        note("shot %d: dropped a RAW with no JPEG\r\n", shots, 0, 0, 0);
        release();
    }
    if (CARD_ABSENT || !ready_once()) {
        note("shot %d: camera not ready for RAW, JPEG only\r\n", shots, 0, 0, 0);
        skips++;
        return 1;
    }
    raw_alloc = fw_malloc(NEED + 32);
    U a = ((U)raw_alloc + 31) & ~31u;
    if (!raw_alloc || a < 0x1a0000 || a > 0x800000 - NEED) {
        note("shot %d: no memory for RAW (%08x), JPEG only\r\n", shots, (U)raw_alloc, 0, 0);
        if (raw_alloc) fw_free(raw_alloc);
        raw_alloc = 0;
        skips++;
        return 1;
    }
    raw_block = (volatile B *)a;
    for (U i = 0; i < NEED / 4; i++) ((volatile U *)a)[i] = pattern(i);
    for (U i = 0; i < sizeof shot; i++) ((B *)&shot)[i] = 0;
    shot.req = (Request){0, 10, 0, 0, 1280, HEIGHT, 0, a + GUARD, 0, 0};
    shot.block = raw_block;
    shot.state = ARMED;

    U result = fast_once();
    t_raw = fw_ticks();
    if (result == 0) {
        pending = 1;
        if (!clear_record()) {
            quarantined = 1;
            note("shot %d: record not cleared, RAW off after this\r\n", shots, 0, 0, 0);
        }
        return 1;
    }
    if (result <= 4 || result == 14) {          /* nothing was requested */
        note("shot %d: RAW not started (code %d), JPEG only\r\n", shots, result, 0, 0);
        release();
        skips++;
        return 1;
    }
    quarantined = 1;                            /* after the mode switch: keep the buffer */
    pending = 0;
    skips++;
    int route = normal_route() && photo_quiet();
    note("shot %d: RAW failed (code %d), JPEG %s\r\n", shots, result,
         (U)(route ? "taken" : "skipped, power off"), 0);
    write_log();
    return route;
}

/* Timed long exposure: sum RAW frames for long_secs (up to 64 frames) into acc, then take the
   normal JPEG. acc is written as RAW/PICTnnnn.DNG after the JPEG is saved. Returns 1 to go on
   with the JPEG. */
#include "align.h"

static int long_exposure(void)
{
    if (quarantined || pending || acc || CARD_ABSENT || !ready_once()) {
        note("long: camera not ready, JPEG only\r\n", 0, 0, 0, 0);
        return 1;
    }
    acc = fw_malloc(1280 * HEIGHT * 2);
    raw_alloc = fw_malloc(NEED + 32);
    U a = ((U)raw_alloc + 31) & ~31u;
    if (!acc || !raw_alloc || a < 0x1a0000 || a > 0x800000 - NEED) {
        if (acc) fw_free(acc);
        if (raw_alloc) fw_free(raw_alloc);
        acc = 0; raw_alloc = 0;
        note("long: no memory, JPEG only\r\n", 0, 0, 0, 0);
        return 1;
    }
    raw_block = (volatile B *)a;
    {
        u32 nodes = 0;
        U gap = largest_gap(&nodes);
        note("long: start, acc %08x raw %08x gap %07x\r\n", (U)acc, a, gap, 0);
        write_log();                   /* breadcrumb: survives a crash below */
    }
    for (U i = 0; i < 1280 * HEIGHT; i++) acc[i] = 0;
    for (U i = 0; i < GUARD / 4; i++) {
        ((volatile U *)a)[i] = pattern(i);
        ((volatile U *)a)[(GUARD + SIZE) / 4 + i] = pattern((GUARD + SIZE) / 4 + i);
    }
    U abytes = 2 * 1280 * 2 + (align_on ? 2 * (AF_W * AF_H + AC_W * AC_H + AV_W * AV_H) : 0);
    unsigned short *r0 = fw_malloc(abytes), *r1 = r0 + 1280;
    if (!r0 && align_on) { abytes = 2 * 1280 * 2; r0 = fw_malloc(abytes); r1 = r0 + 1280; }
    if (!r0) {
        fw_free(acc); fw_free(raw_alloc); acc = 0; raw_alloc = 0;
        note("long: no memory, JPEG only\r\n", 0, 0, 0, 0);
        return 1;
    }
    unsigned char *rf = 0, *rc = 0, *rv = 0, *cf = 0, *cc = 0, *cv = 0;
    if (abytes > 2 * 1280 * 2) {
        rf = (unsigned char *)(r1 + 1280); cf = rf + AF_W * AF_H;
        rc = cf + AF_W * AF_H; cc = rc + AC_W * AC_H;
        rv = cc + AC_W * AC_H; cv = rv + AV_W * AV_H;
    }
    int dx = 0, dy = 0, most = 0;
    U t0 = fw_ticks(), result = 0;
    acc_frames = 0;
    int trail = long_secs < 0;
    U secs = trail ? -long_secs : long_secs;
    while (acc_frames < 64 && fw_ticks() - t0 < secs * 100) {
        blink_hold(1);
        for (U i = 0; i < sizeof shot; i++) ((B *)&shot)[i] = 0;
        shot.req = (Request){0, 10, 0, 0, 1280, HEIGHT, 0, a + GUARD, 0, 0};
        shot.block = raw_block;
        shot.state = ARMED;
        result = fast_once();
        if (result) break;
        if (!clear_record()) { result = 15; break; }
        const volatile B *p = raw_block + GUARD;
        if (rf) {
            if (!acc_frames) build_thumbs(p, rf, rc, rv, r1);
            else {
                build_thumbs(p, cf, cc, cv, r1);
                find_shift(rf, rc, rv, cf, cc, cv, &dx, &dy);
                int m = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
                if (m > most) most = m;
            }
        }
        accumulate(p, acc, 2 * dx, 2 * dy, trail, r0);
        acc_frames++;
    }
    fw_free(r0);
    volatile U *w = (volatile U *)a;
    for (U i = 0; i < GUARD / 4; i++)
        if (w[i] != pattern(i) || w[(GUARD + SIZE) / 4 + i] != pattern((GUARD + SIZE) / 4 + i))
            result = 12;
    int route = 1;
    if (result >= 5 && result != 15) {
        quarantined = 1;                       /* keep the RAW buffer, as for single shots */
        route = normal_route() && photo_quiet();
    } else if (result != 15) {
        fw_free(raw_alloc);
    } else quarantined = 1;
    raw_alloc = 0; raw_block = 0;
    if (!acc_frames || result == 12) {
        fw_free(acc); acc = 0;
    }
    note("long: %d frames in %dms (code %d), align %d px\r\n", acc_frames, (fw_ticks() - t0) * 10, result,
         rf ? 2 * most : (U)-1);
    write_log();                       /* breadcrumb: frames done, JPEG next */
    t_press = fw_ticks();
    if (!route) { write_log(); blink_hold(0); }
    return route;
}

static int pair_shutter(void)
{
    if (acc) {                         /* previous long exposure still being saved */
        note("long: still saving, press ignored\r\n", 0, 0, 0, 0);
        return -1;
    }
    if (long_secs) {
        if (!long_exposure()) return -1;
        int r = fw_shutter();
        if (r < 0) { blink_hold(0); if (acc) { fw_free(acc); acc = 0; } }
        return r;
    }
    if (!raw_on) return fw_shutter();
    shots++;
    t_press = fw_ticks();
    t_jpeg = 0;
    blink_hold(1);
    if (shots <= 2) state("before");
    if (!take_raw()) { blink_hold(0); return -1; }
    int r = fw_shutter();
    if (r < 0) {
        blink_hold(0);
        if (pending) {
            note("shot %d: shutter said %d, RAW dropped\r\n", shots, (U)r, 0, 0);
            release();
        }
    }
    return r;
}

/* The JPEG frame has been taken (start of the capture overlay). */
void raw_probe_capture(int w, int h)
{
    (void)w; (void)h;
    if (!t_jpeg) t_jpeg = fw_ticks();
    blink_hold(0);
}

static int photo_number(void)
{
    static const char prefix[] = "C:\\DCIM\\PICT";
    const volatile char *p = (const volatile char *)FW_PHOTO_PATH;
    int i, n = 0;
    for (i = 0; prefix[i]; i++) if (p[i] != prefix[i]) return -1;
    for (p += i, i = 0; i < 4; i++, p++) {
        if (*p < '0' || *p > '9') return -1;
        n = n * 10 + (*p - '0');
    }
    return n;
}

/* Integrity checks moved off the shutter path. 0 = good. */
static U verify(void)
{
    if (!sync_cpu(raw_block, NEED)) return 9;
    if (sample_hash() != raw_sample) return 11;          /* written after completion */
    volatile U *w = (volatile U *)raw_block;
    for (U i = 0; i < GUARD / 4; i++)
        if (w[i] != pattern(i) || w[(GUARD + SIZE) / 4 + i] != pattern((GUARD + SIZE) / 4 + i))
            return 12;
    for (U i = GUARD / 4; i < (GUARD + HEIGHT * ROW) / 4; i += 8) {
        U j = 0;
        while (j < 8 && w[i + j] == pattern(i + j)) j++;
        if (j == 8) return 13;
    }
    return 0;
}

#include "dng_header.h"

static void put32(B *b, U off, U v)
{
    for (int i = 0; i < 4; i++) b[off + i] = v >> (8 * i);
}

/* Writes RAW\PICTnnnn.DNG: the fixed header, then the 1280 x 720 16-bit BGGR plane.
   As Shot white balance is a gray-world estimate from the plane (sparse, unclipped samples). */
static int write_dng(int number, const unsigned short *plane, U white)
{
    char name[24];
    B *head = fw_malloc(DNG_HEADER_LEN);
    if (!head) return 0;
    for (U i = 0; i < DNG_HEADER_LEN; i++) head[i] = dng_header[i];
    U r = 0, g = 0, b = 0, hi = white - white / 20, lo = white / 50;
    for (U y = 0; y + 1 < HEIGHT; y += 16)
        for (U x = 0; x + 1 < 1280; x += 16) {
            const unsigned short *q = plane + y * 1280 + x;
            U bb = q[0], gg = (q[1] + q[1280]) / 2, rr = q[1281];
            if (gg > lo && bb < hi && gg < hi && rr < hi) { r += rr; g += gg; b += bb; }
        }
    while ((r | g | b) >= (1u << 22)) { r >>= 1; g >>= 1; b >>= 1; }
    if (g > 1000) {
        put32(head, DNG_NEUTRAL_OFF, r * 1000 / g * 1000);
        put32(head, DNG_NEUTRAL_OFF + 16, b * 1000 / g * 1000);
    }
    put32(head, DNG_WHITE_OFF, white);

    fw_sprintf(name, "C:\\RAW\\PICT%04d.DNG", number);
    int fd = create_new(name);
    if (fd < 0 && fw_mkdir("C:\\RAW") >= 0)       /* fails harmlessly if RAW exists */
        fd = create_new(name);
    if (fd < 0) {
        fw_sprintf(name, "C:\\PICT%04d.DNG", number);
        fd = create_new(name);
    }
    int ok = fd >= 0 && fw_write(fd, head, DNG_HEADER_LEN) == DNG_HEADER_LEN;
    fw_free(head);
    for (U i = 0; ok && i < 1280 * HEIGHT; i += 1280 * 8)
        ok = fw_write(fd, plane + i, 1280 * 8 * 2) == 1280 * 8 * 2;
    if (fd >= 0) {
        fw_delay(5);
        ok = fw_close(fd) == 0 && ok;
    }
    return ok;
}

static int save_raw(int number)
{
    unsigned short *plane = fw_malloc(1280 * HEIGHT * 2);
    if (!plane) return 0;
    const volatile B *p = raw_block + GUARD;
    unsigned short *o = plane;
    for (U i = 0; i < HEIGHT * ROW; i += 5, o += 4) {
        U b0 = p[i], b1 = p[i + 1], b2 = p[i + 2], b3 = p[i + 3], b4 = p[i + 4];
        o[0] = b0 | ((b1 & 3) << 8);
        o[1] = (b1 >> 2) | ((b2 & 15) << 6);
        o[2] = (b2 >> 4) | ((b3 & 63) << 4);
        o[3] = (b3 >> 6) | (b4 << 2);
    }
    int ok = write_dng(number, plane, 1023);
    fw_free(plane);
    return ok;
}

static void save_long(int number)
{
    int ok = write_dng(number, acc, long_secs < 0 ? 1023 : 1023 * acc_frames);
    note("long: PICT%04d.DNG %s (%d frames)\r\n", (U)number, (U)(ok ? "saved" : "NOT saved"), acc_frames, 0);
}

void raw_probe_finish(u32 status)
{
    blink_hold(0);
    if (acc) {
        int number = photo_number();
        if (!status && number > 0) save_long(number);
        fw_free(acc);
        acc = 0;
        write_log();
        return;
    }
    if (!pending) return;
    U t_done = fw_ticks();
    int number = photo_number();
    U bad = verify();
    if (bad) {
        note("shot %d: RAW check failed (code %d), not saved\r\n", shots, bad, 0, 0);
        if (bad != 13) quarantined = 1;       /* 11/12: memory may still be written */
    } else if (status || number <= 0) {
        note("shot %d: JPEG not saved (%d), RAW dropped\r\n", shots, status, 0, 0);
    } else if (save_raw(number)) {
        pairs++;
        note("PICT%04d: raw %dms, jpeg +%dms, saved +%dms\r\n", (U)number,
             (t_raw - t_press) * 10, t_jpeg ? (t_jpeg - t_raw) * 10 : 0,
             (fw_ticks() - t_done) * 10);
    } else {
        note("shot %d: could not write PICT%04d.DNG\r\n", shots, (U)number, 0, 0);
    }
    release();
    if (shots <= 2) state("after");
    write_log();
}

void raw_probe_gallery(void)
{
    if (!enabled) return;
    state("gallery");
    write_log();
}

void raw_probe_apply(void)
{
    if (FW_ID_WORD != 0x000DA8E5u || !cfg_int("raw_pair", 0)) return;
    if (WORD(0x107260) != 0x149338 || WORD(0xde760) != 0xda8e5 ||
        RAM32(FW_PHOTO_FINISH_CALL) != FW_WORD_PHOTO_FINISH_CALL ||
        RAM32(FW_CAPTURE_OVERLAY_CALL) == FW_WORD_CAPTURE_OVERLAY_CALL) {
        log_printf("RAW+JPEG: firmware not as expected, off\r\n");
        return;
    }
    u32 site = FW_PHOTO_SHUTTER_CALL;
    u32 branch = 0xEB000000u | ((((u32)pair_shutter - site - 8) >> 2) & 0x00FFFFFFu);
    raw_on = cfg_int("raw", 1) != 0;
    long_secs = cfg_int("long", 0);
    align_on = cfg_int("align", 1) != 0;
    { int a = long_secs < 0 ? -long_secs : long_secs;
      if (a != 2 && a != 5 && a != 10) long_secs = 0; }
    enabled = patch32(site, FW_WORD_PHOTO_SHUTTER_CALL, branch);
    log_printf("RAW+JPEG: %s\r\n", (u32)(enabled ? "on, see RAWPAIR.TXT" : "shutter hook not as expected"));
}
#else
int raw_align_get(void) { return 0; }
void raw_align_set(int on) { (void)on; }
int raw_long_get(void) { return 0; }
void raw_long_set(int s) { (void)s; }
void raw_probe_capture(int w, int h) { (void)w; (void)h; }
void raw_probe_finish(u32 status) { (void)status; }
void raw_probe_gallery(void) {}
void raw_probe_apply(void) {}
#endif
