/*
 * kit.h -- what GILB's small games share (docs/GAMES.md): the frame around a game (start, pause, game over,
 * leaving), the buttons, the side panel with the score, the best score's file, and drawing.
 *
 * A game is two files: its rules (<name>_rules.c, no API, tested on a computer: games/tests) and its picture
 * (<name>.c, a kit_game_t). Nothing is drawn that did not change, nothing is allocated, and between two
 * frames the processor sleeps.
 */
#ifndef GILB_GAMES_KIT_H
#define GILB_GAMES_KIT_H
#include "gilb_app.h"

#define KIT_FRAME_MS 20u             /* 50 frames a second */

/* The buttons as a game sees them. LEFT is VOL+ and RIGHT is VOL-, as they lie on the player; MENU on the
 * start and pause cards swaps them. BACK and POWER are the kit's: BACK leaves, a tap on POWER pauses. */
enum { KB_NONE = 0, KB_LEFT, KB_RIGHT, KB_PLAY, KB_MENU, KB_OTHER };

/* Colours: the user's theme, and a few mixed from it. */
enum { KC_BACK, KC_FIELD, KC_FIELD2, KC_TEXT, KC_DIM, KC_ACCENT, KC_DANGER, KC_SUCCESS, KC_WARN, KC_LINE,
       KC_ON_ACCENT, KC_COUNT };
extern uint16_t kit_color[KC_COUNT];
uint16_t kit_mix(uint16_t a, uint16_t b, int eighths);   /* a, with this many eighths of b */

/* The field: cols x rows square cells of s pixels, its corner at x, y; the panel's box right of it. */
typedef struct {
    int16_t x, y, w, h, s, cols, rows;
    int16_t panel_x, panel_w;
} kit_field_t;
extern kit_field_t kit_f;
/* rows cells high; cols cells wide, in the middle of the room left of the panel (0: as many as fit). */
void kit_layout(int cols, int rows);

typedef struct {
    const char *name;                /* on the start card and the panel */
    const char *file;                /* the best score's file, 8.3 */
    const char *play, *menu;         /* what PLAY and MENU do while playing: one short word each */
    const char *label[2];            /* the panel's third and fourth numbers (NULL: none) */
    void (*start)(uint32_t seed);    /* a new game (and the first one, before anything is drawn) */
    void (*redraw)(void);            /* the field is blank now: draw all of it */
    int (*tick)(void);               /* a frame of the game, and draw what changed: 1 when it is over */
    int (*key)(int button);          /* a button went down (KB_*): 1 to pause */
    uint32_t (*number)(int i);       /* 0 the score, 1 and 2 the labels' */
} kit_game_t;

int kit_run(const gilb_api_t *api, const kit_game_t *g);   /* app_main's whole body */

/* The left, right, PLAY or MENU button held now, and for how many ms (0: none). */
int kit_held(uint32_t *ms);

/* ---- drawing ---- */
#define KIT_BUF 2048                 /* pixels in one drawing buffer */
/* The buffer to draw the next picture in, w x h <= KIT_BUF pixels, rows w apart; kit_put sends it. */
extern uint16_t *kit_buf;
void kit_put(int x, int y, int w, int h);
void kit_fill(int x, int y, int w, int h, uint16_t c);
/* A tile with a light upper and a dark lower edge, one pixel of bg left around it. */
void kit_tile(int x, int y, int w, int h, uint16_t c, uint16_t bg);
void kit_tile_in(int pitch, int x, int y, int w, int h, uint16_t c, uint16_t bg);     /* the same, into kit_buf */
/* A smooth disc of size d in kit_buf, rows `pitch` apart, its box at x, y; what is outside it stays. */
void kit_disc(int pitch, int x, int y, int d, uint16_t c);
void kit_text(int font, int align, int x, int y, int w, int h, const char *s, uint16_t fg, uint16_t bg);
char *kit_number(char out[12], uint32_t v);

/* xorshift32: *s must not be 0 */
static inline uint32_t kit_random(uint32_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 17;
    return *s ^= *s << 5;
}

#endif
