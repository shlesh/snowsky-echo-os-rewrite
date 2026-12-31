/*
 * Album covers from song files (services/cover_find.c, jpeg.c), on a PC, under the compiler's checks for
 * memory and arithmetic. usage: test_cover DIR [damaged copies of each file]   (gen_cover_fixtures.py made DIR)
 *
 *  1. every picture, at every size the player uses, against ffmpeg's reading of it, averaged down;
 *  2. every song gives the picture its name says, or none;
 *  3. damaged copies: any answer, but an answer: no crash, no loop, never a row out of order.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cover_find.h"

static uint8_t *g_d;
static uint32_t g_n;
static uint16_t g_px[JPG_MAX * JPG_MAX];
static int g_rows, g_fail, g_checks;

static uint32_t rd(void *u, uint32_t off, void *b, uint32_t n)
{
    (void)u;
    if (off >= g_n)
        return 0;
    n = n > g_n - off ? g_n - off : n;
    memcpy(b, g_d + off, n);
    return n;
}

static int row(void *u, int y, const uint16_t *p, int w)
{
    (void)u;
    if (y != g_rows || y >= w || w > JPG_MAX) {
        printf("row %d of %d came as number %d\n", y, w, g_rows);
        exit(1);
    }
    memcpy(g_px + y * w, p, (size_t)w * 2);
    g_rows++;
    return 0;
}

static int load(const char *dir, const char *name)
{
    char p[512];
    FILE *f;

    snprintf(p, sizeof p, "%s/%s", dir, name);
    if (!(f = fopen(p, "rb")))
        return -1;
    free(g_d);
    fseek(f, 0, SEEK_END);
    g_n = (uint32_t)ftell(f);
    rewind(f);
    g_d = malloc(g_n + 1);
    if (fread(g_d, 1, g_n, f) != g_n)
        g_n = 0;
    fclose(f);
    return 0;
}

static int decode(uint32_t a, uint32_t b, int un, int side)            /* the square's side, 0: refused */
{
    static jpg_t j;
    long most = 40000000;
    int r;

    g_rows = 0;
    jpg_start(&j, rd, row, NULL, a, b, un, side);
    while (!(r = jpg_step(&j)))
        if (!most--) {
            printf("a picture without an end\n");
            exit(1);
        }
    if (r > 0 && g_rows != j.size) {
        printf("%d rows of %d\n", g_rows, j.size);
        exit(1);
    }
    return r > 0 ? j.size : 0;
}

static double differs(const char *dir, const char *pic, int len, int side)     /* mean, of 255; -1: no reference */
{
    char p[512];
    int w, h, m, x0, y0;
    double sum = 0;
    uint8_t *d;
    FILE *f;

    snprintf(p, sizeof p, "%s/%.*s.rgb", dir, len, pic);
    if (!(f = fopen(p, "rb")) || fscanf(f, "%d %d", &w, &h) != 2 || fgetc(f) != '\n')
        return -1;
    d = malloc((size_t)w * h * 3);
    if (fread(d, 3, (size_t)w * h, f) != (size_t)w * h)
        return -1;
    fclose(f);
    m = w < h ? w : h;
    x0 = (w - m) / 2;
    y0 = (h - m) / 2;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            uint16_t c = g_px[y * side + x];
            double got[3] = { (c >> 11) * 255 / 31.0, (c >> 5 & 63) * 255 / 63.0, (c & 31) * 255 / 31.0 }, s[3] = { 0 }, n = 0;

            for (int v = y * m / side; v < ((y + 1) * m + side - 1) / side; v++)
                for (int u = x * m / side; u < ((x + 1) * m + side - 1) / side; u++, n++)
                    for (int k = 0; k < 3; k++)
                        s[k] += d[((y0 + v) * w + x0 + u) * 3 + k];
            for (int k = 0; k < 3; k++)
                sum += got[k] > s[k] / n ? got[k] - s[k] / n : s[k] / n - got[k];
        }
    free(d);
    return sum / side / side / 3;
}

static void check(int ok, const char *what, const char *name, int side, double d)
{
    g_checks++;
    if (!ok) {
        g_fail++;
        printf("FAIL %s: %s, side %d: %.2f\n", name, what, side, d);
    }
}

static int song(int side)                                              /* as services/cover.c does it */
{
    cover_place_t p;
    uint8_t buf[512];
    int r;

    for (int n = 0; cover_place(rd, NULL, g_n, n, &p); n++) {
        if (n > 8 || p.b > g_n || p.a > p.b) {
            printf("place %d: %u..%u of %u\n", n, (unsigned)p.a, (unsigned)p.b, (unsigned)g_n);
            exit(1);
        }
        while (!(r = cover_seek(rd, NULL, &p, buf)))
            ;
        if (r > 0 && (r = decode(p.a, p.b, p.un, side)) > 0)
            return r;
    }
    return 0;
}

int main(int argc, char **argv)
{
    static const int k_side[] = { 56, 84, 132, 196 };
    int most = argc > 2 ? atoi(argv[2]) : 40, songs = 0, pics = 0, shown = 0, damaged = 0;
    struct dirent *e;
    DIR *d = opendir(argv[1]);

    srand(1);
    while (d && (e = readdir(d))) {
        const char *n = e->d_name, *dash = strchr(n, '-');
        int jpg = strstr(n, ".jpg") != NULL;

        if (n[0] == '.' || strstr(n, ".rgb") || load(argv[1], n))
            continue;
        if (jpg)
            for (unsigned i = 0; i < 4; i++) {
                int side = decode(0, g_n, 0, k_side[i]);
                double x = side ? differs(argv[1], n, (int)strlen(n) - 4, side) : 0;

                /* (a progressive picture's first pass: less exact, no less than this) */
                check(side > 0 && x >= 0 && x < (strstr(n, "steps") ? 9 : 6), "not as ffmpeg reads it", n, side, x);
                if (argc > 3)
                    printf("%-14s %3d %5.2f\n", n, side, x);
            }
        else {
            int side = song(84), none = !strncmp(n, "none", 4);

            check(none ? !side : side > 0 && differs(argv[1], n, (int)(dash - n), side) < 9 &&
                  differs(argv[1], n, (int)(dash - n), side) >= 0, none ? "has none" : "not its picture", n, side, 0);
        }
        *(jpg ? &pics : &songs) += 1;
        if (g_n > 300000 || !g_n)
            continue;
        for (int k = 0; k < most; k++) {                               /* damaged: more often near the start */
            uint32_t len = g_n;
            uint8_t was[16];
            uint32_t at[16];
            int m = 1 + rand() % 16;

            for (int i = 0; i < m; i++) {
                at[i] = (uint32_t)rand() % (rand() % 3 && len > 900 ? 900 : len);
                was[i] = g_d[at[i]];
                g_d[at[i]] = (uint8_t)(rand() % 3 ? rand() : rand() & 1 ? 255 : 0);
            }
            if (rand() % 4 == 0)
                g_n = (uint32_t)rand() % len;
            shown += (jpg ? decode(0, g_n, rand() % 8 == 0, k_side[rand() & 3]) : song(k_side[rand() & 3])) > 0;
            damaged++;
            g_n = len;
            while (m-- > 0)
                g_d[at[m]] = was[m];
        }
    }
    if (d)
        closedir(d);
    free(g_d);
    printf("covers: %d pictures, %d songs, %d checks, %d failed; %d damaged copies (%d still shown)\n", pics, songs, g_checks,
           g_fail, damaged, shown);
    return g_fail || pics < 12 || songs < 20;
}
