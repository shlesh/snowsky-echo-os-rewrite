/* wallop_rules.c -- the brick breaker's rules (wallop_rules.h). */
#include "wallop_rules.h"
#include "kit.h"

#define LEVELS 6
static const uint16_t k_wall[LEVELS][WALLOP_ROWS] = {    /* a bit for each brick */
    { 0x3FF, 0x3FF, 0x3FF, 0x3FF },
    { 0x155, 0x2AA, 0x155, 0x2AA, 0x155 },
    { 0x030, 0x078, 0x0FC, 0x1FE, 0x3FF },
    { 0x333, 0x333, 0x333, 0x333, 0x333, 0x333 },
    { 0x0FC, 0x186, 0x333, 0x333, 0x186, 0x0FC },
    { 0x387, 0x1CE, 0x0FC, 0x0FC, 0x1CE, 0x387 },
};

/* Where the ball meets the bat gives its new way: across and up, together always 128 long. */
#define WAYS 7
static const int8_t k_way[WAYS][2] = {
    { -111, 64 }, { -86, 95 }, { -48, 119 }, { 18, 127 }, { 48, 119 }, { 86, 95 }, { 111, 64 },
};

static void on_bat(wallop_t *g)
{
    g->x = g->bat + (g->bat_w - g->ball) * 128;
    g->y = (g->bat_y - g->ball) * 256;
}

static void build(wallop_t *g)
{
    int strong = (g->level - 1) / 2;         /* the upper rows take two hits: one more every other level */

    g->left_over = 0;
    for (int r = 0; r < WALLOP_ROWS; r++)
        for (int c = 0; c < WALLOP_COLS; c++) {
            g->brick[r][c] = k_wall[(g->level - 1) % LEVELS][r] >> c & 1 ? 1 + (r < strong) : 0;
            g->left_over += g->brick[r][c] != 0;
        }
    g->state = WA_READY;
    g->hits = g->dry = 0;
    on_bat(g);
}

int wallop_start(wallop_t *g, int w, int h, uint32_t seed)
{
    uint8_t *p = (uint8_t *)g;

    if (w < 160 || h < 128 || w > 1024 || h > 512)
        return -1;
    for (unsigned i = 0; i < sizeof *g; i++)
        p[i] = 0;
    g->w = (int16_t)w;
    g->h = (int16_t)h;
    g->brick_w = (int16_t)(w / WALLOP_COLS);
    g->brick_h = (int16_t)(h / 16);
    g->left = (int16_t)((w - g->brick_w * WALLOP_COLS) / 2);
    g->top = (int16_t)(2 * g->brick_h);
    g->ball = (int16_t)(h / 26);
    g->bat_w = (int16_t)(w / 6);
    g->bat_h = (int16_t)(h / 24);
    g->bat_y = (int16_t)(h - 2 * g->bat_h);
    g->bat = (w - g->bat_w) * 128;
    g->balls = WALLOP_BALLS;
    g->level = 1;
    g->rng = seed ? seed : 1u;
    build(g);
    return 0;
}

/* Off the bat in one of the ways, faster with each level and each hit, up to 1.7 times. */
static void send(wallop_t *g, int way)
{
    int pct = 100 + 6 * (g->level - 1) + g->hits, v = g->h * 2;

    if (pct > 170)
        pct = 170;
    v = v * pct / 100;
    g->vx = v * k_way[way][0] / 128;
    g->vy = -v * k_way[way][1] / 128;
}

void wallop_launch(wallop_t *g)
{
    if (g->state != WA_READY)
        return;
    g->state = WA_FLIES;
    send(g, kit_random(&g->rng) & 1 ? 2 : 4);
}

void wallop_next(wallop_t *g)
{
    if (g->state != WA_CLEARED)
        return;
    if (g->level < 99)
        g->level++;
    build(g);
}

/* The bricks a box touches: their first and last column and row, clipped to the wall; 0 when none can be. */
static int span(const wallop_t *g, int x, int y, int w, int h, int at[4])
{
    x -= g->left;
    y -= g->top;
    if (x + w <= 0 || y + h <= 0 || x >= g->brick_w * WALLOP_COLS || y >= g->brick_h * WALLOP_ROWS)
        return 0;
    at[0] = x > 0 ? x / g->brick_w : 0;
    at[1] = (x + w - 1) / g->brick_w;
    at[2] = y > 0 ? y / g->brick_h : 0;
    at[3] = (y + h - 1) / g->brick_h;
    if (at[1] >= WALLOP_COLS)
        at[1] = WALLOP_COLS - 1;
    if (at[3] >= WALLOP_ROWS)
        at[3] = WALLOP_ROWS - 1;
    return 1;
}

int wallop_brick_in(const wallop_t *g, int x, int y, int w, int h)
{
    int at[4];

    if (span(g, x, y, w, h, at))
        for (int r = at[2]; r <= at[3]; r++)
            for (int c = at[0]; c <= at[1]; c++)
                if (g->brick[r][c])
                    return 1;
    return 0;
}

/* The ball at x, y (24.8) runs into bricks: each of them takes a hit. 1 when there was one. */
static int smash(wallop_t *g, int32_t x, int32_t y)
{
    int at[4], hit = 0;

    if (!span(g, x >> 8, y >> 8, g->ball, g->ball, at))
        return 0;
    for (int r = at[2]; r <= at[3]; r++)
        for (int c = at[0]; c <= at[1]; c++)
            if (g->brick[r][c]) {
                hit = 1;
                g->dry = 0;
                g->score += 5u;
                if (!--g->brick[r][c]) {
                    g->score += 5u;
                    g->left_over--;
                }
            }
    return hit;
}

static void move_bat(wallop_t *g, int dir)
{
    int32_t v, most = (g->w - g->bat_w) * 256;

    if (dir != g->dir) {
        g->dir = (int8_t)dir;
        g->run = 0;
    }
    if (!dir)
        return;
    v = g->w + g->w * g->run / 10;           /* slow at first, for a short tap, then up to 2.6 times that */
    if (g->run < 16)
        g->run++;
    g->bat += dir * v;
    if (g->bat < 0)
        g->bat = 0;
    if (g->bat > most)
        g->bat = most;
}

int wallop_step(wallop_t *g, int dir)
{
    int32_t x, y, right = (g->w - g->ball) * 256, on = (g->bat_y - g->ball) * 256;

    if (g->state == WA_CLEARED || g->state == WA_OVER)
        return g->state;
    move_bat(g, dir);
    if (g->state == WA_READY) {
        on_bat(g);
        return g->state;
    }

    x = g->x + g->vx;
    if (x < 0 || x > right) {
        x = x < 0 ? -x : 2 * right - x;
        g->vx = -g->vx;
    }
    if (smash(g, x, g->y))
        g->vx = -g->vx;
    else
        g->x = x;

    y = g->y + g->vy;
    if (y < 0) {
        y = -y;
        g->vy = -g->vy;
    }
    if (smash(g, g->x, y)) {
        g->vy = -g->vy;
    } else if (g->vy > 0 && g->y <= on && y > on && g->x + g->ball * 256 > g->bat && g->x < g->bat + g->bat_w * 256) {
        /* the ball's middle, along the bat with half a ball more on both sides */
        int32_t at = (g->x - g->bat) / 256 + g->ball, way = at * WAYS / (g->bat_w + g->ball);

        if (g->hits < 60)
            g->hits++;
        way = way < 0 ? 0 : way >= WAYS ? WAYS - 1 : way;
        /* From corner to corner the bat, stopped by the edge, meets it at the same place for ever: after
         * a few times without a brick it takes a way of its own. */
        if (++g->dry > 6) {
            g->dry = 4;
            way = (int32_t)(kit_random(&g->rng) % WAYS);
        }
        send(g, (int)way);
        g->y = on;
    } else {
        g->y = y;
    }

    if (!g->left_over) {
        g->score += 100u;
        g->state = WA_CLEARED;
    } else if (g->y > (g->h - g->ball) * 256) {
        g->balls--;
        g->hits = g->dry = 0;
        g->state = g->balls ? WA_READY : WA_OVER;
        if (g->balls)
            on_bat(g);
        else
            g->y = (g->h - g->ball) * 256;
    }
    return g->state;
}
