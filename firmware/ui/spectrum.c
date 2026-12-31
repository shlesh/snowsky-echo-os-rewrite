/*
 * spectrum.c -- Now Playing's Spectrum view (BACK tap: Cover -> Lyrics -> Up Next -> Spectrum), in its
 * own overlay (viz, startup/ap_ovl.c): only loaded while it is on screen.
 *
 * Each tick (Now Playing's poll, about 25 a second) takes the 256 frames in the middle of the PCM
 * block the DAC is playing (audio_pcm_window: what is heard now), mono, a Hann window, a fixed-point
 * 256-point FFT, and 24 bars over log-spaced bins; a bar rises at once and falls 4 px a tick, its peak
 * cap holds 12 ticks then falls. Drawn by one custom band op (drivers/display.h display_custom):
 * every pixel of the box from the bars, no op per bar. Nothing is computed while the view is not up.
 */
#include <stdint.h>
#include <string.h>

#include "audio/audio.h"
#include "drivers/display.h"
#include "ui/frame.h"
#include "ui/np_extra.h"
#include "ui/ui.h"
#include "theme/theme.h"
#include "services/config.h"
#include "ui/layout.h"

#define NFFT  256
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define NBAR  24
/* The box, from the layout's [spectrum] (docs/LAYOUTS.md): its bar of kind=spectrum (s_e), parsed
 * before this overlay took the window (startup/ap_ovl.c ap_npx_draw). The bars stand on s_y1; a bar and
 * its gap: BAR_P, the gap 2 px. */
static const lay_el_t *s_e;
/* The box ends above Now Playing's band (rows BAND_Y.., ui/screens.c: progress, volume, seek): a frame
 * that touched the band's rows made np_draw load the lay overlay to draw it, then viz again, every tick
 * (Nya's 512 MB log, 2026-12-02: Spine's 26 px header moved the built-in box to rows 34..139; 41-111 ms
 * frames, the loads 3-38 ms each while the music read the card). */
#define BAND_Y NP_BAND_Y
#define X0    s_e->x
#define Y0    s_e->y
static int s_y1;
#define BAR_P (s_e->w / NBAR > 2 ? s_e->w / NBAR : 2)
#define BAR_W (BAR_P - 2)
#define BAR_H (s_y1 - Y0 + 1 - 4)        /* the tallest bar, its cap above it */

/* sin(2 pi i / 256), i = 0..64, Q15 */
static const int16_t k_sin[65] = {
    0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793, 12539,
    13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403, 22005,
    22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898,
    29268, 29621, 29956, 30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412,
    32521, 32609, 32678, 32728, 32757, 32767,
};
/* the bins of each bar (bar i: bins k_edge[i] .. k_edge[i + 1] - 1; a bin is rate / 256 wide, 172 Hz
 * at 44.1 kHz): about 170 Hz to 16 kHz, closer than octaves at the bottom (a 256-point FFT has one
 * bin there), wider at the top where music has little */
static const uint8_t k_edge[NBAR + 1] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 13, 15, 18, 21, 24, 28, 32, 37, 43, 49, 56, 64, 73, 83, 94,
};

static int16_t s_re[NFFT], s_im[NFFT];
static uint8_t s_bar[NBAR], s_peak[NBAR], s_hold[NBAR];

static int isin(unsigned k)            /* sin(2 pi k / 256), Q15 */
{
    k &= 255u;
    return k < 64u ? k_sin[k] : k < 128u ? k_sin[128u - k] : k < 192u ? -k_sin[k - 128u] : -k_sin[256u - k];
}

static void fft(void)
{
    for (unsigned i = 1, j = 0; i < NFFT; i++) {   /* bit reversal */
        unsigned b = NFFT >> 1;

        for (; j & b; b >>= 1)
            j ^= b;
        j |= b;
        if (i < j) {
            int16_t t = s_re[i];

            s_re[i] = s_re[j];
            s_re[j] = t;
        }
    }
    memset(s_im, 0, sizeof s_im);
    for (unsigned size = 2; size <= NFFT; size <<= 1) {   /* halved each stage: no overflow */
        unsigned half = size >> 1, step = NFFT / size;

        for (unsigned i = 0; i < NFFT; i += size)
            for (unsigned j = 0; j < half; j++) {
                int wr = isin(j * step + 64u), wi = -isin(j * step);
                unsigned a = i + j, b = a + half;
                int tr = (s_re[b] * wr - s_im[b] * wi) >> 15, ti = (s_re[b] * wi + s_im[b] * wr) >> 15;

                s_re[b] = (int16_t)((s_re[a] - tr) >> 1);
                s_im[b] = (int16_t)((s_im[a] - ti) >> 1);
                s_re[a] = (int16_t)((s_re[a] + tr) >> 1);
                s_im[a] = (int16_t)((s_im[a] + ti) >> 1);
            }
    }
}

/* A bin's magnitude as a height: quarter octaves (1.5 dB) of |re| + |im|, 40 of them (60 dB) tall;
 * bar b lifted b / 3 steps (up to 10.5 dB at the top: music's spectrum falls with frequency) */
static int height(unsigned m, int b)
{
    int msb = 31 - __builtin_clz(m | 1u), lv = 4 * msb + (int)(msb >= 2 ? (m >> (msb - 2)) & 3u : 0u);

    lv += b / 3 - 10;
    return lv <= 0 ? 0 : lv >= 40 ? BAR_H : lv * BAR_H / 40;
}

/* s_e: the layout's bars, or none (nothing drawn). live: the cover view's ([np]), NULL: [spectrum]'s */
static int box(const lay_el_t *live)
{
    int n = 1;
    const lay_el_t *els = live ? live : lay_screen_els(LS_SPECTRUM, &n);

    s_e = NULL;
    for (int i = 0; i < n; i++)
        if (els[i].kind == LK_BAR && els[i].field == LF_SPECTRUM && els[i].h > 8) {
            s_e = &els[i];
            s_y1 = Y0 + s_e->h - 1;
            if (s_y1 >= BAND_Y && Y0 < BAND_Y - 16)
                s_y1 = BAND_Y - 1;
        }
    return s_e != NULL;
}

void viz_tick(const lay_el_t *live)
{
    int ok, lo = 255, hi = 0;                /* the rows above the base that change */

    if (!box(live))
        return;
    ok = audio_pcm_window(s_re, NFFT) > 0;

    if (ok) {
        for (unsigned i = 0; i < NFFT; i++) {      /* Hann */
            int w = (32767 - isin(i + 64u)) >> 1;

            s_re[i] = (int16_t)(s_re[i] * w >> 15);
        }
        fft();
    }
    for (int b = 0; b < NBAR; b++) {
        int h = 0, bar = s_bar[b], top = s_peak[b];

        for (unsigned k = k_edge[b]; ok && k < k_edge[b + 1]; k++) {
            int re = s_re[k], im = s_im[k], v = height((unsigned)((re < 0 ? -re : re) + (im < 0 ? -im : im)), b);

            h = v > h ? v : h;
        }
        s_bar[b] = (uint8_t)(h >= s_bar[b] ? h : s_bar[b] > 4 ? s_bar[b] - 4 : 0);
        if (s_bar[b] >= s_peak[b]) {
            s_peak[b] = s_bar[b];
            s_hold[b] = 12;
        } else if (s_hold[b]) {
            s_hold[b]--;
        } else {
            s_peak[b] = s_peak[b] > 2 ? s_peak[b] - 2 : 0;
        }
        if (s_bar[b] != bar || s_peak[b] != top) {      /* (a peak is never below its bar) */
            hi = MAX(hi, MAX(top, s_peak[b]));
            lo = MIN(lo, MIN(bar, s_bar[b]));
        }
    }
    /* Only the rows that change: on a whole screen's spectrum that is most of the work (the pixels go
     * out by hand). 3 more for a peak's 2 rows and the steps, never below the box. */
    if (lo <= hi)                        /* (else nothing moves: paused and all down) */
        ui_invalidate(X0, s_y1 - hi - 3, X0 + NBAR * BAR_P - 1, s_y1 - MAX(lo, 3) + 3);
}

static void band(const display_band_t *d)
{
    const theme_t *t = T;
    uint16_t back = lay_color(s_e->b, t->background), lit = lay_color(s_e->color, t->accent),
             peak = lay_color(s_e->color2, t->text), off = lay_color(s_e->a, t->text_off);
    const int x0 = X0, y1 = s_y1, bar_p = BAR_P, bar_w = BAR_W, bar_h = BAR_H, steps = s_e->flags & LG_STEPS;

    for (int y = d->ya; y <= d->yb; y++) {
        uint16_t *row = d->band + (y - d->band_y) * DISPLAY_W, bk[4] = { back, back, back, back };
        int up = y1 - y, x = d->cx0, b = (x - x0) / bar_p, xe = x0 + b * bar_p + bar_w;  /* up: rows above the base */
        /* steps: an LCD's segments, 3 rows lit and 1 gap; the unlit ones faint (off=), the peak one
         * segment (gaps: Retro's panel) */
        int gap = (up & 3) == 3 || up >= (bar_h & ~3);

        if ((t->grad & 1) && back == t->background)     /* (the theme's gradient behind the bars: ui/frame.c) */
            display_grad_row(bk, back, t->background2, BODY_Y, DISPLAY_H - 1, y);

        for (; x <= d->cx1; b++, xe += bar_p) {         /* a bar and its gap at a time */
            int bar = s_bar[b], top = s_peak[b], c = -1;

            if (steps)
                c = gap ? -1 : up >> 2 < (bar + 3) >> 2 ? lit : top && up >> 2 == top >> 2 ? peak : off;
            else if (up < bar)
                c = (s_e->flags & LG_TINT) && (b & 1) ? peak : lit;
            else if (top && (unsigned)(up - top - 1) < 2u)
                c = peak;
            for (; x < xe + 2 && x <= d->cx1; x++)
                row[x] = c >= 0 && x < xe ? (uint16_t)c : bk[x & 3];
        }
    }
}

static const char *viz_words(const lay_el_t *e, char *b, int cap)
{
    return e->field == LF_TITLE ? g_np.title : e->field == LF_ARTIST ? g_np.artist : e->field == LF_ALBUM ? g_np.album : "";
}

void viz_draw(const lay_el_t *live)
{
    lay_ctx_t x = { viz_words, 0, 0, 0, NO_ICON, 0, T->text, 137 };

    if (!live)
        lay_screen_draw(LS_SPECTRUM, &x, 0);   /* (what else the layout has: words, boxes) */
    if (box(live))
        display_custom(X0, Y0, X0 + NBAR * BAR_P - 1, s_y1, band, 0, 1);
}
