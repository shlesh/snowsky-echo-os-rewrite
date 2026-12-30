/* rowfall_rules.c -- the falling blocks' rules (rowfall_rules.h). */
#include "rowfall_rules.h"
#include "kit.h"

/* rows from the top, the left square is bit 0 of each */
#define SHAPE(a, b, c) (uint16_t)((a) | (b) << 3 | (c) << 6)
static const uint16_t k_shape[ROWFALL_SHAPES] = {
    SHAPE(0, 6, 0),                 /*  ##     two in a row */
    SHAPE(0, 7, 0),                 /* ###     three in a row */
    SHAPE(1, 3, 0),                 /* a corner of three */
    SHAPE(3, 3, 0),                 /* the square: turning it changes nothing */
    SHAPE(1, 7, 0), SHAPE(4, 7, 0), /* a hook, both ways */
    SHAPE(2, 7, 0),                 /* three with one on the middle */
    SHAPE(6, 3, 0), SHAPE(3, 6, 0), /* a step, both ways */
};

uint16_t rowfall_shape(int shape, int turn)
{
    uint16_t m = k_shape[shape];

    for (turn = shape == 3 ? 0 : turn & 3; turn; turn--) {
        uint16_t to = 0;

        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++)
                if (m >> (y * 3 + x) & 1)
                    to |= (uint16_t)(1u << (x * 3 + 2 - y));
        m = to;
    }
    return m;
}

static int fits(const rowfall_t *r, int turn, int x, int y)
{
    uint16_t m = rowfall_shape(r->shape, turn);

    for (int i = 0; i < 9; i++)
        if (m >> i & 1) {
            int cx = x + i % 3, cy = y + i / 3;

            if (cx < 0 || cx >= ROWFALL_W || cy < 0 || cy >= ROWFALL_H || r->cell[cy][cx])
                return 0;
        }
    return 1;
}

static uint8_t from_bag(rowfall_t *r)
{
    int i;
    uint8_t s;

    if (!r->in_bag)
        for (; r->in_bag < ROWFALL_SHAPES; r->in_bag++)
            r->bag[r->in_bag] = r->in_bag;
    i = (int)(kit_random(&r->rng) % r->in_bag);
    s = r->bag[i];
    r->bag[i] = r->bag[--r->in_bag];
    return s;
}

/* The next shape at the top; no room for it ends the game. */
static int enter(rowfall_t *r)
{
    r->shape = r->next;
    r->next = from_bag(r);
    r->turn = 0;
    r->x = (ROWFALL_W - 3) / 2;
    r->y = rowfall_shape(r->shape, 0) & 7 ? 0 : -1;
    r->state = fits(r, 0, r->x, r->y) ? RF_FALLS : RF_OVER;
    return r->state;
}

void rowfall_start(rowfall_t *r, uint32_t seed)
{
    uint8_t *p = (uint8_t *)r;

    for (unsigned i = 0; i < sizeof *r; i++)
        p[i] = 0;
    r->rng = seed ? seed : 1u;
    r->next = from_bag(r);
    enter(r);
}

int rowfall_move(rowfall_t *r, int dx)
{
    if (r->state != RF_FALLS || !fits(r, r->turn, r->x + dx, r->y))
        return 0;
    r->x = (int8_t)(r->x + dx);
    return 1;
}

int rowfall_turn(rowfall_t *r)
{
    static const int8_t k_try[5][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, 1 }, { 0, -1 } };
    int to = (r->turn + 1) & 3;

    if (r->state != RF_FALLS)
        return 0;
    for (int i = 0; i < 5; i++)
        if (fits(r, to, r->x + k_try[i][0], r->y + k_try[i][1])) {
            r->turn = (uint8_t)to;
            r->x = (int8_t)(r->x + k_try[i][0]);
            r->y = (int8_t)(r->y + k_try[i][1]);
            return 1;
        }
    return 0;
}

int rowfall_lands(const rowfall_t *r)
{
    return r->state == RF_FALLS && !fits(r, r->turn, r->x, r->y + 1);
}

int rowfall_covers(const rowfall_t *r, int x, int y)
{
    x -= r->x;
    y -= r->y;
    return r->state == RF_FALLS && x >= 0 && x < 3 && y >= 0 && y < 3 &&
           (rowfall_shape(r->shape, r->turn) >> (y * 3 + x) & 1);
}

static int lay_down(rowfall_t *r)
{
    uint16_t m = rowfall_shape(r->shape, r->turn);

    for (int i = 0; i < 9; i++)
        if (m >> i & 1)
            r->cell[r->y + i / 3][r->x + i % 3] = (uint8_t)(1 + r->shape);
    r->full = 0;
    for (int y = 0; y < ROWFALL_H; y++) {
        int n = 0;

        for (int x = 0; x < ROWFALL_W; x++)
            n += r->cell[y][x] != 0;
        if (n == ROWFALL_W)
            r->full |= (uint16_t)(1u << y);
    }
    if (r->full)
        return r->state = RF_ROWS;
    return enter(r);
}

int rowfall_step(rowfall_t *r)
{
    if (r->state != RF_FALLS)
        return r->state;
    if (rowfall_lands(r))
        return lay_down(r);
    r->y++;
    return RF_FALLS;
}

int rowfall_drop(rowfall_t *r)
{
    if (r->state != RF_FALLS)
        return r->state;
    while (!rowfall_lands(r)) {
        r->y++;
        r->score++;
    }
    return lay_down(r);
}

int rowfall_clear(rowfall_t *r)
{
    static const uint8_t points[4] = { 0, 10, 30, 60 };
    int to = ROWFALL_H - 1, n = 0;

    if (r->state != RF_ROWS)
        return r->state;
    for (int y = ROWFALL_H - 1; y >= 0; y--) {
        if (r->full >> y & 1) {
            n++;
            continue;
        }
        if (to != y)
            for (int x = 0; x < ROWFALL_W; x++)
                r->cell[to][x] = r->cell[y][x];
        to--;
    }
    for (; to >= 0; to--)
        for (int x = 0; x < ROWFALL_W; x++)
            r->cell[to][x] = 0;
    r->score += points[n < 4 ? n : 3] * rowfall_level(r);
    r->rows = (uint16_t)(r->rows + n);
    r->full = 0;
    return enter(r);
}

uint32_t rowfall_level(const rowfall_t *r)
{
    return 1u + r->rows / 8u;
}

uint32_t rowfall_step_ms(const rowfall_t *r)
{
    uint32_t t = 800u;

    for (uint32_t i = 1; i < rowfall_level(r) && t > 80u; i++)
        t -= t / 6u;
    return t > 80u ? t : 80u;
}
