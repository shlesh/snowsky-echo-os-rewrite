/*
 * rowfall.c -- Rowfall, a falling-blocks puzzle (docs/GAMES.md). Its rules: rowfall_rules.c.
 */
#include "rowfall_rules.h"
#include "kit.h"

#define LAND_MS  450u                /* what lies on something can still be moved for this long */
#define FLASH_MS 240u                /* full rows light up before they go */
#define HOLD_MS  200u                /* left or right held: from here on again and again... */
#define AGAIN_MS 60u                 /* ...this often */

enum { EMPTY = 0, LANE = 32, FLASH = 33 };   /* what a square shows, besides 1.. for a shape's colour */

static rowfall_t r;
static uint8_t s_drawn[ROWFALL_H][ROWFALL_W];
static uint8_t s_next_drawn;
static uint16_t s_shape_color[ROWFALL_SHAPES];
static uint32_t s_wait, s_flash, s_moves;    /* ms to the next step, of the flash; moves made in this hold */

static void colors(void)
{
    static const uint8_t mix[ROWFALL_SHAPES][3] = {      /* two of the theme's colours, and how much of the second */
        { KC_WARN, KC_WARN, 0 }, { KC_ACCENT, KC_ACCENT, 0 }, { KC_DANGER, KC_DANGER, 0 },
        { KC_TEXT, KC_WARN, 3 }, { KC_SUCCESS, KC_SUCCESS, 0 }, { KC_ACCENT, KC_SUCCESS, 4 },
        { KC_DANGER, KC_ACCENT, 4 }, { KC_WARN, KC_DANGER, 4 }, { KC_ACCENT, KC_TEXT, 5 },
    };

    for (int i = 0; i < ROWFALL_SHAPES; i++)
        s_shape_color[i] = kit_mix(kit_color[mix[i][0]], kit_color[mix[i][1]], mix[i][2]);
}

static void draw_square(int px, int py, int v)
{
    int n = kit_f.s;
    uint16_t bg = kit_color[KC_FIELD];

    if (v == FLASH)
        kit_fill(px, py, n, n, kit_color[KC_TEXT]);
    else if (v == EMPTY || v == LANE) {
        uint16_t c = v == LANE ? kit_mix(bg, kit_color[KC_ACCENT], 1) : bg;

        for (int i = 0; i < n * n; i++)
            kit_buf[i] = c;
        kit_buf[n * n - 1] = kit_mix(bg, kit_color[KC_DIM], 3);      /* a dot where four squares meet */
        kit_put(px, py, n, n);
    } else
        kit_tile(px, py, n, n, s_shape_color[v - 1], bg);
}

/* The well: what lies in it, what falls, and the lane below that, down to where it will land. */
static void draw(void)
{
    int8_t lane[ROWFALL_W];          /* the lowest square of what falls in each column, -1: none */

    for (int x = 0; x < ROWFALL_W; x++) {
        lane[x] = -1;
        for (int y = 0; y < ROWFALL_H; y++)
            if (rowfall_covers(&r, x, y))
                lane[x] = (int8_t)y;
    }
    for (int x = 0; x < ROWFALL_W; x++)
        for (int y = 0, open = 1; y < ROWFALL_H; y++) {
            int v = r.cell[y][x];

            if (v && lane[x] >= 0 && y > lane[x])
                open = 0;            /* (the lane ends on the first square that lies there) */
            if (r.state == RF_ROWS && (r.full >> y & 1))
                v = FLASH;
            else if (rowfall_covers(&r, x, y))
                v = 1 + r.shape;
            else if (!v && open && lane[x] >= 0 && y > lane[x])
                v = LANE;
            if (v != s_drawn[y][x]) {
                s_drawn[y][x] = (uint8_t)v;
                draw_square(kit_f.x + x * kit_f.s, kit_f.y + y * kit_f.s, v);
            }
        }
    if (s_next_drawn != r.next) {    /* the next shape, left of the well */
        int n = kit_f.s, x0 = kit_f.x - 1 - (kit_f.x - 1 + 3 * n) / 2, y0 = kit_f.y + 14;
        uint16_t m = rowfall_shape(s_next_drawn = r.next, 0);

        for (int i = 0; i < 9; i++) {
            if (m >> i & 1)
                kit_tile(x0 + i % 3 * n, y0 + i / 3 * n, n, n, s_shape_color[r.next], kit_color[KC_BACK]);
            else
                kit_fill(x0 + i % 3 * n, y0 + i / 3 * n, n, n, kit_color[KC_BACK]);
        }
    }
}

static void start(uint32_t seed)
{
    kit_layout(ROWFALL_W, ROWFALL_H);
    colors();
    rowfall_start(&r, seed);
    s_wait = rowfall_step_ms(&r);
    s_flash = s_moves = 0;
}

static void redraw(void)
{
    for (int y = 0; y < ROWFALL_H; y++)
        for (int x = 0; x < ROWFALL_W; x++)
            s_drawn[y][x] = 0xFF;
    s_next_drawn = 0xFF;
    kit_text(GT_SMALL, GA_CENTER, 0, kit_f.y, kit_f.x - 1, 9, "NEXT", kit_color[KC_DIM], kit_color[KC_BACK]);
    draw();
}

/* After a step or a drop: the time until the next one, or the full rows light up. */
static void stepped(int state)
{
    if (state == RF_ROWS)
        s_flash = FLASH_MS;
    s_wait = rowfall_step_ms(&r);
    if (rowfall_lands(&r) && s_wait < LAND_MS)
        s_wait = LAND_MS;
}

static int tick(void)
{
    uint32_t ms;
    int b = kit_held(&ms);

    if (b != KB_LEFT && b != KB_RIGHT)
        s_moves = 0;
    else if (ms >= HOLD_MS + s_moves * AGAIN_MS) {
        s_moves++;
        rowfall_move(&r, b == KB_LEFT ? -1 : 1);
    }
    if (r.state == RF_ROWS) {
        if (s_flash > KIT_FRAME_MS)
            s_flash -= KIT_FRAME_MS;
        else
            stepped(rowfall_clear(&r));
    } else if (s_wait > KIT_FRAME_MS) {
        s_wait -= KIT_FRAME_MS;
    } else {
        stepped(rowfall_step(&r));
    }
    draw();
    return r.state == RF_OVER;
}

static int key(int button)
{
    if (button == KB_LEFT || button == KB_RIGHT) {
        s_moves = 0;
        rowfall_move(&r, button == KB_LEFT ? -1 : 1);
    } else if (button == KB_PLAY) {
        rowfall_turn(&r);
    } else if (r.state == RF_FALLS) {
        stepped(rowfall_drop(&r));
    }
    return 0;
}

static uint32_t number(int i)
{
    return i == 0 ? r.score : i == 1 ? rowfall_level(&r) : r.rows;
}

int app_main(const gilb_api_t *api)
{
    static const kit_game_t game = {
        "Rowfall", "ROWFALL.SCO", "Turn", "Drop", { "LEVEL", "ROWS" }, start, redraw, tick, key, number,
    };

    return kit_run(api, &game);
}
