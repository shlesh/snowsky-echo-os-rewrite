/*
 * sim_prog.c -- the small games (sdk/games, docs/GAMES.md) in the simulator: --app adder.
 *
 * A .APP file holds code for the player's chip, which a PC cannot run, so the games are compiled into the
 * simulator from the same source. They start from Home > Games as on the player, or with --app once the firmware
 * is up (sim_hw.c's cpu_wait_tick, the main loop's wait), and get the same API: services/prg_api.c draws, reads the buttons and the files as on the
 * player. What needs the chip (more memory, sound, the USB serial port, the fast clock) says no.
 */
#include <string.h>

#include "sim.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/panel_io.h"
#include "services/input.h"
#include "services/log.h"
#include "services/power.h"
#include "services/prg_api.h"
#include "services/prg_list.h"
#include "services/fs.h"
#include "ui/nav.h"
#include "ui/ui.h"

int app_adder(const gilb_api_t *api);      /* each game's app_main, renamed by the Makefile */
int app_rowfall(const gilb_api_t *api);
int app_wallop(const gilb_api_t *api);

#define APPS 3
static const struct { const char *name; int (*entry)(const gilb_api_t *); } k_app[APPS] = {
    { "adder", app_adder }, { "rowfall", app_rowfall }, { "wallop", app_wallop },
};
static const char k_title[APPS][PRG_NAME] = { "Adder (snake)", "Rowfall (blocks)", "Wallop (bricks)" };
static int s_app = -1;                 /* the one --app asked for, until it has run */

static uint32_t p_ms(void) { return time_ms(); }
static void p_sleep(uint32_t ms)
{
    uint32_t t0 = time_ms();

    do {
        prg_poll();
        cpu_wait_tick();
    } while (time_ms() - t0 < ms);
}
static int p_more_mem(gilb_mem_t *out, int max) { return 0; }
static int p_serial_open(void) { return -1; }
static int p_no(void) { return 0; }
static long p_serial_read(void *buf, unsigned long n) { return -1; }
static long p_serial_write(const void *buf, unsigned long n) { return -1; }
static int p_sound_open(uint32_t rate, int32_t *ring, uint32_t frames, uint32_t blocks) { return -2; }
static uint32_t p_sound_pos(void) { return 0; }
static void p_nothing(void) { }
static int p_fast(int on) { return -5; }

static const gilb_api_t k_api = {
    .version = GILB_API_VERSION, .api_size = sizeof(gilb_api_t), .screen_w = DISPLAY_W, .screen_h = DISPLAY_H,
    PRG_API_COMMON, .sync = panel_io_sync, .poll = prg_poll, .ms = p_ms, .sleep_ms = p_sleep,
    .more_mem = p_more_mem, .more_mem_a = p_more_mem, .serial_open = p_serial_open, .serial_ready = p_no,
    .serial_read = p_serial_read, .serial_write = p_serial_write, .sound_open = p_sound_open,
    .sound_pos = p_sound_pos, .sound_close = p_nothing, .fast = p_fast,
};

int sim_app(const char *name)
{
    for (unsigned i = 0; i < sizeof k_app / sizeof k_app[0]; i++)
        if (!strcmp(name, k_app[i].name))
            s_app = (int)i;
    if (s_app < 0)
        sim_log("no such program: %s (there are adder, rowfall and wallop)", name);
    return s_app < 0 ? -1 : 0;
}

static void run(int i)
{
    fs_mkdir("/Internal/GILB");        /* (on the player the games' own folder is there: they are in it) */
    fs_mkdir(GILB_APP_DIR);
    input_mock_clear();
    prg_drain();
    prg_poll_start();
    log_printf("programs: %s start (simulator)", k_app[i].name);
    log_printf("programs: %s ended (%d)", k_app[i].name, k_app[i].entry(&k_api));
    input_mock_clear();
    prg_drain();
}

void sim_app_run(void)
{
    int i = s_app;

    if (i < 0 || !nav_top())           /* (still starting) */
        return;
    s_app = -1;
    run(i);
    ui_invalidate_all();
}

void programs_run(void)                /* Home > Games (services/programs.c on the player) */
{
    int sel = 0;

    power_screen(1);
    while (prg_pick(k_title, APPS, &sel))
        run(sel);
    prg_drain();
}
