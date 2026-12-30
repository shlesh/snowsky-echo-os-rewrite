/* adder_rules.h -- the snake's rules: no screen, no clock, no API (games/tests/rules_test.c checks them). */
#ifndef ADDER_RULES_H
#define ADDER_RULES_H
#include <stdint.h>

#define ADDER_MAX_W 40
#define ADDER_MAX_H 20
#define ADDER_START_LEN 4

/* A cell: empty, a part of the body (AD_BODY + the direction of the next part, towards the head; the head: its
 * own direction), an apple or the bonus. */
enum { AD_EMPTY = 0, AD_BODY = 1, AD_APPLE = 5, AD_BONUS = 6 };
enum { AD_RIGHT = 0, AD_DOWN, AD_LEFT, AD_UP };
enum { AD_RUNS = 0, AD_DEAD, AD_FULL /* the snake fills the field: won */ };

typedef struct {
    uint8_t w, h, state, dir;
    int8_t turn[2];                  /* turns asked for and not taken yet: one a step */
    uint8_t turns, apples;           /* apples since the last bonus */
    uint8_t bonus_left;              /* steps until the bonus goes away */
    uint16_t head, tail, len, bonus;
    uint32_t score, rng;
    uint8_t cell[ADDER_MAX_W * ADDER_MAX_H];
} adder_t;

int adder_start(adder_t *a, int w, int h, uint32_t seed);    /* 0, or -1: a size that does not fit */
void adder_turn(adder_t *a, int right);                      /* 1 right, 0 left; a third waiting one is dropped */
int adder_step(adder_t *a);                                  /* one cell further: AD_RUNS, AD_DEAD, AD_FULL */
uint32_t adder_step_ms(const adder_t *a);                    /* the time for a step: shorter as it grows */
/* The cell next to i that way, or -1 past the edge. */
int adder_next(const adder_t *a, int i, int dir);

#endif
