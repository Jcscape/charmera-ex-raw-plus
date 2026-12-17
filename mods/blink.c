/* Shutter feedback for photo mode. Stock passes zero to PHOTO_FINISH on
 * success. PREVIEW_DRAW composes the UI over the live-view pixels. */
#include "fw.h"
#include "mods.h"

#define fw_finish ((void (*)(u32, u32))FW_PHOTO_FINISH)
#define fw_draw ((void (*)(void *, u32, u32, u32, u32))FW_PREVIEW_DRAW)
#define fw_fill ((void (*)(void *, u32, int))FW_WORD_FILL)
#define fw_ticks ((u32 (*)(void))FW_TICKS)

enum { BLINK_TICKS = 12, PENDING_TICKS = 100, PREVIEW_BYTES = 160 * 80 * 2 };

/* Capture and preview run on different firmware tasks. Publishing the aligned
 * generation last lets the preview consume each completion without clearing it. */
static volatile u32 capture_at, capture_generation;
static u32 seen_generation, blink_at;
static int blinking, blink_enabled;
static volatile int held;
static volatile u32 held_at;
enum { HOLD_LIMIT = 300 };   /* 3 s: never leave the preview black if a capture is abandoned */

/* RAW + JPEG: black from the shutter press until the JPEG frame is taken. */
void blink_hold(int on)
{
    if (on && !raw_probe_enabled()) return;
    held_at = fw_ticks();
    held = on && blink_enabled;
}

static void blink_finish(u32 status, u32 file)
{
    fw_finish(status, file);
    if (status == 0 && blink_enabled && !raw_probe_enabled()) {
        capture_at = fw_ticks();
        capture_generation++;
    }
    raw_probe_finish(status);
}

static void blink_draw(void *frame, u32 a, u32 b, u32 c, u32 d)
{
    if (held && fw_ticks() - held_at > HOLD_LIMIT) held = 0;
    if (held) {
        fw_fill(frame, 0, PREVIEW_BYTES);
        fw_draw(frame, a, b, c, d);
        return;
    }
    u32 generation = capture_generation;
    if (generation != seen_generation || blinking) {
        u32 captured = capture_at;
        u32 now = fw_ticks();
        if (generation != seen_generation) {
            seen_generation = generation;
            blinking = now - captured < PENDING_TICKS;
            blink_at = now;
        }
        if (blinking && now - blink_at < BLINK_TICKS)
            fw_fill(frame, 0, PREVIEW_BYTES);
        else
            blinking = 0;
    }
    if (!blinking) timer_preview(frame);
    fw_draw(frame, a, b, c, d);
}

static u32 arm_bl(u32 address, u32 target)
{
    return 0xEB000000u | (((target - (address + 8)) >> 2) & 0x00FFFFFFu);
}

void blink_apply(void)
{
    int blink = cfg_int("capture_blink", 0) == 1;
    int timer = cfg_int("film_modes", 0) && cfg_int("film_names", 1) && cfg_int("film_menu", 1);
    int preview_ok = RAM32(FW_PREVIEW_DRAW_CALL) == FW_WORD_PREVIEW_DRAW_CALL;
    if (!preview_ok && (blink || timer))
        log_printf("preview feedback: firmware hook not as expected\r\n");
    blink = blink && preview_ok;
    if ((blink || raw_probe_hooked()) &&
        patch32(FW_PHOTO_FINISH_CALL, FW_WORD_PHOTO_FINISH_CALL,
                arm_bl(FW_PHOTO_FINISH_CALL, (u32)blink_finish)) && blink) {
        blink_enabled = 1;
        log_printf("capture blink: on\r\n");
    }
    if (!preview_ok) return;
    if (timer) timer = timer_enable();
    if (!blink_enabled && !timer) return;
    patch32(FW_PREVIEW_DRAW_CALL, FW_WORD_PREVIEW_DRAW_CALL,
            arm_bl(FW_PREVIEW_DRAW_CALL, (u32)blink_draw));
}
