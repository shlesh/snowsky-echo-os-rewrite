/*
 * test_fonts.c -- the ECHO's fonts (firmware/drivers/fonts/echo, tools/make_font.py) in the text engine:
 *   1. each has every letter the standard fonts have, the same lines, and digits of one width
 *   2. a font without one of the sets, or with other lines, is refused and the last one stays
 *   3. damaged files: refused, or drawn, but never a read or a write outside (built with the
 *      compiler's memory checks: tools/check.sh)
 *
 * Usage: test_fonts <damaged copies of each> <font.fnt>...
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"

extern const uint32_t rechord_fonts_blob[];
extern const uint32_t rechord_fonts_len;

static int s_checks, s_fails;
#define OK(cond, ...) do { s_checks++; if (!(cond)) { s_fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static const font_t *const k_f[] = { &font_b13, &font_m13, &font_t17, &font_d28, &font_px };
#define NF ((int)(sizeof k_f / sizeof k_f[0]))

static uint32_t s_rnd = 1;
static uint32_t rnd(uint32_t n)
{
    s_rnd = s_rnd * 1664525u + 1013904223u;
    return (uint32_t)(((uint64_t)s_rnd * n) >> 32);
}

static int utf8(uint32_t c, char *s)
{
    int n = 0;

    if (c < 0x80) s[n++] = (char)c;
    else if (c < 0x800) s[n++] = (char)(0xC0 | c >> 6), s[n++] = (char)(0x80 | (c & 63));
    else s[n++] = (char)(0xE0 | c >> 12), s[n++] = (char)(0x80 | (c >> 6 & 63)), s[n++] = (char)(0x80 | (c & 63));
    s[n] = 0;
    return n;
}

static void standard(void)
{
    if (text_fonts_init(rechord_fonts_blob, rechord_fonts_len) != NF) {
        printf("FAIL: the standard fonts do not load\n");
        exit(1);
    }
}

static uint8_t *load(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b;

    if (!f || fseek(f, 0, SEEK_END) || (*len = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) || !(b = malloc((size_t)*len)) ||
        fread(b, 1, (size_t)*len, f) != (size_t)*len) {
        printf("FAIL: cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    return b;
}

/* Everything the screens do with text, at the band's edges too. The band is exactly as big as its rows. */
static void use(void)
{
    static const char *const k_s[] = {
        "The quick brown fox 0123456789 -1:59:59 /\\|()[]{}<>@#%&*_~^`", "\xC3\x84\xC3\xB6\xC5\x81\xE2\x80\xA6 \xE2\x86\x92 \xEF\xBF\xBD \xF0\x9F\x8E\xB5",
        "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80 \xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7\xE0\xA4\xBF \xE0\xA4\xB0\xE0\xA5\x8D\xE0\xA4\xAE",
    };
    uint16_t *band = malloc(TEXT_BAND_W * 24 * 2);
    text_glyph_t g[64];
    text_line_t ln[3];
    char out[96];

    memset(band, 0, TEXT_BAND_W * 24 * 2);
    for (int f = 0; f < NF; f++)
        for (unsigned i = 0; i < sizeof k_s / sizeof k_s[0]; i++) {
            int w = text_width(k_f[f], k_s[i], -1);

            text_draw_band(k_f[f], band, 100, 24, -5, 118, 0, TEXT_BAND_W, k_s[i], -1, 0xFFFF);
            for (int d = 0; d < 4; d++)                   /* its last letter at the right edge */
                text_draw_band(k_f[f], band, 100, 24, TEXT_BAND_W - w + d, 122, 0, TEXT_BAND_W, k_s[i], -1, 0x07E0);
            text_draw_band(k_f[f], band, 100, 24, 200, 101, 210, 260, k_s[i], -1, 0xF800);
            text_fit(k_f[f], k_s[i], -1, 90, out, sizeof out);
            text_wrap(k_f[f], k_s[i], -1, 120, 3, ln);
            text_shape(k_f[f], k_s[i], -1, g, 64);
        }
    free(band);
}

static void same_letters(const char *path)
{
    static uint8_t has[NF][0x10000 / 8];
    int line[NF][4], bad = 0;
    long len;
    uint8_t *b = load(path, &len);
    char s[4];

    standard();
    memset(has, 0, sizeof has);
    for (int f = 0; f < NF; f++) {
        for (uint32_t c = 0x20; c < 0x10000; c++)
            if ((c < 0xD800 || c > 0xDFFF) && utf8(c, s) && text_has_all(k_f[f], s))
                has[f][c >> 3] |= (uint8_t)(1 << (c & 7));
        line[f][0] = text_line_h(k_f[f]), line[f][1] = text_base(k_f[f]);
        line[f][2] = text_ink_up(k_f[f]), line[f][3] = text_ink_down(k_f[f]);
    }
    OK(len <= 96256, "%s: %ld B do not fit the window", path, len);
    OK(text_fonts_init(b, (uint32_t)len) == NF, "%s: not taken", path);
    for (int f = 0; f < NF; f++) {
        for (uint32_t c = 0x20; c < 0x10000; c++)
            if (has[f][c >> 3] >> (c & 7) & 1 && utf8(c, s) && !text_has_all(k_f[f], s) && bad++ < 5)
                printf("  %s, set %d: no U+%04X\n", path, f, (unsigned)c);
        OK(line[f][0] == text_line_h(k_f[f]) && line[f][1] == text_base(k_f[f]) &&
              line[f][2] == text_ink_up(k_f[f]) && line[f][3] == text_ink_down(k_f[f]), "%s, set %d: other lines", path, f);
        for (char c = '1'; k_f[f] != &font_px && c <= '9'; c++)
            OK(text_width(k_f[f], &c, 1) == text_width(k_f[f], "0", 1), "%s, set %d: %c is not as wide as 0", path, f, c);
    }
    OK(!bad, "%s: %d letters missing", path, bad);
    use();

    {   /* other lines, or a set missing: refused, and this font stays */
        uint32_t o = b[16] | (uint32_t)b[17] << 8 | (uint32_t)b[18] << 16;
        uint8_t *c = malloc((size_t)len);
        int w = text_width(&font_b13, "Hamburg", -1);

        memcpy(c, b, (size_t)len);
        c[o + 5]++;
        OK(text_fonts_init(c, (uint32_t)len) < 0, "%s: a higher line was taken", path);
        c[o + 5]--;
        c[o] = '?';
        OK(text_fonts_init(c, (uint32_t)len) < 0, "%s: a missing set was taken", path);
        free(c);
        OK(text_width(&font_b13, "Hamburg", -1) == w, "%s: gone after a refused one", path);
    }
    standard();
    free(b);
}

/* All ink, the unused pixels at each row's end too: nothing may be drawn right of the clip. */
static void all_ink(const char *path)
{
    long len;
    uint8_t *b = load(path, &len);
    uint16_t *band = malloc(TEXT_BAND_W * 24 * 2);
    int over = 0;

    for (int i = 0; i < NF; i++) {
        const uint8_t *h = b + 16 + 4 * NF + 40 * i;
        uint32_t at = h[24] | (uint32_t)h[25] << 8 | (uint32_t)h[26] << 16, n = h[36] | (uint32_t)h[37] << 8 | (uint32_t)h[38] << 16;

        if (at + n <= (uint32_t)len)
            memset(b + at, 0xFF, n);
    }
    OK(text_fonts_init(b, (uint32_t)len) == NF, "%s: not taken with all ink", path);
    for (int f = 0; f < NF; f++)
        for (char c = '!'; c <= '~'; c++)
            for (int x = TEXT_BAND_W - 24; x < TEXT_BAND_W; x++)
                for (int clip = TEXT_BAND_W - 8; clip <= TEXT_BAND_W; clip += 8) {
                    memset(band, 0, TEXT_BAND_W * 24 * 2);
                    text_draw_band(k_f[f], band, 100, 24, x, 124, 0, clip, &c, 1, 0xFFFF);
                    for (int y = 0; y < 24; y++)
                        for (int k = 0; k < TEXT_BAND_W; k++)
                            over += band[y * TEXT_BAND_W + k] && (k >= clip || k < TEXT_BAND_W - 32);
                }
    OK(!over, "%s: %d pixels outside", path, over);
    standard();
    free(band);
    free(b);
}

static void damaged(const char *path, int times)
{
    long len, m;
    uint8_t *b = load(path, &len);
    int taken = 0;
    /* where the numbers are: the file's header, the sets' (40 B each, right behind it) and the tables */
    const uint32_t part[] = { 16, 16 + 4 * 5 + 40 * 5, 24000, (uint32_t)len };

    for (int t = 0; t < times; t++) {
        uint8_t *c;

        m = t % 8 ? len : (long)rnd((uint32_t)len);
        c = malloc(m ? (size_t)m : 1);                   /* (exactly as long: a read behind it is seen) */
        memcpy(c, b, (size_t)m);
        for (int k = 1 + (int)rnd(4); k > 0 && m; k--) {
            uint32_t at = rnd(part[rnd(4)]) % (uint32_t)m;

            if (rnd(2))
                c[at] = (uint8_t)(rnd(2) ? 0xFF : rnd(256));
            else if ((at &= ~3u) + 4 <= (uint32_t)m)
                memcpy(c + at, (uint32_t[1]){ rnd(2) ? 0xFFFFFFF0u + 4 * rnd(4) : rnd(200000) & ~3u }, 4);
        }
        if (text_fonts_init(c, (uint32_t)m) >= 0) {
            taken++;
            use();
        }
        standard();
        free(c);
    }
    OK(taken > 0 && taken < times, "%s: %d of %d damaged copies taken", path, taken, times);
    free(b);
}

int main(int argc, char **argv)
{
    int times = argc > 1 ? atoi(argv[1]) : 0;

    for (int i = 2; i < argc; i++) {
        same_letters(argv[i]);
        if (i == 2)
            all_ink(argv[i]);
        damaged(argv[i], times);
    }
    OK(argc > 2, "no fonts given");
    printf("test_fonts: %d checks, %d failures\n", s_checks, s_fails);
    return s_fails > 0;
}
