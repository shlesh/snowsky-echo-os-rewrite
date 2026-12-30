/*
 * adder.c -- Adder, a snake that turns left and right (docs/GAMES.md). Its rules: adder_rules.c.
 */
#include "adder_rules.h"
#include "kit.h"

static adder_t s;
static uint8_t s_drawn[ADDER_MAX_W * ADDER_MAX_H];   /* what each cell shows, 0xFF: nothing yet */
static uint32_t s_wait;                              /* ms until the next step */

/* What cell i shows: 0 empty, 1 apple, 2 bonus, 16.. a part of the body with a bit for each side that goes on,
 * 32.. the head by its direction (40..: dead). */
static uint8_t look(int i)
{
    int c = s.cell[i], m;

    if (c < AD_BODY || c >= AD_BODY + 4)
        return c == AD_APPLE ? 1 : c == AD_BONUS ? 2 : 0;
    if (i == s.head)
        return (uint8_t)((s.state == AD_DEAD ? 40 : 32) + s.dir);
    m = 1 << (c - AD_BODY);
    for (int d = 0; d < 4; d++) {                    /* the part before it points here */
        int n = adder_next(&s, i, d);

        if (n >= 0 && n != s.head && s.cell[n] == AD_BODY + ((d + 2) & 3))
            m |= 1 << d;
    }
    return (uint8_t)(16 + m);
}

static uint16_t ground(int i)
{
    return kit_color[((i % s.w) ^ (i / s.w)) & 1 ? KC_FIELD : KC_FIELD2];
}

static void body(int n, int m, uint16_t c)
{
    int in = n >= 12 ? 2 : 1, hi = n - 1 - in;

    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int bx = x >= in && x <= hi, by = y >= in && y <= hi, on;

            /* the middle, and the sides that go on */
            on = (bx && by) || (by && x > hi && (m & 1)) || (bx && y > hi && (m & 2)) ||
                 (by && x < in && (m & 4)) || (bx && y < in && (m & 8));
            /* a corner with nothing beyond is round */
            if ((x == in || x == hi) && (y == in || y == hi) && !(m & (x == in ? 4 : 1)) && !(m & (y == in ? 8 : 2)))
                on = 0;
            if (on)
                kit_buf[y * n + x] = c;
        }
}

static void draw_cell(int i, uint8_t v)
{
    int n = kit_f.s, t = n >= 12 ? 2 : 1;
    uint16_t bg = ground(i), body_c = kit_color[KC_ACCENT];

    for (int k = 0; k < n * n; k++)
        kit_buf[k] = bg;
    if (v == 1) {
        kit_disc(n, 1, 2, n - 3, kit_color[KC_DANGER]);
        kit_buf[n + n / 2] = kit_buf[2 * n + n / 2 - 1] = kit_buf[n + n / 2 + 1] = kit_color[KC_SUCCESS];
    } else if (v == 2) {
        kit_disc(n, 1, 1, n - 2, kit_color[KC_WARN]);
        kit_disc(n, n / 2 - t, n / 2 - t, 2 * t + (n & 1), kit_mix(kit_color[KC_WARN], 0xFFFF, 5));
    } else if (v >= 32) {
        int d = v & 3, side = n / 2 - t - 1, front = d < 2 ? n / 2 + 1 : n / 2 - t;
        uint16_t eye = v >= 40 ? kit_color[KC_DANGER] : kit_color[KC_ON_ACCENT];

        body(n, 1 << ((d + 2) & 3), kit_mix(body_c, kit_color[KC_TEXT], 3));
        for (int k = 0; k < 2 * t * t; k++) {        /* two eyes, t x t, side by side */
            int across = (k < t * t ? side : n - side - t) + k % t, along = front + k / t % t;

            kit_buf[(d & 1 ? along : across) * n + (d & 1 ? across : along)] = eye;
        }
    } else if (v >= 16) {
        body(n, v & 15, body_c);
        kit_disc(n, n / 2 - t, n / 2 - t, 2 * t + (n & 1), kit_mix(body_c, bg, 3));
    }
    kit_put(kit_f.x + i % s.w * n, kit_f.y + i / s.w * n, n, n);
}

static void draw(void)
{
    for (int i = 0; i < s.w * s.h; i++) {
        uint8_t v = look(i);

        if (v != s_drawn[i])
            draw_cell(i, s_drawn[i] = v);
    }
}

static void start(uint32_t seed)
{
    kit_layout(0, 16);
    if (kit_f.cols > ADDER_MAX_W)
        kit_layout(ADDER_MAX_W, 16);
    adder_start(&s, kit_f.cols, kit_f.rows, seed);
    s_wait = 400u;
}

static void redraw(void)
{
    for (int i = 0; i < ADDER_MAX_W * ADDER_MAX_H; i++)
        s_drawn[i] = 0xFF;
    draw();
}

static int tick(void)
{
    if (s_wait > KIT_FRAME_MS) {
        s_wait -= KIT_FRAME_MS;
        return 0;
    }
    adder_step(&s);
    s_wait = adder_step_ms(&s);
    draw();
    return s.state != AD_RUNS;
}

static int key(int button)
{
    if (button == KB_LEFT || button == KB_RIGHT) {
        adder_turn(&s, button == KB_RIGHT);
        return 0;
    }
    return 1;
}

static uint32_t number(int i)
{
    return i ? s.len : s.score;
}

int app_main(const gilb_api_t *api)
{
    static const kit_game_t game = {
        "Adder", "ADDER.SCO", "Pause", "Pause", { "LENGTH", 0 }, start, redraw, tick, key, number,
    };

    return kit_run(api, &game);
}
