/*
 * prg_list.c -- Home > Games: the list of programs and the loader's messages, in the look of the player's
 * own menus (prg_list.h). In the prg overlay; the simulator builds it too.
 */
#include <stdio.h>
#include <string.h>

#include "services/prg_list.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/panel_io.h"
#include "services/input.h"
#include "services/power.h"
#include "ui/frame.h"
#include "ui/layout.h"
#include "ui/nav.h"
#include "ui/ui.h"

void ap_pump(void);                      /* startup/ap_ui.c: the music, storage queue, log, BT */

/* The ground and the header, as on every page. */
static void ground(void)
{
    hdr_t h;

    memset(&h, 0, sizeof h);
    nav_header(&h);
    h.icon = ICON_GAMEPAD;
    snprintf(h.title, sizeof h.title, "Games");
    frame_status(&h);
    display_clear(T->background);
}

static void finish(void)
{
    frame_draw();                        /* (last, as in nav_draw: a layout's taller header is over the rows) */
    display_flush_rows(0, DISPLAY_H - 1);
    ui_invalidate_all();                 /* (the pages' own state of the screen is no longer true) */
}

static void draw(const char (*name)[PRG_NAME], int n, int sel, int top, int rows, int rh)
{
    rc_t c;

    ground();
    memset(&c, 0, sizeof c);
    c.icon = ICON_PLAY;
    for (int i = 0; i < rows && top + i < n; i++) {
        snprintf(c.t, sizeof c.t, "%s", name[top + i]);
        list_row_draw(&c, LIST_Y + i * rh, top + i == sel);
    }
    if (n > rows) {                      /* the scrollbar */
        int h = rows * rh - 4, th = h * rows / n;

        ui_fill(DISPLAY_W - 3, LIST_Y + 2 + (h - th) * top / (n - rows), 3, th, T->scroll);
    }
    finish();
}

/* The next button (let go, or held), or KEY_NONE after ms. */
static int next_key(uint32_t ms, int *steps)
{
    uint32_t t0 = time_ms();
    input_event_t ev;

    while (time_ms() - t0 < ms) {
        input_scan(keys_adc(), keys_power());
        while (input_next(&ev) > 0)
            if (ev.gesture == IG_TAP || ev.gesture == IG_REPEAT || ev.gesture == IG_HOLD) {
                power_activity();
                *steps = ev.gesture == IG_REPEAT ? ev.steps : 1;
                return ev.key;
            }
        ap_pump();
        cpu_wait_tick();
    }
    return KEY_NONE;
}

void prg_drain(void)
{
    input_event_t ev;

    while (input_next(&ev) > 0)
        ;
}

void prg_message(const char *l1, const char *l2, int wait)
{
    int x = 40, w = DISPLAY_W - 2 * x, s;

    ground();
    ui_text(look_font(l1, &font_m13), x, DISPLAY_H / 2 - 8, w, 1, l1, T->text, 0, DISPLAY_H - 1);
    if (l2)
        ui_text(look_font(l2, &font_b13), x, DISPLAY_H / 2 + 14, w, 1, l2, T->text_dim, 0, DISPLAY_H - 1);
    if (wait)
        ui_text(look_font("Any button: back", &font_b13), x, DISPLAY_H - 14, w, 1, "Any button: back", T->accent, 0,
                DISPLAY_H - 1);
    finish();
    if (wait)
        next_key(60000u, &s);
}

int prg_pick(const char (*name)[PRG_NAME], int n, int *sel)
{
    int rh = g_lrow_h >= 18 ? g_lrow_h : 21, rows = LIST_ROWS(rh), top = 0;

    for (;;) {
        int steps, k;

        if (*sel < top)
            top = *sel;
        else if (*sel >= top + rows)
            top = *sel - rows + 1;
        draw(name, n, *sel, top, rows, rh);
        k = next_key(0xFFFFFFFFu, &steps);
        if (k == nav_kmap(KEY_LIST_UP))
            *sel = *sel - steps < 0 ? 0 : *sel - steps;
        else if (k == nav_kmap(KEY_LIST_DN))
            *sel = *sel + steps >= n ? n - 1 : *sel + steps;
        else if (k == KEY_SELECT)
            return 1;
        else if (k == KEY_BACK || k == KEY_POWER || k == KEY_MENU)
            return 0;
    }
}
