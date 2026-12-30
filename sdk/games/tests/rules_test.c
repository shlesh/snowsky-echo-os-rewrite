/*
 * rules_test.c -- the games' rules on a computer: known positions, then thousands of random games in which
 * nothing may ever be out of place (tools/check.sh).
 *
 *   cc -fsanitize=address,undefined -I sdk/games/kit -I sdk/games/adder ... sdk/games/tests/rules_test.c *_rules.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adder_rules.h"
#include "kit.h"
#include "rowfall_rules.h"
#include "wallop_rules.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static uint32_t s_rng = 2463534242u;
static uint32_t rnd(uint32_t n) { return kit_random(&s_rng) % n; }

/* ---- Adder ---- */

/* The body is one chain from the tail to the head, as long as it says, and the counts of everything fit. */
static void adder_whole(const adder_t *a)
{
    int n = a->w * a->h, body = 0, apples = 0, bonus = 0, i = a->tail, len = 1;

    for (int k = 0; k < n; k++) {
        body += a->cell[k] >= AD_BODY && a->cell[k] < AD_BODY + 4;
        apples += a->cell[k] == AD_APPLE;
        bonus += a->cell[k] == AD_BONUS;
        CHECK(a->cell[k] <= AD_BONUS);
    }
    while (i != a->head) {
        CHECK(a->cell[i] >= AD_BODY && a->cell[i] < AD_BODY + 4);
        i = adder_next(a, i, a->cell[i] - AD_BODY);
        CHECK(i >= 0 && ++len <= n);
    }
    CHECK(len == a->len && body == a->len);
    CHECK(bonus == (a->bonus_left != 0) && (!bonus || a->cell[a->bonus] == AD_BONUS));
    CHECK(apples == 1 || (apples == 0 && a->state == AD_FULL));
}

/* Turns towards direction d (never straight back). */
static void adder_to(adder_t *a, int d)
{
    if (((d - a->dir) & 3) == 1)
        adder_turn(a, 1);
    else if (((d - a->dir) & 3) == 3)
        adder_turn(a, 0);
}

static void test_adder(void)
{
    static adder_t a;
    uint32_t best = 0;

    CHECK(adder_start(&a, 5, 16, 1) == -1 && adder_start(&a, 41, 16, 1) == -1 && adder_start(&a, 20, 21, 1) == -1);
    CHECK(adder_start(&a, 26, 16, 0) == 0);              /* (a seed of 0 would stop the random numbers) */
    adder_whole(&a);

    /* straight on into the wall: from column 4 of 26 it is 21 steps to the edge */
    for (int i = 0; i < 21; i++)
        CHECK(adder_step(&a) == AD_RUNS);
    CHECK(adder_step(&a) == AD_DEAD && adder_step(&a) == AD_DEAD);

    /* a third turn waiting is dropped; the two are taken one a step */
    adder_start(&a, 26, 16, 7);
    adder_turn(&a, 1); adder_turn(&a, 1); adder_turn(&a, 0);
    adder_step(&a);
    CHECK(a.dir == AD_DOWN && a.turns == 1);
    adder_step(&a);
    CHECK(a.dir == AD_LEFT && a.turns == 0);

    /* four long, it can follow its own tail round a square of four: the tail's cell is free */
    adder_start(&a, 26, 16, 7);
    for (int i = 0; i < 40 && a.len == ADDER_START_LEN; i++) {
        adder_turn(&a, 1);
        CHECK(adder_step(&a) == AD_RUNS);
    }

    /* random games on every size */
    for (int g = 0; g < 3000; g++) {
        int w = 6 + (int)rnd(35), h = 2 + (int)rnd(19);

        CHECK(adder_start(&a, w, h, rnd(0xFFFFFFFFu)) == 0);
        for (int i = 0; i < 600 && a.state == AD_RUNS; i++) {
            uint32_t was = a.score;

            if (rnd(3) == 0)
                adder_turn(&a, (int)rnd(2));
            adder_step(&a);
            adder_whole(&a);
            CHECK(a.score >= was && adder_step_ms(&a) >= 80u && adder_step_ms(&a) <= 180u);
        }
    }

    /* a player who never dies: up and down the columns and back along the top row, until the field is full */
    for (int g = 0; g < 12; g++) {
        int w = 6 + 2 * (int)rnd(4), h = 4 + (int)rnd(5);

        CHECK(adder_start(&a, w, h, rnd(0xFFFFFFFFu)) == 0);
        for (long i = 0; i < 200000 && a.state == AD_RUNS; i++) {
            int x = a.head % w, y = a.head / w, d;

            if (y == 0)
                d = x > 0 ? AD_LEFT : AD_DOWN;
            else if (x % 2 == 0)
                d = y < h - 1 ? AD_DOWN : AD_RIGHT;
            else
                d = y > (x == w - 1 ? 0 : 1) ? AD_UP : AD_RIGHT;
            if (((d - a.dir) & 3) == 2)      /* (the start lies across the columns: turn round in two steps) */
                d = y > 1 ? AD_UP : AD_DOWN;
            adder_to(&a, d);
            adder_step(&a);
        }
        adder_whole(&a);
        if (a.state == AD_FULL) {
            CHECK(a.len == w * h);
            best++;
        }
    }
    CHECK(best >= 6);                        /* (the others ran into themselves while turning round) */
}

/* ---- Rowfall ---- */

static int squares(uint16_t m)
{
    int n = 0;

    for (; m; m &= (uint16_t)(m - 1))
        n++;
    return n;
}

static void test_rowfall(void)
{
    static rowfall_t r;
    static const uint8_t size[ROWFALL_SHAPES] = { 2, 3, 3, 4, 4, 4, 4, 4, 4 };
    int cleared[4] = { 0 };

    for (int s = 0; s < ROWFALL_SHAPES; s++)
        for (int t = 0; t < 4; t++) {
            CHECK(squares(rowfall_shape(s, t)) == size[s]);
            CHECK(rowfall_shape(s, t) == rowfall_shape(s, t + 4));
            for (int s2 = 0; s2 < s; s2++)
                CHECK(rowfall_shape(s, t) != rowfall_shape(s2, 0));
        }

    /* each shape once before any comes again */
    rowfall_start(&r, 99);
    for (int round = 0; round < 20; round++) {
        int seen = 0;

        for (int i = 0; i < ROWFALL_SHAPES; i++) {
            seen |= 1 << r.shape;
            memset(r.cell, 0, sizeof r.cell);
            CHECK(rowfall_drop(&r) == RF_FALLS);
        }
        CHECK(seen == (1 << ROWFALL_SHAPES) - 1);
    }

    /* two full rows with one that is not between them: what lies above comes down by the right number */
    rowfall_start(&r, 5);
    memset(r.cell, 0, sizeof r.cell);
    for (int x = 0; x < ROWFALL_W; x++)
        r.cell[15][x] = r.cell[13][x] = 1;
    r.cell[14][3] = 2;
    r.cell[12][7] = 3;
    r.full = 1u << 15 | 1u << 13;
    r.state = RF_ROWS;
    CHECK(rowfall_clear(&r) == RF_FALLS && r.score == 30 && r.rows == 2);
    CHECK(r.cell[15][3] == 2 && r.cell[14][7] == 3 && !r.cell[13][0] && !r.cell[12][7]);

    /* random games: what lies there is what was dropped less what was cleared, and it always ends */
    for (int g = 0; g < 3000; g++) {
        int lying = 0, steps = 0;
        /* some players fill rows: they drop where it lands lowest */
        int good = g % 2;

        rowfall_start(&r, rnd(0xFFFFFFFFu));
        while (r.state != RF_OVER && steps++ < 20000) {
            uint32_t was = r.score;
            int now = 0, shape = r.shape, rows = r.rows;

            if (good && r.state == RF_FALLS) {
                int best = -1000, bt = 0, bx = 0;

                for (int t = 0; t < 4; t++)
                    for (int x = -2; x < ROWFALL_W; x++) {
                        rowfall_t c = r;
                        int v = 0;

                        for (int i = 0; i < t; i++)
                            rowfall_turn(&c);
                        for (int i = 0; i < 12 && c.x != x; i++)
                            rowfall_move(&c, c.x < x ? 1 : -1);
                        rowfall_drop(&c);
                        for (int cx = 0; cx < ROWFALL_W; cx++)
                            for (int cy = 0, top = 0; cy < ROWFALL_H; cy++) {
                                if (c.cell[cy][cx])
                                    top = 1, v -= ROWFALL_H - cy;
                                else if (top)
                                    v -= 30;
                            }
                        for (int cy = 0; cy < ROWFALL_H; cy++)
                            v += c.full >> cy & 1 ? 200 : 0;
                        if (v > best)
                            best = v, bt = t, bx = x;
                    }
                for (int i = 0; i < bt; i++)
                    rowfall_turn(&r);
                for (int i = 0; i < 12 && r.x != bx; i++)
                    rowfall_move(&r, r.x < bx ? 1 : -1);
                rowfall_drop(&r);
            } else {
                switch (rnd(6)) {
                case 0: rowfall_move(&r, -1); break;
                case 1: rowfall_move(&r, 1); break;
                case 2: rowfall_turn(&r); break;
                case 3: if (r.state == RF_FALLS) { rowfall_drop(&r); break; }   /* fall through */
                default: r.state == RF_ROWS ? rowfall_clear(&r) : rowfall_step(&r);
                }
            }
            CHECK(r.score >= was && r.shape < ROWFALL_SHAPES && r.next < ROWFALL_SHAPES);
            CHECK(rowfall_step_ms(&r) >= 80u && rowfall_step_ms(&r) <= 800u);
            for (int y = 0; y < ROWFALL_H; y++)
                for (int x = 0; x < ROWFALL_W; x++) {
                    now += r.cell[y][x] != 0;
                    CHECK(r.cell[y][x] <= ROWFALL_SHAPES);
                    CHECK(!rowfall_covers(&r, x, y) || !r.cell[y][x]);      /* it falls through nothing */
                }
            if (r.rows != rows) {
                CHECK(now == lying - (r.rows - rows) * ROWFALL_W && r.rows - rows <= 3);
                cleared[r.rows - rows]++;
            } else if (now != lying) {
                CHECK(now == lying + size[shape]);
            }
            lying = now;
            if (good && r.rows > 30)
                break;
        }
        CHECK(steps < 20000);
    }
    CHECK(cleared[1] > 100 && cleared[2] > 10 && cleared[3] > 0);
}

/* ---- Wallop ---- */

static void wallop_whole(const wallop_t *g)
{
    int left = 0;

    for (int r = 0; r < WALLOP_ROWS; r++)
        for (int c = 0; c < WALLOP_COLS; c++)
            left += g->brick[r][c] != 0;
    CHECK(left == g->left_over && g->balls <= WALLOP_BALLS);
    CHECK((left == 0) == (g->state == WA_CLEARED));
    CHECK((g->balls == 0) == (g->state == WA_OVER));
    CHECK(g->bat >= 0 && g->bat <= (g->w - g->bat_w) * 256);
    CHECK(g->x >= 0 && g->x <= (g->w - g->ball) * 256 && g->y >= 0 && g->y <= (g->h - g->ball) * 256);
    CHECK(!wallop_brick_in(g, (int)(g->x >> 8), (int)(g->y >> 8), g->ball, g->ball));   /* never inside a brick */
}

static void test_wallop(void)
{
    static const int size[][2] = { { 338, 208 }, { 220, 160 }, { 160, 128 }, { 1024, 512 } };
    static wallop_t g;
    int most = 0;

    CHECK(wallop_start(&g, 159, 200, 1) == -1 && wallop_start(&g, 300, 127, 1) == -1);

    /* the bat: a short tap moves it a little, holding it runs to the edge and stays */
    CHECK(wallop_start(&g, 338, 208, 1) == 0);
    wallop_step(&g, 1);
    CHECK(g.bat > (338 - g.bat_w) * 128 && g.bat < (338 - g.bat_w) * 128 + 3 * 256);
    for (int i = 0; i < 300; i++)
        wallop_step(&g, 1);
    CHECK(g.bat == (338 - g.bat_w) * 256 && g.state == WA_READY);
    CHECK(g.x == g.bat + (g.bat_w - g.ball) * 128);      /* the ball lies on it */

    for (unsigned z = 0; z < sizeof size / sizeof size[0]; z++)
        for (int n = 0; n < 40; n++) {
            int good = n % 3 != 0, idle = 0;
            long steps = 0;

            CHECK(wallop_start(&g, size[z][0], size[z][1], rnd(0xFFFFFFFFu)) == 0);
            while (g.state != WA_OVER && g.level < 9 && steps++ < 400000) {
                uint32_t was = g.score;
                int balls = g.balls, dir = 0;

                if (g.state == WA_READY)
                    wallop_launch(&g);
                else if (g.state == WA_CLEARED)
                    wallop_next(&g);
                if (good) {                              /* follows the ball, not quite in the middle */
                    int32_t at = g.bat + g.bat_w * 128 + ((int32_t)(steps / 700 % 5) - 2) * g.bat_w * 40;
                    int32_t ball = g.x + g.ball * 128;

                    dir = ball < at - 512 ? -1 : ball > at + 512 ? 1 : 0;
                } else if (rnd(20) == 0)
                    dir = (int)rnd(3) - 1;
                wallop_step(&g, dir);
                wallop_whole(&g);
                CHECK(g.score >= was && g.balls >= balls - 1);
                CHECK(abs(g.vx) < g.ball * 256 && abs(g.vy) < g.ball * 256);     /* it cannot jump over anything */
                idle = g.score == was ? idle + 1 : 0;
                CHECK(!good || idle < 12000);            /* two minutes without a brick: a ball in a loop */
            }
            if (g.level > most)
                most = g.level;
        }
    CHECK(most == 9);                                    /* every wall can be cleared */
}

int main(void)
{
    test_adder();
    test_rowfall();
    test_wallop();
    puts("games: ok");
    return 0;
}
