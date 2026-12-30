/* adder_rules.c -- the snake's rules (adder_rules.h). */
#include "adder_rules.h"
#include "kit.h"

int adder_next(const adder_t *a, int i, int dir)
{
    int x = i % a->w, y = i / a->w;

    switch (dir & 3) {
    case AD_RIGHT: return x + 1 < a->w ? i + 1 : -1;
    case AD_DOWN: return y + 1 < a->h ? i + a->w : -1;
    case AD_LEFT: return x > 0 ? i - 1 : -1;
    default: return y > 0 ? i - a->w : -1;
    }
}

static int is_body(int c)
{
    return c >= AD_BODY && c < AD_BODY + 4;
}

/* A random empty cell, -1 when there is none. */
static int empty_cell(adder_t *a)
{
    int n = a->w * a->h, left = 0, k;

    for (int i = 0; i < n; i++)
        left += a->cell[i] == AD_EMPTY;
    if (!left)
        return -1;
    k = (int)(kit_random(&a->rng) % (uint32_t)left);
    for (int i = 0;; i++)
        if (a->cell[i] == AD_EMPTY && k-- == 0)
            return i;
}

/* The next apple. With no cell left the bonus becomes the apple, and with none of that either it is won. */
static void place_apple(adder_t *a)
{
    int i = empty_cell(a);

    if (i < 0 && a->bonus_left) {
        i = a->bonus;
        a->bonus_left = 0;
    }
    if (i < 0)
        a->state = AD_FULL;
    else
        a->cell[i] = AD_APPLE;
}

int adder_start(adder_t *a, int w, int h, uint32_t seed)
{
    uint8_t *p = (uint8_t *)a;
    int row;

    if (w < ADDER_START_LEN + 2 || h < 2 || w > ADDER_MAX_W || h > ADDER_MAX_H)
        return -1;
    for (unsigned i = 0; i < sizeof *a; i++)
        p[i] = 0;
    a->w = (uint8_t)w;
    a->h = (uint8_t)h;
    a->rng = seed ? seed : 1u;
    row = h / 2 * w;
    for (int i = 0; i < ADDER_START_LEN; i++)
        a->cell[row + 1 + i] = AD_BODY + AD_RIGHT;
    a->tail = (uint16_t)(row + 1);
    a->head = (uint16_t)(row + ADDER_START_LEN);
    a->len = ADDER_START_LEN;
    place_apple(a);
    return 0;
}

void adder_turn(adder_t *a, int right)
{
    if (a->turns < 2)
        a->turn[a->turns++] = right ? 1 : 3;
}

int adder_step(adder_t *a)
{
    int to, was;

    if (a->state != AD_RUNS)
        return a->state;
    if (a->turns) {
        a->dir = (uint8_t)((a->dir + a->turn[0]) & 3);
        a->turn[0] = a->turn[1];
        a->turns--;
    }
    to = adder_next(a, a->head, a->dir);
    was = to < 0 ? AD_EMPTY : a->cell[to];
    /* (the tail's cell is free: the tail moves on in the same step) */
    if (to < 0 || (is_body(was) && to != a->tail))
        return a->state = AD_DEAD;

    a->cell[a->head] = (uint8_t)(AD_BODY + a->dir);
    if (was == AD_APPLE || was == AD_BONUS) {
        a->len++;
    } else {
        int t = a->tail;

        a->tail = (uint16_t)adder_next(a, t, a->cell[t] - AD_BODY);
        a->cell[t] = AD_EMPTY;
    }
    a->cell[to] = (uint8_t)(AD_BODY + a->dir);
    a->head = (uint16_t)to;

    if (was == AD_BONUS) {
        a->score += 20u + a->bonus_left;
        a->bonus_left = 0;
    } else if (a->bonus_left && --a->bonus_left == 0) {
        a->cell[a->bonus] = AD_EMPTY;
    }
    if (was == AD_APPLE) {
        a->score += 10u;
        place_apple(a);
        if (++a->apples >= 5 && !a->bonus_left && a->state == AD_RUNS) {
            int i = empty_cell(a);

            if (i >= 0) {
                a->apples = 0;
                a->bonus = (uint16_t)i;
                a->bonus_left = (uint8_t)(a->w + a->h);
                a->cell[i] = AD_BONUS;
            }
        }
    }
    /* (the last free cell was the bonus's, or an apple's that no cell was left for) */
    if (a->len == a->w * a->h)
        a->state = AD_FULL;
    return a->state;
}

uint32_t adder_step_ms(const adder_t *a)
{
    uint32_t less = 2u * (uint32_t)(a->len - ADDER_START_LEN);

    return less < 100u ? 180u - less : 80u;
}
