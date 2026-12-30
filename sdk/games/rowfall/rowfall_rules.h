/* rowfall_rules.h -- the falling blocks' rules: no screen, no clock, no API (games/tests/test_rules.c).
 *
 * Nine shapes of two, three and four squares fall into a well 10 wide and 16 high. A full row goes away. No
 * shape is longer than three squares, so three rows are the most that can go at once. */
#ifndef ROWFALL_RULES_H
#define ROWFALL_RULES_H
#include <stdint.h>

#define ROWFALL_W 10
#define ROWFALL_H 16
#define ROWFALL_SHAPES 9

enum { RF_FALLS = 0, RF_ROWS /* full rows wait for rowfall_clear() */, RF_OVER };

typedef struct {
    uint8_t cell[ROWFALL_H][ROWFALL_W];     /* 0 empty, else 1 + the shape it came from */
    uint8_t state, shape, turn, next;
    int8_t x, y;                            /* the shape's 3 x 3 box in the well; its empty part may lie outside */
    uint8_t bag[ROWFALL_SHAPES], in_bag;    /* each shape comes once before any comes again */
    uint16_t full;                          /* RF_ROWS: a bit for each full row */
    uint16_t rows;
    uint32_t score, rng;
} rowfall_t;

void rowfall_start(rowfall_t *r, uint32_t seed);
/* The squares of a shape turned that often: bit y * 3 + x of its 3 x 3 box. */
uint16_t rowfall_shape(int shape, int turn);
int rowfall_move(rowfall_t *r, int dx);     /* one to the side: 1 when there was room */
int rowfall_turn(rowfall_t *r);             /* a quarter to the right, next to a wall or a block pushed off it */
int rowfall_lands(const rowfall_t *r);      /* 1: what falls lies on something */
int rowfall_step(rowfall_t *r);             /* one row down, or it stays there: the state */
int rowfall_drop(rowfall_t *r);             /* all the way down at once: the state */
int rowfall_clear(rowfall_t *r);            /* RF_ROWS: the full rows go, the next shape comes: the state */
uint32_t rowfall_level(const rowfall_t *r); /* 1, and one more every 8 rows */
uint32_t rowfall_step_ms(const rowfall_t *r);
int rowfall_covers(const rowfall_t *r, int x, int y);   /* 1: what falls is on this square */

#endif
