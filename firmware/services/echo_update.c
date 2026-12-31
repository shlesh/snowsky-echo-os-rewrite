/*
 * echo_update.c -- a newer version of this firmware from a file copied onto the player (the ECHO only).
 *
 * ECHO_OS.IMG on the music storage or on the card, not in a folder, is installed at the next start, when a USB disk
 * session ends, and from Settings > System > Firmware update. The Echo Mini's updater (fw_update.c) writes both copies
 * of the firmware; here only copy 1 is ours, copy 2 is the official firmware and stays as it is: the driver refuses
 * to write it (drivers/emmc_rknanoc.c emmc_fw_write).
 *
 *   1. the whole file is read: its marks, its length, its checksum. Nothing has been written yet;
 *   2. it is copied behind copy 1 (STAGE), each block read back: from here on neither the file system nor a card that is
 *      pulled out matters;
 *   3. copy 1's first sector is cleared, the rest is copied from STAGE, the first sector comes last. Stopped anywhere
 *      in between, copy 1 has no valid start and the boot ROM takes copy 2.
 *
 * The file stays until the new version has started once: that one finds itself in it and deletes it.
 * Code in an overlay (services/ovl.h): while copy 1 is written nothing may be loaded from it, so everything used here is
 * resident, the letters too (drivers/text.h), and afterwards the player restarts.
 */
#include <stdint.h>
#include <string.h>

#include "echo_update.h"
#include "fs.h"
#include "log.h"
#include "scratch.h"
#include "drivers/board.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/emmc.h"
#include "drivers/panel_io.h"
#include "drivers/text.h"
#include "drivers/usb_msc.h"
#include "services/fw_update.h"
#include "services/input.h"

#define HALF   (ECHO_FW_SECTORS / 2u)
#define STAGE  (HALF / 2u)               /* the room behind copy 1, as long as copy 1 */
#define BLK    16u                       /* sectors at a time */
#define DATA   (g_scratch)               /* a block, */
#define BACK   (g_scratch + BLK * 128u)  /* the same one read back, */
#define HEAD   (g_scratch + BLK * 256u)  /* and the file's first sector */
#define MIN_MV 3600u                     /* on battery: about a fifth left */

#ifdef OS_VERSION
#define VERSION "ECHO OS " OS_VERSION
#else
#define VERSION __DATE__
#endif

#define BLACK  0x0000
#define WHITE  0xFFFF
#define GREY   0x8410
#define CYAN   0x07FF

enum { OK = 0, NO_FILE, BAD_FILE, DAMAGED, NO_READ, NO_WAY_BACK, BATTERY, NO_WRITE };
static const char *const k_why[] = {
    "", "Copy ECHO_OS.IMG onto the player, not into a folder", "ECHO_OS.IMG is not this player's firmware",
    "ECHO_OS.IMG is damaged: copy it again", "ECHO_OS.IMG cannot be read: copy it again",
    "The official firmware is not whole, so there is no way back", "Charge the player first", "The storage does not take it",
};

typedef struct {
    fs_file_t *f;
    uint32_t end;                        /* the sector of the header's copy: the last one that is installed */
    uint32_t crc;                        /* of the sectors before it */
    uint32_t done, all;                  /* sectors, for the bar */
} job_t;

static void text(const font_t *f, int base, const char *s, uint16_t c)
{
    int n = (int)strlen(s);

    display_text(f, 0, 0, DISPLAY_W - 1, DISPLAY_H - 1, (DISPLAY_W - text_width(f, s, n)) / 2, base, s, n, c);
}

static void page(const char *big, const char *small)
{
    display_clear(BLACK);
    text(&font_t17, 84, big, WHITE);
    text(&font_b13, 112, small, GREY);
    display_flush_rows(0, DISPLAY_H - 1);
}

/* more: sectors done since the last call */
static void bar(job_t *j, uint32_t more)
{
    const int x = 60, y = 138, w = DISPLAY_W - 120;
    int was = (int)(j->done * (uint32_t)w / j->all), is;

    j->done += more;
    is = (int)(j->done * (uint32_t)w / j->all);
    if (more && is == was)
        return;
    display_clear(BLACK);                /* (only its own rows are sent: the text above it stays) */
    display_fill_rect(x, y, x + w - 1, y + 5, 0x2104);
    if (is)
        display_fill_rect(x, y, x + is - 1, y + 5, CYAN);
    display_flush_rows(y, y + 5);
}

/* PLAY: 1; another button, or ms gone by: 0 */
static int answer(uint32_t ms)
{
    input_event_t ev;
    uint32_t t = time_ms();

    input_mock_clear();
    while (time_ms() - t < ms) {
        input_scan(keys_adc(), keys_power());
        while (input_poll(&ev) > 0)
            if (ev.adc_value != INPUT_ADC_REPEAT)
                return ev.type == KEY_SELECT;
        cpu_wait_tick();
    }
    return 0;
}

/* Copy 2 as the boot ROM wants it: the mark, and the header's copy where the header says. */
static int way_back(void)
{
    uint32_t end;

    if (emmc_fw_sectors() != ECHO_FW_SECTORS || emmc_read(EMMC_FW_BASE + HALF, 1, DATA) || memcmp((uint8_t *)DATA + 0x1F8, "RKnanoFW", 8))
        return 0;
    end = DATA[0x1F4 / 4] >> 9;
    return end && end < HALF && !emmc_read(EMMC_FW_BASE + HALF + end, 1, BACK) && !memcmp(DATA, BACK, 512);
}

/* The whole file. *same: copy 1 is this file already. */
static int check(job_t *j, int *same)
{
    const uint8_t *h = (const uint8_t *)HEAD;
    long size = fs_file_size(j->f), at, n;
    uint32_t crc = 0;

    *same = 1;
    if (fs_seek(j->f, 0) < 0 || fs_read(j->f, HEAD, 512) != 512)
        return NO_READ;
    j->end = HEAD[0x1F4 / 4] >> 9;
    if (memcmp(h + 0x10, "SNOWSKY ECHO OS", 16) || memcmp(h + 0x1F8, "RKnanoFW", 8) || (HEAD[0x1F4 / 4] & (BLK * 512u - 1u)) ||
        !j->end || j->end >= STAGE || size != (long)(((j->end * 512u + 0x104000u) & ~0xFFFFFu) + 4u))
        return BAD_FILE;
    j->all = 3u * j->end;
    if (fs_seek(j->f, 0) < 0)
        return NO_READ;
    for (at = 0; at < size - 4; at += n) {
        uint32_t s = (uint32_t)at >> 9;

        n = BLK * 512u;
        if (fs_read(j->f, DATA, (unsigned long)n) != n)
            return NO_READ;
        if (s == j->end) {
            j->crc = crc;
            if (memcmp(DATA, HEAD, 512))
                return DAMAGED;
        }
        if (s < j->end) {
            if (*same && (emmc_read(EMMC_FW_BASE + s, BLK, BACK) || memcmp(DATA, BACK, (unsigned long)n)))
                *same = 0;
            bar(j, BLK);
        }
        crc = fwu_crc(crc, (const uint8_t *)DATA, (uint32_t)n);
    }
    if (fs_read(j->f, DATA, 4) != 4)
        return NO_READ;
    return DATA[0] == crc ? OK : DAMAGED;
}

/* n sectors written and read back, three times at most. */
static int put(uint32_t at, uint32_t n, const uint32_t *b)
{
    for (int i = 0; i < 3; i++)
        if (!emmc_fw_write(at, n, b) && !emmc_read(EMMC_FW_BASE + at, n, BACK) && !memcmp(b, BACK, n * 512u))
            return 1;
    return 0;
}

/* The firmware, all but its first sector, to sector `to` of the area: from the file, or from STAGE. */
static int copy(job_t *j, uint32_t to)
{
    uint32_t crc = 0;

    if (to && fs_seek(j->f, 0) < 0)
        return NO_READ;
    for (uint32_t at = 0; at < j->end; at += BLK) {
        uint32_t skip = at ? 0u : 1u;

        if (to ? fs_read(j->f, DATA, BLK * 512u) != (long)(BLK * 512u) : emmc_read(EMMC_FW_BASE + STAGE + at, BLK, DATA) != 0)
            return NO_READ;
        if (!at)
            memcpy(DATA, HEAD, 512);     /* (STAGE never gets the first sector: nobody takes it for a firmware) */
        crc = fwu_crc(crc, (const uint8_t *)DATA, BLK * 512u);
        if (!put(to + at + skip, BLK - skip, DATA + skip * 128u))
            return NO_WRITE;
        bar(j, BLK);
    }
    return crc != j->crc ? NO_READ : put(to + j->end, 1, HEAD) ? OK : NO_WRITE;
}

/* Does not come back: on the cable the player restarts, on battery it switches off (without the cable nothing would hold
 * its power through a restart). */
static void restart(void)
{
    int cable = usb_cable();

    page("The new version is installed", cable ? "The player restarts" : "Now switch it on again");
    answer(2500);
    if (cable)
        board_restart();
    board_power_off();
}

void echo_update(int asked)
{
    const char *path = "/Internal/ECHO_OS.IMG";
    job_t j;
    int r = NO_FILE, same = 0;

    memset(&j, 0, sizeof j);
    j.all = 1;                           /* (the bar, until the file says how much there is to do) */
    if (!(j.f = fs_open_read(path)))
        j.f = fs_open_read(path = "/SD/ECHO_OS.IMG");
    if (j.f) {
        page("Looking at the new version", "This takes a few seconds");
        r = check(&j, &same);
        if (!r && !same)
            r = !way_back() ? NO_WAY_BACK : !usb_cable() && (unsigned)adc_value(0) * 5000u >> 10 < MIN_MV ? BATTERY : OK;
        log_printf("update: %s: %s", path, r ? k_why[r] : same ? "it is this version" : "to install");
        log_flush("update");
        if (!r && !same) {
            page("Installing the new version", "Do not switch the player off");
            bar(&j, 0);
            r = copy(&j, STAGE);
            log_printf("update: copied %d", r);
        }
        fs_close(j.f);
        if (!r && same) {
            r = fs_remove(path);
            log_printf("update: the file is removed: %d", r);
            page("The new version is installed", VERSION);
            answer(1500);
            return;
        }
    }
    if (r == NO_FILE && !asked)
        return;
    if (r) {
        if (!j.f)
            log_printf("update: none");
        page(j.f ? "The new version is not installed" : "No new version found", k_why[r]);
        answer(8000);
        return;
    }
    /* From here on copy 1 is not whole: only on to the end, or off (then copy 2 starts). */
    emmc_sync();
    for (;;) {
        for (int i = 0; i < 3; i++) {
            j.done = 2u * j.end;
            memset(DATA, 0xFF, 512);
            if (put(0, 1, DATA) && !copy(&j, 0) && put(0, 1, HEAD))
                restart();
        }
        page("The storage does not take it", "PLAY: try again");
        while (!answer(60000))
            ;
        page("Installing the new version", "Do not switch the player off");
        bar(&j, 0);
    }
}
