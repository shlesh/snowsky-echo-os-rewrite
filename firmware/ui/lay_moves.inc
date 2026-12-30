/*
 * lay_moves.inc -- the parts of Now Playing's layout that change every second: the progress bar and the times.
 *
 * The ECHO: in main memory (ui/screens.c includes it), so that a second's redraw next to the live spectrum needs no
 * overlay. The Echo Mini: in the lay overlay (ui/layout.c includes it), which is in the window then anyway.
 */
int player_get_volume(void);              /* (player/player_audio.c: the volume in dB) */

LAY_MOVES void lay_bar(const lay_el_t *e)
{
    const theme_t *t = T;
    int w = e->w, fill;

    if (e->field == LF_SPECTRUM)         /* (the live spectrum: np_light(), ui/spectrum.c) */
        return;
    if (e->field == LF_VOLUME) {
        int db = player_get_volume();

        fill = (db + 60) * w / 60;
    } else {
        fill = g_np.dur ? (int)((uint32_t)w * (g_np.pos < g_np.dur ? g_np.pos : g_np.dur) / g_np.dur) : 0;
    }
    fill = fill < 0 ? 0 : fill > w ? w : fill;
    if (e->flags & LG_STEPS) {           /* steps: cells of 6 px, 2 apart, lit up to the fill */
        for (int x = 0; x + 6 <= w; x += 8)
            ui_fill(e->x + x, e->y, 6, e->h, x < fill ? lay_color(e->color, t->bar_fill) : lay_color(e->color2, t->surface));
        return;
    }
    if (e->flags & LG_ALT) {             /* outline: a frame, the fill inside it */
        ui_frame_rect(e->x, e->y, w, e->h, lay_color(e->color2, t->text));
        if (fill > 2)
            ui_fill(e->x + 2, e->y + 2, (fill < w - 2 ? fill : w - 2) - 2, e->h - 4, lay_color(e->color, t->bar_fill));
    } else {                             /* line: the track, its fill, the head */
        ui_fill(e->x, e->y, w, e->h, lay_color(e->color2, t->bar_track));
        ui_fill(e->x, e->y, fill, e->h, lay_color(e->color, t->bar_fill));
        if (e->field == LF_PROGRESS)
            ui_fill(e->x + fill - 1, e->y - 2, 2, e->h + 4, t->text);
    }
}

LAY_MOVES void lay_fmt_t(char *o, int cap, uint32_t s)
{
    if (s >= 3600u)
        snprintf(o, (unsigned)cap, "%u:%02u:%02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u), (unsigned)(s % 60u));
    else
        snprintf(o, (unsigned)cap, "%u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u));
}

/* elapsed, or remaining ("-2:31"; the pixel font has no U+2212: its "-") */
LAY_MOVES void lay_time(const lay_el_t *e, char *b, int cap)
{
    b[0] = 0;
    if (e->field == LF_ELAPSED) {
        lay_fmt_t(b, cap, g_np.pos);
    } else if (g_np.dur) {
        int m = e->font == LFN_PX ? 1 : 3;

        memcpy(b, m == 1 ? "-" : "\xE2\x88\x92", (size_t)m);
        lay_fmt_t(b + m, cap - m, g_np.dur > g_np.pos ? g_np.dur - g_np.pos : 0);
    }
}
