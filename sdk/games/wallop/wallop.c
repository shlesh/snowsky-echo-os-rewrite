/*
 * wallop.c -- Wallop, a brick breaker (docs/GAMES.md). Its rules: wallop_rules.c.
 */
#include "wallop_rules.h"
#include "kit.h"

#define CLEAR_MS 700u                /* a rest before the next wall */

static wallop_t g;
static uint8_t s_drawn[WALLOP_ROWS][WALLOP_COLS];
static int s_ball_x, s_ball_y, s_bat;       /* as drawn; s_bat < 0: not yet, s_ball_x < 0: no ball drawn */
static uint32_t s_rest;

static void draw_bricks(void)
{
    static const uint8_t mix[WALLOP_ROWS][3] = {
        { KC_DANGER, KC_DANGER, 0 }, { KC_DANGER, KC_WARN, 5 }, { KC_WARN, KC_SUCCESS, 2 },
        { KC_SUCCESS, KC_SUCCESS, 0 }, { KC_SUCCESS, KC_ACCENT, 5 }, { KC_ACCENT, KC_ACCENT, 0 },
    };

    for (int r = 0; r < WALLOP_ROWS; r++)
        for (int c = 0; c < WALLOP_COLS; c++) {
            int v = g.brick[r][c], x = kit_f.x + g.left + c * g.brick_w, y = kit_f.y + g.top + r * g.brick_h;
            uint16_t col = kit_mix(kit_color[mix[r][0]], kit_color[mix[r][1]], mix[r][2]);

            if (v == s_drawn[r][c])
                continue;
            s_drawn[r][c] = (uint8_t)v;
            if (!v) {
                kit_fill(x, y, g.brick_w, g.brick_h, kit_color[KC_FIELD]);
                continue;
            }
            kit_tile_in(g.brick_w, 0, 0, g.brick_w, g.brick_h, col, kit_color[KC_FIELD]);
            if (v > 1)                       /* two hits: a dark band along it */
                for (int i = 4; i < g.brick_w - 4; i++)
                    for (int j = g.brick_h / 2 - 1; j <= g.brick_h / 2; j++)
                        kit_buf[j * g.brick_w + i] = kit_mix(col, kit_color[KC_BACK], 6);
            kit_put(x, y, g.brick_w, g.brick_h);
        }
}

static void clear_buf(int n)
{
    for (int i = 0; i < n; i++)
        kit_buf[i] = kit_color[KC_FIELD];
}

static void draw_bat(int again)
{
    int x = (int)(g.bat >> 8), x0 = x, x1 = x + g.bat_w;

    if (x == s_bat && !again)
        return;
    if (s_bat >= 0) {                        /* in one picture with the ground it left */
        x0 = s_bat < x ? s_bat : x;
        x1 = (s_bat > x ? s_bat : x) + g.bat_w;
    }
    clear_buf((x1 - x0) * g.bat_h);
    kit_tile_in(x1 - x0, x - x0, 0, g.bat_w, g.bat_h, kit_color[KC_ACCENT], kit_color[KC_FIELD]);
    kit_put(kit_f.x + x0, kit_f.y + g.bat_y, x1 - x0, g.bat_h);
    s_bat = x;
}

static void draw_ball(void)
{
    int x = (int)(g.x >> 8), y = (int)(g.y >> 8), d = g.ball, x0 = x, y0 = y, w = d, h = d;
    int ox = s_ball_x, oy = s_ball_y;

    if (x == ox && y == oy)
        return;
    if (ox >= 0) {                           /* where it was and where it is in one picture: no flicker */
        x0 = ox < x ? ox : x;
        y0 = oy < y ? oy : y;
        w = (ox > x ? ox : x) + d - x0;
        h = (oy > y ? oy : y) + d - y0;
        if (w > 3 * d || h > 3 * d || y0 + h > g.bat_y || wallop_brick_in(&g, x0, y0, w, h)) {
            kit_fill(kit_f.x + ox, kit_f.y + oy, d, d, kit_color[KC_FIELD]);    /* ...but not over a brick */
            x0 = x, y0 = y, w = h = d;
        }
    }
    clear_buf(w * h);
    kit_disc(w, x - x0, y - y0, d, kit_color[KC_TEXT]);
    kit_put(kit_f.x + x0, kit_f.y + y0, w, h);
    s_ball_x = x;
    s_ball_y = y;
    if (y + d > g.bat_y || oy + d > g.bat_y)
        draw_bat(1);                         /* (it passed the bat, or came back from below it) */
}

static void draw(void)
{
    draw_bricks();
    draw_bat(0);
    draw_ball();
}

static void start(uint32_t seed)
{
    kit_layout(0, 16);
    wallop_start(&g, kit_f.w, kit_f.h, seed);
    s_rest = 0;
}

static void redraw(void)
{
    kit_fill(kit_f.x, kit_f.y, kit_f.w, kit_f.h, kit_color[KC_FIELD]);
    for (int r = 0; r < WALLOP_ROWS; r++)
        for (int c = 0; c < WALLOP_COLS; c++)
            s_drawn[r][c] = 0;
    s_bat = s_ball_x = -1;
    draw();
}

static int tick(void)
{
    int b = kit_held(0), dir = b == KB_LEFT ? -1 : b == KB_RIGHT ? 1 : 0;

    if (g.state == WA_CLEARED) {
        if (s_rest < CLEAR_MS)
            s_rest += KIT_FRAME_MS;
        else {
            s_rest = 0;
            wallop_next(&g);
        }
    }
    for (uint32_t t = 0; t < KIT_FRAME_MS; t += WALLOP_STEP_MS)
        wallop_step(&g, dir);
    draw();
    return g.state == WA_OVER;
}

static int key(int button)
{
    if (button == KB_PLAY && g.state == WA_READY) {
        wallop_launch(&g);
        return 0;
    }
    return button == KB_PLAY || button == KB_MENU;
}

static uint32_t number(int i)
{
    return i == 0 ? g.score : i == 1 ? g.level : g.balls;
}

int app_main(const gilb_api_t *api)
{
    static const kit_game_t game = {
        "Wallop", "WALLOP.SCO", "Throw", "Pause", { "LEVEL", "BALLS" }, start, redraw, tick, key, number,
    };

    return kit_run(api, &game);
}
