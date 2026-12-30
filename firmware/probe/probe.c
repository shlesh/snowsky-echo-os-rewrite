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
 * held for three seconds, or ten minutes without a button, goes there too (on battery: the player goes off).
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
#define PASS_MS  40u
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
    case KEY_DOWN:   return "VOLUME -";
    case KEY_UP:     return "VOLUME +";
    case KEY_SELECT: return "PLAY    ";
    case KEY_MENU:   return "MENU    ";
    case KEY_BACK:   return "RETURN  ";
    default:        return "none    ";
    }
}

/* ---- the pages ---- */
static const struct { uint8_t port, n; const char *what; } k_pin[] = {
    { 0, 11, "CARD   0.11" }, { 0, 13, "SOCKET 0.13" }, { 2, 8, "SOCKET 2.8 " }, { 2, 3, "CHARGE 2.3 " },
    { 2, 5, "POWER  2.5 " }, { 2, 9, "?      2.9 " }, { 0, 12, "?      0.12" }, { 1, 11, "?      1.11" },
};
#define PINS (sizeof k_pin / sizeof k_pin[0])
static uint8_t s_seen[PINS];                     /* bit 0: read as 0 once, bit 1: as 1 */
static uint32_t s_shown[4 + PINS];               /* what is on the screen: only a change is drawn */

static int changed(unsigned i, uint32_t v)
{
    if (s_shown[i] == v)
        return 0;
    s_shown[i] = v;
    return 1;
}

static void page_pins(int fresh, int key, unsigned raw)
{
    unsigned power = (unsigned)keys_power(), bat = adc(0) * 5000u >> 10, remote = adc(2);

    if (fresh) {
        for (unsigned i = 0; i < sizeof s_shown / sizeof s_shown[0]; i++)
            s_shown[i] = 0xFFFFFFFFu;
        s_ink = 0x07FF;
        text(0, 4, "ECHO TEST 1/3  PINS + BUTTONS");
        s_ink = 0xFFFF;
        text(0, 28, "BUTTON");
        text(16, 28, "READING");
        text(0, 48, "BATTERY       MV   REMOTE");
        for (unsigned i = 0; i < PINS; i++)
            text(i & 1u ? 15 : 0, 76 + (int)(i / 2u) * 22, k_pin[i].what);
        s_ink = 0x07E0;
        text(0, 176, "MENU: NEXT PAGE");
        text(0, 198, "HOLD RETURN: BACK TO THE PC");
    }
    s_ink = 0xFFE0;
    if (changed(0, power ? 100u : (uint32_t)key))
        text(7, 28, power ? "POWER   " : key_name(key));
    if (changed(1, raw))
        number(24, 28, raw, 4, 10);
    if (changed(2, bat))
        number(8, 48, bat, 5, 10);
    if (changed(3, remote))
        number(26, 48, remote, 4, 10);
    for (unsigned i = 0; i < PINS; i++) {
        int v = pin(k_pin[i].port, k_pin[i].n), x = i & 1u ? 27 : 12, y = 76 + (int)(i / 2u) * 22;

        s_seen[i] |= (uint8_t)(1u << v);
        if (changed(4u + i, (uint32_t)v | (uint32_t)s_seen[i] << 1)) {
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
    text(1, 190, "MENU: NEXT PAGE");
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
    text(0, 4, "ECHO TEST 3/3  CHIP");
    s_ink = 0xFFFF;
    for (unsigned i = 0; i < sizeof k_reg / sizeof k_reg[0]; i++) {
        number(i & 1u ? 15 : 0, 26 + (int)(i / 2u) * 20, k_reg[i] >> 16 << 8 | (k_reg[i] & 0xFFu), 6, 16);
        number(i & 1u ? 22 : 7, 26 + (int)(i / 2u) * 20, REG32(k_reg[i]), 8, 16);
    }
    s_ink = 0x07E0;
    text(0, 198, "MENU: FIRST PAGE");
}

uint32_t Main(void)
{
    int page = 0, fresh = 1, last = KEY_NONE;
    unsigned held = 0, idle = 0;

    rescue_flag();
    watchdog_start();
    board_early_init();
    adc_init();
    panel_io_init();
    watchdog_feed();
    panel_init_sequence();
    fill(0, 0, DISPLAY_W, DISPLAY_H, 0x0000);
    backlight_on();

    for (;;) {
        unsigned raw = adc(1);
        int key = input_map_adc((int)raw);

        watchdog_feed();
        if (fresh)
            fill(0, 0, DISPLAY_W, DISPLAY_H, 0x0000);
        if (page == 0)
            page_pins(fresh, key, raw);
        else if (page == 1)
            page_colours(fresh);
        else
            page_chip(fresh);
        fresh = 0;
        if (key == KEY_MENU && last != KEY_MENU) {
            page = (page + 1) % 3;
            fresh = 1;
        }
        held = key == KEY_BACK ? held + 1u : 0u;
        idle = key != KEY_NONE || keys_power() ? 0u : idle + 1u;
        last = key;
        if (held * PASS_MS >= 3000u || idle * PASS_MS >= 600000u)
            rescue();
        delay_ms(PASS_MS);
    }
}
