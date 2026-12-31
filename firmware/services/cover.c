/*
 * cover.c -- see cover.h. The cov overlay: finding a kept cover, and making one (cover_find.c finds the
 * picture, jpeg.c reads it).
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "cover.h"
#include "cover_find.h"
#include "config.h"
#include "lib.h"
#include "log.h"
#include "scratch.h"
#include "audio/audio.h"
#include "drivers/clock.h"
#include "drivers/emmc.h"
#include "ui/np_extra.h"

#define MAGIC 0x31564F43u            /* "COV1" */
#define PASS_US 3000u                /* as the library job's */
#define ROOM 28672u                  /* the job's part of the shared buffer (lib_int.h LIB_JOB_SCRATCH) */

enum { C_IDLE, C_PLACE, C_SEEK, C_MAKE };

typedef struct {
    uint32_t magic;
    uint8_t st, who, place, folder;  /* folder: the picture beside the song, after those inside it */
    cov_ask_t a;
    uint32_t size, t0;
    cover_place_t p;
    char path[40];
    jpg_t j;
    uint32_t end;                    /* (MAGIC too: nobody else wrote here) */
} work_t;
_Static_assert(sizeof(work_t) <= ROOM, "the cover job's memory");
#define W ((work_t *)g_scratch)

/* resident: they outlive the buffer */
static fs_file_t *s_in, *s_out;
static uint32_t s_none[16], s_seen;  /* songs without one, till the volumes change */
static uint8_t s_nnone;

/* ---- the files --------------------------------------------------------------------------------- */

static void path_of(char *o, unsigned n, unsigned vol, uint32_t key, int side)
{
    vol = vol && g_lib.data == LIB_DATA_SD && g_lib.mounted[1] && g_lib.writable[1];
    snprintf(o, n, "/%s/GILB/COVERS/%X/%08X.%03u", vol ? "SD" : "Internal", (unsigned)(key >> 28), (unsigned)key, (unsigned)side);
}

static uint32_t mix(uint32_t h, uint32_t v)
{
    return (h ^ v) * 16777619u;
}

static uint32_t key_of(const fs_ref_t *s, const char *album)
{
    uint32_t h = 2166136261u;
    int n = 0;

    for (; album[n] && n < 40; n++)
        h = mix(h, (uint8_t)album[n]);
    h = mix(h, n ? s->pclus : ~s->clus);
    h = mix(h ^ h >> 15, s->vol);
    return h ^ h >> 13;
}

static int kept(const cov_ask_t *a, fs_ref_t *out)
{
    char p[40];
    fs_file_t *f;

    path_of(p, sizeof p, a->song.vol, a->key, a->side);
    if (!(f = fs_open_read(p)))
        return 0;
    fs_file_ref(f, out);
    fs_close(f);
    if (out->size != a->side * a->side * 2u)                    /* (one that was never finished) */
        out->size = 0;
    return out->size != 0;
}

static fs_ref_t folder_of(const fs_ref_t *t)
{
    return (fs_ref_t) { .clus = t->pclus, .size = t->psize, .vol = t->vol,
                        .flags = (uint8_t)(FS_REF_DIR | ((t->flags & FS_REF_PCONTIG) ? FS_REF_CONTIG : 0)) };
}

/* ---- asking for one ---------------------------------------------------------------------------- */

static int same(const char *a, const char *b)                  /* b: small letters; a: any */
{
    while (*b && (*a | (*a >= 'A' && *a <= 'Z' ? 32 : 0)) == *b)
        a++, b++;
    return !*b;
}

typedef struct { fs_ref_t c[2]; } made_t;

static int made_cb(void *u, const char *name, const fs_ref_t *r)
{
    made_t *m = u;

    if (r->flags & FS_REF_DIR)
        return 0;
    if (r->size == 56u * 56u * 2u && same(name, "cover56.rgb"))
        m->c[0] = *r;
    else if (r->size == 112u * 112u * 2u && same(name, "cover112.rgb"))
        m->c[1] = *r;
    return m->c[0].size && m->c[1].size;
}

/* 1: kept, *out names it. Else what the folder has ready-made (tools/make_covers.py) is in m, and without
 * that the cover is asked for. */
static int look(int who, const fs_ref_t *song, const char *album, int side, fs_ref_t *out, made_t *m)
{
    cov_ask_t a = { *song, key_of(song, album), (uint8_t)side, 1 };
    fs_ref_t d = folder_of(song);
    int on = !g_cfg.show[SH_COVERS] && side && !g_cov_wipe;

    memset(m, 0, sizeof *m);
    out->size = 0;
    if (on && kept(&a, out))
        return 1;
    if (fs_scan_ref(&d, made_cb, m) < 0)
        m->c[0].size = m->c[1].size = 0;
    if (!on || m->c[0].size || m->c[1].size)
        return 0;
    if (s_seen != g_lib.changed) {
        s_seen = g_lib.changed;
        s_nnone = 0;
    }
    for (unsigned i = 0; i < s_nnone && i < 16u; i++)
        if (s_none[i] == a.key)
            return 0;
    if (!who || !g_cov_ask[who].on)                             /* (the grid's: from the top) */
        g_cov_ask[who] = a;
    return 0;
}

int cov_np(const fs_ref_t *song, const char *album)
{
    made_t m;
    fs_file_t *f;
    int got = 0;

    if (look(0, song, album, g_cov_side, &g_np_cover_hi, &m))
        return 2;
    g_np_cover_hi = m.c[1];
    if (m.c[0].size && (f = fs_open_ref(&m.c[0]))) {
        got = fs_read(f, g_np_cover, sizeof g_np_cover) == (long)sizeof g_np_cover;
        fs_close(f);
    }
    return got | (m.c[1].size ? 2 : 0);
}

void cov_grid(fs_ref_t *out, const fs_ref_t *song, const char *album)
{
    made_t m;

    if (!look(1, song, album, GRID_COVER, out, &m))
        *out = m.c[0];
}

/* ---- making one -------------------------------------------------------------------------------- */

static uint32_t rd(void *u, uint32_t off, void *buf, uint32_t n)
{
    long r = fs_seek(s_in, (long)off) < 0 ? 0 : fs_read(s_in, buf, n);

    return r > 0 ? (uint32_t)r : 0;
}

/* Row y of w, spread over the side when the picture is smaller. */
static int row(void *u, int y, const uint16_t *px, int w)
{
    int side = ((work_t *)u)->a.side;
    uint16_t line[JPG_MAX];
    long n = side * 2;

    if (!y) {
        char *p = ((work_t *)u)->path;

        if (!(s_out = fs_open_write(p))) {                       /* the folders first, from the second name on */
            for (int i = 1, k = 0; p[i]; i++)
                if (p[i] == '/' && ++k > 1) {
                    p[i] = 0;
                    (void)fs_mkdir(p);
                    p[i] = '/';
                }
            s_out = fs_open_write(p);
        }
    }
    for (int x = 0; x < side; x++)
        line[x] = px[x * w / side];
    for (int k = (y * side + w - 1) / w; s_out && k < side && k * w / side == y; k++)
        if (fs_write(s_out, line, (unsigned long)n) != n)
            return -1;
    return s_out ? 0 : -1;
}

static void drop(void)                                          /* what is open is closed */
{
    fs_close(s_out);
    fs_close(s_in);
    s_in = s_out = NULL;
}

static void done(work_t *w, int ok)
{
    cov_ask_t *a = &g_cov_ask[w->who];

    drop();
    if (ok | w->who)                                            /* (the grid asks for its next one) */
        g_cov_new = 1;
    if (!ok)
        s_none[s_nnone++ & 15u] = w->a.key;
    if (s_nnone == 32u)
        s_nnone = 16;
    if (a->key == w->a.key && a->side == w->a.side)
        a->on = 0;
    log_printf("cover: %08X.%u %s %s, %u ms", (unsigned)w->a.key, (unsigned)w->a.side, ok ? "from" : "none in",
               w->folder ? "the folder" : "the song", (unsigned)(time_ms() - w->t0));
    w->st = C_IDLE;
}

typedef struct { fs_ref_t r; int rank; } near_t;

static int near_cb(void *u, const char *name, const fs_ref_t *r)
{
    static const char k_name[4][8] = { "cover", "folder", "front", "album" };
    near_t *b = u;
    int n = 0;

    while (name[n])
        n++;
    if ((r->flags & FS_REF_DIR) || n < 8 || (!same(name + n - 4, ".jpg") && !same(name + n - 5, ".jpeg")))
        return 0;
    for (int i = 0; i < b->rank; i++)
        if (same(name, k_name[i])) {
            b->rank = i;
            b->r = *r;
        }
    return !b->rank;
}

static int file_cb(void *u, const char *name, const fs_ref_t *r)
{
    if (r->flags & FS_REF_DIR)
        return 0;
    snprintf(u, 13, "%s", name);
    return 1;
}

static void wipe(work_t *w)                                     /* one file a call */
{
    char p[40], name[13];

    w->path[0] = 0;
    path_of(p, sizeof p, w->place >> 4, (uint32_t)w->place << 28, 0);
    p[(w->place >> 4 && p[1] == 'S' ? 3 : 9) + 14] = 0;         /* (its folder) */
    name[0] = 0;
    if (fs_scan(p, file_cb, name) > 0 && name[0]) {
        snprintf(w->path, sizeof w->path, "%s/%s", p, name);
        if (fs_remove(w->path) == 0)
            return;
    }
    if (++w->place == 32) {
        g_cov_wipe = 0;
        s_nnone = 0;
        g_cov_new = 1;
    }
}

static int step(work_t *w)                                      /* 0: nothing left to do */
{
    int r;

    switch (w->st) {
    case C_IDLE:
        if (g_cov_wipe) {
            wipe(w);
            return 1;
        }
        w->who = !g_cov_ask[0].on;
        w->a = g_cov_ask[w->who];
        w->place = w->folder = 0;
        if (!w->a.on)
            return 0;
        {
            fs_ref_t r;

            if (kept(&w->a, &r)) {                              /* (asked for while its card was not mounted, after a USB */
                g_cov_ask[w->who].on = 0;                       /* disk session: it is there) */
                g_cov_new = 1;
                return 1;
            }
        }
        w->t0 = time_ms();
        path_of(w->path, sizeof w->path, w->a.song.vol, w->a.key, w->a.side);
        w->size = w->a.song.size;
        s_in = fs_open_ref(&w->a.song);
        w->st = C_PLACE;
        break;
    case C_PLACE:
        if (!w->folder && s_in && cover_place(rd, NULL, w->size, w->place, &w->p)) {
            w->place++;
            w->st = C_SEEK;
        } else if (!w->folder) {                                /* none in the song: the folder's */
            near_t b = { .rank = 4 };
            fs_ref_t d = folder_of(&w->a.song);

            drop();
            w->folder = 1;
            (void)fs_scan_ref(&d, near_cb, &b);
            if (b.rank == 4 || !(s_in = fs_open_ref(&b.r)))
                done(w, 0);
            w->p = (cover_place_t) { 0, b.r.size, 0 };
            if (w->st)
                w->st = C_SEEK;
        } else {
            done(w, 0);
        }
        break;
    case C_SEEK:
        r = cover_seek(rd, NULL, &w->p, w->j.pool);
        if (r > 0) {
            if (fs_seek(s_in, (long)w->p.a) >= 0)
                (void)fs_mark(s_in);                            /* (its readers go back no further than this) */
            jpg_start(&w->j, rd, row, w, w->p.a, w->p.b, w->p.un, w->a.side);
        }
        if (r)
            w->st = r > 0 ? C_MAKE : C_PLACE;
        break;
    default:
        r = jpg_step(&w->j);
        if (r > 0) {
            r = fs_close(s_out);
            s_out = NULL;
            done(w, r >= 0);
        } else if (r < 0) {
            if (s_out) {
                fs_close(s_out);
                s_out = NULL;
                (void)fs_remove(w->path);
            }
            w->st = C_PLACE;
        }
    }
    return 1;
}

void cov_step(int stop)
{
    static uint8_t s_lost;           /* (the library's job had the buffer) */
    work_t *w = W;
    uint64_t t_end;

    if (stop || s_lost || w->magic != MAGIC || w->end != MAGIC) {
        drop();                      /* (a cover not whole: kept() sees it) */
        s_lost = (uint8_t)stop;
        if (stop)
            return;
        memset(w, 0, offsetof(work_t, j));
        w->magic = w->end = MAGIC;
    }
    t_end = time_us() + PASS_US;
    while (step(w) && time_us() < t_end && emmc_wq_free() > 8u)      /* (what is queued goes out in one write) */
        ;
}
