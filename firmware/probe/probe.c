/*
 * probe.c -- the first program for a real SNOWSKY ECHO (make probe BOARD=echo; docs/ECHO.md, "The test program").
 *
 * It draws and it reads buttons and pins, nothing else: no storage, sound, USB or Bluetooth driver is
 * linked, and the clocks stay as the boot ROM left them. It answers what the stock firmware's code could not:
 * is the picture in its place with the right colours, which button gives which reading, and what the socket,
 * card and charger pins say.
 *
 * The way back does not depend on any of that working: before anything else the "start in USB rescue mode"
 * flag is set and the watchdog runs, so a program that hangs resets into the rescue mode by itself. RETURN
 * held, or no button for some minutes, goes there too (on battery: the player goes off).
 *
 * A short press only shows what was read, so that one photo of page 1 has all buttons on it.
 */
#include <stdint.h>

#include "drivers/board.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/font.h"
#include "drivers/panel_io.h"
#include "services/bootcrumb.h"
#include "services/input.h"
#include "services/log.h"
#include "services/watchdog.h"

#define REG32(a) (*(volatile uint32_t *)(a))
#define ADC      ((volatile uint32_t *)0x400D0000u)
/* Times are what delay_ms() is asked for. Nothing here knows the clock: at the crystal's 24 MHz it waits about
 * three times as long, at a PLL's 96 MHz about as long as asked. */
#define PASS_MS  12u
#define HOLD_MS  1500u
#define IDLE_MS  300000u
#define SCALE    2
#define CELL     (8 * SCALE)
#define COLS     (DISPLAY_W / CELL)

/* ---- what the shared drivers would call and this program leaves out ---- */
void bootcrumb(uint32_t step) { (void)step; }
uint32_t bootcrumb_step(void) { return 0; }
uint32_t bootcrumb_prev_step(void) { return 0; }
void bootcrumb_fault(uint32_t pc, uint32_t lr, uint32_t exc) { (void)pc; (void)lr; (void)exc; }
void log_printf(const char *fmt, ...) { (void)fmt; }

static void rescue(void) __attribute__((noreturn));
void bootguard_fault(const uint32_t *frame, uint32_t exc);
void bootguard_fault(const uint32_t *frame, uint32_t exc) { (void)frame; (void)exc; rescue(); }

static void pin_low(unsigned pin)
{
    REG32(0x50010040u + (pin >> 3) * 4u) = 0x30000u << ((pin & 7u) * 2u);
    REG32(0x50030000u) &= ~(1u << pin);
    REG32(0x50030004u) |= 1u << pin;
}

/* the Bluetooth module off, as bt_jieli.c does it (called by board_early_init) */
void bt_early_pins(void) { pin_low(7); pin_low(17); pin_low(16); }
void bt_board_off(void) { bt_early_pins(); }

/* ---- the way back ---- */
static void rescue_flag(void)                    /* the two marks board_reboot_rockusb() leaves for the ROM */
{
    static const char k_tag[16] __attribute__((aligned(4))) = "NanoCRebootFlag";

    for (unsigned i = 0; i < 4u; i++)
        REG32(0x0309FFF0u + 4u * i) = ((const uint32_t *)(const void *)k_tag)[i];
    REG32(0x5002004Cu) = 0xFFFF18AFu;
}

static void rescue(void)
{
    backlight_set(0);
    board_reboot_rockusb();
}

/* ---- drawing: text in 16 x 16 cells, straight to the panel ---- */
static void window(int x0, int y0, int x1, int y1)
{
    y0 += PANEL_ROW_OFFSET;
    y1 += PANEL_ROW_OFFSET;
    panel_io_send_cmd(0x2A);
    panel_io_send_data((uint8_t)(x0 >> 8)); panel_io_send_data((uint8_t)x0);
    panel_io_send_data((uint8_t)(x1 >> 8)); panel_io_send_data((uint8_t)x1);
    panel_io_send_cmd(0x2B);
    panel_io_send_data((uint8_t)(y0 >> 8)); panel_io_send_data((uint8_t)y0);
    panel_io_send_data((uint8_t)(y1 >> 8)); panel_io_send_data((uint8_t)y1);
    panel_io_send_cmd(0x2C);
}

static void fill(int x, int y, int w, int h, uint16_t c)
{
    window(x, y, x + w - 1, y + h - 1);
    for (int n = w * h; n > 0; n--)
        panel_io_send_pixel(c);
    watchdog_feed();
}

static uint16_t s_ink = 0xFFFF, s_paper = 0x0000;

static void text(int col, int y, const char *s)
{
    for (; *s && col < COLS; s++, col++) {
        const uint8_t *g = font_glyph((uint8_t)*s);

        window(col * CELL, y, col * CELL + CELL - 1, y + CELL - 1);
        for (int r = 0; r < CELL; r++)
            for (int b = 0; b < CELL; b++)
                panel_io_send_pixel(g[r / SCALE] & (0x80u >> (b / SCALE)) ? s_ink : s_paper);
    }
    watchdog_feed();
}

/* a number right-aligned in n cells */
static void number(int col, int y, uint32_t v, int n, unsigned base)
{
    char b[12];

    b[n] = 0;
    for (int i = n - 1; i >= 0; i--) {
        b[i] = i == n - 1 || v || base == 16u ? "0123456789ABCDEF"[v % base] : ' ';
        v /= base;
    }
    text(col, y, b);
}

/* ---- readings ---- */
static unsigned adc(unsigned ch)
{
    ADC[2] &= ~0x10u;
    ADC[2] = (ADC[2] & ~0x67u) | ch | 0x18u;
    delay_ms(1);
    for (int n = 0; n < 20 && (ADC[1] & 1u); n++)
        delay_ms(1);
    return ADC[0] & 0x3FFu;
}

static int pin(unsigned port, unsigned n)
{
    static const uint32_t k_port[3] = { 0x40160000u, 0x40170000u, 0x50030000u };

    return (int)(REG32(k_port[port] + 0x50u) >> n & 1u);
}

static const char *key_name(int k)
{
    switch (k) {
    case KEY_POWER:  return "POWER ";
    case KEY_DOWN:   return "VOL - ";
    case KEY_UP:     return "VOL + ";
    case KEY_SELECT: return "PLAY  ";
    case KEY_MENU:   return "MENU  ";
    case KEY_BACK:   return "RETURN";
    default:         return "-     ";
    }
}

/* ---- the pages: rows of 18 pixels ---- */
#define ROW(r) (3 + 18 * (r))
#define PRESSES 6u
static struct { uint8_t key; uint16_t raw; } s_press[PRESSES];   /* the last ones, the oldest first */
static unsigned s_presses;                       /* ever */

static void pressed(int key, unsigned raw)
{
    if (s_presses >= PRESSES)
        for (unsigned i = 1; i < PRESSES; i++)
            s_press[i - 1u] = s_press[i];
    s_press[s_presses < PRESSES ? s_presses : PRESSES - 1u].key = (uint8_t)key;
    s_press[s_presses < PRESSES ? s_presses : PRESSES - 1u].raw = (uint16_t)raw;
    s_presses++;
}

static const struct { uint8_t port, n; const char *what; } k_pin[] = {
    { 0, 11, "CARD   0.11" }, { 0, 13, "SOCKET 0.13" }, { 2, 8, "SOCKET 2.8 " }, { 2, 3, "CHARGE 2.3 " },
    { 2, 5, "POWER  2.5 " }, { 2, 9, "?      2.9 " }, { 0, 12, "?      0.12" }, { 1, 11, "?      1.11" },
};
#define PINS (sizeof k_pin / sizeof k_pin[0])
static uint8_t s_seen[PINS];                     /* bit 0: read as 0 once, bit 1: as 1 */
static uint32_t s_shown[5 + PINS];               /* what is on the screen: only a change is drawn */

static int changed(unsigned i, uint32_t v)
{
    if (s_shown[i] == v)
        return 0;
    s_shown[i] = v;
    return 1;
}

static void page_pins(int fresh, int key, unsigned raw)
{
    unsigned bat = adc(0) * 5000u >> 10, remote = adc(2);

    if (fresh) {
        for (unsigned i = 0; i < sizeof s_shown / sizeof s_shown[0]; i++)
            s_shown[i] = 0xFFFFFFFFu;
        s_ink = 0x07FF;
        text(0, ROW(0), "ECHO TEST 1/3");
        s_ink = 0xFFFF;
        text(0, ROW(1), "PRESS ALL 6, FROM THE LEFT:");
        text(20, ROW(0), "BAT");
        text(0, ROW(5), "NOW");
        text(17, ROW(5), "REMOTE");
        for (unsigned i = 0; i < PINS; i++)
            text(i & 1u ? 15 : 0, ROW(6 + (int)(i / 2u)), k_pin[i].what);
        s_ink = 0x07E0;
        text(0, ROW(10), "HOLD MENU: NEXT PAGE");
        text(0, ROW(11), "HOLD RETURN: BACK TO THE PC");
    }
    s_ink = 0xFFE0;
    if (changed(0, s_presses))
        for (unsigned i = 0; i < PRESSES && i < s_presses; i++) {
            int x = i & 1u ? 15 : 0, y = ROW(2 + (int)(i / 2u));

            number(x, y, i + 1u, 1, 10);
            text(x + 2, y, key_name(s_press[i].key));
            if (s_press[i].key == KEY_POWER)     /* (a pin of its own, no reading) */
                text(x + 9, y, "    ");
            else
                number(x + 9, y, s_press[i].raw, 4, 10);
        }
    if (changed(1, (uint32_t)key))
        text(4, ROW(5), key_name(key));
    if (changed(2, raw))
        number(11, ROW(5), raw, 4, 10);
    if (changed(3, remote))
        number(24, ROW(5), remote, 4, 10);
    if (changed(4, bat))
        number(24, ROW(0), bat, 5, 10);
    for (unsigned i = 0; i < PINS; i++) {
        int v = pin(k_pin[i].port, k_pin[i].n), x = i & 1u ? 27 : 12, y = ROW(6 + (int)(i / 2u));

        s_seen[i] |= (uint8_t)(1u << v);
        if (changed(5u + i, (uint32_t)v | (uint32_t)s_seen[i] << 1)) {
            text(x, y, v ? "1" : "0");
            text(x + 1, y, s_seen[i] == 3u ? "*" : " ");     /* it has changed since the start */
        }
    }
}

static void page_colours(int fresh)
{
    static const struct { uint16_t c; const char *n; } k[] = {
        { 0xF800, "RED" }, { 0x07E0, "GREEN" }, { 0x001F, "BLUE" }, { 0xFFFF, "WHITE" },
    };

    if (!fresh)
        return;
    fill(0, 0, DISPLAY_W, DISPLAY_H, 0x0000);
    fill(0, 0, DISPLAY_W, 1, 0xFFFF);                        /* a line on each edge of the picture */
    fill(0, DISPLAY_H - 1, DISPLAY_W, 1, 0xFFFF);
    fill(0, 0, 1, DISPLAY_H, 0xFFFF);
    fill(DISPLAY_W - 1, 0, 1, DISPLAY_H, 0xFFFF);
    s_ink = 0x07FF;
    text(1, 8, "ECHO TEST 2/3  SCREEN");
    for (int i = 0; i < 4; i++) {
        fill(16 + i * 112, 36, 104, 48, k[i].c);
        s_ink = 0xFFFF;
        text(1 + i * 7, 90, k[i].n);
    }
    for (int i = 0; i < 32; i++)
        fill(16 + i * 14, 120, 14, 32, (uint16_t)(i << 11 | i << 6 | i));
    text(1, 164, "WHITE LINE ON ALL 4 EDGES?");
    s_ink = 0x07E0;
    text(1, 190, "HOLD MENU: NEXT PAGE");
}

/* Every pin that has changed since the start, but the screen's: for a signal that is on another pin than expected. */
static uint32_t s_moved[3];

static void watch_pins(void)
{
    static const uint32_t k_mask[3] = { 0xFC007FFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    static uint32_t s_first[3], s_on;

    for (unsigned i = 0; i < 3u; i++) {
        uint32_t v = REG32((i == 0 ? 0x40160000u : i == 1u ? 0x40170000u : 0x50030000u) + 0x50u) & k_mask[i];

        if (!s_on)
            s_first[i] = v;
        s_moved[i] |= v ^ s_first[i];
    }
    s_on = 1;
}

static void page_chip(int fresh)
{
    static const uint32_t k_reg[] = {            /* the clocks as the boot ROM leaves them, and the pin setup */
        0x40180000u, 0x40180004u, 0x40180008u, 0x40180010u, 0x40180014u, 0x40180018u, 0x4018002Cu, 0x5002004Cu,
        0x50010000u, 0x50010008u, 0x50010040u, 0x500100C4u, 0x500100CCu, 0x40160004u, 0x50030000u, 0x50030004u,
    };

    if (!fresh)
        return;
    s_ink = 0x07FF;
    text(0, ROW(0), "ECHO TEST 3/3  CHIP");
    for (unsigned i = 0; i < sizeof k_reg / sizeof k_reg[0]; i++) {
        int x = i & 1u ? 16 : 0, y = ROW(1 + (int)(i / 2u));

        s_ink = 0x07E0;
        number(x, y, k_reg[i] >> 16 << 8 | (k_reg[i] & 0xFFu), 6, 16);
        s_ink = 0xFFFF;
        number(x + 6, y, REG32(k_reg[i]), 8, 16);
    }
    s_ink = 0xFFE0;
    text(0, ROW(9), "CHANGED");
    number(8, ROW(9), s_moved[0], 5, 16);
    number(14, ROW(9), s_moved[1], 5, 16);
    number(20, ROW(9), s_moved[2], 5, 16);
    s_ink = 0x07E0;
    text(0, ROW(10), "HOLD MENU: FIRST PAGE");
}

/* The card and socket pins, set as the stock firmware sets them: inputs, the pull bit 0 for the card and 1 for the
 * socket. With 1 for the card it read 0 on a real ECHO, card in or out (2026-12-31). */
static void sense_pins(void)
{
    REG32(0x50010004u) = 0x0CC00000u;            /* GPIO0.11 and 0.13 are GPIOs */
    REG32(0x40160004u) &= ~(1u << 11 | 1u << 13);
    REG32(0x50010014u) = 0x00280020u;
}

uint32_t Main(void)
{
    int page = 0, fresh = 1, key = KEY_NONE, was = -1;
    unsigned held = 0, idle = 0;

    rescue_flag();
    watchdog_start();
    board_early_init();
    adc_init();
    sense_pins();
    panel_io_init();
    watchdog_feed();
    panel_init_sequence();
    fill(0, 0, DISPLAY_W, DISPLAY_H, 0x0000);
    backlight_on();

    for (;;) {
        unsigned raw = adc(1);
        int now = keys_power() ? KEY_POWER : input_map_adc((int)raw);

        watchdog_feed();
        watch_pins();
        if (now == was && now != key) {          /* twice the same: a voltage on its way is no button */
            key = now;
            held = 0;
            if (key != KEY_NONE)
                pressed(key, raw);
        }
        was = now;
        if (fresh)
            fill(0, 0, DISPLAY_W, DISPLAY_H, 0x0000);
        if (page == 0)
            page_pins(fresh, key, raw);
        else if (page == 1)
            page_colours(fresh);
        else
            page_chip(fresh);
        fresh = 0;
        held++;
        idle = key != KEY_NONE ? 0u : idle + 1u;
        if (key == KEY_MENU && held == HOLD_MS / PASS_MS) {
            page = (page + 1) % 3;
            fresh = 1;
        }
        if ((key == KEY_BACK && held >= HOLD_MS / PASS_MS) || idle >= IDLE_MS / PASS_MS)
            rescue();
        delay_ms(PASS_MS);
    }
}
