/* kit.c -- the frame around GILB's small games: kit.h. */
#include "kit.h"

#define IDLE_MS   120000u            /* no button for this long: leave, so that GILB's own timers run again */
#define DEAF_MS   600u               /* the game just ended: a button pressed for it does not start another */
#define SCORE_MAGIC 0x31434F53u      /* "SOC1" */

static const gilb_api_t *A;
static const kit_game_t *G;
uint16_t kit_color[KC_COUNT];
kit_field_t kit_f;

/* ---- drawing ----------------------------------------------------------------------------------- */

/* Two buffers by turns: blit may still read the last one when it returns (gilb_app.h). */
static uint16_t s_buf[2][KIT_BUF] __attribute__((aligned(4)));
static int s_buf_i;
uint16_t *kit_buf = s_buf[0];

static void next_buf(void)
{
    s_buf_i ^= 1;
    kit_buf = s_buf[s_buf_i];
}

void kit_put(int x, int y, int w, int h)
{
    A->blit(x, y, w, h, kit_buf, w);
    next_buf();
}

void kit_fill(int x, int y, int w, int h, uint16_t c)
{
    int rows, n;

    if (w <= 0 || h <= 0)
        return;
    rows = KIT_BUF / w;
    if (rows > h)
        rows = h;
    n = rows * w;
    for (int i = 0; i < n; i++)
        kit_buf[i] = c;
    for (; h > 0; y += rows, h -= rows)     /* (the same pixels again and again: none changes) */
        A->blit(x, y, w, h < rows ? h : rows, kit_buf, w);
    next_buf();
}

uint16_t kit_mix(uint16_t a, uint16_t b, int k)
{
    int r = (a >> 11) * (8 - k) + (b >> 11) * k;
    int g = (a >> 5 & 63) * (8 - k) + (b >> 5 & 63) * k;
    int bl = (a & 31) * (8 - k) + (b & 31) * k;

    return (uint16_t)((r + 4) >> 3 << 11 | (g + 4) >> 3 << 5 | (bl + 4) >> 3);
}

void kit_tile_in(int pitch, int x, int y, int w, int h, uint16_t c, uint16_t bg)
{
    uint16_t hi = kit_mix(c, 0xFFFF, 3), lo = kit_mix(c, 0x0000, 3), corner = kit_mix(bg, c, 4);

    for (int r = 0; r < h; r++)
        for (int i = 0; i < w; i++) {
            int ex = i == 0 || i == w - 1, ey = r == 0 || r == h - 1;
            int cx = i == 1 || i == w - 2, cy = r == 1 || r == h - 2;

            kit_buf[(y + r) * pitch + x + i] = ex || ey ? bg : cx && cy ? corner : r == 1 ? hi : r == h - 2 ? lo : c;
        }
}

void kit_tile(int x, int y, int w, int h, uint16_t c, uint16_t bg)
{
    kit_tile_in(w, 0, 0, w, h, c, bg);
    kit_put(x, y, w, h);
}

void kit_disc(int pitch, int x, int y, int d, uint16_t c)
{
    int in = (d - 1) * (d - 1), out = (d + 1) * (d + 1);     /* the edge, a pixel wide, as squares of 2 r */

    for (int r = 0; r < d; r++)
        for (int i = 0; i < d; i++) {
            int dx = 2 * i + 1 - d, dy = 2 * r + 1 - d, q = dx * dx + dy * dy;
            uint16_t *p = &kit_buf[(y + r) * pitch + x + i];

            if (q <= in)
                *p = c;
            else if (q < out)
                *p = kit_mix(*p, c, (out - q) * 8 / (out - in));
        }
}

void kit_text(int font, int align, int x, int y, int w, int h, const char *s, uint16_t fg, uint16_t bg)
{
    gilb_box_t b = { (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h };

    A->text(font, &b, align, s, fg, bg);
}

char *kit_number(char out[12], uint32_t v)
{
    char t[10];
    int n = 0, i = 0;

    do
        t[n++] = (char)('0' + v % 10u);
    while (v /= 10u);
    while (n)
        out[i++] = t[--n];
    out[i] = 0;
    return out;
}

/* ---- the best score: 16 bytes next to the program --------------------------------------------- */

static struct {
    uint32_t magic, best, swap, check;
} s_rec;
static uint32_t s_saved_best, s_saved_swap;

static char *rec_path(char *p)
{
    const char *part[3] = { A->dir, "/", G->file };
    char *o = p;

    for (int i = 0; i < 3; i++)
        for (const char *c = part[i]; *c; c++)
            *o++ = *c;
    *o = 0;
    return p;
}

static uint32_t rec_check(void)
{
    return (s_rec.magic ^ s_rec.best * 0x9E3779B1u ^ s_rec.swap << 7) + 0x5EED5EEDu;
}

/* Anything wrong with the file (cut short, damaged, none yet): it starts at 0. */
static void rec_load(void)
{
    char path[64];
    void *f = A->open(rec_path(path), GF_READ);
    int ok = 0;

    if (f) {
        ok = A->read(f, &s_rec, sizeof s_rec) == (long)sizeof s_rec && s_rec.magic == SCORE_MAGIC &&
             s_rec.check == rec_check() && s_rec.swap <= 1u;
        A->close(f);
    }
    if (!ok)
        s_rec.best = s_rec.swap = 0;
    s_saved_best = s_rec.best;
    s_saved_swap = s_rec.swap;
}

/* Only when something changed; without a place to write (a full or exFAT storage) the game goes on. */
static void rec_save(void)
{
    char path[64];
    void *f;

    if (s_rec.best == s_saved_best && s_rec.swap == s_saved_swap)
        return;
    s_saved_best = s_rec.best;
    s_saved_swap = s_rec.swap;
    s_rec.magic = SCORE_MAGIC;
    s_rec.check = rec_check();
    if ((f = A->open(rec_path(path), GF_WRITE)) != 0) {
        A->write(f, &s_rec, sizeof s_rec);
        A->close(f);
    }
}

/* ---- the buttons --------------------------------------------------------------------------------
 * Five of them share one wire: one at a time. A volume button pressed while the other is still down
 * comes as GE_CHORD, with no release after it: it counts as that other button, for as long as the
 * wire reads it (api->down). */

static uint8_t s_key, s_chord;       /* the button down (GK_*); it came by a chord */
static uint32_t s_key_t;

static int button_of(int k)
{
    switch (k) {
    case GK_VOLUP: return s_rec.swap ? KB_RIGHT : KB_LEFT;
    case GK_VOLDOWN: return s_rec.swap ? KB_LEFT : KB_RIGHT;
    case GK_PLAY: return KB_PLAY;
    case GK_MENU: return KB_MENU;
    default: return k == GK_NONE ? KB_NONE : KB_OTHER;
    }
}

/* The button an event presses (KB_*), KB_NONE for all the other events. */
static int pressed(const gilb_key_t *e)
{
    if (e->gesture == GE_CHORD) {
        s_key = s_key == GK_VOLUP ? GK_VOLDOWN : GK_VOLUP;
        s_chord = 1;
    } else if (e->gesture == GE_DOWN) {
        s_key = e->key;
        s_chord = 0;
    } else {
        if (e->gesture == GE_TAP || e->gesture == GE_RELEASE)
            s_key = GK_NONE;
        return KB_NONE;
    }
    s_key_t = A->ms();
    return button_of(s_key);
}

int kit_held(uint32_t *ms)
{
    int b;

    if (s_chord && (s_key = (uint8_t)A->down()) == GK_NONE)
        s_chord = 0;
    b = button_of(s_key);
    if (b == KB_OTHER)
        b = KB_NONE;
    if (ms)
        *ms = b ? A->ms() - s_key_t : 0;
    return b;
}

/* ---- the picture around the game ---------------------------------------------------------------- */

static uint32_t s_shown[4];          /* the panel's numbers as drawn */

void kit_layout(int cols, int rows)
{
    int w = A->screen_w, h = A->screen_h, m, room;

    kit_f.panel_w = (int16_t)(w / 4);
    kit_f.s = (int16_t)((h - 4) / rows);
    m = (h - rows * kit_f.s) / 2;
    room = w - kit_f.panel_w - 3 * m;
    if (!cols)
        cols = room / kit_f.s;
    kit_f.cols = (int16_t)cols;
    kit_f.rows = (int16_t)rows;
    kit_f.w = (int16_t)(cols * kit_f.s);
    kit_f.h = (int16_t)(rows * kit_f.s);
    kit_f.x = (int16_t)(m + (room - kit_f.w) / 2);
    kit_f.y = (int16_t)m;
    kit_f.panel_x = (int16_t)(w - m - kit_f.panel_w);
}

static uint32_t panel_value(int i)
{
    return i == 0 ? G->number(0) : i == 1 ? s_rec.best : G->number(i - 1);
}

/* The panel: the name, then a label over each number. all = 0: only the numbers that changed. */
static void panel(int all)
{
    int n = !G->label[0] ? 2 : !G->label[1] ? 3 : 4;
    int x = kit_f.panel_x, w = kit_f.panel_w, y0 = kit_f.y + 25, step = (A->screen_h - kit_f.y - y0) / n;
    char b[12];

    if (all)
        kit_text(GT_TITLE, GA_LEFT, x, kit_f.y, w, 20, G->name, kit_color[KC_ACCENT], kit_color[KC_BACK]);
    for (int i = 0; i < n; i++) {
        uint32_t v = panel_value(i);
        int y = y0 + i * step, font = i ? GT_TITLE : GT_BIG;

        if (!all && v == s_shown[i])
            continue;
        s_shown[i] = v;
        if (all)
            kit_text(GT_SMALL, GA_LEFT, x, y, w, 9, i == 0 ? "SCORE" : i == 1 ? "BEST" : G->label[i - 2],
                     kit_color[KC_DIM], kit_color[KC_BACK]);
        kit_number(b, v);
        if (step < 42 || A->text(GT_BIG, 0, 0, b, 0, 0) > w)
            font = GT_TITLE;
        kit_text(font, GA_LEFT, x, y + 10, w, step - 11 < 32 ? step - 11 : 32, b, kit_color[i ? KC_TEXT : KC_ACCENT],
                 kit_color[KC_BACK]);
    }
}

static void frame(int x, int y, int w, int h, uint16_t c)     /* one pixel, just inside the box */
{
    kit_fill(x, y, w, 1, c);
    kit_fill(x, y + h - 1, w, 1, c);
    kit_fill(x, y + 1, 1, h - 2, c);
    kit_fill(x + w - 1, y + 1, 1, h - 2, c);
}

static void draw_all(void)
{
    kit_fill(0, 0, A->screen_w, A->screen_h, kit_color[KC_BACK]);
    frame(kit_f.x - 1, kit_f.y - 1, kit_f.w + 2, kit_f.h + 2, kit_color[KC_LINE]);
    panel(1);
    G->redraw();
}

/* The buttons, as they lie on top of the player, and what each does in this game. */
static void legend(void)
{
    static const char *const name[6] = { "POWER", "VOL+", "VOL-", "PLAY", "MENU", "BACK" };
    const char *what[6] = { "Pause", s_rec.swap ? "Right" : "Left", s_rec.swap ? "Left" : "Right", G->play,
                            G->menu, "Leave" };
    int w = A->screen_w;

    for (int i = 0; i < 6; i++) {
        int x = i * w / 6, x1 = (i + 1) * w / 6;

        kit_text(GT_SMALL, GA_CENTER, x, 0, x1 - x, 11, name[i], kit_color[KC_DIM], kit_color[KC_FIELD]);
        kit_text(GT_BODY, GA_CENTER, x, 11, x1 - x, 17, what[i], kit_color[KC_TEXT], kit_color[KC_FIELD]);
    }
    kit_fill(0, 28, w, 1, kit_color[KC_LINE]);
}

/* A card over the field: a title, two lines, and whether MENU swaps the sides now. */
static void card(const char *title, const char *line1, const char *line2, int swaps)
{
    static const char swap[] = "MENU: SWAP LEFT AND RIGHT";
    int least = A->text(GT_SMALL, 0, 0, swap, 0, 0) + 14;
    int w = kit_f.w * 5 / 8 > least ? kit_f.w * 5 / 8 : least, h = 86, x = kit_f.x + (kit_f.w - w) / 2;
    int y = 29 + (A->screen_h - 29 - h) / 2;
    uint16_t bg = kit_color[KC_BACK];

    legend();
    frame(x - 1, y - 1, w + 2, h + 2, bg);
    frame(x, y, w, h, kit_color[KC_ACCENT]);
    kit_fill(x + 1, y + 1, w - 2, 7, bg);
    kit_text(GT_TITLE, GA_CENTER, x + 1, y + 8, w - 2, 22, title, kit_color[KC_ACCENT], bg);
    kit_text(GT_BODY, GA_CENTER, x + 1, y + 30, w - 2, 20, line1, kit_color[KC_TEXT], bg);
    kit_text(GT_BODY, GA_CENTER, x + 1, y + 50, w - 2, 20, line2, kit_color[KC_TEXT], bg);
    kit_text(GT_SMALL, GA_CENTER, x + 1, y + 70, w - 2, h - 71, swaps ? swap : "", kit_color[KC_DIM], bg);
}

static void line_number(char *o, const char *s, uint32_t v)
{
    while (*s)
        *o++ = *s++;
    kit_number(o, v);
}

/* ---- the frame loop ------------------------------------------------------------------------------ */

enum { S_START, S_PLAY, S_PAUSE, S_OVER };

static uint32_t s_best_before;       /* the best score when this game started */

static void show(int state)
{
    char b[32];

    if (state == S_START) {
        line_number(b, "Best score: ", s_rec.best);
        card(G->name, "PLAY: start", s_rec.best ? b : "No best score yet", 1);
    } else if (state == S_PAUSE) {
        card("Paused", "PLAY: go on", "BACK: leave", 1);
    } else if (state == S_OVER) {
        line_number(b, G->number(0) > s_best_before ? "New best score: " : "Your score: ", G->number(0));
        card("Game over", b, "PLAY: play again", 0);
    }
}

static void colors(void)
{
    uint16_t c[GC_COUNT] = { 0 };

    A->colors(c, GC_COUNT);
    kit_color[KC_BACK] = c[GC_BACK];
    kit_color[KC_FIELD] = c[GC_SURFACE];
    kit_color[KC_FIELD2] = kit_mix(c[GC_SURFACE], c[GC_BACK], 3);
    kit_color[KC_TEXT] = c[GC_TEXT];
    kit_color[KC_DIM] = c[GC_DIM];
    kit_color[KC_ACCENT] = c[GC_ACCENT];
    kit_color[KC_DANGER] = c[GC_DANGER];
    kit_color[KC_SUCCESS] = c[GC_SUCCESS];
    kit_color[KC_WARN] = c[GC_WARN];
    kit_color[KC_LINE] = c[GC_DIVIDER];
    kit_color[KC_ON_ACCENT] = c[GC_ON_ACCENT];
}

int kit_run(const gilb_api_t *api, const kit_game_t *g)
{
    int state = S_START, leave = 0;
    uint32_t next, last_key, deaf = 0;

    A = api;
    G = g;
    colors();
    rec_load();
    g->start(api->ms() | 1u);
    draw_all();
    show(S_START);
    next = last_key = api->ms();

    while (!leave && !api->poll()) {         /* (POWER held 2 s: poll says so) */
        gilb_key_t e;
        uint32_t now;
        int was = state;

        while (!leave && api->key(&e)) {
            int b = pressed(&e);

            last_key = api->ms();
            /* (on BACK's release, or its hold: GILB's list would take the rest of the press for itself) */
            if (e.key == GK_BACK && (e.gesture == GE_TAP || e.gesture == GE_HOLD))
                leave = 1;
            else if (state == S_PLAY) {
                if ((e.key == GK_POWER && e.gesture == GE_TAP) ||
                    ((b == KB_LEFT || b == KB_RIGHT || b == KB_PLAY || b == KB_MENU) && g->key(b)))
                    state = S_PAUSE;
            } else if (b == KB_PLAY && (int32_t)(last_key - deaf) >= 0) {
                if (state != S_PAUSE) {
                    g->start(last_key * 2654435761u | 1u);
                    s_best_before = s_rec.best;
                }
                state = S_PLAY;
            } else if (b == KB_MENU && state != S_OVER) {    /* (the game's own MENU may still be coming) */
                s_rec.swap ^= 1u;
                legend();
            }
        }
        now = api->ms();
        if (now - last_key >= IDLE_MS)
            break;
        if (state == S_PLAY && was != S_PLAY)
            draw_all();
        if (state == S_PLAY) {
            int over = g->tick();

            if (g->number(0) > s_rec.best)
                s_rec.best = g->number(0);
            panel(0);
            if (over) {
                state = S_OVER;
                deaf = now + DEAF_MS;
            }
        }
        if (state != was && state != S_PLAY) {
            show(state);
            if (state == S_OVER)
                rec_save();
        }
        now = api->ms();
        next += KIT_FRAME_MS;
        if ((int32_t)(next - now) > 0)
            api->sleep_ms(next - now);
        else
            next = now;                      /* (late: the game slows down, it never jumps) */
    }
    rec_save();
    api->sync();
    return 0;
}
