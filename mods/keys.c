/* Photo mode key events.
 *
 * Photo mode (state 0x102) waits for messages with receive(queue, &msg_id, data, size)
 * (0x25a44) at 0x1d614. That call goes to photo_receive(), which lets keys_handler (set by
 * another mod, e.g. the film menu) swallow messages before photo mode sees them; a
 * swallowed message is dropped and the next one is received instead.
 *
 * mods/language.c also sees each message first (it drops the hidden language step 0x7064).
 *
 * Messages measured on the camera (key_log): 0x7001 shutter, 0x7002 down, 0x7003 up,
 * 0x7061 play (opens the gallery), 0x7063 power short press (options screen), 0x7006
 * power off; there are no long-press messages for the other buttons. 0x7017 is a 5 s
 * timer, 0x7042 / 0x703e follow UI changes, 0x500d / 0x500e / 0x7032 a capture,
 * 0x5013 / 0x5014 storage. Ticks from 0x90344 run at about 100 per second.
 *
 * key_log = on also writes each message id and tick to C:\HACKKEYS.TXT.
 */
#include "fw.h"
#include "mods.h"

#define fw_receive ((int (*)(void *queue, u32 *msg, void *data, int size))FW_RECEIVE)
#define fw_poll    ((int (*)(void *queue, u32 *msg, void *data, int size))FW_RECEIVE_POLL)
#define fw_ticks   ((u32 (*)(void))FW_TICKS)
#define RECEIVE_CALL FW_RECEIVE_CALL
#define PHOTO_BUSY (*(volatile unsigned char *)FW_PHOTO_BUSY)

enum { SHUTTER = 0x7001, TICKS_PER_SECOND = 100, TIMER_GRACE = 30 };
static const int timer_choices[] = { 0, 3, 10 };
static int timer_enabled, timer_choice;
static volatile u32 timer_start, timer_length;

int timer_enable(void)
{
    timer_enabled = RAM32(RECEIVE_CALL) == FW_WORD_RECEIVE_CALL &&
                    RAM32(FW_RECEIVE_POLL) == FW_WORD_RECEIVE_POLL;
    log_printf("self timer: %s\r\n", (u32)(timer_enabled ? "available" : "hooks not as expected"));
    return timer_enabled;
}

int timer_available(void) { return timer_enabled; }
int timer_seconds(void) { return timer_choices[timer_choice]; }
void timer_adjust(int direction) { timer_choice = (timer_choice + direction + 3) % 3; }

/* Preview only reads the countdown. The photo task owns cancellation and capture. */
void timer_preview(unsigned short *frame)
{
    u32 length = timer_length;
    if (!length) return;
    u32 elapsed = fw_ticks() - timer_start;
    if (elapsed >= length) return;
    int seconds = (length - elapsed + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
    int digits = seconds == 10 ? 2 : 1;
    int left = (PREVIEW_W - (digits * 18 - 3)) / 2;
    for (int y = 26; y < 53; y++)
        for (int x = left - 3; x < PREVIEW_W - left + 3; x++)
            frame[y * PREVIEW_W + x] = 0;
    for (int i = 0; i < digits; i++) {
        const unsigned char *g = film_glyph('0' + (digits == 1 ? seconds : 1 - i));
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (g[row] & (0x10 >> col))
                    for (int y = 0; y < 3; y++)
                        for (int x = 0; x < 3; x++)
                            frame[(29 + row * 3 + y) * PREVIEW_W +
                                  left + i * 18 + col * 3 + x] = 0xffff;
    }
}

int (*keys_handler)(u32 msg);

static int key_log;
static char klog[1000];
static int klen, kcount;

static void log_key(u32 msg)
{
    int fd;
    if (kcount >= 100 || klen > (int)sizeof(klog) - 64) return;
    klen += fw_sprintf(klog + klen, "%3d  msg 0x%04x  tick %d\r\n", kcount++, msg, fw_ticks());
    fd = fw_open("C:\\HACKKEYS.TXT", O_CREATE_TRUNC_RW);
    if (fd < 0) return;
    fw_write(fd, klog, klen);
    fw_close(fd);
}

static int photo_receive(void *queue, u32 *msg, void *data, int size)
{
    for (;;) {
        int r;
        if (timer_length) {
            /* Service real button and storage messages before delivering the delayed
               shutter. Yield to the preview task when the queue is empty. */
            r = fw_poll(queue, msg, data, size);
            if (r == -1) {
                u32 elapsed = fw_ticks() - timer_start;
                if (elapsed >= timer_length) {
                    u32 length = timer_length;
                    timer_length = 0;
                    if (elapsed - length <= TIMER_GRACE && !PHOTO_BUSY) {
                        unsigned char *bytes = data;
                        for (int i = 0; bytes && i < size; i++) bytes[i] = 0;
                        *msg = SHUTTER;
                        return 0;
                    }
                } else {
                    fw_delay(2);
                }
                continue;
            }
            if (*msg == SHUTTER) {
                timer_length = 0;
                continue;
            }
            /* Keys that can change screens, storage changes, and another capture. */
            if ((*msg >= 0x7000 && *msg <= 0x700a) ||
                *msg == 0x7061 || *msg == 0x7063 ||
                *msg == 0x500d || *msg == 0x5013 || *msg == 0x5014)
                timer_length = 0;
        } else {
            r = fw_receive(queue, msg, data, size);
        }
        if (r == -1) return r;
        extras_idle();
        if (key_log) log_key(*msg);
        if (language_key(*msg)) continue;
        if (keys_handler && keys_handler(*msg)) continue;
        if (timer_enabled && timer_choice && *msg == SHUTTER && !PHOTO_BUSY) {
            timer_start = fw_ticks();
            timer_length = timer_seconds() * TICKS_PER_SECOND;
            continue;
        }
        return r;
    }
}

/* "bl target" placed at addr. */
static u32 arm_bl(u32 addr, u32 target)
{
    return 0xEB000000u | (((target - (addr + 8)) >> 2) & 0x00FFFFFFu);
}

/* Continues the previous HACKKEYS.TXT so several boots can be logged in one session. */
static void key_log_start(void)
{
    int fd = fw_open("C:\\HACKKEYS.TXT", O_RDONLY);
    if (fd >= 0) {
        klen = fw_read(fd, klog, sizeof(klog) - 200);
        fw_close(fd);
        if (klen < 0) klen = 0;
    }
    klen += fw_sprintf(klog + klen, "--- boot\r\n");
}

void keys_apply(void)
{
    key_log = cfg_int("key_log", 0);
    if (key_log) key_log_start();
    if (!key_log && !keys_handler && !language_active() && !extras_active() && !timer_enabled) return;
    if (patch32(RECEIVE_CALL, FW_WORD_RECEIVE_CALL, arm_bl(RECEIVE_CALL, (u32)photo_receive))) {
        if (key_log) log_printf("keys: logging photo mode messages to HACKKEYS.TXT\r\n");
    } else {
        keys_handler = 0;
        timer_enabled = 0;
    }
}
