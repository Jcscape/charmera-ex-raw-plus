#ifndef MODS_H
#define MODS_H

void presets_apply(void);
void sounds_apply(void);
void boot_apply(void);
void film_apply(void);
void keys_apply(void);
void language_apply(void);
int language_key(u32 msg);
int language_active(void);
int restore_apply(void);
void blink_apply(void);
void raw_probe_apply(void);
int raw_probe_enabled(void);
int raw_probe_hooked(void);
void raw_probe_set(int on);
int raw_long_get(void);
int raw_align_get(void);
void raw_align_set(int on);
void raw_long_set(int s);
void raw_probe_capture(int w, int h);
void raw_probe_finish(u32 status);
void raw_probe_gallery(void);
void blink_hold(int on);
int timer_enable(void);
int timer_available(void);
int timer_seconds(void);
void timer_adjust(int direction);
void timer_preview(unsigned short *frame);
void last_film_load(int count);
int last_film_get(void);
void last_film_select(int mode);

/* PIXEL modes (mods/pixel.c): two-tone, dither and four-shade looks. */
void pixel_apply(void);
int pixel_capture(unsigned char *buf, int w, int h);
void pixel_preview(unsigned short *frame);
int pixel_mode(void);
const char *pixel_name(void);
void pixel_set_mode(int m);

/* UI color themes (mods/theme.c). */
#define THEMES 13
void theme_apply(void);
void theme_set(int t);
int theme_get(void);
const char *theme_name(void);
const char *theme_word(void);
unsigned short theme_text_color(void);

/* Extras (mods/extras.c): hidden firmware features and per-photo effects. */
void extras_apply(void);
void extras_capture(unsigned char *buf, int w, int h, char *note);
void extras_capture_done(u32 t0);
u32 extras_ticks(void);
void extras_idle(void);
void extras_preview(unsigned short *frame);
int extras_active(void);
int extras_burst(void);
void extras_set_burst(int on);
int extras_lottery(void);
void extras_set_lottery(int level);
int extras_grain(void);
void extras_set_grain(int strength);
int extras_bloom(void);
void extras_set_bloom(int strength);

/* Set by a mod to see photo mode messages first; return 1 to swallow one (mods/keys.c). */
extern int (*keys_handler)(u32 msg);

/* Film border (mods/border.c). */
enum { BORDER_NEGATIVE, BORDER_SLIDE, BORDER_MONO, BORDER_STYLES };
#define PREVIEW_W  160
#define PREVIEW_H  80
#define PREVIEW_X0 24
#define PREVIEW_X1 136
void border_draw(unsigned char *buf, int w, int h, const char *label, int style, int number);
void border_preview(unsigned short *frame, int style);
const unsigned char *film_glyph(char c);   /* 5x7 font row bytes (mods/film.c) */

/* Stock photo frames (mods/frames.c). */
#define FRAMES 4
int frames_capture(unsigned char *buf, int w, int h, int f);
void frames_preview(unsigned short *frame, int f);
const char *frames_name(int f);

#endif
