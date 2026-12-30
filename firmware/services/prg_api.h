/* prg_api.h -- services/prg_api.c for the loader (programs.c) and the simulator (sim/sim_prog.c).
 * What each function does: sdk/include/gilb_app.h. */
#ifndef GILB_PRG_API_H
#define GILB_PRG_API_H
#include "../../sdk/include/gilb_app.h"

void prg_blit(int x, int y, int w, int h, const uint16_t *px, int pitch);
void prg_backlight(int pct);
const uint8_t *prg_glyph(int ch);
int prg_colors(uint16_t *out, int max);
int prg_text(int font, const gilb_box_t *box, int align, const char *s, uint16_t fg, uint16_t bg);
int prg_key(gilb_key_t *ev);
int prg_down(void);
void prg_poll_start(void);           /* before a program starts: POWER counts from here */
int prg_poll(void);
void *prg_open(const char *path, int mode);
long prg_read(void *f, void *buf, unsigned long n);
long prg_write(void *f, const void *buf, unsigned long n);
long prg_seek(void *f, long off);
long prg_size(void *f);
int prg_close(void *f);
int prg_exists(const char *path);
void prg_log(const char *s);

#define PRG_API_COMMON .blit = prg_blit, .backlight = prg_backlight, .glyph = prg_glyph, .key = prg_key, \
    .open = prg_open, .read = prg_read, .write = prg_write, .seek = prg_seek, .size = prg_size, .close = prg_close, \
    .exists = prg_exists, .log = prg_log, .dir = GILB_APP_DIR, .colors = prg_colors, .text = prg_text, .down = prg_down

#endif
