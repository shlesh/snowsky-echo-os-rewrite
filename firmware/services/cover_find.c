/*
 * cover_find.c -- see cover_find.h. Every length in a file is checked against what holds it, and every
 * walk has an end: a damaged file has no cover, nothing worse.
 */
#include <string.h>

#include "cover_find.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }

typedef struct {
    jpg_read_t rd;
    void *u;
    uint32_t size;
    int n;                                /* the place asked for: counted down */
    cover_place_t *p;
} find_t;

static int take(const find_t *f, uint32_t at, uint8_t *b, uint32_t n)
{
    return at < f->size && n <= f->size - at && f->rd(f->u, at, b, n) == n;
}

static int place(find_t *f, uint32_t a, uint32_t len, int un)      /* 1: this is the one asked for */
{
    if (a >= f->size || !len || f->n-- > 0)
        return 0;
    f->p->a = a;
    f->p->b = len > f->size - a ? f->size : a + len;
    f->p->un = (uint8_t)un;
    return 1;
}

/* An ID3v2 tag at `at`: its whole length, 0 when there is none. *hit: its frames are the place. */
static uint32_t id3(find_t *f, uint32_t at, int *hit)
{
    uint8_t h[10];
    uint32_t n;

    if (!take(f, at, h, 10) || memcmp(h, "ID3", 3) || (h[6] | h[7] | h[8] | h[9]) > 127)
        return 0;
    n = (uint32_t)h[6] << 21 | (uint32_t)h[7] << 14 | (uint32_t)h[8] << 7 | h[9];
    *hit = place(f, at + 10, n, h[5] >> 7);
    return n + (h[5] & 16 ? 20 : 10);
}

static int flac(find_t *f, uint32_t at)                             /* at: after "fLaC" */
{
    uint32_t a = 0, len = 0;
    uint8_t h[8];

    for (int i = 0; i < 128 && take(f, at, h, 8); i++) {
        uint32_t n = be32(h) & 0xFFFFFF;

        if ((h[0] & 127) == 6 && n > 32 && (!len || be32(h + 4) == 3)) {   /* (3: the front cover) */
            a = at + 8;
            len = n - 4;
            if (be32(h + 4) == 3)
                break;
        }
        if (h[0] & 128 || n > f->size)
            break;
        at += 4 + n;
    }
    return place(f, a, len, 0);
}

/* RIFF and AIFF chunks from at: an "id3 " one */
static int chunks(find_t *f, uint32_t at, int big)
{
    uint8_t h[8];

    for (int i = 0; i < 128 && take(f, at, h, 8); i++) {
        uint32_t n = big ? be32(h + 4) : le32(h + 4);
        int hit = 0;

        if ((h[0] | 32) == 'i' && (h[1] | 32) == 'd' && h[2] == '3' && id3(f, at + 8, &hit) && hit)
            return 1;
        if (n > f->size || at > f->size)
            break;
        at += 8 + n + (n & 1);
    }
    return 0;
}

static int mp4(find_t *f)
{
    static const char k_way[5][5] = { "moov", "udta", "meta", "ilst", "covr" };
    uint32_t a = 0, b = f->size;

    for (int d = 0, i = 0; d < 5 && i < 512; i++) {
        uint8_t h[16];
        uint32_t n, head = 8;

        if (a >= b || !take(f, a, h, 8))
            return 0;
        n = be32(h);
        if (n == 1) {                                               /* (a 64-bit length) */
            if (!take(f, a, h, 16) || be32(h + 8))
                return 0;
            n = be32(h + 12);
            head = 16;
        }
        if (!n || n > b - a)
            n = b - a;
        if (n < head)
            return 0;
        if (memcmp(h + 4, k_way[d], 4)) {
            a += n;
            continue;
        }
        b = a + n;
        a += head + (d == 2 ? 4 : 0);                               /* (meta: a version first) */
        d++;
        if (d == 5)
            return a < b && place(f, a, b - a, 0);
    }
    return 0;
}

int cover_place(jpg_read_t rd, void *u, uint32_t size, int n, cover_place_t *p)
{
    static const uint8_t k_asf[4] = { 0x30, 0x26, 0xB2, 0x75 };
    find_t f = { rd, u, size, n, p };
    uint32_t at = 0, k;
    uint8_t h[32];
    int hit = 0;

    for (int i = 0; i < 4 && (k = id3(&f, at, &hit)) != 0; i++) {
        if (hit)
            return 1;
        at += k;
        if (at > size)
            return 0;
    }
    if (!take(&f, at, h, 32))
        return 0;
    if (!memcmp(h, "fLaC", 4))
        return flac(&f, at + 4);
    if (!memcmp(h + 4, "ftyp", 4))
        return mp4(&f);
    if (!memcmp(h, k_asf, 4))
        return place(&f, at, le32(h + 16), 0);
    if (!memcmp(h, "DSD ", 4))
        return !le32(h + 24) && id3(&f, le32(h + 20), &hit) && hit;
    if (!memcmp(h, "RIFF", 4) || !memcmp(h, "FORM", 4))
        return chunks(&f, at + 12, h[0] == 'F');
    for (k = 32; k <= 160; k += 128)                                /* an APE tag at the end, before an ID3v1 one */
        if (size > k && take(&f, size - k, h, 32) && !memcmp(h, "APETAGEX", 8)) {
            uint32_t len = le32(h + 12);

            return len >= 32 && len <= size - k + 32 && place(&f, size - k + 32 - len, len - 32, 0);
        }
    return 0;
}

int cover_seek(jpg_read_t rd, void *u, cover_place_t *p, uint8_t *buf)
{
    for (int i = 0; i < 4; i++) {
        uint32_t n = 512 - (p->a & 511), k;

        if (p->a + 4 > p->b || p->b < 4)
            return -1;
        if (n < 4)
            n += 508;
        if (n > 512)
            n = 512;
        if (n > p->b - p->a)
            n = p->b - p->a;
        if (rd(u, p->a, buf, n) != n)
            return -1;
        for (k = 0; k + 3 < n; k++) {
            if (buf[k] == 0xFF && buf[k + 1] == 0xD8 && buf[k + 2] == 0xFF) {
                p->a += k;
                return 1;
            }
            if (buf[k] == 0x89 && buf[k + 1] == 'P' && buf[k + 2] == 'N' && buf[k + 3] == 'G')
                return -1;                                          /* (needs 32 KB more than there is) */
        }
        p->a += k;                                                  /* (the last three are looked at again) */
    }
    return 0;
}
