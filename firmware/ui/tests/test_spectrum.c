/*
 * test_spectrum.c -- ui/spectrum.c redraws only the rows whose bars or peaks changed. Here the panel is a
 * picture in memory: after every tick only the area given to ui_invalidate is drawn, a few rows at a time and
 * cut at both sides as the display code does, and the whole box must then be what a full redraw gives, worked
 * out pixel by pixel. Nothing outside the box may be asked for: the row below it is another overlay's.
 *   cc -std=c99 -Wall -Werror -Ifirmware -Ifirmware/ui -Ifirmware/drivers firmware/ui/tests/test_spectrum.c
 */
#include <stdio.h>
#include <stdlib.h>

#include "ui/spectrum.c"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 5) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)

np_now_t g_np;
static uint16_t s_panel[DISPLAY_H][DISPLAY_W], s_band[8 * DISPLAY_W];
static theme_t s_theme;
static lay_el_t s_el;
static int s_loud, s_ok, s_calls, s_rows, s_a[4], s_dirty;

const theme_t *theme_get(void) { return &s_theme; }
uint16_t lay_color(unsigned c, uint16_t dflt) { return c ? (uint16_t)(0x1000u + c) : dflt; }
const lay_el_t *lay_screen_els(int id, int *n) { (void)id; *n = 1; return &s_el; }
void lay_screen_draw(int id, const lay_ctx_t *c, int dy) { (void)id; (void)c; (void)dy; }
void display_grad_row(uint16_t pat[4], uint16_t top, uint16_t bottom, int gy0, int gy1, int y)
{
    for (int i = 0; i < 4; i++)
        pat[i] = (uint16_t)(0x4000 + y * 4 + i);
}
int audio_pcm_window(int16_t *out, int n)
{
    for (int i = 0; i < n; i++)
        out[i] = (int16_t)(s_loud ? (rand() % (2 * s_loud) - s_loud) * (i % (1 + rand() % 3) ? 1 : -1) : 0);
    return s_ok ? n : 0;
}
void ui_invalidate(int x0, int y0, int x1, int y1)
{
    s_a[0] = x0; s_a[1] = y0; s_a[2] = x1; s_a[3] = y1;
    s_dirty = 1;
}

/* the dirty area only, in bands of 1..8 rows and in two pieces side by side */
void display_custom(int x0, int y0, int x1, int y1, display_band_fn fn, uint32_t arg, int opaque)
{
    int split = s_a[0] + rand() % (s_a[2] - s_a[0] + 1);

    (void)opaque;
    for (int side = 0; side < 2; side++)
        for (int y = MAX(y0, s_a[1]), h; y <= MIN(y1, s_a[3]); y += h) {
            display_band_t d = { s_band, y, 0, x0, y0, x1, y1, y, 0, 0, 0, arg };

            h = MIN(1 + rand() % 8, MIN(y1, s_a[3]) - y + 1);
            d.band_h = h;
            d.yb = y + h - 1;
            d.cx0 = MAX(x0, side ? split + 1 : s_a[0]);
            d.cx1 = MIN(x1, side ? s_a[2] : split);
            if (d.cx0 > d.cx1)
                continue;
            for (int i = 0; i < 8 * DISPLAY_W; i++)
                s_band[i] = 0xDEAD;
            fn(&d);
            s_calls++;
            s_rows += side ? 0 : h;
            for (int r = 0; r < 8; r++)
                for (int x = 0; x < DISPLAY_W; x++) {
                    int in = r < h && x >= d.cx0 && x <= d.cx1;

                    CHECK(in == (s_band[r * DISPLAY_W + x] != 0xDEAD), "row %d column %d %s", y + r, x,
                          in ? "not written" : "written outside the piece");
                    if (in)
                        s_panel[y + r][x] = s_band[r * DISPLAY_W + x];
                }
        }
}

static uint16_t want(int x, int y)
{
    int p = MAX(s_el.w / NBAR, 2), b = (x - s_el.x) / p, in = (x - s_el.x) % p < p - 2, up = s_y1 - y,
        most = (s_y1 - s_el.y + 1 - 4) & ~3;
    uint16_t bk = s_el.b ? (uint16_t)(0x1000u + s_el.b) : s_theme.background, lit = 0x1001, peak = 0x1002, off = 0x1003;

    if ((s_theme.grad & 1) && !s_el.b)
        bk = (uint16_t)(0x4000 + y * 4 + (x & 3));
    if (!in)
        return bk;
    if (s_el.flags & LG_STEPS)
        return (up & 3) == 3 || up >= most ? bk : up >> 2 < (s_bar[b] + 3) >> 2 ? lit
             : s_peak[b] && up >> 2 == s_peak[b] >> 2 ? peak : off;
    return up < s_bar[b] ? (s_el.flags & LG_TINT) && (b & 1) ? peak : lit
         : s_peak[b] && up >= s_peak[b] + 1 && up <= s_peak[b] + 2 ? peak : bk;
}

static void run(int x, int y, int w, int h, int flags, int grad, int back)
{
    static const int k_loud[] = { 0, 40, 900, 9000, 16000, 300, 0, 0, 16000, 2 };
    int last;

    memset(&s_el, 0, sizeof s_el);
    s_el.kind = LK_BAR; s_el.field = LF_SPECTRUM; s_el.flags = (uint8_t)flags;
    s_el.x = (int16_t)x; s_el.y = (int16_t)y; s_el.w = (int16_t)w; s_el.h = (int16_t)h;
    s_el.color = 1; s_el.color2 = 2; s_el.a = 3; s_el.b = (uint8_t)back;
    s_theme.background = 0x0AAA;
    s_theme.grad = (uint8_t)grad;
    memset(s_bar, 0, sizeof s_bar); memset(s_peak, 0, sizeof s_peak); memset(s_hold, 0, sizeof s_hold);
    last = y + h - 1 >= NP_BAND_Y && y < NP_BAND_Y - 16 ? NP_BAND_Y - 1 : y + h - 1;
    s_a[0] = 0; s_a[1] = 0; s_a[2] = DISPLAY_W - 1; s_a[3] = DISPLAY_H - 1;
    viz_draw(NULL);                                      /* the view opens: all of it */
    for (int tick = 0; tick < 200; tick++) {
        int bad = 0;

        s_loud = k_loud[tick / 20];
        s_ok = tick / 20 != 7;                           /* (paused: they fall, then nothing is drawn) */
        s_dirty = 0;
        viz_tick(NULL);
        if (s_dirty) {
            CHECK(s_a[1] >= y && s_a[3] <= last && s_a[1] <= s_a[3] && s_a[0] >= x && s_a[2] < x + w,
                  "asks for %d..%d, the box is %d..%d", s_a[1], s_a[3], y, last);
            viz_draw(NULL);
        }
        for (int r = y; r <= last; r++)
            for (int c = x; c < x + NBAR * MAX(w / NBAR, 2); c++)
                bad += s_panel[r][c] != want(c, r);
        CHECK(!bad, "box %d,%d %dx%d flags %x tick %d: %d wrong pixels", x, y, w, h, flags, tick, bad);
    }
    CHECK(!s_dirty || s_loud, "still drawing though nothing moves");
}

int main(void)
{
    static const int k_flags[] = { 0, LG_TINT, LG_STEPS };

    srand(1);
    for (int f = 0; f < 3; f++)
        for (int g = 0; g < 3; g++) {
            run(0, 28, DISPLAY_W, NP_BAND_Y - 28, k_flags[f], g == 1, g == 2 ? 9 : 0);      /* the whole screen */
            run(5, 40, 130, 26, k_flags[f], g == 1, g == 2 ? 9 : 0);                        /* small, next to a cover */
            run(3, NP_BAND_Y - 60, 77, 90, k_flags[f], g == 1, g == 2 ? 9 : 0);             /* cut at the band */
            run(0, 30, 72, 9, k_flags[f], g == 1, g == 2 ? 9 : 0);                          /* the smallest there is */
        }
    printf("spectrum: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
