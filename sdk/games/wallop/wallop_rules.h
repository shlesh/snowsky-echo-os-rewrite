/* wallop_rules.h -- the brick breaker's rules: no screen, no clock, no API (games/tests/rules_test.c).
 *
 * Everything is in the field's own pixels; positions and speeds have 8 bits below the point. The ball is a
 * square for the rules: it moves across, then down, and turns back on what it would run into. */
#ifndef WALLOP_RULES_H
#define WALLOP_RULES_H
#include <stdint.h>

#define WALLOP_COLS 10
#define WALLOP_ROWS 6
#define WALLOP_BALLS 3
#define WALLOP_STEP_MS 10u

enum { WA_READY = 0 /* the ball lies on the bat */, WA_FLIES, WA_CLEARED /* wait for wallop_next() */, WA_OVER };

typedef struct {
    int16_t w, h;                    /* the field */
    int16_t brick_w, brick_h, left, top;    /* the wall: its bricks and its corner */
    int16_t ball, bat_w, bat_h, bat_y;
    uint8_t state, balls, level, hits;      /* hits: the bat's with this ball, which make it faster */
    int8_t dir;                             /* the bat's way, and for how many steps */
    uint8_t run, dry;                       /* dry: the bat's hits since the last brick */
    uint8_t brick[WALLOP_ROWS][WALLOP_COLS];    /* hits it still takes */
    uint8_t left_over;                      /* bricks still there */
    int32_t x, y, vx, vy, bat;              /* the ball's corner and speed, the bat's left end: 24.8 */
    uint32_t score, rng;
} wallop_t;

int wallop_start(wallop_t *g, int w, int h, uint32_t seed);     /* 0, or -1: a field that does not fit */
void wallop_launch(wallop_t *g);
int wallop_step(wallop_t *g, int dir);      /* 10 ms; dir -1, 0, 1 moves the bat: the state */
void wallop_next(wallop_t *g);              /* WA_CLEARED: the next wall */
/* 1 when a brick lies in this box of the field. */
int wallop_brick_in(const wallop_t *g, int x, int y, int w, int h);

#endif
