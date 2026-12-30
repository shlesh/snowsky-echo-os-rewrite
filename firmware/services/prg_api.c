/*
 * prg_api.c -- the half of a program's API (sdk/include/gilb_app.h) that asks nothing of the chip: the
 * screen, the buttons, POWER held, files. In the prg overlay with programs.c; the simulator builds it too
 * (sim/sim_prog.c), so a program there runs on the same code.
 */
#include <stddef.h>

#include "services/prg_api.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/font.h"
#include "drivers/panel_io.h"
#include "drivers/text.h"
#include "services/fs.h"
#include "services/input.h"
#include "services/log.h"
#include "theme/theme.h"

void ap_pump(void);                  /* startup/ap_ui.c: the music, storage queue, log, BT */

static uint32_t s_power_t0;          /* POWER held since (prg_poll), 0 = up */

/* ---- the screen ---- */

void prg_blit(int x, int y, int w, int h, const uint16_t *px, int pitch)
{
    if (!px || w <= 0 || h <= 0)
        return;
    if (x < 0) { px -= x; w += x; x = 0; }
    if (y < 0) { px -= (long)y * pitch; h += y; y = 0; }
    if (x + w > DISPLAY_W)
        w = DISPLAY_W - x;
    if (y + h > DISPLAY_H)
        h = DISPLAY_H - y;
    if (w <= 0 || h <= 0)
        return;
    for (int r = 0; r < h; r += DISPLAY_BAND_ROWS) {   /* (the display's own band size, proven) */
        int n = h - r < DISPLAY_BAND_ROWS ? h - r : DISPLAY_BAND_ROWS;
        panel_io_blit(x, y + r + PANEL_ROW_OFFSET, x + w - 1, y + r + n - 1 + PANEL_ROW_OFFSET,
                      px + (long)r * pitch, pitch);
    }
}

void prg_backlight(int pct)
{
    backlight_set(pct <= 0 ? 0 : pct >= 100 ? 100 : 100 - pct);
}

const uint8_t *prg_glyph(int ch)
{
    return font_glyph((uint8_t)ch);
}

/* (version 7) The theme's colours, in GC_*'s order. */
int prg_colors(uint16_t *out, int max)
{
    const theme_t *t = theme_get();
    const uint16_t c[GC_COUNT] = {
        [GC_BACK] = t->background, [GC_SURFACE] = t->surface, [GC_TEXT] = t->text, [GC_DIM] = t->text_dim,
        [GC_ACCENT] = t->accent, [GC_DANGER] = t->danger, [GC_SUCCESS] = t->success, [GC_WARN] = t->warn,
        [GC_DIVIDER] = t->divider, [GC_ON_ACCENT] = t->on_accent,
    };
    int n = 0;

    for (; out && n < max && n < GC_COUNT; n++)
        out[n] = c[n];
    return n;
}

/* (version 7) One line of text, drawn as the player's own screens are: a display list of two entries. */
int prg_text(int font, const gilb_box_t *b, int align, const char *s, uint16_t fg, uint16_t bg)
{
    static const font_t *const k[] = { &font_s8, &font_b13, &font_m13, &font_t17, &font_d28 };
    const font_t *f = k[font >= 0 && font <= GT_BIG ? font : GT_BODY];
    int w = 0, n = 0, x;

    if (s) {
        while (s[n])
            n++;
        w = text_width(f, s, n);
    }
    if (!b || b->w <= 0 || b->h <= 0)
        return w;
    x = align == GA_LEFT || w > b->w ? b->x : align == GA_RIGHT ? b->x + b->w - w : b->x + (b->w - w) / 2;
    display_clear(bg);
    display_text(f, b->x, b->y, b->x + b->w - 1, b->y + b->h - 1, x,
                 b->y + (b->h - text_line_h(f)) / 2 + text_base(f), s, n, fg);
    display_flush_rect(b->x, b->y, b->x + b->w - 1, b->y + b->h - 1);
    return w;
}

/* ---- the buttons ---- */

int prg_key(gilb_key_t *ev)
{
    input_event_t e;

    if (input_next(&e) <= 0)
        return 0;
    ev->key = e.key;
    ev->gesture = e.gesture;
    ev->taps = e.taps;
    ev->steps = e.steps;
    ev->t_ms = e.t_ms;
    return 1;
}

/* (version 7) What the wire reads now. */
int prg_down(void)
{
    return input_map_adc(keys_adc());
}

void prg_poll_start(void)
{
    s_power_t0 = 0;
}

/* The player's own work, and POWER: 1 once it was held for 2 s. */
int prg_poll(void)
{
    uint32_t now = time_ms();

    input_scan(keys_adc(), keys_power());
    ap_pump();
    if (!keys_power())
        s_power_t0 = 0;
    else if (!s_power_t0)
        s_power_t0 = now | 1u;
    /* (signed: t0 is now | 1, a millisecond ahead when now is even, and an unsigned
       now - t0 then read as "held for ever": a tap left the program) */
    return s_power_t0 && (int32_t)(now - s_power_t0) >= 2000;
}

/* ---- files, the log ---- */

void *prg_open(const char *path, int mode)
{
    if (!path)
        return NULL;
    return mode == GF_WRITE ? fs_open_write(path) : mode == GF_APPEND ? fs_open_append(path) : fs_open_read(path);
}

long prg_read(void *f, void *buf, unsigned long n) { return f ? fs_read(f, buf, n) : -1; }
long prg_write(void *f, const void *buf, unsigned long n) { return f ? fs_write(f, buf, n) : -1; }
long prg_seek(void *f, long off) { return f ? fs_seek(f, off) : -1; }
long prg_size(void *f) { return f ? fs_file_size(f) : -1; }
int prg_close(void *f) { return f ? fs_close(f) : -1; }
int prg_exists(const char *path) { return path ? fs_exists(path) : 0; }
void prg_log(const char *s) { log_printf("app: %s", s ? s : ""); }
