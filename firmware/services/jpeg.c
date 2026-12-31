/*
 * jpeg.c -- see jpeg.h. The files it reads come from anywhere: every length, table, code and position
 * in them is checked before it is used, and a picture cut short ends grey, never in a loop.
 */
#include <string.h>

#include "jpeg.h"

/* ---- bytes and bits ---------------------------------------------------------------------------- */

static int gb(jpg_t *j, jpg_src_t *s)
{
    for (;;) {
        int c;

        if (s->i == s->have) {
            uint32_t n = s->cap - (s->pos & 511u);          /* (then whole sectors) */

            if (n > j->end - s->pos)
                n = j->end - s->pos;
            s->i = 0;
            s->have = (uint16_t)(n ? j->rd(j->u, s->pos, s->b, n) : 0);
            if (!s->have || s->have > n) {
                s->have = 0;
                s->eof = 1;
                return 0;
            }
            s->pos += s->have;
        }
        c = s->b[s->i++];
        if (j->un && s->ff && !c) {                         /* (put in by the tag's writer) */
            s->ff = 0;
            continue;
        }
        s->ff = c == 0xFF;
        return c;
    }
}

static int gw(jpg_t *j, jpg_src_t *s)
{
    int a = gb(j, s);

    return a << 8 | gb(j, s);
}

static void src_at(jpg_src_t *s, uint32_t pos, uint8_t *b, unsigned cap)
{
    memset(s, 0, sizeof *s);
    s->pos = pos;
    s->b = b;
    s->cap = (uint16_t)cap;
}

/* The next marker's code: from here on, what comes before it is not looked at. 0: the file ended. */
static int marker(jpg_t *j, jpg_src_t *s, int most)
{
    while (most-- > 0 && !s->eof)
        if (gb(j, s) == 0xFF) {
            int c;

            while ((c = gb(j, s)) == 0xFF && !s->eof)
                ;
            if (c)
                return c;
        }
    return s->eof ? 0 : -1;
}

/* At least 17 bits in acc; past the scan's end (a marker) they are 0. */
static void fill(jpg_t *j, jpg_src_t *s)
{
    while (s->n <= 16) {
        int c = 0;

        if (!s->mk) {
            c = gb(j, s);
            if (c == 0xFF) {
                int m;

                while ((m = gb(j, s)) == 0xFF && !s->eof)
                    ;
                if (m)
                    s->mk = (uint8_t)m, c = 0;
            }
            if (s->eof)
                s->mk = 0xD9, c = 0;
        }
        s->acc |= (uint32_t)c << (24 - s->n);
        s->n += 8;
    }
}

static int bits(jpg_t *j, jpg_src_t *s, int k)
{
    int v;

    if (!k)
        return 0;
    fill(j, s);
    v = (int)(s->acc >> (32 - k));
    s->acc <<= k;
    s->n = (uint8_t)(s->n - k);
    return v;
}

static int value(jpg_t *j, jpg_src_t *s, int k)             /* k bits as a signed value */
{
    int v = bits(j, s, k);

    return k && v < 1 << (k - 1) ? v - (1 << k) + 1 : v;
}

static int sym(jpg_t *j, jpg_src_t *s, const jpg_huf_t *h)
{
    uint32_t v;
    int l = 1;

    fill(j, s);
    v = s->acc >> 16;
    while (v >= h->lim[l])
        if (++l > 16)
            return -1;
    s->acc <<= l;
    s->n = (uint8_t)(s->n - l);
    return h->v[(uint16_t)((v >> (16 - l)) + h->off[l])];
}

/* ---- the headers ------------------------------------------------------------------------------- */

static const uint8_t k_zz[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

/* 2048 * cos(m * pi / 16), m = 0..8 */
static const int16_t k_cos[9] = { 2048, 2009, 1892, 1703, 1448, 1138, 784, 400, 0 };

void jpg_start(jpg_t *j, jpg_read_t rd, jpg_row_t row, void *u, uint32_t off, uint32_t end, int un, int side)
{
    memset(j, 0, sizeof *j);
    j->rd = rd;
    j->row = row;
    j->u = u;
    j->end = end > off ? end : off;
    j->un = (uint8_t)un;
    j->size = (int16_t)(side < 1 ? 1 : side > JPG_MAX ? JPG_MAX : side);
    memset(j->slot, 255, sizeof j->slot);
    src_at(&j->in, off, j->pool, JPG_POOL);
}

static int tables(jpg_t *j, int len)                        /* DHT */
{
    while (len > 16) {
        int t = gb(j, &j->in), cls = t >> 4, id = t & 15, k, n = 0, code = 0, busy = j->used;
        uint8_t cnt[17];
        jpg_huf_t *h;

        if (cls > 1 || id > 3)
            return -1;
        for (int c = 0; c < 2; c++)                         /* not one a scan or another name has */
            for (int i = 0; i < 4; i++)
                if (j->slot[c][i] < 7 && (c != cls || i != id))
                    busy |= 1 << j->slot[c][i];
        for (k = 0; k < 7 && busy >> k & 1; k++)
            ;
        if (k == 7)
            return -1;
        h = &j->huf[k];
        j->slot[cls][id] = (uint8_t)k;
        for (int l = 1; l <= 16; l++) {
            cnt[l] = (uint8_t)gb(j, &j->in);
            h->off[l] = (uint16_t)(n - code);
            n += cnt[l];
            code += cnt[l];
            if (code > 1 << l)
                return -1;
            h->lim[l] = (uint32_t)code << (16 - l);
            code <<= 1;
        }
        len -= 17 + n;
        if (n > 162 || len < 0)
            return -1;
        for (int i = 0; i < n; i++)
            h->v[i] = (uint8_t)gb(j, &j->in);
    }
    return 0;
}

static int frame(jpg_t *j, int len)                         /* SOF */
{
    jpg_src_t *s = &j->in;
    int rgb = 1;
    int32_t m;

    if (j->nc || gb(j, s) != 8)
        return -1;
    j->h = (uint16_t)gw(j, s);
    j->w = (uint16_t)gw(j, s);
    j->nc = (uint8_t)gb(j, s);
    if (!j->w || !j->h || (j->nc != 1 && j->nc != 3) || len != 6 + 3 * j->nc)
        return -1;
    j->hmax = j->vmax = 1;
    for (int c = 0; c < j->nc; c++) {
        int hv;

        j->cp[c].id = (uint8_t)gb(j, s);
        hv = gb(j, s);
        j->cp[c].q = (uint8_t)gb(j, s);
        if (j->nc == 1)
            hv = 0x11;                                      /* (one component: its blocks in order) */
        j->cp[c].h = (uint8_t)(hv >> 4);
        j->cp[c].v = hv & 15;
        rgb &= j->cp[c].id == "RGB"[c];
        if (!j->cp[c].h || j->cp[c].h == 3 || j->cp[c].h > 4 || !j->cp[c].v || j->cp[c].v > 2 || j->cp[c].q > 3)
            return -1;
        if (j->cp[c].h > j->hmax)
            j->hmax = j->cp[c].h;
        if (j->cp[c].v > j->vmax)
            j->vmax = j->cp[c].v;
    }
    j->rgb |= (uint8_t)rgb;
    j->mcux = (uint16_t)((j->w + 8 * j->hmax - 1) / (8 * j->hmax));
    j->mcuy = (uint16_t)((j->h + 8 * j->vmax - 1) / (8 * j->vmax));
    if ((uint32_t)j->mcux * j->mcuy > 400000u)       /* (100 megapixels: not a cover, and minutes of work) */
        return -1;
    m = j->w < j->h ? j->w : j->h;
    for (j->n = 1; j->n < 8 && m * j->n < 10 * j->size; j->n = (uint8_t)(j->n * 2))   /* (a quarter more than asked) */
        ;
    j->want = (uint8_t)((1 << j->nc) - 1);
    {
        int at = 0;

        for (int c = 0; c < j->nc; c++) {
            int h = j->cp[c].h, v = j->cp[c].v;

            j->cp[c].bw = (uint16_t)(((j->w * h + j->hmax - 1) / j->hmax + 7) / 8);
            j->cp[c].bh = (uint16_t)(((j->h * v + j->vmax - 1) / j->vmax + 7) / 8);
            j->cp[c].pw = (uint16_t)(j->mcux * h);
            j->cp[c].at = (uint16_t)at;
            at += j->mcux * h * v;
        }
        if (at > JPG_DCS && j->sof == 2)
            j->n = 1;                                       /* (very wide: the first pass has enough) */
    }
    return 0;
}

static void begin(jpg_t *j)                                 /* the scans are known: the picture's sums */
{
    int n = j->n;
    int32_t mn = j->w < j->h ? j->w : j->h;
    unsigned cap = JPG_POOL / (unsigned)j->ns & ~511u;

    j->m = mn * n / 8;
    if (j->m < 1)
        j->m = 1;
    j->ox = (j->w * n / 8 - j->m) / 2;
    j->oy = (j->h * n / 8 - j->m) / 2;
    if (j->size > j->m)
        j->size = (int16_t)j->m;
    j->step = (((uint32_t)j->size << 20) + (uint32_t)j->m - 1u) / (uint32_t)j->m;
    for (int x = 0; x < n; x++)
        for (int k = 0; k < n; k++) {
            int a = (2 * x + 1) * k * (8 / n) & 31;         /* the angle in sixteenths of pi */

            a = a > 16 ? 32 - a : a;
            j->basis[x * 8 + k] = !k ? k_cos[4] : a > 8 ? (int16_t)-k_cos[16 - a] : k_cos[a];
        }
    for (int i = 0; i < j->ns; i++)
        src_at(&j->sc[i].s, j->sc[i].s.pos, j->pool + cap * (unsigned)i, cap);
    j->st = 1;
}

static int scan(jpg_t *j)                                   /* SOS: kept when the picture needs it */
{
    jpg_src_t *s = &j->in;
    jpg_scan_t *q = &j->sc[j->ns];
    int bit = 0, r, need = 0;
    uint8_t ac[3];

    if (!j->nc)
        return -1;
    memset(q, 0, sizeof *q);
    q->n = (uint8_t)gb(j, s);
    if (!q->n || q->n > j->nc)
        return -1;
    for (int i = 0; i < q->n; i++) {
        int id = gb(j, s), t = gb(j, s), c = 0;

        while (c < j->nc && (j->cp[c].id != id || bit >> c & 1))
            c++;
        if (c == j->nc || (t >> 4) > 3 || (t & 15) > 3)
            return -1;
        bit |= 1 << c;
        q->c[i] = (uint8_t)c;
        q->dc[i] = j->slot[0][t >> 4];
        ac[i] = j->slot[1][t & 15];
    }
    q->ss = (uint8_t)gb(j, s);
    q->se = (uint8_t)gb(j, s);
    r = gb(j, s);
    q->al = r & 15;
    if (j->sof < 2) {
        q->ss = q->al = 0;
        q->se = 63;
    }
    if (q->ss > q->se || q->se > 63 || q->al > 13 || s->eof)
        return -1;
    q->every = q->left = j->every;
    q->s.pos = s->pos - s->have + s->i;
    if (q->ss == 0 && !(r >> 4) && !(j->got_dc & bit)) {
        for (int i = 0; i < q->n; i++)
            need |= q->dc[i] < 7 ? 1 << q->dc[i] : 256;
        j->got_dc |= (uint8_t)bit;
    } else if (q->ss == 1 && !(r >> 4) && q->n == 1 && j->n > 1 && !(j->got_ac & bit)) {
        ;
    } else {
        return 0;
    }
    for (int i = 0; q->se && i < q->n; i++) {
        need |= ac[i] < 7 ? 1 << ac[i] : 256;
        j->cp[q->c[i]].ac = ac[i];
        j->got_ac |= (uint8_t)(1 << q->c[i]);
    }
    if (need > 255)
        return -1;                                          /* (a table that never came) */
    j->used |= (uint8_t)need;
    j->ns++;
    if (j->got_dc == j->want && (j->n == 1 || j->got_ac == j->want))
        begin(j);
    return 0;
}

static int header(jpg_t *j)                                 /* one marker, or a piece of what is passed over */
{
    jpg_src_t *s = &j->in;
    int m, len, r = 0;

    if (j->skip) {
        uint32_t in = (uint32_t)(s->have - s->i);

        if (!j->un && j->skip > in) {
            s->pos += j->skip - in;
            s->i = s->have = 0;
            j->skip = 0;
            if (s->pos >= j->end)
                s->pos = j->end;
            return 0;
        }
        for (int k = 0; k < 2048 && j->skip; k++, j->skip--)
            (void)gb(j, s);
        return 0;
    }
    m = marker(j, s, 2048);
    if (m < 0 || m == 1 || (m >= 0xD0 && m <= 0xD8))
        return 0;
    if (!m || m == 0xD9) {                                  /* the end: what is there has to do */
        if (!j->nc || j->got_dc != j->want)
            return -1;
        begin(j);
        return 0;
    }
    len = gw(j, s) - 2;
    if (len < 0)
        return -1;
    if (m == 0xDB) {
        while (len > 0 && !r) {
            int t = gb(j, s), big = t >> 4;

            len -= 65 + 64 * !!big;
            if (big > 1 || (t & 15) > 3 || len < 0)
                return -1;
            for (int k = 0; k < 64; k++)
                j->qt[t & 15][k] = (uint16_t)(big ? gw(j, s) : gb(j, s));
        }
    } else if (m == 0xC4) {
        r = tables(j, len);
    } else if (m >= 0xC0 && m <= 0xC2) {
        j->sof = m & 15;
        r = frame(j, len);
    } else if (m > 0xC2 && m < 0xD0 && m != 0xC8) {
        return -1;                                          /* (lossless, arithmetic) */
    } else if (m == 0xDD) {
        j->every = (uint16_t)gw(j, s);
    } else if (m == 0xDA) {
        r = scan(j);
    } else if (m == 0xEE && len >= 12) {                    /* Adobe's: 0 = no colour change */
        int a = gb(j, s);

        for (int k = 1; k < 11; k++)
            (void)gb(j, s);
        j->rgb |= a == 'A' && !gb(j, s);
        j->skip = (uint32_t)(len - (a == 'A' ? 12 : 11));
    } else {
        j->skip = (uint32_t)len;
    }
    return s->eof ? -1 : r;
}

/* ---- the blocks -------------------------------------------------------------------------------- */

/* Sixteenths of the square's rows (or columns) before line s of the scaled picture. */
static int32_t part(const jpg_t *j, int32_t s, int32_t from)
{
    s -= from;
    return s <= 0 ? 0 : s >= j->m ? j->size * 16 : (int32_t)(((uint32_t)s * j->step) >> 16);
}

/* Block (bx, by) of component c, n x n values at px, into the sums: each value by the share of each of
 * the square's pixels it covers. A pixel's shares are 16 x 16 = 256 in all, so a sum never overflows. */
static void add(jpg_t *j, int c, int bx, int by, const uint8_t *px)
{
    int n = j->n, hx = j->hmax / j->cp[c].h, vy = j->vmax / j->cp[c].v;
    int32_t xs[9];

    for (int i = 0; i <= n; i++)
        xs[i] = part(j, (int32_t)(bx * n + i) * hx, j->ox);
    if (xs[0] == xs[n])
        return;
    for (int y = 0; y < n; y++, px += n) {
        int32_t a = part(j, (int32_t)(by * n + y) * vy, j->oy), b = part(j, (int32_t)(by * n + y + 1) * vy, j->oy);

        while (a < b) {
            int32_t e = (a | 15) + 1 < b ? (a | 15) + 1 : b;
            uint32_t wy = (uint32_t)(e - a);
            uint16_t *to = j->sum[(a >> 4) % JPG_LINES][c];

            a = e;
            for (int i = 0; i < n; i++) {
                int32_t p = xs[i];
                uint32_t v = px[i] * wy;

                while (p < xs[i + 1]) {
                    int32_t q = (p | 15) + 1 < xs[i + 1] ? (p | 15) + 1 : xs[i + 1];

                    to[p >> 4] = (uint16_t)(to[p >> 4] + v * (uint32_t)(q - p));
                    p = q;
                }
            }
        }
    }
}

static uint8_t clamp8(int32_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* The n x n lowest frequencies as n x n values: the block at n/8 of its size. */
static void idct(const jpg_t *j, uint8_t *px)
{
    int n = j->n;
    int32_t t[64];

    for (int u = 0; u < n; u++) {
        int any = 0;

        for (int v = 0; v < n; v++)
            any |= j->co[v * 8 + u];
        for (int y = 0; y < n; y++) {
            int32_t a = 0;

            for (int v = 0; any && v < n; v++)
                a += j->basis[y * 8 + v] * j->co[v * 8 + u];
            t[y * 8 + u] = (a + 1024) >> 11;
        }
    }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int32_t a = 0;

            for (int u = 0; u < n; u++)
                a += j->basis[x * 8 + u] * t[y * 8 + u];
            *px++ = clamp8(((a + 4096) >> 13) + 128);
        }
}

static int32_t scaled(int32_t v, uint32_t q)
{
    v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
    v *= (int32_t)(q > 32767u ? 32767u : q);
    return v < -16383 ? -16383 : v > 16383 ? 16383 : v;
}

static int block(jpg_t *j, jpg_scan_t *q, int i, int bx, int by)
{
    int c = q->c[i], k = q->ss, any = 0, n = j->n;
    int16_t *dc = j->dc + j->cp[c].at + (by % j->cp[c].v) * j->cp[c].pw + bx;
    const uint16_t *qt = j->qt[j->cp[c].q];
    uint8_t px[64];
    int32_t v;

    if (!k) {
        int t = sym(j, &q->s, &j->huf[q->dc[i]]);

        if (t < 0 || t > 15)
            return -1;
        q->pred[i] = (int16_t)(q->pred[i] + value(j, &q->s, t));
        v = scaled(q->pred[i] * (1 << q->al), qt[0]);
        if (!q->se && (j->got_ac >> c & 1)) {               /* (its other frequencies are in a later scan) */
            *dc = (int16_t)v;
            return 0;
        }
        k = 1;
    } else {
        v = *dc;
    }
    if (q->se)
        memset(j->co, 0, sizeof j->co);
    if (q->eob) {
        q->eob--;
    } else {
        while (k <= q->se) {
            int rs = sym(j, &q->s, &j->huf[j->cp[c].ac]), r = rs >> 4, s = rs & 15, z;

            if (rs < 0)
                return -1;
            if (!s) {
                if (r == 15) {
                    k += 16;
                    continue;
                }
                if (j->sof == 2)
                    q->eob = (1u << r) - 1u + (uint32_t)bits(j, &q->s, r);
                break;
            }
            k += r;
            if (k > q->se)
                return -1;
            r = value(j, &q->s, s);
            z = k_zz[k];
            if ((z & 7) < n && z >> 3 < n) {
                j->co[z] = (int16_t)scaled(r * (1 << q->al), qt[k]);
                any |= r;
            }
            k++;
        }
    }
    if (any) {
        j->co[0] = (int16_t)v;
        idct(j, px);
    } else {
        memset(px, clamp8(((v + 4) >> 3) + 128), sizeof px);
    }
    add(j, c, bx, by, px);
    return 0;
}

static void restart(jpg_t *j, jpg_scan_t *q)
{
    jpg_src_t *s = &q->s;

    if (!s->mk) {
        int m = marker(j, s, 4096);

        s->mk = (uint8_t)(m > 0 ? m : 0xD9);
    }
    if (s->mk >= 0xD0 && s->mk <= 0xD7)
        s->mk = 0;
    s->acc = 0;
    s->n = 0;
    q->eob = 0;
    memset(q->pred, 0, sizeof q->pred);
    q->left = q->every;
}

static int unit(jpg_t *j)                                   /* one unit of the scan, and on to the next */
{
    jpg_scan_t *q = &j->sc[j->si];
    int c = q->c[0], r = 0, end;

    if (q->every && !q->left)
        restart(j, q);
    q->left--;
    if (q->n == 1) {                                        /* a component alone: its own blocks in rows */
        int by = j->my * j->cp[c].v + j->sv;

        r = block(j, q, 0, j->mx, by);
        end = ++j->mx >= j->cp[c].bw && (j->mx = 0, ++j->sv >= j->cp[c].v || by + 1 >= j->cp[c].bh);
    } else {
        for (int i = 0; i < q->n && !r; i++) {
            c = q->c[i];
            for (int b = 0; b < j->cp[c].h * j->cp[c].v && !r; b++)
                r = block(j, q, i, j->mx * j->cp[c].h + b % j->cp[c].h, j->my * j->cp[c].v + b / j->cp[c].h);
        }
        end = ++j->mx >= j->mcux;
    }
    if (end) {
        j->mx = 0;
        j->sv = 0;
        if (++j->si == j->ns) {                             /* the row of units is done, and the rows it ends */
            j->si = 0;
            j->my++;
            j->ready = (int16_t)(part(j, (int32_t)j->my * j->vmax * j->n, j->oy) >> 4);
            if (j->my == j->mcuy)
                j->ready = j->size;
        }
    }
    return r;
}

/* ---- the rows ---------------------------------------------------------------------------------- */

/* A finished row as RGB565, its rounding spread over 4 x 4 pixels: no steps in a sky. */
static int give(jpg_t *j)
{
    static const uint8_t k_mix[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    uint16_t (*s)[JPG_MAX] = j->sum[j->out % JPG_LINES];

    for (int x = 0; x < j->size; x++) {
        int32_t y = s[0][x] >> 8, cb = (s[1][x] >> 8) - 128, cr = (s[2][x] >> 8) - 128, r, g, b;
        int d = k_mix[(j->out & 3) * 4 + (x & 3)];

        if (j->nc == 1) {
            r = g = b = y;
        } else if (j->rgb) {
            r = y, g = cb + 128, b = cr + 128;
        } else {
            r = clamp8(y + ((359 * cr + 128) >> 8));
            g = clamp8(y - ((88 * cb + 183 * cr + 128) >> 8));
            b = clamp8(y + ((454 * cb + 128) >> 8));
        }
        r = (r - (r >> 5) + d / 2) >> 3;                    /* (255 is 31, 0 is 0, the steps even) */
        g = (g - (g >> 6) + d / 4) >> 2;
        b = (b - (b >> 5) + d / 2) >> 3;
        j->line[x] = (uint16_t)(r << 11 | g << 5 | b);
    }
    memset(s, 0, sizeof j->sum[0]);
    return j->row(j->u, j->out++, j->line, j->size) < 0 ? -1 : 0;
}

int jpg_step(jpg_t *j)
{
    int r = 0;

    if (j->st == 0) {
        r = header(j);
    } else if (j->st == 1) {
        if (j->out < j->ready)
            r = give(j);
        else if (j->my == j->mcuy)
            j->st = 2;
        else
            for (int k = 0; k < 4 && !r && j->out >= j->ready && j->my < j->mcuy; k++)
                r = unit(j);
    }
    if (r < 0)
        j->st = 3;
    return j->st < 2 ? 0 : j->st == 2 ? 1 : -1;
}
