/*
 * screens.c -- the screen tree of DESIGN.md 1.2 on the templates of 2.2 (nav.c, frame.c):
 * Home, Folders and the folder browser, Now Playing (and the USB DAC session on its template),
 * Options, Queue, Track info, Settings with its groups, the choice list, the slider, the
 * questions (cable, power menu, restore defaults) and the viewers (About, Diagnostics, Battery,
 * the USB disk session). Bluetooth's screen is startup/ap_bt.c.
 *
 * The Library's own screens are in the library overlay (ui/lib_ui.c); its Home row, Now Playing's
 * favourite / playlist rows and the Library data setting are here; the EQ's Custom bands are in
 * ui/eq_page.c.
 * Not built yet, so not in the tree (no dead rows): volume limit, sleep timer,
 * Visualizer, Key guide.
 */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "nav.h"
#include "ui.h"
#include "audio/audio.h"
#include "drivers/board.h"
#include "services/wallclock.h"
#include "drivers/bt_jieli.h"
#include "drivers/clock.h"
#include "drivers/panel_io.h"
#include "drivers/usb_uac.h"
#include "services/config.h"
#include "services/dirlist.h"
#include "services/fs.h"
#include "services/log.h"
#include "services/power.h"
#include "services/queue.h"
#include "services/lib.h"
#include "ui/np_extra.h"
#include "ui/layout.h"
#include "player.h"
#include "services/ovl.h"              /* OVL_TEXT: functions in overlays */

/* ap_ui.c */
void ap_later(void (*fn)(void));
int ap_cable(void);
void ap_usb_disk(void), ap_usb_dac(void), ap_dac_test(void), ap_usb_console(void), ap_usb_probe(void);
void ap_self_test(void);              /* startup/ap_ovl.c: services/selftest.c */
void ap_programs(void);               /* startup/ap_ovl.c: services/programs.c (Home > Games) */
void ap_usb_detect(void), ap_bt_listen(void), ap_te_probe(void), ap_hifi_probe(void), ap_update(void), ap_power_off(void), ap_screen(int on);
void ap_sd_test(void);
void ap_cable_choice(int c);
const char *ap_keys_text(void);
int ap_diag_count(void);
void ap_diag_row(int i, row_t *r);
const char *player_source(void);
int player_from_lib(void);
extern const page_t pg_bt;
const char *bt_state_text(bt_state_t st);   /* ap_bt.c */
void ap_bt_act(int a, int i);              /* ap_ovl.c */

#define MINUS "\xE2\x88\x92"
#define DOT " \xC2\xB7 "

/* ---- key tables (DESIGN.md 3.2) ---------------------------------------------------------------- */

#define LIST_MOVE { KEY_LIST_UP, IG_DOWN, A_UP }, { KEY_LIST_UP, IG_REPEAT, A_UP }, \
                  { KEY_LIST_DN, IG_DOWN, A_DOWN }, { KEY_LIST_DN, IG_REPEAT, A_DOWN }
const keydef_t k_list[] = {
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_OPEN_HOLD, ASK },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
static const keydef_t k_menu[] = {       /* lists that are not music (Settings and its pages): PLAY held =
                                          * Now Playing (user request 2026-10-18; DEFAULT when nothing plays) */
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_GO_NP, ASK },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
static const keydef_t k_home[] = {
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_GO_NP, ASK },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { 0 }
};
const keydef_t k_opts[] = {
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_CLOSE, LINE },
    { KEY_BACK, IG_TAP, A_CLOSE }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
static const keydef_t k_choice[] = {
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN },
    { KEY_MENU, IG_TAP, A_NP },
    { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
const keydef_t k_question[] = {
    LIST_MOVE,
    { KEY_SELECT, IG_TAP, A_OPEN },
    { KEY_BACK, IG_TAP, A_SAFE },
    { 0 }
};
static const keydef_t k_np[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP },
    { KEY_VOL_DN, IG_DOWN, A_VOL_DN }, { KEY_VOL_DN, IG_REPEAT, A_VOL_DN },
    { KEY_UP, IG_HOLD, A_SEEK }, { KEY_DOWN, IG_HOLD, A_SEEK },     /* 2x+hold: seek */
    { KEY_UP, IG_RELEASE, A_SEEK_GO }, { KEY_DOWN, IG_RELEASE, A_SEEK_GO },
    { KEY_SELECT, IG_TAP, A_PLAY }, { KEY_SELECT, IG_HOLD, A_PLAY_HOLD, ASK },
    { KEY_SELECT, IG_END, A_PLAY_END },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { KEY_BACK, IG_TAP, A_VIEW }, { KEY_BACK, IG_HOLD, A_HOME, LINE },   /* (back: MENU) */
    { 0 }
};
static const keydef_t k_dac[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP },
    { KEY_VOL_DN, IG_DOWN, A_VOL_DN }, { KEY_VOL_DN, IG_REPEAT, A_VOL_DN },
    { KEY_SELECT, IG_TAP, A_PLAY }, { KEY_SELECT, IG_HOLD, A_PLAY_HOLD, LINE },
    { KEY_SELECT, IG_END, A_PLAY_END },
    { KEY_MENU, IG_TAP, A_NOP },
    { KEY_BACK, IG_TAP, A_END }, { KEY_BACK, IG_HOLD, A_END },
    { 0 }
};
static const keydef_t k_slider[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP },
    { KEY_VOL_DN, IG_DOWN, A_VOL_DN }, { KEY_VOL_DN, IG_REPEAT, A_VOL_DN },
    { KEY_SELECT, IG_TAP, A_DONE }, { KEY_SELECT, IG_HOLD, A_DEFAULT, LINE },
    { KEY_MENU, IG_TAP, A_NP },
    { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
static const keydef_t k_view[] = {          /* paged: VOL turns pages */
    { KEY_LIST_UP, IG_DOWN, A_UP }, { KEY_LIST_DN, IG_DOWN, A_DOWN },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
static const keydef_t k_session[] = {        /* the USB disk session: storage is the computer's */
    { KEY_BACK, IG_HOLD, A_NOP, LINE },
    { 0 }
};

/* ---- small helpers ------------------------------------------------------------------------------ */

static void fmt_time(char *o, int cap, uint32_t s)
{
    if (s >= 3600u)
        snprintf(o, (unsigned)cap, "%u:%02u:%02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u), (unsigned)(s % 60u));
    else
        snprintf(o, (unsigned)cap, "%u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u));
}

static void fmt_db(char *o, int cap, int db)
{
    snprintf(o, (unsigned)cap, db < 0 ? MINUS "%d" : "%d", db < 0 ? -db : db);
}

/* len bytes of src into dst (cap), NUL-terminated. (The libc's printf has no "%.*s".) */
static void cpy(char *dst, int cap, const char *src, int len)
{
    if (len > cap - 1)
        len = cap - 1;
    memcpy(dst, src, (size_t)len);
    dst[len] = 0;
}

/* A file name as a row: the extension dropped (audio), a leading track number apart ("13. Name"). */
static int split_name(const char *name, int audio, char *out, int cap)
{
    const char *p = name, *dot = audio ? strrchr(name, '.') : NULL;
    int num = 0, nd = 0, len;

    while (*p >= '0' && *p <= '9' && nd < 3)
        num = num * 10 + (*p++ - '0'), nd++;
    if (audio && nd && (*p == '.' || *p == ' ' || *p == '-' || *p == '_') && p[1] && p != dot) {
        while (*p == '.' || *p == ' ' || *p == '-' || *p == '_')
            p++;
    } else {
        p = name;
        num = 0;
    }
    len = dot && dot > p ? (int)(dot - p) : (int)strlen(p);
    cpy(out, cap, p, len);
    return num;
}

static int playing_clus(uint32_t *clus)
{
    audio_status_t st;

    audio_status(&st);
    *clus = st.track.ref.clus;
    return st.seq != 0;
}

int np_loaded(void)
{
    uint32_t c;

    return playing_clus(&c);
}

static const char *const k_modes[] = { "Normal", "Shuffle", "Repeat one", "Repeat all" };

static int mode_icon(void)
{
    switch (queue_mode()) {
    case Q_SHUFFLE:    return ICON_SHUFFLE;
    case Q_REPEAT_ONE: return ICON_REPEAT1;
    case Q_REPEAT_ALL: return ICON_REPEAT;
    default:           return NO_ICON;
    }
}

/* ---- the header (nav_tick, every pass) --------------------------------------------------------- */

extern const page_t pg_dac;

void nav_header(hdr_t *h)
{
    const page_t *p = nav_top();
    const power_battery_t *b = power_battery();
    audio_status_t st;
    int ps = player_get_state();

    audio_status(&st);
    h->icon = p ? p->icon : NO_ICON;
    h->mode_icon = NO_ICON;
    if (p == &pg_np) {
        h->np = 1;
        snprintf(h->title, sizeof h->title, "%u / %u", st.seq ? (unsigned)st.track.index + 1u : 0u,
                 (unsigned)queue_count());
        h->mode_icon = (uint8_t)mode_icon();
        h->play = ps == PLAYER_PLAYING ? 1 : ps == PLAYER_PAUSED ? 2 : 0;   /* (Look: Retro shows it: ui/frame.c) */
    } else if (p) {
        if (p->title_fn)
            p->title_fn(h->title, sizeof h->title);
        else
            str_put(h->title, sizeof h->title, p->title ? p->title : "");
        if (st.seq && (ps == PLAYER_PLAYING || ps == PLAYER_PAUSED) && p != g_dac_page) {
            h->play = ps == PLAYER_PLAYING ? 1 : 2;
            fmt_time(h->elapsed, sizeof h->elapsed, (uint32_t)(player_get_position_ms() / 1000));
        }
    }
    if (bt_routed()) {
        memcpy(h->vol, "BT ", 3);
        fmt_db(h->vol + 3, sizeof h->vol - 3, player_get_volume());
    } else {
        fmt_db(h->vol, sizeof h->vol, player_get_volume());
    }
    h->out = bt_state() == BT_CONNECTED ? ICON_BT : audio_output_usb() ? ICON_USBC : ICON_SPEAKER;
    h->lock = (uint8_t)g_locked;
    h->batt = (uint8_t)(b->pct10 / 10u > 100u ? 100u : b->pct10 / 10u);
    h->charging = b->vbus && !b->full;
    wallclock_text(h->clock, sizeof h->clock);
}

#ifndef GILB_PROGRAMS
#define GILB_PROGRAMS 0                 /* make PROGRAMS=1: Home > Games (docs/PROGRAMS.md, docs/GAMES.md) */
#endif

/* ---- Home --------------------------------------------------------------------------------------- */

enum { H_NP, H_FOLDERS, H_LIB, H_QUEUE, H_BT, H_USB, H_GAMES, H_SETTINGS, H_N };
extern const page_t pg_vols, pg_queue, pg_set;
enum { G_ROOT, G_PLAYBACK, G_DISPLAY, G_POWER, G_USB, G_SYSTEM, G_DEV, G_KEYS, G_KNP, G_KMENU, G_HOME };

static int home_ids(uint8_t *ids)
{
    int n = 0, loaded = np_loaded();

    for (int i = 0; i < H_N; i++)
        if (((i != H_NP && i != H_QUEUE) || loaded) && (i != H_GAMES || GILB_PROGRAMS)
#if PANEL_ECHO
            && !(i >= H_LIB && i <= H_GAMES && g_cfg.show[SH_HOME + i - H_LIB])
#endif
            )
            ids[n++] = (uint8_t)i;
    return n;
}

static int home_count(void)
{
    uint8_t ids[H_N];

    return home_ids(ids);
}

static void np_title(char *o, int cap);

static void home_row(int i, row_t *r)
{
    static const uint8_t icons[H_N] = { ICON_PLAY, ICON_FOLDER, ICON_LIBRARY, ICON_QUEUE, ICON_BT, ICON_USB, ICON_GAMEPAD, ICON_GEAR };
    static const char *const names[H_N] = { "Now Playing", "Folders", "Library", "Queue", "Bluetooth", "USB", "Games", "Settings" };
    uint8_t ids[H_N];
    int id;

    home_ids(ids);
    id = ids[i];
    r->id = (uint16_t)id;
    r->icon = icons[id];
    r->flags = R_CHEV;
    str_put(r->text, sizeof r->text, names[id]);
    switch (id) {
    case H_NP:
        np_title(r->value, sizeof r->value);
        break;
    case H_LIB:
        ap_lib_home_value(r->value, sizeof r->value);
        break;
    case H_QUEUE: {
        audio_status_t st;

        audio_status(&st);
        snprintf(r->value, sizeof r->value, "%u / %u", (unsigned)st.track.index + 1u, (unsigned)queue_count());
        break;
    }
    case H_BT:
        if (bt_state() == BT_CONNECTED)
            str_put(r->value, sizeof r->value, bt_peer()->name[0] ? bt_peer()->name : "Connected");
        else
            str_put(r->value, sizeof r->value, bt_state_text(bt_state()));
        break;
    case H_USB:
        str_put(r->value, sizeof r->value, audio_output_usb() ? "USB-C earphones" : ap_cable() ? "cable in" :
                 "no cable");
        break;
    }
}

static void home_act(int a, int i)
{
    uint8_t ids[H_N];

    if (a != A_OPEN || i >= home_ids(ids))
        return;
    switch (ids[i]) {
    case H_NP:       nav_push(&pg_np, 0); break;
    case H_FOLDERS:  nav_push(&pg_vols, 0); break;
    case H_LIB:      ap_lib_open(); break;
    case H_QUEUE:    nav_push(&pg_queue, 0); break;
    case H_BT:       nav_push(&pg_bt, 0); break;
    case H_USB:      nav_push(&pg_set, G_USB); break;
#if GILB_PROGRAMS
    case H_GAMES:    ap_later(ap_programs); break;
#endif
    case H_SETTINGS: nav_push(&pg_set, G_ROOT); break;
    }
}

static void home_enter(int first)
{
    if (first)
        nav_set_cursor(np_loaded() ? 0 : 0);   /* Now Playing when loaded, else Folders: both row 0 */
}

static int home_hold(int i) { return np_loaded(); }

const page_t pg_home = {
    .name = "home", .kind = PK_LIST, .icon = ICON_HOME, .live = 1, .keys = k_home, .title = "GILB",
    .count = home_count, .row = home_row, .act = home_act, .enter = home_enter, .hold = home_hold,
};

/* ---- Folders: the volumes, then the folder browser ---------------------------------------------- */

static char s_path[256];                  /* the deepest browser level on the stack */
static char s_vols[2][16];
static int s_nvols;
extern const page_t pg_br, pg_br_opts;

static void vols_scan(void)
{
    fs_dirent_t e;
    uint32_t got, total;

    s_nvols = 0;
    for (uint32_t i = 0; i < 2; i++)
        if (fs_list_dir("/", i, &e, 1, &got, &total) == 0 && got)
            str_put(s_vols[s_nvols++], sizeof s_vols[0], e.name);
}

static int vols_count(void)
{
    vols_scan();
    return s_nvols < 2 ? s_nvols + 1 : s_nvols;     /* no card: its row greyed */
}

static void vols_row(int i, row_t *r)
{
    int sd = i >= s_nvols || strcmp(s_vols[i], "Internal");

    r->id = (uint16_t)sd;
    r->icon = sd ? ICON_SD : ICON_CHIP;
    r->flags = R_CHEV;
    str_put(r->text, sizeof r->text, sd ? "SD card" : "Internal");
    if (i >= s_nvols) {
        r->flags = R_OFF;
        snprintf(r->value, sizeof r->value, "no card");
    }
}

static int br_find(const char *name)
{
    for (int i = 0; i < dirlist_count(); i++)
        if (!strcmp(dirlist_name(i), name))
            return i;
    return -1;
}

/* Open the browser at path (a folder on a volume) and cursor: each level pushed with its cursor
 * on the next one down. */
static void browse_to(const char *path, int cursor)
{
    const char *p = path + 1, *q;
    int vi;

    q = strchr(p, '/');
    for (vi = 0; vi < s_nvols; vi++)
        if ((int)strlen(s_vols[vi]) == (q ? (int)(q - p) : (int)strlen(p)) && !strncmp(s_vols[vi], p, strlen(s_vols[vi])))
            break;
    if (vi == s_nvols)
        return;
    nav_set_cursor(vi);
    snprintf(s_path, sizeof s_path, "/%s", s_vols[vi]);
    nav_push(&pg_br, 1);
    while (q) {
        char name[FS_NAME_MAX];
        int k;

        p = q + 1;
        q = strchr(p, '/');
        cpy(name, sizeof name, p, q ? (int)(q - p) : (int)strlen(p));
        if ((k = br_find(name)) < 0 || !dirlist_is_dir(k))
            return;
        nav_set_cursor(k);
        {
            size_t l = strlen(s_path);

            if (l + strlen(name) + 2 > sizeof s_path)
                return;
            snprintf(s_path + l, sizeof s_path - l, "/%s", name);
        }
        nav_push(&pg_br, nav_arg() + 1);
    }
    if (nav_cursor() == 0 && cursor > 0)
        nav_set_cursor(cursor);
}

static void vols_enter(int first)
{
    vols_scan();
    if (first && g_cfg.browse[0] == '/' && g_cfg.browse[1])
        browse_to(g_cfg.browse, g_cfg.cursor);   /* Folders reopens where you were */
}

/* PLAY on a track or a folder: Now Playing at once, named from the row (DESIGN 4.1: within 100 ms);
 * the queue and the decoder start after that frame (nav_after()), as tags and format fill in. */
static struct { uint8_t kind, later; uint32_t old_seq; char path[300]; int (*fn)(void); } s_pend;
enum { PEND_FILE = 1, PEND_TREE, PEND_FN };

static void np_pending(const char *name);

static void play_later(int kind, const char *path, const char *name)
{
    audio_status_t st;

    audio_status(&st);
    str_put(s_pend.path, sizeof s_pend.path, path);
    s_pend.kind = (uint8_t)kind;
    s_pend.later = 0;
    s_pend.old_seq = st.seq;
    if (nav_find(&pg_np) < 0)
        nav_push(&pg_np, 0);
    else
        nav_pop_to(nav_find(&pg_np) + 1);
    np_pending(name);
}

/* The library's way to play (ui/lib_ui.c): Now Playing named at once, the queue made by fn after
 * the frame, as a folder's is (PLAYER_OK or not). */
OVL_TEXT(lib) void np_play_fn(const char *name, int (*fn)(void))
{
    play_later(PEND_FN, "", name);
    s_pend.fn = fn;
}

static long s_seek_go = -1;                /* a seek to start after the frame (np_act A_SEEK_GO), ms */

void nav_after(void)
{
    int k = s_pend.kind, rc;

    if (s_seek_go >= 0) {                     /* (after the band's frame: key->px stays the band's) */
        if (player_seek(s_seek_go) != PLAYER_OK)
            nav_toast(ICON_WARN, TOAST_WARN, "Seek failed");
        s_seek_go = -1;
    }

    if (!k)
        return;
    if (!s_pend.later) {                      /* the pass that put Now Playing on the panel ends there; the
                                               * track starts in the next: frame and start in one pass were
                                               * 13 + 90 ms on the device ("worst pass 103 ms on player: draw
                                               * 13, start 90", round 1), 8 + 47 in QEMU on the DMA path */
        s_pend.later = 1;
        return;
    }
    s_pend.kind = 0;
    rc = k == PEND_FILE ? player_open(s_pend.path) : k == PEND_TREE ? player_open_tree(s_pend.path) : s_pend.fn();
    if (rc == PLAYER_OK) {
        if (audio_paused())                   /* else player_play() resumes the old track, not the pick */
            player_stop();                    /* (not player_get_state(): its audio_status() marks the
                                               * old track heard, moving the queue back onto it) */
        rc = player_play();
    }
    if (rc != PLAYER_OK) {
        const char *n = strrchr(s_pend.path, '/');

        log_printf("browser: play '%s' failed (%d)", n ? n + 1 : s_pend.path, rc);
        log_flush("error");
        s_pend.old_seq = 0xFFFFFFFFu;
        if (nav_top() == &pg_np)
            nav_pop();
        nav_toast(ICON_WARN, TOAST_DANGER, rc == PLAYER_ERR_EMPTY ? "Nothing to play here" : "Cannot play (%d)", rc);
    }
}

static void vols_act(int a, int i)
{
    char path[24];

    if (i >= s_nvols) {
        nav_toast(ICON_SD, TOAST_WARN, "No SD card");
        return;
    }
    snprintf(path, sizeof path, "/%s", s_vols[i]);
    if (a == A_OPEN) {
        str_put(s_path, sizeof s_path, path);
        nav_push(&pg_br, 1);
    } else if (a == A_OPEN_HOLD) {
        play_later(PEND_TREE, path, s_vols[i]);
    }
}

const page_t pg_vols = {
    .name = "folders", .kind = PK_LIST, .icon = ICON_FOLDER, .live = 1, .keys = k_list, .title = "Folders",
    .count = vols_count, .row = vols_row, .act = vols_act, .enter = vols_enter,
};

static int s_br_n, s_br_more;
static uint8_t s_br_gen;               /* g_dl_gen of our listing */
static uint16_t s_br_skip[8];             /* each folder level's listing page (dirlist.h): a folder with
                                           * more than DL_MAX entries shows them a page at a time, the
                                           * last row going to the next page (until 2026-12-09 only the
                                           * first page could be seen) */
static uint16_t *s_br_at = s_br_skip;      /* this level's (br_load) */
#define BR_SKIP (*s_br_at)

static void br_load(void)
{
    int more, n;

    s_br_at = &s_br_skip[nav_arg() & 7];
    n = dirlist_load(s_path, NULL, BR_SKIP, &more);

    if (n < 0)
        log_printf("browser: list '%s' failed (%d)", s_path, n);
    s_br_n = n < 0 ? 0 : n;
    s_br_more = n > 0 && more;
    s_br_gen = g_dl_gen;
}

/* The page's entries, then "More files" (or, on the last page, the first again) */
static int br_count(void) { return s_br_n + (s_br_more || BR_SKIP); }

static void br_row(int i, row_t *r)
{
    uint32_t clus;
    int dir = dirlist_is_dir(i);

    if (i >= s_br_n) {
        r->id = (uint16_t)i;
        r->icon = ICON_FOLDER;
        r->flags = R_CHEV;
        snprintf(r->text, sizeof r->text, s_br_more ? "More files (from %d)" : "Back to the first files",
                 BR_SKIP + s_br_n + 1);
        return;
    }
    r->id = (uint16_t)i;
    r->icon = dir ? ICON_FOLDER : ICON_NOTE;
    r->flags = dir ? R_CHEV : 0;
    r->num = (uint16_t)split_name(dirlist_name(i), !dir, r->text, sizeof r->text);
    if (r->num)
        r->flags |= R_NUM;
    if (!dir && playing_clus(&clus) && dirlist_ref(i)->clus == clus)
        r->flags |= R_PLAYING;
}

static void br_title(char *o, int cap)
{
    const char *s = strrchr(s_path, '/');

    str_put(o, (unsigned)cap, nav_arg() == 1 && !strcmp(s_path, "/SD") ? "SD card" : s ? s + 1 : s_path);
}

/* The playing track's row in this folder, -1. */
static int br_playing(void)
{
    uint32_t clus;

    if (!playing_clus(&clus))
        return -1;
    for (int i = 0; i < s_br_n; i++)
        if (!dirlist_is_dir(i) && dirlist_ref(i)->clus == clus)
            return i;
    return -1;
}

static void br_enter(int first)
{
    int k;

    if (first)
        s_br_skip[nav_arg() & 7] = 0;    /* (a folder opens at its first page) */
    br_load();                            /* (again on return: a play queue reuses the listing) */
    if ((k = br_playing()) >= 0 && (first || nav_below() != &pg_br))
        nav_set_cursor(k);                /* the library opens at the playing track */
    str_put(g_cfg.browse, sizeof g_cfg.browse, s_path);
}

static void br_leave(void)
{
    char *s = strrchr(s_path, '/');

    if (s && s != s_path)
        *s = 0;
}

static void br_tick(void)
{
    if (s_br_gen != g_dl_gen) {           /* the play queue read another folder (its next tracks) */
        br_load();
        list_reload();
    }
    if (!strcmp(g_cfg.browse, s_path))
        g_cfg.cursor = (uint16_t)nav_cursor();
}

static int br_join(char *out, int cap, const char *name)
{
    return snprintf(out, (unsigned)cap, "%s/%s", s_path, name) < cap ? 0 : -1;
}

static void br_act(int a, int i)
{
    char full[300];

    if (i >= s_br_n) {                    /* "More files": the next page, or the first again */
        if (a == A_OPEN) {
            BR_SKIP = (uint16_t)(s_br_more ? BR_SKIP + s_br_n : 0);
            br_load();
            nav_set_cursor(0);
            list_reload();
        }
        return;
    }
    if (br_join(full, sizeof full, dirlist_name(i)))
        return;
    if (a == A_OPEN && dirlist_is_dir(i)) {
        if (strlen(full) < sizeof s_path) {
            strcpy(s_path, full);
            nav_push(&pg_br, nav_arg() + 1);
        }
    } else if (a == A_OPEN) {
        play_later(PEND_FILE, full, dirlist_name(i));
    } else if (a == A_OPEN_HOLD && dirlist_is_dir(i)) {
        play_later(PEND_TREE, full, dirlist_name(i));
    } else if (a == A_OPEN_HOLD) {                     /* the folder from its first track */
        for (int k = 0; k < s_br_n; k++)
            if (!dirlist_is_dir(k)) {
                br_join(full, sizeof full, dirlist_name(k));
                play_later(PEND_FILE, full, dirlist_name(k));
                break;
            }
    }
}

static int br_hold(int i) { return i < s_br_n; }

const page_t pg_br = {
    .name = "browser", .kind = PK_LIST, .icon = ICON_FOLDER, .keys = k_list, .title_fn = br_title,
    .count = br_count, .row = br_row, .act = br_act, .enter = br_enter, .leave = br_leave, .tick = br_tick,
    .hold = br_hold, .options = &pg_br_opts,
};

/* MENU on Now Playing with nothing under it: the playing track's album in the Library when the queue
 * came from there (issue 2: the folder instead was a surprise), else (or not found) its folder. */
void np_library(void)
{
    const char *src = player_source();

    if (player_from_lib()) {
        ap_lib_np(LIB_NP_ALBUM);
        if (nav_top() != &pg_np)
            return;
    }
    if (!src || src[0] != '/')
        return;
    nav_pop();
    str_put(g_cfg.browse, sizeof g_cfg.browse, src);
    g_cfg.cursor = 0;
    nav_push(&pg_vols, 0);
}

/* ---- Now Playing (2.2 N) ------------------------------------------------------------------------ */

const uint16_t k_hues[8] = {            /* the monogram tile's hues (content, not theme: tools/ui_mockups.py) */
    0x7A7A, 0x2C70, 0xC287, 0x3B78, 0xAA2B, 0x5C65, 0xB3C3, 0x4AF5
};

np_now_t g_np;                        /* (ui/np_extra.h: the npx overlay's views read it too) */
#define N g_np

/* Now Playing's layout, parsed by the lay overlay (ui/layout.c, docs/LAYOUTS.md); here so the second's
 * redraw finds its rectangles without the overlay. s_lay_on: the cover view on screen came from it. */
lay_el_t g_lay[LAY_MAX];
uint8_t g_lay_n;
char g_lay_str[LAY_STR];
int32_t g_lay_key = -1;
lay_el_t g_lrow[LROW_MAX];
uint8_t g_lrow_n, g_lrow_h = ROW_H;
lay_el_t g_lhdr[LHDR_MAX];
uint8_t g_lhdr_n;
lay_el_t g_lscr[LSCR_MAX];
char g_lscr_str[LSCR_STR];
uint8_t g_lscr_n, g_lscr_id, g_lscr_row = 18;
int32_t g_lscr_key = -1;
static uint8_t s_lay_on;

uint16_t lay_color(unsigned c, uint16_t dflt)
{
    const theme_t *t = T;

    if (c == LCOL_PANEL)
        return ui_mix(t->background, t->text, 36);
    return c < sizeof(theme_t) / 2u ? ((const uint16_t *)t)[c] : dflt;
}

#define BAND_Y NP_BAND_Y
int ap_npx_view(void);                    /* startup/ap_ovl.c: a view (Lyrics, Up Next, Spectrum) is on */

#if PANEL_ECHO
#define LAY_MOVES
#include "ui/lay_moves.inc"

/* The rectangle of what changes each second, a time or a progress bar: 1, or 0 (it does not). */
static int lay_moves(const lay_el_t *e, int r[4])
{
    int bar = e->kind == LK_BAR && e->field == LF_PROGRESS;

    if (!bar && !(e->kind == LK_TEXT && (e->field == LF_ELAPSED || e->field == LF_REMAIN)))
        return 0;
    r[0] = e->x - bar;
    r[2] = e->x + e->w - !bar;
    if (bar || e->font == LFN_SEG) {
        r[1] = e->y - (bar ? 2 : SEG_H(e));
        r[3] = e->y + (bar ? e->h + 1 : 1);
    } else {
        const font_t *f = lay_font(e->font, 0, "0");

        r[1] = e->y - text_ink_up(f) - 1;
        r[3] = e->y + text_ink_down(f) + 1;
    }
    return 1;
}

static int meet(const int a[4], const int b[4])
{
    return a[0] <= b[2] && b[0] <= a[2] && a[1] <= b[3] && b[1] <= a[3];
}

/* The cover view's live spectrum: a bar of kind=spectrum in [np] (docs/LAYOUTS.md), Display > Live spectrum.
 * 25 times a second only it changes, and each second the times and the progress bar: np_light() draws those from main
 * memory and the viz overlay, so that nothing is read from the storage while a song plays. That needs nothing else of the
 * layout in their places (boxes and frames may be): checked once a layout, or the bar stays dark. */
const lay_el_t *np_live(void)
{
    static int32_t key = -1;
    static uint8_t at;                   /* its place + 1, 0: none */
    int r[4], q[4];

    if (key != g_lay_key) {
        int grow = 0;

        key = g_lay_key;
        at = 0;
        for (int i = 0; i < g_lay_n; i++)
            if (g_lay[i].kind == LK_BAR && g_lay[i].field == LF_SPECTRUM && g_lay[i].y + g_lay[i].h <= BAND_Y)
                at = (uint8_t)(i + 1);
            else if (g_lay[i].kind == LK_TEXT && (g_lay[i].flags & LG_WRAP))
                grow = g_lay[i].b;
        for (int i = 0; at && i < g_lay_n; i++) {
            const lay_el_t *m = &g_lay[i];

            if (i == at - 1)
                r[0] = m->x, r[1] = m->y, r[2] = m->x + m->w - 1, r[3] = m->y + m->h - 1;
            else if (!lay_moves(m, r))
                continue;
            if (m->kind == LK_TEXT && ((m->flags & LG_FLOW) || m->font == LFN_SEG))
                at = 0;                  /* (a place or digits only the overlay knows) */
            for (int j = 0; at && j < g_lay_n; j++) {
                const lay_el_t *e = &g_lay[j];
                int up = 0;

                if (j == at - 1 || lay_moves(e, q) || e->kind == LK_BOX || e->kind == LK_FRAME)
                    continue;
                if (e->kind == LK_TEXT)
                    up = e->font == LFN_SEG ? SEG_H(e) : text_ink_up(lay_font(e->font, 0, "0")) + 1;
                q[0] = e->x < 0 ? 0 : e->x;     /* (a badge after another: anywhere in its rows) */
                q[1] = e->y - up;
                q[2] = e->kind == LK_BADGE ? DISPLAY_W : e->x + (e->kind == LK_ICON ? 14 : e->w);
                q[3] = e->y + (e->kind == LK_TEXT ? 4 : e->kind == LK_BADGE ? 11 : e->kind == LK_COVER ? e->w : 14);
                q[3] += e->kind != LK_TEXT && e->kind != LK_BADGE ? 0 : e->flags & LG_WRAP ? 20 : e->flags & LG_FLOW ? grow : 0;
                if (meet(r, q))
                    at = 0;
            }
        }
    }
    return at && !g_cfg.show[SH_LIVE] && at <= g_lay_n ? &g_lay[at - 1] : NULL;
}

/* Now Playing's cover view when nothing changed but the live spectrum, the times and the progress bar (or the band the
 * volume has): 1 when that was all, 0: draw the layout. */
static int np_light(void)
{
    const lay_el_t *live = s_lay_on && N.seq != 0xFFFFFFFFu ? np_live() : NULL;
    int d[4], r[4], want = 0;
    char b[16];

    if (!live || ap_npx_view())
        return 0;
    for (int i = 0; ui_dirty_rect(i, &d[0], &d[1], &d[2], &d[3]); i++) {
        int ok = d[3] < g_hdr_h || (N.band && d[1] >= BAND_Y);   /* (the header's rows: frame_draw's, after this) */

        for (int j = 0; j < g_lay_n && !ok; j++) {
            const lay_el_t *e = &g_lay[j];

            if (e == live)
                r[0] = e->x, r[1] = e->y, r[2] = e->x + e->w - 1, r[3] = e->y + e->h - 1;
            else if (!lay_moves(e, r))
                continue;
            ok = d[0] >= r[0] && d[1] >= r[1] && d[2] <= r[2] && d[3] <= r[3];
            want |= ok && e == live;
        }
        if (!ok)
            return 0;
    }
    for (int i = 0; i < g_lay_n; i++) {
        const lay_el_t *e = &g_lay[i];

        if (N.band && e->y >= BAND_Y)
            continue;                    /* (the volume or the seek has these rows) */
        if (e->kind == LK_BOX)
            (e->flags & LG_DOTS ? ui_dots : ui_fill)(e->x, e->y, e->w, e->h, lay_color(e->color, T->text));
        else if (e->kind == LK_FRAME)
            ui_frame_rect(e->x, e->y, e->w, e->h, lay_color(e->color, T->text));
        else if (e->kind == LK_BAR)
            lay_bar(e);
        else if (lay_moves(e, r)) {
            lay_time(e, b, sizeof b);
            ui_text(lay_font(e->font, 0, b), e->x, e->y, e->w, e->flags & LG_ALIGN, b, lay_color(e->color, T->text), r[1], r[3]);
        }
    }
    if (want)
        ap_npx_live();
    return 1;
}
#endif

/* What changes on the layout's screen: each second its times and progress bars; a pause, its covers'
 * marks (the rows a text's font may reach, generously). */
static void lay_inval(int pause)
{
    for (int i = 0; i < g_lay_n; i++) {
        const lay_el_t *e = &g_lay[i];

        if (pause) {
            if (e->kind == LK_COVER && (e->flags & LG_PAUSE))
                ui_invalidate(e->x + e->w - 22, e->y + e->w - 22, e->x + e->w - 5, e->y + e->w - 5);
#if PANEL_ECHO
        } else {
            int r[4];

            if (lay_moves(e, r))
                ui_invalidate(r[0], r[1], r[2], r[3]);
#else
        } else if (e->kind == LK_BAR && e->field == LF_PROGRESS) {
            ui_invalidate(e->x - 1, e->y - 2, e->x + e->w, e->y + e->h + 1);
        } else if (e->kind == LK_TEXT && (e->field == LF_ELAPSED || e->field == LF_REMAIN)) {
            ui_invalidate(e->x, e->y - 30, e->x + e->w - 1, e->y + 6);   /* (any font's ink: d28 the tallest) */
#endif
        }
    }
}

/* The album cover (tools/make_covers.py, Echo Library): COVER_NAME in the track's folder, COVER_W x
 * COVER_W RGB565 little-endian, rows top down, exactly sizeof s_cover bytes, no header. Drawn at 2x in
 * the art tile; a track without one keeps the monogram tile. COVER_HI_NAME (112 x 112, the same format)
 * is the sharp one: only its ref is kept (g_np_cover_hi), and the layout's cover (ui/layout.c) reads it
 * from the file as the screen is drawn. */
#define COVER_NAME "cover56.rgb"
#define COVER_HI_NAME "cover112.rgb"
#define COVER_W 56
uint16_t g_np_cover[COVER_W * COVER_W];   /* (ui/np_extra.h: Look: Retro's cover reads it too) */
fs_ref_t g_np_cover_hi;                   /* cover112.rgb, size 0: none */
#define s_cover g_np_cover

#if PANEL_ECHO
#include "services/cover.h"
#define cover_load(song) ap_cov_np(song, N.album)
#else
static int cover_find(void *u, const char *name, const fs_ref_t *r)
{
    fs_ref_t *c = u;                     /* c[0] cover56.rgb, c[1] cover112.rgb */

    if (r->flags & FS_REF_DIR)
        return 0;
    if (r->size == sizeof s_cover && !strcasecmp(name, COVER_NAME))
        c[0] = *r;
    else if (r->size == 4u * sizeof s_cover && !strcasecmp(name, COVER_HI_NAME))
        c[1] = *r;
    return c[0].size && c[1].size;
}

/* bit 0: the cover in track t's folder is in s_cover; bit 1: g_np_cover_hi names its sharp one */
static int cover_load(const fs_ref_t *t)
{
    fs_ref_t d = { .clus = t->pclus, .size = t->psize, .vol = t->vol,
                   .flags = (uint8_t)(FS_REF_DIR | ((t->flags & FS_REF_PCONTIG) ? FS_REF_CONTIG : 0)) }, c[2];
    fs_file_t *f;
    int got = 0;

    c[0].size = c[1].size = 0;
    if (fs_scan_ref(&d, cover_find, c) < 0)
        c[0].size = c[1].size = 0;
    g_np_cover_hi = c[1];
    if (c[0].size && (f = fs_open_ref(&c[0]))) {
        got = fs_read(f, s_cover, sizeof s_cover) == (long)sizeof s_cover;
        fs_close(f);
    }
    return got | (c[1].size ? 2 : 0);
}
#endif

/* The seek (VOL+ 2x+hold forward, VOL- 2x+hold back; DESIGN 2.2 N's Seek band): the target moves
 * 2 s every 100 ms held, 10 s after 2 s; the release goes there. Not part of N: a seek outlives
 * np_load(), and the volume before the presses is kept across them. */
static struct {
    uint8_t on, key;
    int8_t dir;
    uint32_t t0, from, to;           /* the hold's time, the position then, the target (ms) */
} K;
static int s_no_seek;                /* a VOL press does not change the volume: no x2 + hold seek either */
static int s_vol0;                   /* the volume before a VOL multi-press (its first press) */

static void np_title(char *o, int cap)
{
    track_info_t ti;

    player_get_track(&ti);
    split_name(ti.title, !ti.artist[0], o, cap);
}

static void initials(const char *s, char *o)
{
    const char *last = NULL, *p;
    int n = 0;

    for (p = s; *p; p++)
        if ((p == s || p[-1] == ' ') && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')))
            last = p;
    for (p = s; *p && !n; p++)
        if ((p == s || p[-1] == ' ') && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')))
            o[n++] = (char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
    if (last && n && last != p - 1)
        o[n++] = (char)(*last >= 'a' && *last <= 'z' ? *last - 32 : *last);
    o[n] = 0;
}

static void np_load(const audio_status_t *st)
{
    static const char *const codecs[] = { "", "FLAC", "WAV", "MP3", "AIFF", "AAC", "ALAC", "OGG", "OPUS", "WAV",
                                          "AIFF", "WV", "DSD", "APE", "WMA", "WMA", "WMA" };
    track_info_t ti;
    const char *album;
    unsigned h = 0, r = st->track.rate;

    memset(&N, 0, sizeof N);
    N.seq = st->seq;
    if (!st->seq)
        return;
    N.clus = st->track.ref.clus;
    player_get_track(&ti);
    split_name(ti.title, !ti.artist[0], N.title, sizeof N.title);
    str_put(N.artist, sizeof N.artist, ti.artist);
    str_put(N.album, sizeof N.album, ti.album);
    N.cover = (uint8_t)cover_load(&st->track.ref);
    N.dur = ti.duration_ms > 0 ? (uint32_t)(ti.duration_ms / 1000) : 0;
    album = N.album[0] ? N.album : N.title;
    initials(album, N.init);
    for (const char *p = album; *p; p++)
        h += (uint8_t)*p;
    N.hue = (uint8_t)(h % 8u);
    str_put(N.codec, sizeof N.codec, st->track.codec < 17u ? codecs[st->track.codec] : "?");
    if (r % 1000u)
        snprintf(N.fmt, sizeof N.fmt, "%u/%u.%u", (unsigned)st->track.bits, r / 1000u, r % 1000u / 100u);
    else
        snprintf(N.fmt, sizeof N.fmt, "%u/%u", (unsigned)st->track.bits, r / 1000u);
    N.hires = st->track.bits > 16u || r > 48000u;
    {   /* the facts line: bit rate (the file's, or the MP3 frame's) and size */
        uint32_t sz = st->track.ref.size, kb = st->track.kbps ? st->track.kbps :
                      N.dur ? (uint32_t)((uint64_t)sz * 8u / 1000u / N.dur) : 0u;

        if (kb)
            snprintf(N.facts, sizeof N.facts, "%u KBPS \xC2\xB7 %u.%u MB", (unsigned)kb, (unsigned)(sz >> 20),
                     (unsigned)((sz & 0xFFFFFu) * 10u >> 20));
        else
            snprintf(N.facts, sizeof N.facts, "%u.%u MB", (unsigned)(sz >> 20), (unsigned)((sz & 0xFFFFFu) * 10u >> 20));
    }
    {
        int nx = queue_next_pos();
        char name[FS_NAME_MAX];

        if (nx >= 0 && queue_ref(nx) && fs_ref_name(queue_ref(nx), name, sizeof name) == 0) {
            int ascii = 1;

            split_name(name, 1, N.next, sizeof N.next);
            for (char *p = N.next; *p; p++) {
                ascii &= (uint8_t)*p < 0x80u;
                if (*p >= 'a' && *p <= 'z')
                    *p = (char)(*p - 32);
            }
            if (!ascii)
                N.next[0] = 0;
        }
    }
}

/* DESIGN 2.2 N, revision 2 (no key bar): the tile 112 px at (6, 24), the text column x 126..312,
 * badges y 108..118, the facts line at baseline 130, the band y 138..169. */
#define ART_X 6
#define ART_Y 24
#define ART_S 112
#define TX 126
#define TW (DISPLAY_W - 134)
#define BADGE_Y 108
#define PAUSE_X (ART_X + ART_S - 22)
#define PAUSE_Y (ART_Y + ART_S - 22)

static void np_inval_band(void) { ui_invalidate(0, BAND_Y, DISPLAY_W - 1, DISPLAY_H - 1); }

void np_band_off(void)                    /* (the chord took back the VOL press that showed it) */
{
    if (N.band == 1 && nav_top() == &pg_np) {
        N.band = 0;
        np_inval_band();
    }
}

static int head_x(void)
{
    return N.dur ? 8 + (int)((DISPLAY_W - 16u) * (N.pos < N.dur ? N.pos : N.dur) / N.dur) : 8;
}

static void np_pending(const char *name)
{
    memset(&N, 0, sizeof N);
    N.seq = 0xFFFFFFFFu;                  /* (not a track yet: np_poll() takes the new one when it comes) */
    split_name(name, 1, N.title, sizeof N.title);
    initials(N.title, N.init);
    ui_invalidate(0, BODY_Y, DISPLAY_W - 1, DISPLAY_H - 1);
}

/* The seek's target after `held` ms of the hold: 2 s at once and every 100 ms, 10 s a step after
 * 2 s; within the track (to 1 s before its end). Stock MINIV390 also moves only the shown time while
 * the key is held and seeks once at the release (seg27 0x307e15e/0x307e21c, the release 0x307e2aa ->
 * 0x03088390: mailbox ch 1 cmd 0xB DECODE_SEEK, ms), in flat 8 s steps a repeat (~80 ms, mov r1,#8000
 * at 0x307e19a); here finer first, faster later (the user's ask). */
static uint32_t seek_target(uint32_t held)
{
    uint32_t d = held < 2000u ? 2000u * (1u + held / 100u) : 40000u + 10000u * (1u + (held - 2000u) / 100u);
    int64_t to = (int64_t)K.from + (K.dir > 0 ? (int64_t)d : -(int64_t)d);
    int64_t end = N.dur ? (int64_t)N.dur * 1000 - 1000 : to;

    if (to > end)
        to = end;
    return to < 0 ? 0u : (uint32_t)to;
}

/* DESIGN 2.2 N, Seek: the target marker (3 x 12) and the fill in accent, the target time (M13), the
 * delta centred, the total on the right. */
#if PANEL_ECHO
static void band_panel(void)              /* the volume's and the seek's: a panel of its own under the picture */
{
    if (!g_cfg.look) {
        ui_fill(0, BAND_Y, DISPLAY_W, DISPLAY_H - BAND_Y, T->surface);
        ui_fill(0, BAND_Y, DISPLAY_W, 1, T->divider);
    }
}
#endif

static void seek_band(void)
{
    const theme_t *t = T;
    char a[12], d[16];
    uint32_t to = K.to / 1000u, from = K.from / 1000u, dd = to > from ? to - from : from - to;
    int x = N.dur ? 8 + (int)((DISPLAY_W - 16u) * (to < N.dur ? to : N.dur) / N.dur) : 8;
#if PANEL_ECHO
    enum { DY = 2 };

    band_panel();
#else
    enum { DY = 0 };
#endif

    ui_fill(8, BAND_Y + 4 + DY, DISPLAY_W - 16, 4, t->bar_track);
    ui_fill(8, BAND_Y + 4 + DY, x - 8, 4, t->accent);
    ui_fill(x - 1, BAND_Y + DY, 3, 12, t->accent);
    fmt_time(a, sizeof a, to);
    ui_text(&font_m13, 8, BAND_Y + 25 + DY, 62, 0, a, t->text, BAND_Y + 12, DISPLAY_H - 1);
    memcpy(d, to >= from ? "+" : MINUS, to >= from ? 2 : 4);
    fmt_time(d + strlen(d), (int)(sizeof d - strlen(d)), dd);
    ui_text(&font_b13, 72, BAND_Y + 25 + DY, DISPLAY_W - 164, 1, d, t->accent, BAND_Y + 12, DISPLAY_H - 1);
    if (N.dur) {
        fmt_time(a, sizeof a, N.dur);
        ui_text(&font_b13, DISPLAY_W - 88, BAND_Y + 25 + DY, 80, 2, a, t->text_dim, BAND_Y + 12, DISPLAY_H - 1);
    }
}

void np_seek_cancel(void)
{
    if (K.on) {
        K.on = 0;
        log_printf("ui: seek cancelled");
        if (N.band == 2) {
            N.band = 0;
            if (nav_top() == &pg_np)
                np_inval_band();
        }
    }
}

static void np_poll(void)
{
    audio_status_t st;
    int paused = player_get_state() == PLAYER_PAUSED;
    uint32_t pos;

    audio_status(&st);
    if (st.seq != N.seq && !(N.seq == 0xFFFFFFFFu && (s_pend.kind || st.seq == s_pend.old_seq))) {
        if (N.seq && N.seq != 0xFFFFFFFFu && st.seq && st.track.ref.clus == N.clus) {
            N.seq = st.seq;                   /* the same file again (a seek): nothing to redraw */
        } else {
            uint8_t band = N.band;
            uint32_t until = N.until;

            np_load(&st);
            N.band = band;                    /* (the volume band stays its 1.5 s) */
            N.until = until;
            ui_invalidate(0, BODY_Y, DISPLAY_W - 1, DISPLAY_H - 1);
        }
    }
#if PANEL_ECHO
    if (g_cov_new && N.seq == st.seq) {       /* (made now, or the layout shows it at another size) */
        g_cov_new = 0;
        N.cover = (uint8_t)cover_load(&st.track.ref);
        if (N.cover)
            ui_invalidate(0, BODY_Y, DISPLAY_W - 1, DISPLAY_H - 1);
    }
#endif
    if (K.on) {                               /* the seek's target follows the time held */
        if (!input_held_ms(K.key)) {          /* (its release never came: another key took the ladder) */
            const input_event_t *e = g_ev;

            g_ev = NULL;
            np_act(A_SEEK_GO, 0);
            g_ev = e;
        } else {
            uint32_t to = seek_target(time_ms() - K.t0);

            if (to != K.to) {
                K.to = to;
                np_inval_band();
            }
        }
    }
    if (paused != N.paused) {
        N.paused = (uint8_t)paused;
        if (s_lay_on)
            lay_inval(1);
        else
            ui_invalidate(PAUSE_X, PAUSE_Y, PAUSE_X + 17, PAUSE_Y + 17);
    }
    if (N.band == 1 && (int32_t)(time_ms() - N.until) >= 0) {
        N.band = 0;
        np_inval_band();
    }
    pos = s_seek_go >= 0 ? N.pos : (uint32_t)(player_get_position_ms() / 1000);   /* (a seek about to go: its target) */
    ap_npx_tick();                        /* the next lyrics line, when it is due */
#if PANEL_ECHO
    if (!paused && s_lay_on && N.seq != 0xFFFFFFFFu && !ap_npx_live_in() && np_live()) {
        const lay_el_t *e = np_live();       /* (its overlay lost the window: that redraw brings it back) */

        ui_invalidate(e->x, e->y, e->x + e->w - 1, e->y + e->h - 1);
    }
#endif
    if (pos != N.pos) {
        int a = head_x();

        N.pos = pos;
        if (!N.band) {
            int b = head_x();

            if (s_lay_on) {
                lay_inval(0);
            } else {
                ui_invalidate((a < b ? a : b) - 1, BAND_Y + 2, (a > b ? a : b) + 1, BAND_Y + 9);
                ui_invalidate(8, BAND_Y + 11, 70, DISPLAY_H - 1);
                ui_invalidate(DISPLAY_W - 88, BAND_Y + 11, DISPLAY_W - 8, DISPLAY_H - 1);
            }
        }
    }
}

static void cover_band(const display_band_t *b)          /* s_cover at 2x over the tile */
{
    for (int y = b->ya; y <= b->yb; y++) {
        const uint16_t *src = s_cover + (y - ART_Y) / 2 * COVER_W;
        uint16_t *dst = b->band + (y - b->band_y) * DISPLAY_W;

        for (int x = b->cx0; x <= b->cx1; x++)
            dst[x] = src[(x - ART_X) / 2];
    }
}

static void art(const char *init, int hue, int paused, int cover)
{
    uint16_t c = k_hues[hue & 7], dark = ui_mix(c, 0, 90);

    if (cover)
        display_custom(ART_X, ART_Y, ART_X + ART_S - 1, ART_Y + ART_S - 1, cover_band, 0, 1);
    else if (g_cfg.look)                   /* Retro: a solid box, the letters in the background colour */
        ui_fill(ART_X, ART_Y, ART_S, ART_S, T->text);
    else
        for (int k = 0; k < 4; k++)
            ui_fill(ART_X, ART_Y + k * (ART_S / 4), ART_S, ART_S / 4, ui_mix(c, dark, k * 85));
    if (init[0] && !cover) {
        int w = text_width(&font_d28, init, -1);

        ui_text(&font_d28, ART_X + (ART_S - w) / 2, ART_Y + ART_S / 2 + 10, w, 0, init,
                g_cfg.look ? T->background : 0xFFFF, ART_Y, ART_Y + ART_S - 1);
    }
    if (paused) {
        ui_fill(PAUSE_X, PAUSE_Y, 18, 18, ui_mix(T->background, 0, 77));
        ui_icon(ICON_PAUSE, PAUSE_X + 3, PAUSE_Y + 3, 0xFFFF);
    }
}

static int badge(int x, const char *s, uint16_t bg, uint16_t fg, int outline)
{
    int w = text_width(&font_s8, s, -1) + 6;

    if (g_cfg.look) {                      /* Retro: two colours, outlined */
        bg = fg = T->text;
        outline = 1;
    }
    if (outline) {
        ui_frame_rect(x, BADGE_Y, w, 11, bg);
    } else {
        ui_fill(x + 1, BADGE_Y, w - 2, 11, bg);
        ui_fill(x, BADGE_Y + 1, 1, 9, bg);
        ui_fill(x + w - 1, BADGE_Y + 1, 1, 9, bg);
    }
    ui_text(&font_s8, x + 3, BADGE_Y + 9, w - 6, 0, s, fg, BADGE_Y, BADGE_Y + 10);
    return x + w + 4;
}

/* Title (T17, two lines), artist, album at x 114..312. */
static void text_col(const char *title, const char *artist, const char *album)
{
    const theme_t *t = T;
    text_line_t ln[2];
    const font_t *f = look_font(title, &font_t17);
    int n = text_wrap(f, title, -1, TW, 2, ln), yb = n == 2 ? 42 : 48;
    char b[100];

    for (int i = 0; i < n; i++) {
        cpy(b, sizeof b, title + ln[i].off, ln[i].len);
        ui_text(f, TX, yb + 20 * i, TW, 0, b, t->text, BODY_Y + 2, BADGE_Y - 1);
    }
    yb = n == 2 ? 82 : 70;
    ui_text(look_font(artist, &font_b13), TX, yb, TW, 0, artist, t->text, BODY_Y + 2, BADGE_Y - 1);
    ui_text(look_font(album, &font_b13), TX, yb + 18, TW, 0, album, g_cfg.look ? t->text : t->text_dim,
            BODY_Y + 2, BADGE_Y - 1);
}

static void vol_band(int db, int bt)
{
    const theme_t *t = T;
    char v[16];
    const int vw = DISPLAY_W - 100;
    int w = (db + 60) * vw / 60;

    w = w < 0 ? 0 : w > vw ? vw : w;
#if PANEL_ECHO
    band_panel();
#endif
    ui_icon(bt ? ICON_BT : ICON_SPEAKER, 8, BAND_Y + 9, g_cfg.look ? t->text : t->accent);
    if (g_cfg.look) {                      /* Retro: outlined, as its progress bar */
        ui_frame_rect(26, BAND_Y + 10, vw, 10, t->text);
        if (w > 4)
            ui_fill(28, BAND_Y + 12, w - 4, 6, t->bar_fill);
    } else {
        ui_fill(26, BAND_Y + 12, vw, 6, t->bar_track);
        ui_fill(26, BAND_Y + 12, w, 6, t->bar_fill);
    }
    if (bt) {
        memcpy(v, "BT ", 3);
        fmt_db(v + 3, sizeof v - 3, db);
    } else {
        fmt_db(v, sizeof v - 3, db);
        memcpy(v + strlen(v), " dB", 4);
    }
    ui_text(look_font(v, &font_m13), DISPLAY_W - 70, BAND_Y + 22, 62, 2, v, t->text, BAND_Y, DISPLAY_H - 1);
}

/* Does a pending redraw reach the band's rows? (A view's band from the layout costs an overlay swap:
 * not for the Spectrum's 25 redraws a second of its own box.) */
static int band_dirty(void)
{
    int y0, y1;

    for (int i = 0; i < ui_dirty_band_count(); i++)
        if (ui_dirty_band(i, &y0, &y1) && y1 >= BAND_Y)
            return 1;
    return 0;
}

/* Now Playing: the Look's layout (ui/layout.c, docs/LAYOUTS.md) draws the cover view and, for the
 * views (the npx and viz overlays), the band's rows first: what the layout queues is the UI's own
 * drawing, so the view's overlay may take the window after it. When the layout overlay cannot be had
 * (USB-C earphones hold the window): the tile and the text column by hand, no band. */
static void np_draw(void)
{
    const theme_t *t = T;

    ui_fill(0, BODY_Y, DISPLAY_W, DISPLAY_H - BODY_Y, t->background);
    if (g_cfg.look)                       /* Retro: a darker panel (14 % of the way to the text) in a light rim, as
                                             the reference LCD's lit glass (the user's photo, 2026-11-24) */
        ui_fill(3, BODY_Y + 2, DISPLAY_W - 6, DISPLAY_H - BODY_Y - 5, ui_mix(t->background, t->text, 36));
    if (!N.seq) {
        ui_text(&font_b13, 0, 92, DISPLAY_W, 1, "Nothing playing", t->text_dim, BODY_Y, BAND_Y);
        return;
    }
#if PANEL_ECHO
    if (np_light())
        goto band;
#endif
    if (N.seq != 0xFFFFFFFFu && ap_npx_view()) {
        if (!N.band && band_dirty())
            s_lay_on = (uint8_t)(ap_lay_np(2) > 0);
        if (ap_npx_draw())
            goto band;
    }
    if (ap_lay_np(N.band != 0)) {
        s_lay_on = 1;
        goto band;
    }
    s_lay_on = 0;
    art(N.init, N.hue, N.paused, N.cover & 1);   /* (no overlay: the 56 x 56 one) */
    text_col(N.title, N.seq == 0xFFFFFFFFu ? "" : N.artist, N.seq == 0xFFFFFFFFu ? "" : N.album);
band:
    if (N.band == 1)
        vol_band(player_get_volume(), bt_routed());
    else if (N.band == 2)
        seek_band();
}

static void ensure_playing(int rc)
{
    if (rc != PLAYER_OK)
        nav_toast(ICON_QUEUE, TOAST_TEXT, "End of the queue");
    else if (player_get_state() == PLAYER_PAUSED)
        player_play();
}

#if PANEL_ECHO
/* The volume after n presses up (or down, n < 0): Settings > Playback > Volume step, Volume limit */
static int vol_to(int n)
{
    int now = player_get_volume(), to = now + n * (g_cfg.show[SH_STEP] + 1),
        top = bt_state() == BT_CONNECTED ? 0 : -10 * g_cfg.show[SH_LIMIT];

    if (n > 0 && to > top) {
        if (top && now >= top)
            nav_toast(ICON_SPEAKER, TOAST_WARN, "Volume limit: %d dB", top);
        to = now > top ? now : top;
    }
    return to;
}
#else
static int vol_to(int n) { return player_get_volume() + n; }
#endif

void np_act(int a, int i)
{
    const input_event_t *ev = g_ev;

    if (K.on && ev && ev->key != K.key && a != A_SEEK_GO)
        np_act(A_SEEK_GO, 0);                /* another key: the seek held so far goes first */
    switch (a) {
    case A_VOL_UP:
    case A_VOL_DN: {
        int n = ev && ev->gesture == IG_REPEAT ? ev->steps : 1, v;

        /* single presses stay instant; a second press held becomes the seek at its hold (no
         * repeat first), and the seek then takes the presses' steps back (s_vol0) */
        if (K.on || (ev && ev->gesture == IG_REPEAT && ev->taps >= 2 && !s_no_seek))
            break;
        if (!ev || ev->taps <= 1)
            s_vol0 = player_get_volume();

        v = vol_to(a == A_VOL_UP ? n : -n);
        player_set_volume(v < -90 ? -90 : v > 0 ? 0 : v);
        N.band = 1;
        N.until = time_ms() + 1500u;
        if (nav_top() == &pg_np)
            np_inval_band();
        break;
    }
    case A_PLAY:                          /* the first tap at once; 2x / 3x when the window closes */
        if (ev->taps <= 1) {
            int st = player_get_state();

            if (st == PLAYER_PLAYING)
                player_pause();
            else
                log_printf("ui: play: %d", player_play());
        }
        N.win = 1;
        break;
    case A_PLAY_END:
        N.win = 0;
        if (ev->taps == 2)
            ensure_playing(player_next());
        else if (ev->taps == 3)
            ensure_playing(player_prev());
        break;
    case A_PLAY_HOLD:
        if (ev->taps <= 1)
            ensure_playing(player_next());
        break;
    case A_SEEK:                              /* VOL 2x (or 3x) + hold */
        if (!ev || ev->taps < 2 || K.on || !np_loaded())
            break;
        if (player_get_volume() != s_vol0) {
            log_printf("ui: volume back to %d dB (the seek's presses)", s_vol0);
            player_set_volume(s_vol0);
            N.band = 0;
        }
        if (!player_seekable()) {
            nav_toast(ICON_WARN, TOAST_WARN, "Can't seek in %s", N.codec[0] ? N.codec : "this format");
            if (nav_top() == &pg_np)
                np_inval_band();
            break;
        }
        K.on = 1;
        K.key = ev->key;
        K.dir = ev->key == nav_kmap(KEY_VOL_UP) ? 1 : -1;
        K.t0 = ev->t_ms;
        K.from = (uint32_t)player_get_position_ms();
        K.to = seek_target(0);
        N.band = 2;
        log_printf("ui: seek %s from %u ms", K.dir > 0 ? "forward" : "back", (unsigned)K.from);
        if (nav_top() == &pg_np)
            np_inval_band();
        break;
    case A_SEEK_GO:
        if (!K.on)
            break;
        if (ev && ev->key == K.key && ev->gesture == IG_RELEASE)
            K.to = seek_target(ev->t_ms - K.t0);     /* (the release's own time: exact, screen off too) */
        K.on = 0;
        N.band = 0;
        log_printf("ui: seek to %u ms (%c%u s)", (unsigned)K.to, K.to >= K.from ? '+' : '-',
                   (unsigned)((K.to >= K.from ? K.to - K.from : K.from - K.to) / 1000u));
        s_seek_go = (long)K.to;               /* (nav_after: once the band is gone from the panel) */
        N.pos = K.to / 1000u;
        if (nav_top() == &pg_np)
            np_inval_band();
        break;
    case A_VIEW:
        ap_npx_next();
        break;
    }
}

#if PANEL_ECHO
static void sleep_next(void)
{
    unsigned m;

    power_sleep_next();
    m = power_sleep_left();
    nav_toast(ICON_MOON, TOAST_TEXT, m ? "Off in %u minutes" : "Sleep timer: Off", m);
    list_row_changed(nav_cursor());       /* (its row, where one shows it) */
}

static const char *sleep_text(char *b, int cap)
{
    unsigned m = power_sleep_left();

    snprintf(b, (unsigned)cap, m ? "%u min" : "Off", m);
    return b;
}
#endif

const char *const g_ba_names[] = {        /* BA_* */
    "Nothing", "Louder", "Quieter", "Next track", "Previous track", "Play / pause", "Now Playing / library",
    "Options", "Home", "Back", "Cover / lyrics", "Favourite", "Play mode", "Next theme", "Screen off", "Lock keys",
#if PANEL_ECHO
    "Sleep timer", "Bluetooth on / off",
#endif
    "Play folder / album"
};

static void toggle_play(void)
{
    if (player_get_state() == PLAYER_PLAYING)
        player_pause();
    else
        log_printf("ui: play: %d", player_play());
}

static void theme_next(void);
static uint8_t *theme_sel(void);

void ui_do(int ba)
{
    log_printf("ui: button: %s", ba <= BA_ROW ? g_ba_names[ba] : "?");
    if (!power_screen_on() && (ba == BA_NP || ba == BA_OPTIONS || ba == BA_HOME || ba == BA_BACK || ba == BA_VIEW ||
                               ba == BA_THEME || ba == BA_SCREEN || ba == BA_LOCK
#if PANEL_ECHO
                               || ba == BA_BT
#endif
                               ))
        return;                           /* (blind: only what is heard, and the favourite) */
    switch (ba) {
    case BA_LOUDER:
    case BA_QUIETER:
        np_act(ba == BA_LOUDER ? A_VOL_UP : A_VOL_DN, 0);
        if (nav_top() != &pg_np)
            nav_toast(ICON_SPEAKER, TOAST_TEXT, "Volume: %d dB", player_get_volume());
        break;
    case BA_NEXT:
        ensure_playing(player_next());
        break;
    case BA_PREV:
        ensure_playing(player_prev());
        break;
    case BA_PLAY:
        toggle_play();
        break;
    case BA_NP:
        nav_act(A_NP);
        break;
    case BA_OPTIONS:
        nav_act(A_OPTIONS);
        break;
    case BA_HOME:
        nav_act(A_HOME);
        break;
    case BA_BACK:
        nav_act(A_BACK);
        break;
    case BA_VIEW:
        if (nav_top() == &pg_np)
            ap_npx_next();
        else
            nav_act(A_NP);
        break;
    case BA_FAV:
        if (np_loaded())
            ap_lib_np(LIB_NP_FAV_KEY);
        else
            nav_toast(ICON_NOTE, TOAST_TEXT, "Nothing is playing");
        break;
    case BA_MODE: {
        int m = player_cycle_mode() % 4;

        nav_toast(mode_icon() == NO_ICON ? ICON_REPEAT : mode_icon(), TOAST_TEXT, "Play mode: %s", k_modes[m]);
        break;
    }
    case BA_THEME:
        theme_next();
        break;
    case BA_SCREEN:
        ap_screen(0);
        break;
#if PANEL_ECHO
    case BA_SLEEP:
        sleep_next();
        break;
    case BA_BT:                           /* the page's first row; without headphones to connect to, the page */
        if (!g_cfg.bt_paired && nav_top() != &pg_bt)
            nav_push(&pg_bt, 0);
        ap_bt_act(A_OPEN, 0);
        nav_toast(ICON_BT, TOAST_TEXT, "Bluetooth: %s", bt_state_text(bt_state()));
        break;
#endif
    case BA_LOCK:
        g_locked = 1;
        nav_toast(ICON_LOCK, TOAST_TEXT, "Keys locked");
        break;
    }
}

static int is_volume(int ba) { return ba == BA_LOUDER || ba == BA_QUIETER; }

/* Some press on Now Playing must leave it (MENU's or BACK's own, or a hold). */
static int np_way_out(void)
{
    static const uint8_t k[] = { BTN_PLAY_HOLD, BTN_MENU, BTN_MENU_HOLD, BTN_BACK, BTN_BACK_HOLD };

    for (unsigned i = 0; i < sizeof k; i++) {
        int a = g_cfg.btn[k[i]];

        if (a == BA_NP || a == BA_HOME || a == BA_BACK)
            return 1;
    }
    return 0;
}

int np_user(const input_event_t *ev)
{
    static uint8_t s_fired;               /* this VOL press's hold came */
    const uint8_t *b;
    int g = ev->gesture;

    if (K.on && ev->key != K.key)
        np_act(A_SEEK_GO, 0);
    if (ev->key == KEY_UP || ev->key == KEY_DOWN) {
        int tv, hv;

        b = &g_cfg.btn[ev->key == nav_kmap(KEY_VOL_UP) ? BTN_UP : BTN_DN];
        tv = is_volume(b[0]);
        hv = is_volume(b[1]);
        s_no_seek = !tv;
        if (g == IG_DOWN) {
            s_fired = 0;
            if (tv) {                     /* at once: a hold that is something else takes it back */
                np_act(b[0] == BA_LOUDER ? A_VOL_UP : A_VOL_DN, 0);
                return b[0] == BA_LOUDER ? A_VOL_UP : A_VOL_DN;
            }
        } else if (g == IG_REPEAT) {
            if (hv)
                np_act(b[1] == BA_LOUDER ? A_VOL_UP : A_VOL_DN, 0);
        } else if (g == IG_HOLD) {
            s_fired = 1;
            if (tv && ev->taps >= 2) {
                np_act(A_SEEK, 0);
            } else if (!hv && b[1] != BA_NONE) {
                if (tv && player_get_volume() != s_vol0) {
                    player_set_volume(s_vol0);
                    N.band = 0;
                    if (nav_top() == &pg_np)
                        np_inval_band();
                }
                ui_do(b[1]);
            }
        } else if (g == IG_RELEASE) {
            if (K.on)
                np_act(A_SEEK_GO, 0);
            else if (!s_fired && !hv && !tv)
                ui_do(b[0]);              /* (let go between the first repeat and a longer hold time) */
        } else if (g == IG_TAP && !tv) {
            ui_do(b[0]);
        }
        return 0;
    }
    if (ev->key == KEY_SELECT) {
        b = &g_cfg.btn[BTN_PLAY];
        if (g == IG_TAP) {
            if (b[0] == BA_PLAY)
                np_act(A_PLAY, 0);        /* (at once; the 2nd and 3rd press: when the window closes) */
            else
                ui_do(b[0]);
        } else if (g == IG_HOLD) {
            if (ev->taps <= 1 || b[0] != BA_PLAY)
                ui_do(b[1]);
        } else if (g == IG_END && b[0] == BA_PLAY) {
            N.win = 0;
            if (ev->taps >= 2) {
                int a = g_cfg.btn[ev->taps == 2 ? BTN_PLAY2 : BTN_PLAY3];

                if (a != BA_NEXT && a != BA_PREV)
                    toggle_play();        /* (the first press's pause is not what was meant) */
                if (a != BA_NONE)
                    ui_do(a);
            }
        }
        return 0;
    }
    if (g != IG_TAP && g != IG_HOLD)
        return 0;
    if (ev->key == KEY_BACK && g == IG_TAP && !np_way_out())
        ui_do(BA_BACK);
    else if (ev->key == KEY_MENU || ev->key == KEY_BACK)
        ui_do(g_cfg.btn[(ev->key == KEY_MENU ? BTN_MENU : BTN_BACK) + (g == IG_HOLD)]);
    return 0;
}

static void np_enter(int first)
{
    audio_status_t st;

    audio_status(&st);
    if (N.seq == 0xFFFFFFFFu && (s_pend.kind || st.seq == s_pend.old_seq))
        return;                           /* (starting: np_pending() has it) */
    np_load(&st);
    N.paused = player_get_state() == PLAYER_PAUSED;
    N.pos = (uint32_t)(player_get_position_ms() / 1000);
}

extern const page_t pg_np_opts;

const page_t pg_np = {
    .name = "player", .kind = PK_CUSTOM, .keys = k_np, .act = np_act, .enter = np_enter, .draw = np_draw,
    .tick = np_poll, .options = &pg_np_opts,
};

/* ---- the USB DAC session (Now Playing's template; ap_ui.c runs it) -----------------------------
 * The page lives in the usbdac overlay (core A cleanup item 4, 2026-11-30: ~950 B out of resident code):
 * only usb_dac_session (that overlay) pushes it, and the window stays held for the whole session
 * (usb_uac_run), which pops it before it ends. Resident code never names pg_dac (NOCROSSREFS): it
 * compares with g_dac_page, which the session sets while the page can be on the stack (NULL else). */

usb_uac_status_t g_uac;
int g_uac_leave;
const page_t *g_dac_page;
static usb_uac_status_t s_uac_shown;

OVL_TEXT(usbdac) static void dac_lines(char *a, char *b, int cap)
{
    const usb_uac_status_t *u = &g_uac;

    if (!u->configured)
        snprintf(a, (unsigned)cap, "waiting for the host");
    else if (!u->bits)
        snprintf(a, (unsigned)cap, "%s speed, idle", u->high_speed ? "high" : "full");
    else
        snprintf(a, (unsigned)cap, "PCM %u bit" DOT "%u.%u kHz", (unsigned)u->bits, (unsigned)(u->rate / 1000u),
                 (unsigned)(u->rate % 1000u / 100u));
    if (u->mute)
        snprintf(b, (unsigned)cap, "host muted" DOT "late %u", (unsigned)u->underruns);
    else
        snprintf(b, (unsigned)cap, "host %d.%d dB" DOT "late %u" DOT "lost %u", (int)(u->volume_256db / 256),
                 (int)((u->volume_256db < 0 ? -u->volume_256db : u->volume_256db) % 256 * 10 / 256),
                 (unsigned)u->underruns, (unsigned)(u->dropped + u->missed));
}

OVL_TEXT(usbdac) static void dac_draw(void)
{
    const theme_t *t = T;
    char a[48], b[48], f[12];

    ui_fill(0, BODY_Y, DISPLAY_W, DISPLAY_H - BODY_Y, t->background);
    art("DAC", 3, 0, 0);
    dac_lines(a, b, sizeof a);
    text_col("Computer audio", a, b);
    snprintf(f, sizeof f, "%u/%u", (unsigned)g_uac.bits, (unsigned)(g_uac.rate / 1000u));
    if (g_uac.bits) {
        int hi = g_uac.bits > 16u || g_uac.rate > 48000u;
        int x = badge(TX, "PCM", hi ? t->hires : t->badge_bg, hi ? 0 : t->badge_text, 0);

        x = badge(x, f, hi ? t->hires : t->badge_bg, hi ? t->hires : t->text_dim, 1);
        badge(x, g_uac.high_speed ? "UAC2" : "UAC1", t->divider, t->text_dim, 1);
    }
    vol_band(player_get_volume(), bt_routed());
}

OVL_TEXT(usbdac) static void dac_tick(void)
{
    if (memcmp(&g_uac, &s_uac_shown, sizeof g_uac)) {
        usb_uac_status_t now = g_uac;
        char a[48], b[48], c[48], d[48];

        dac_lines(a, b, sizeof a);
        g_uac = s_uac_shown;              /* (what is on the panel, in the same words) */
        dac_lines(c, d, sizeof c);
        g_uac = now;
        if (strcmp(a, c) || strcmp(b, d))
            ui_invalidate(TX, BODY_Y, DISPLAY_W - 8, BADGE_Y - 1);
        if (g_uac.bits != s_uac_shown.bits || g_uac.rate != s_uac_shown.rate || g_uac.high_speed != s_uac_shown.high_speed)
            ui_invalidate(TX, BADGE_Y, DISPLAY_W - 8, BADGE_Y + 10);
        s_uac_shown = g_uac;
    }
}

OVL_TEXT(usbdac) static void dac_act(int a, int i)
{
    const input_event_t *ev = g_ev;

    switch (a) {
    case A_VOL_UP:
    case A_VOL_DN: {
        int n = ev->gesture == IG_REPEAT ? ev->steps : 1, v = vol_to(a == A_VOL_UP ? n : -n);

        player_set_volume(v < -90 ? -90 : v > 0 ? 0 : v);
        np_inval_band();
        break;
    }
    case A_PLAY_END:                      /* the host's transport once the taps are counted: one key each */
        usb_uac_key(ev->taps >= 3 ? USB_UAC_PREV : ev->taps == 2 ? USB_UAC_NEXT : USB_UAC_PLAY_PAUSE);
        break;
    case A_PLAY_HOLD:
        usb_uac_key(USB_UAC_NEXT);
        break;
    case A_END:
        g_uac_leave = 1;
        break;
    }
}

OVL_TEXT(usbdac) static void dac_enter(int first)
{
    memset(&s_uac_shown, 0, sizeof s_uac_shown);
}

OVL_RODATA(usbdac) const page_t pg_dac = {
    .name = "usbdac", .kind = PK_CUSTOM, .icon = ICON_DAC, .keys = k_dac, .title = "USB DAC",
    .act = dac_act, .enter = dac_enter, .draw = dac_draw, .tick = dac_tick,
};

/* ---- Options (MENU hold): the thing's verbs, then the listening rows ---------------------------- */

enum { O_PREV, O_QUEUE, O_INFO, O_FOLDER, O_PLAYF, O_SHUF, O_LOCK, O_MODE, O_LFAV, O_LADD, O_SLEEP, O_THEME };
#if PANEL_ECHO                            /* (MENU's press: what one changes while listening first) */
static const uint8_t k_np_o[] = { O_LFAV, O_MODE, O_QUEUE, O_SLEEP, O_THEME, O_LADD, O_FOLDER, O_INFO, O_LOCK };
static const uint8_t k_br_o[] = { O_PLAYF, O_SHUF, O_MODE, O_SLEEP, O_THEME, O_LOCK };
static const uint8_t k_gen_o[] = { O_MODE, O_SLEEP, O_THEME, O_LOCK };
#else
static const uint8_t k_np_o[] = { O_PREV, O_QUEUE, O_INFO, O_FOLDER, O_LFAV, O_LADD, O_LOCK, O_MODE };
static const uint8_t k_br_o[] = { O_PLAYF, O_SHUF, O_LOCK, O_MODE };
static const uint8_t k_gen_o[] = { O_LOCK, O_MODE };
#endif
extern const page_t pg_info;

static const uint8_t *opt_ids(int *n)
{
    const page_t *p = nav_top();

    if (p == &pg_np_opts) {
        *n = sizeof k_np_o;
        return k_np_o;
    }
    if (p == &pg_br_opts) {
        *n = sizeof k_br_o;
        return k_br_o;
    }
    *n = sizeof k_gen_o;
    return k_gen_o;
}

static int opt_count(void)
{
    int n;

    opt_ids(&n);
    return n;
}

static void opt_row(int i, row_t *r)
{
    static const char *const names[] = { "Previous track", "Queue", "Track info", "Go to folder", "Play folder",
                                         "Shuffle folder", "Lock keys", "Play mode", "Add to favourites",
                                         "Add to playlist",
#if PANEL_ECHO
                                         "Sleep timer", "Next theme"
#endif
                                         };
    static const uint8_t icons[] = { ICON_PREV, ICON_QUEUE, ICON_INFO, ICON_FOLDER, ICON_PLAY, ICON_SHUFFLE,
                                     ICON_LOCK, ICON_REPEAT, ICON_CHECK, ICON_QUEUE,
#if PANEL_ECHO
                                     ICON_MOON, ICON_SUN
#endif
                                     };
    int n, id = opt_ids(&n)[i];

    r->id = (uint16_t)id;
    r->icon = icons[id];
    str_put(r->text, sizeof r->text, id == O_LFAV && ap_lib_np_fav() ? "Remove from favourites" : names[id]);
    if (id == O_QUEUE || id == O_INFO || id == O_FOLDER || id == O_LADD)
        r->flags = R_CHEV;
    if (id == O_MODE)
        str_put(r->value, sizeof r->value, k_modes[queue_mode() % 4]);
#if PANEL_ECHO
    if (id == O_SLEEP)
        sleep_text(r->value, sizeof r->value);
    if (id == O_THEME)
        str_put(r->value, sizeof r->value, theme_name(*theme_sel()));
#endif
    if (id == O_QUEUE)
        snprintf(r->value, sizeof r->value, "%u", (unsigned)queue_count());
}

static void opt_title(char *o, int cap)
{
    char t[96];

    t[0] = 0;
    if (nav_below() == &pg_np)
        np_title(t, sizeof t);
    else if (nav_below() == &pg_br) {
        br_title(t, sizeof t);
    }
    snprintf(o, (unsigned)cap, t[0] ? "Options" DOT "%s" : "Options", t);
}

static void opt_act(int a, int i)
{
    int n, id = opt_ids(&n)[i];
    char full[300];

    if (a != A_OPEN)
        return;
    switch (id) {
    case O_PREV:
        nav_pop();
        ensure_playing(player_prev());
        break;
    case O_QUEUE:
        nav_push(&pg_queue, 0);
        break;
    case O_INFO:
        nav_push(&pg_info, 0);
        break;
    case O_FOLDER:
        nav_pop_to(1);
        if (player_source() && player_source()[0] == '/') {
            str_put(g_cfg.browse, sizeof g_cfg.browse, player_source());
            nav_push(&pg_vols, 0);
        }
        break;
    case O_PLAYF:
    case O_SHUF:
        nav_pop();                        /* (the browser again, its listing reloaded) */
        i = nav_cursor();
        if (i >= s_br_n)
            break;
        if (id == O_SHUF && queue_mode() != Q_SHUFFLE) {
            queue_set_mode(Q_SHUFFLE);
            g_cfg.play = Q_SHUFFLE;
            config_save_later();
        }
        br_join(full, sizeof full, dirlist_is_dir(i) ? dirlist_name(i) : "");
        if (!dirlist_is_dir(i))
            full[strlen(full) - 1] = 0;   /* (the folder itself) */
        play_later(PEND_TREE, full, strrchr(full, '/') ? strrchr(full, '/') + 1 : full);
        break;
    case O_LOCK:
        nav_pop();
        ui_do(BA_LOCK);
        break;
#if PANEL_ECHO
    case O_SLEEP:
    case O_THEME:
#endif
    case O_MODE:
        ui_do(id == O_MODE ? BA_MODE :
#if PANEL_ECHO
              id == O_SLEEP ? BA_SLEEP :
#endif
              BA_THEME);
        list_row_changed(i);
        break;
    case O_LFAV:
    case O_LADD:
        ap_lib_np(id == O_LFAV ? LIB_NP_FAV : LIB_NP_ADDPL);
        break;
    }
}

#define OPTS(nm) { .name = "options", .kind = PK_LIST, .icon = ICON_GEAR, .keys = k_opts, .title_fn = opt_title, \
                   .count = opt_count, .row = opt_row, .act = opt_act }
const page_t pg_np_opts = OPTS(np), pg_br_opts = OPTS(br), pg_opts = OPTS(gen);

/* ---- Queue -------------------------------------------------------------------------------------- */

static void q_title(char *o, int cap)
{
    audio_status_t st;

    audio_status(&st);
    snprintf(o, (unsigned)cap, "Queue  %u / %u", st.seq ? (unsigned)st.track.index + 1u : 0u, (unsigned)queue_count());
}

static int q_count(void) { return queue_count() - queue_first(); }   /* (rows: the tracks held) */

static void q_row(int i, row_t *r)
{
    char name[FS_NAME_MAX];
    audio_status_t st;

    i += queue_first();
    audio_status(&st);
    r->id = (uint16_t)i;
    r->num = (uint16_t)(i + 1);
    r->flags = st.seq && (int)st.track.index == i ? R_PLAYING : R_NUM;
    if (queue_ref(i) && fs_ref_name(queue_ref(i), name, sizeof name) == 0)
        split_name(name, 1, r->text, sizeof r->text);
}

static void q_enter(int first)
{
    audio_status_t st;

    audio_status(&st);
    if (first && st.seq)
        nav_set_cursor((int)st.track.index - queue_first());
}

static void q_act(int a, int i)
{
    if (a == A_OPEN && (i += queue_first()) < queue_count()) {
        log_printf("ui: queue: play %d: %d", i, audio_play(i));
        if (nav_find(&pg_np) >= 0)
            nav_pop_to(nav_find(&pg_np) + 1);
        else
            nav_push(&pg_np, 0);
    }
}

static int q_hold(int i) { return 0; }

const page_t pg_queue = {
    .name = "queue", .kind = PK_LIST, .icon = ICON_QUEUE, .keys = k_list, .title_fn = q_title,
    .count = q_count, .row = q_row, .act = q_act, .enter = q_enter, .hold = q_hold,
};

/* ---- viewers (2.2 V): label / value lines, VOL turns pages -------------------------------------- */

#define VIEW_LINES 8                      /* DESIGN 2.2 V rev. 2: 8 lines, baselines 36 + 18 i */
#define VIEW_Y 36
static uint32_t s_view_sig[VIEW_LINES];

/* The viewer's lines from the layout's [info]: a line's elements, moved down its pitch (row) a line. */
static row_t s_vr;

static const char *view_words(const lay_el_t *e, char *b, int cap)
{
    return e->field == LF_LABEL ? s_vr.text : e->field == LF_VALUE ? s_vr.value : "";
}

static int view_line_y(int *row)          /* the first line's baseline (its first element's), the pitch */
{
    int n;
    const lay_el_t *e = lay_screen_els(LS_INFO, &n);

    *row = g_lscr_row;
    return n ? e->y : VIEW_Y;
}

static void view_draw(void)
{
    const theme_t *t = T;
    const page_t *p = nav_top();
    int base = nav_arg() * VIEW_LINES, n = p->count(), row;
    lay_ctx_t x = { view_words, 0, 0, 0, NO_ICON, 0, 0 };

    view_line_y(&row);
    ui_fill(0, BODY_Y, DISPLAY_W, DISPLAY_H - BODY_Y, t->background);
    for (int i = 0; i < VIEW_LINES && base + i < n; i++) {
        memset(&s_vr, 0, sizeof s_vr);
        p->row(base + i, &s_vr);
        x.tone = s_vr.flags & R_OFF ? t->warn : t->text;
        lay_screen_draw(LS_INFO, &x, row * i);
    }
}

static void view_tick(void)
{
    static uint32_t last;
    const page_t *p = nav_top();
    static row_t r;
    int base = nav_arg() * VIEW_LINES, n = p->count();

    if (time_ms() - last < 500u)
        return;
    last = time_ms();
    for (int i = 0; i < VIEW_LINES; i++) {
        uint32_t h = 2166136261u;

        memset(&r, 0, sizeof r);
        if (base + i < n)
            p->row(base + i, &r);
        for (const char *s = r.value; *s; s++)
            h = (h ^ (uint8_t)*s) * 16777619u;
        for (const char *s = r.text; *s; s++)
            h = (h ^ (uint8_t)*s) * 16777619u;
        if (h != s_view_sig[i]) {
            int row, y = view_line_y(&row) + row * i;

            s_view_sig[i] = h;
            ui_invalidate(0, y - 15, DISPLAY_W - 1, y + 4);
        }
    }
}

static void view_enter(int first) { memset(s_view_sig, 0, sizeof s_view_sig); }

static int view_pages(void) { return (nav_top()->count() + VIEW_LINES - 1) / VIEW_LINES; }

static void view_act(int a, int i)
{
    int pg = nav_arg() + (a == A_DOWN ? 1 : a == A_UP ? -1 : 0), n = view_pages();
    const page_t *p = nav_top();

    if (n < 2 || (a != A_UP && a != A_DOWN))
        return;
    pg = (pg + n) % n;
    nav_pop();                            /* (the same viewer again on its new page) */
    nav_push(p, pg);
}

static void view_title(char *o, int cap, const char *name)
{
    if (view_pages() > 1)
        snprintf(o, (unsigned)cap, "%s  %d / %d", name, nav_arg() + 1, view_pages());
    else
        str_put(o, (unsigned)cap, name);
}

#define VIEWER(nm, ttl, ic, cnt, rw) \
    static void nm##_title(char *o, int cap) { view_title(o, cap, ttl); } \
    const page_t pg_##nm = { .name = #nm, .kind = PK_CUSTOM, .icon = ic, .keys = k_view, .title_fn = nm##_title, \
        .count = cnt, .row = rw, .act = view_act, .enter = view_enter, .draw = view_draw, .tick = view_tick }

static void pair(row_t *r, const char *l, const char *v) { str_put(r->text, sizeof r->text, l); str_put(r->value, sizeof r->value, v); }

/* Track info */
static int info_count(void) { return 7; }
static void info_row(int i, row_t *r)
{
    static const char *const l[] = { "Title", "Artist", "Album", "File", "Format", "Length", "Queue" };
    track_info_t ti;
    audio_status_t st;
    char v[64];

    audio_status(&st);
    player_get_track(&ti);
    v[0] = 0;
    switch (i) {
    case 0: str_put(v, sizeof v, N.seq ? N.title : ti.title); break;
    case 1: str_put(v, sizeof v, ti.artist[0] ? ti.artist : MINUS); break;
    case 2: str_put(v, sizeof v, ti.album[0] ? ti.album : MINUS); break;
    case 3: str_put(v, sizeof v, st.track.name); break;
    case 4: snprintf(v, sizeof v, "%s" DOT "%u bit" DOT "%u.%u kHz" DOT "%u ch", N.codec, (unsigned)st.track.bits,
                     (unsigned)(st.track.rate / 1000u), (unsigned)(st.track.rate % 1000u / 100u), (unsigned)st.track.channels); break;
    case 5: fmt_time(v, sizeof v, (uint32_t)(ti.duration_ms / 1000)); break;
    case 6: snprintf(v, sizeof v, "%u / %u", (unsigned)st.track.index + 1u, (unsigned)queue_count()); break;
    }
    pair(r, l[i], v);
}
VIEWER(info, "Track info", ICON_INFO, info_count, info_row);

/* About */
#ifdef OS_VERSION                         /* (a release: sim/Makefile VERSION=) */
#define OS_NAME "ECHO OS " OS_VERSION DOT
#else
#define OS_NAME "GILB"
#endif
static int about_count(void) { return 5; }
static void about_row(int i, row_t *r)
{
    char v[48];
    uint32_t s = time_ms() / 1000u;

    switch (i) {
    case 0: pair(r, "Firmware", OS_NAME " " __DATE__); break;
    case 1: pair(r, "Board", BOARD == BOARD_ECHO ? "SNOWSKY ECHO" : BOARD == BOARD_8G ? "8 GB (HIFIEC)" : "512 MB (MINIV)"); break;
    case 2: pair(r, "Battery", power_battery_text()); break;
    case 3: snprintf(v, sizeof v, "%u h %02u min", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u)); pair(r, "Uptime", v); break;
    case 4: pair(r, "Display", panel_io_path()); break;
    }
}
VIEWER(about, "About", ICON_INFO, about_count, about_row);

/* Battery (RECHO's Debug > Power page) */
static int batt_count(void) { return 6; }
static void batt_row(int i, row_t *r)
{
    const power_battery_t *b = power_battery();
    char v[48];

    v[0] = 0;
    switch (i) {
    case 0:
        if (b->mv)
            snprintf(v, sizeof v, "%u.%u %%" DOT "%u mV", b->pct10 / 10u, b->pct10 % 10u, b->mv);
        else
            snprintf(v, sizeof v, "measuring");
        pair(r, "Charge", v);
        break;
    case 1: pair(r, "Power", !b->vbus ? "battery" : b->full ? "cable, full" : "cable, charging"); break;
    case 2:
        if (b->rate_ok)
            snprintf(v, sizeof v, "%d mV/min", b->mv_min);
        else
            snprintf(v, sizeof v, b->vbus ? "on battery only" : "after 90 s");
        pair(r, "Rate", v);
        break;
    case 3:
        snprintf(v, sizeof v, "%d.%u" DOT "%d.%u" DOT "%d.%u", b->pct_h10[0] / 10,
                 (unsigned)(b->pct_h10[0] < 0 ? -b->pct_h10[0] : b->pct_h10[0]) % 10u, b->pct_h10[1] / 10,
                 (unsigned)(b->pct_h10[1] < 0 ? -b->pct_h10[1] : b->pct_h10[1]) % 10u, b->pct_h10[2] / 10,
                 (unsigned)(b->pct_h10[2] < 0 ? -b->pct_h10[2] : b->pct_h10[2]) % 10u);
        pair(r, "%/h 1, 5, 30 min", v);
        break;
    case 4:
        if (b->left_min)
            snprintf(v, sizeof v, "%u h %02u min", b->left_min / 60u, b->left_min % 60u);
        else
            snprintf(v, sizeof v, "not yet");
        pair(r, "Time left", v);
        break;
    case 5:
        snprintf(v, sizeof v, "A %u MHz" DOT "B %u MHz", (unsigned)(clock_core_hz() / 1000000u),
                 (unsigned)(clock_core_b_hz() / 1000000u));
        pair(r, "Clocks", v);
        break;
    }
}
VIEWER(batt, "Battery", ICON_CHARGE, batt_count, batt_row);

/* Diagnostics (Developer): ap_ui.c's numbers */
VIEWER(diag, "Diagnostics", ICON_BUG, ap_diag_count, ap_diag_row);

/* The USB disk session (ap_ui.c pushes it, then the session holds the loop) */
static int disk_count(void) { return 4; }
static void disk_row(int i, row_t *r)
{
    static const char *const l[][2] = { { "Status", "Connected to a computer" }, { "", "" },
                                        { "To finish", "eject on the computer" }, { "", "or press POWER here" } };
    pair(r, l[i][0], l[i][1]);
}
const page_t pg_usbdisk = { .name = "usbdisk", .kind = PK_CUSTOM, .icon = ICON_USB, .keys = k_session,
    .title = "USB disk", .count = disk_count, .row = disk_row, .draw = view_draw };

/* ---- Settings (groups of rows that are data) --------------------------------------------------- */

enum { S_CYCLE, S_CHOICE, S_SLIDER, S_THEME, S_OPEN, S_DO, S_INFO, S_LOOK, S_LAYOUT, S_FONT };   /* (from S_LAYOUT on: g_lay_names' lists) */
typedef struct {
    uint8_t icon, kind, n, def;
    const char *label;
    uint8_t *field;
    const char *const *names;
    void (*fn)(void);                     /* S_DO: what it does (from the main loop); others: apply */
    const page_t *open;                   /* S_OPEN */
    uint8_t arg, cable;                   /* S_OPEN's argument; cable: greyed without the cable */
} set_t;

extern const page_t pg_eq;
static void apply_play(void) { queue_set_mode(g_cfg.play); }
static void open_eq(void) { nav_push(&pg_eq, 0); }
void ap_eq(int a, int i);                /* startup/ap_ovl.c */
static void open_hp(void);
static void apply_eq(void)
{
    if (g_cfg.eq == 8)                     /* Headphone: its file read (core B told), then the files' list */
        ap_eq(-3, 0), ap_later(open_hp);
    audio_eq();
    if (g_cfg.eq == 7)                     /* Custom: its bands, once the list has closed */
        ap_later(open_eq);
}
static void apply_bright(void) { power_brightness_changed(); }
static void restore_q(void);

/* Display > Refresh themes: GILB/THEMES/ (in Retro, GILB/THEMES/RETRO/) read again (a theme added or edited on the PC); the current
 * theme found again by its name and loaded again (its new colours), else Classic. */
/* The Theme setting of the Look that is on: Modern's and Retro's are two lists and two settings
 * (theme/theme.h theme_set_look; theme=, retro_theme=). One that cannot be had: its list's first. */
static uint8_t *theme_sel(void) { return g_cfg.look ? &g_cfg.retro_theme : &g_cfg.theme; }

void theme_apply(void)
{
    g_lay_key = -1, g_lscr_id = 0;                       /* the Look's layout parsed again (or before the next list) */
    ap_lay_load();
    theme_set_look(g_cfg.look);
    if (theme_load_index(*theme_sel()) != 0)
        theme_load_index(0);
}

/* a button's "Next theme": the Look's next one, kept */
static void look_set(void)
{
    theme_apply();
    frame_invalidate();
    ui_invalidate_all();
}

static void theme_next(void)
{
    *theme_sel() = (uint8_t)((*theme_sel() + 1u) % (unsigned)theme_count());
    look_set();
    config_save_later();
    nav_toast(ICON_SUN, TOAST_TEXT, "Theme: %s", theme_name(*theme_sel()) ? theme_name(*theme_sel()) : "");
}

/* Display > Layout: the Look that is on's (g_cfg.layout[look]): Built-in, or a GILB/LAYOUTS/ file, listed
 * when the picker opens (the lay overlay reads the folder). */
char g_lay_names[LAY_FILES + 1][LAY_NAME];   /* (also the Headphone EQ's list: ui/eq_page.c) */
uint8_t g_lay_cnt, g_lay_pick;
uint8_t g_lay_own;                       /* (ui/layout.h: set by the lay overlay) */

static void lay_list(int fonts)
{
    int r = ap_lay_scan(g_lay_names, (LAY_FILES + 1) | fonts);   /* (no overlay: an empty list) */

    g_lay_cnt = (uint8_t)(r > 0 ? r : 0);
    g_lay_pick = (uint8_t)(r > 0 ? r >> 8 : 0);
}

#if PANEL_ECHO
static void font_pick(void)               /* Display > Font: g_lay_pick, from the list */
{
    str_put(g_cfg.font, sizeof g_cfg.font, g_lay_pick ? g_lay_names[g_lay_pick] : "");
    text_font_apply();
    look_set();
}
#endif

static const set_t *s_edit;              /* (the choice list's setting: below) */
extern const page_t pg_choice;
/* EQ > Headphone: GILB/EQ/'s files (Echo Library writes them) in the Layout picker's list */
/* (the list, the pick and its toasts: ui/eq_page.c eq_file, in the usbout overlay) */
static void hp_apply(void) { ap_eq(-4, 0); }
static const set_t k_hp = { ICON_EQ, S_LAYOUT, 0, 0, "Headphone", &g_lay_pick, 0, hp_apply };

static void open_hp(void)
{
    ap_eq(-2, 0);
    if (g_lay_cnt) {
        s_edit = &k_hp;
        nav_push(&pg_choice, 0);
    }
}

static void lay_apply(void)
{
    char *cur = g_cfg.layout[g_cfg.look ? 1 : 0];

    cur[0] = 0;
    if (g_lay_pick && g_lay_pick < g_lay_cnt)
        memcpy(cur, g_lay_names[g_lay_pick], LAY_NAME);
    g_lay_key = -1, g_lscr_id = 0;
    ap_lay_load();
    frame_invalidate();                       /* (parsed again at the next draw) */
}

/* Display > Look (the user's plan, 2026-11-30): Modern, Retro, then the bundles on the player: a theme of
 * either Look with a layout file of its own name (as GILB's Land saves one; ui/layout.c then brings that
 * layout with the theme, rule A). Picking a bundle sets the Look its theme belongs to and that theme; the
 * list previews as the cursor moves and BACK puts all back, as the Theme list does. Picking Modern or Retro
 * while a bundle of that Look is on goes to the Look's first theme: out of the bundle. Entry e: 0 Modern,
 * 1 Retro, 2.. s_bun[e - 2] = look << 7 | the theme's index in that Look's list. */
static uint8_t s_bun[LAY_FILES], s_bun_n, s_look0, s_th0[2];

static void look_list(void)
{
    s_bun_n = 0;
    lay_list(0);                          /* (GILB/LAYOUTS/'s names: g_lay_names[1..]) */
    for (int r = 0; r < 2; r++)
        for (int i = 0; theme_name_look(r, i) && i < 0x80 && s_bun_n < LAY_FILES; i++)
            for (int k = 1; k < g_lay_cnt; k++)
                if (!strcasecmp(theme_name_look(r, i), g_lay_names[k])) {
                    s_bun[s_bun_n++] = (uint8_t)(r << 7 | i);
                    break;
                }
}

static int bundle_of(int look, int theme)   /* its entry, or 0 */
{
    for (int k = 0; k < s_bun_n; k++)
        if (s_bun[k] == (uint8_t)(look << 7 | theme))
            return k + 2;
    return 0;
}

static void look_pick(int e)
{
    g_cfg.theme = s_th0[0], g_cfg.retro_theme = s_th0[1];   /* (from what was on: a preview changes nothing else) */
    if (e < 2) {
        g_cfg.look = (uint8_t)e;
        if (bundle_of(e, *theme_sel()))
            *theme_sel() = 0;
    } else {
        g_cfg.look = (uint8_t)(s_bun[e - 2] >> 7);
        *theme_sel() = (uint8_t)(s_bun[e - 2] & 0x7Fu);
    }
    look_set();
}

static void theme_refresh(void)
{
    char nm[THEME_NAME_MAX];
    int n, i;
#if PANEL_ECHO
    int got = fs_exists("/SD/GILB") > 0 ? ap_lay_import() : 0;   /* (GILB/ on the card: copied to Internal) */
#endif

    str_put(nm, sizeof nm, theme_name(*theme_sel()) ? theme_name(*theme_sel()) : "");
    n = theme_rescan();
    g_lay_key = -1, g_lscr_id = 0;                       /* (and the layout file: read again at the next draw) */
    i = theme_index(nm);

    *theme_sel() = (uint8_t)(i < 0 ? 0 : i);
    theme_apply();
    config_save_later();
#if PANEL_ECHO
    if (got) {
        nav_toast(got >> 8 ? ICON_WARN : ICON_CHECK, got >> 8 ? TOAST_WARN : TOAST_TEXT,
                  got >> 8 ? "New: %d, not usable: %d" : "New: %d from the card", got & 255, got >> 8);
        return;
    }
#endif
    nav_toast(ICON_CHECK, TOAST_TEXT, "Themes: %d", n);
}
extern const page_t pg_restore;

static const char *const n_resume[] = { "Off", "Folder", "Last track" };
static const char *const n_show[] = { "File names", "Tags" };
static const char *const n_screen[] = { "10 s", "30 s", "1 min", "5 min", "Never" };
static const char *const n_auto[] = { "5 min", "15 min", "30 min", "Never" };
static const char *const n_offon[] = { "Off", "On" };
#if PANEL_ECHO
static const char *const n_onoff[] = { "On", "Off" };
static const char *const n_anim[] = { "On", "Titles only", "Cursor only", "Off" };
static const char *const n_view[] = { "Cover", "Lyrics", "Up next", "Spectrum" };
static const char *const n_filter[] = { "Fast roll-off", "Fast, phase-comp.", "Slow roll-off", "Slow, phase-comp.", "None (NOS)" };
static const char *const n_gain[] = { "Low", "High" };
void audio_dac_options(void);              /* audio/audio.c */
static const char *const n_step[] = { "1 dB", "2 dB", "3 dB" };
static const char *const n_limit[] = { "Off", MINUS "10 dB", MINUS "20 dB", MINUS "30 dB" };
static void apply_limit(void)
{
    int top = -10 * g_cfg.show[SH_LIMIT];

    if (bt_state() != BT_CONNECTED && player_get_volume() > top)
        player_set_volume(top);
}
#endif
static const char *const n_cpu[] = { "Auto", "Max" };
static const char *const n_usb[] = { "Ask", "USB disk", "USB DAC", "Charge only" };
static const char *const n_vbus[] = { "Port", BOARD == BOARD_ECHO ? "GPIO2.0" : "GPIO2.1" };
static const char *const n_dacp[] = { "Battery", "Charge", "Power only" };
static void apply_dacp(void)          /* boards whose charging cannot be switched off (the 8 GB, one of the
                                       * 512 MB boards): it stays Charge, shown as such (testers, 2026-11-29) */
{
    if (!board_usb_switchable())
        g_cfg.dac_charge = CFG_DAC_CHARGE;
}
static const char *const n_rg[] = { "Off", "Track", "Album" };
static const char *const n_clock[] = { "12-hour", "24-hour", "Off" };
static const char *const n_grid[] = { "Cover & year", "Cover, name & year" };
static const char *const n_look[] = { "Modern", "Retro" };
/* -- library (one block: docs/MERGE_NOTES_library.md) -- */
static const char *const n_libdata[] = { "SD card", "Internal" };
static void apply_libdata(void) { g_lib.data = g_cfg.libdata; ap_lib_data_changed(); }
/* -- end library -- */

static const set_t g_root[] = {
    { ICON_PLAY, S_OPEN, 0, 0, "Playback", 0, 0, 0, &pg_set, G_PLAYBACK },
    { ICON_SUN, S_OPEN, 0, 0, "Display", 0, 0, 0, &pg_set, G_DISPLAY },
    { ICON_CHIP, S_OPEN, 0, 0, "Buttons", 0, 0, 0, &pg_set, G_KEYS },
    { ICON_POWER, S_OPEN, 0, 0, "Power", 0, 0, 0, &pg_set, G_POWER },
    { ICON_USB, S_OPEN, 0, 0, "USB", 0, 0, 0, &pg_set, G_USB },
    { ICON_BT, S_OPEN, 0, 0, "Bluetooth", 0, 0, 0, &pg_bt, 0 },
    { ICON_INFO, S_OPEN, 0, 0, "System", 0, 0, 0, &pg_set, G_SYSTEM },
};
static const set_t g_playback[] = {
    { ICON_REPEAT, S_CYCLE, 4, Q_NORMAL, "Play mode", &g_cfg.play, k_modes, apply_play },
    { ICON_PLAY, S_CYCLE, 3, CFG_RESUME_FOLDER, "Resume at power-on", &g_cfg.resume, n_resume },
    { ICON_NOTE, S_CYCLE, 2, 1, "Show", &g_cfg.tags, n_show },
    /* the EQ (coreb/eq.h): stock's list, applied as it is picked (crossfaded on core B); Custom opens
     * its bands */
    { ICON_EQ, S_CHOICE, 9, 0, "EQ", &g_cfg.eq, g_eq_names, apply_eq },
    /* the tags' ReplayGain, on core B: applied at once (audio_shared.h rg_src) */
    { ICON_SPEAKER, S_CYCLE, 3, 0, "ReplayGain", &g_cfg.rg, n_rg },
#if PANEL_ECHO
    { ICON_EQ, S_CYCLE, 5, 0, "Digital filter", &g_cfg.show[SH_FILTER], n_filter, audio_dac_options },
    { ICON_SPEAKER, S_CYCLE, 2, 0, "Gain", &g_cfg.show[SH_GAIN], n_gain, audio_dac_options },
    { ICON_SPEAKER, S_CYCLE, 3, 0, "Volume step", &g_cfg.show[SH_STEP], n_step },
    { ICON_SPEAKER, S_CYCLE, 4, 0, "Volume limit", &g_cfg.show[SH_LIMIT], n_limit, apply_limit },
#endif
    { ICON_LIBRARY, S_CYCLE, 2, LIB_DATA_SD, "Library data", &g_cfg.libdata, n_libdata, apply_libdata },   /* library */
};
static const set_t g_display[] = {
    { ICON_SUN, S_LOOK, 2, 0, "Look", &g_cfg.look, n_look, look_set },   /* Modern, Retro (ui/retro.c), or a bundle */
    { ICON_SUN, S_THEME, 0, 0, "Theme", &g_cfg.theme, 0, theme_apply },
    { ICON_SUN, S_LAYOUT, 0, 0, "Layout", &g_lay_pick, 0, lay_apply },   /* (docs/LAYOUTS.md) */
#if PANEL_ECHO
    { ICON_SUN, S_FONT, 0, 0, "Font", &g_lay_pick, 0, font_pick },
#endif
    { ICON_UPDATE, S_DO, 0, 0, PANEL_ECHO ? "Look for new themes" : "Refresh themes", 0, 0, theme_refresh },   /* (RECHORD/THEMES/: theme/theme_store.c) */
    { ICON_SUN, S_SLIDER, 8, 8, "Brightness", &g_cfg.brightness, 0, apply_bright },
    { ICON_MOON, S_CHOICE, 5, 1, "Screen off after", &g_cfg.screen_off, n_screen },
    /* the time in the header; set from Echo Library (services/clock_set.c) */
    { ICON_INFO, S_CYCLE, 3, CFG_CLOCK_12, "Clock", &g_cfg.clock, n_clock },
    { ICON_CLOCK, S_CYCLE, 2, 1, "Idle screen", &g_cfg.idle, n_offon },   /* (ui/idle.c: the clock while nothing plays) */
#if PANEL_ECHO
    { ICON_SPECTRUM, S_CYCLE, 2, 0, "Live spectrum", &g_cfg.show[SH_LIVE], n_onoff, look_set },   /* (np_live()) */
    { ICON_SUN, S_CYCLE, 4, 0, "Animations", &g_cfg.show[SH_ANIM], n_anim },   /* (ui/nav.c anim_tick) */
    { ICON_NOTE, S_CYCLE, 4, 0, "Now Playing shows", &g_cfg.show[SH_VIEW], n_view, ap_npx_first },
    { ICON_HOME, S_OPEN, 0, 0, "Home shows", 0, 0, 0, &pg_set, G_HOME },
#endif
#if PANEL_ECHO
    { ICON_ALBUM, S_CYCLE, 2, 0, "Songs' covers", &g_cfg.show[SH_COVERS], n_onoff },   /* (services/cover.h) */
#endif
    { ICON_ALBUM, S_CYCLE, 2, PANEL_ECHO, "Album grid", &g_cfg.grid, n_grid },   /* (Library > Albums: ui/nav.c) */
};
#if PANEL_ECHO
#define HOME(i, ic, nm) { ic, S_CYCLE, 2, 0, nm, &g_cfg.show[SH_HOME + (i) - H_LIB], n_onoff }
static const set_t g_home[] = {
    HOME(H_LIB, ICON_LIBRARY, "Library"), HOME(H_QUEUE, ICON_QUEUE, "Queue"), HOME(H_BT, ICON_BT, "Bluetooth"),
    HOME(H_USB, ICON_USB, "USB"), HOME(H_GAMES, ICON_GAMEPAD, "Games"),
};
#endif
/* which volume key moves up in lists, which turns the volume up (ui/nav.h nav_kmap) */
static const char *const n_vkey[] = { "VOL+", "VOL" MINUS };
static const char *const n_hold[] = { "Short", "Normal", "Long" };
static const char *const n_scroll[] = { "Slow", "Normal", "Fast" };
#if PANEL_ECHO
#define BACK_NAME "RETURN"                /* (as FiiO's guide calls the ECHO's) */
#else
#define BACK_NAME "BACK"
#endif
static void buttons_reset(void)
{
    memcpy(g_cfg.btn, g_btn_def, sizeof g_cfg.btn);
    g_cfg.keys_list = RECHORD_LISTS_REVERSED;
    g_cfg.keys_vol = RECHORD_VOLUME_SWAPPED;
    g_cfg.hold = g_cfg.scroll = 1;
    config_save_later();
    ui_invalidate_all();
    nav_toast(ICON_CHECK, TOAST_TEXT, "Buttons: as they came");
}
/* a press or a hold: any of BA_*; the menus' PLAY hold also "what the list does" (BA_ROW) */
#define BTN(i, ic, nm) { ic, S_CHOICE, (i) == BTN_M_PLAY_HOLD ? BA_N + 1 : BA_N, 0, nm, &g_cfg.btn[i], g_ba_names, nav_keys_changed }
static const set_t g_knp[] = {            /* in BTN_*'s order (set_row, set_act) */
    BTN(BTN_UP, ICON_SPEAKER, "VOL+ press"), BTN(BTN_UP_HOLD, ICON_SPEAKER, "VOL+ hold"),
    BTN(BTN_DN, ICON_SPEAKER, "VOL" MINUS " press"), BTN(BTN_DN_HOLD, ICON_SPEAKER, "VOL" MINUS " hold"),
    BTN(BTN_PLAY, ICON_PLAY, "PLAY press"), BTN(BTN_PLAY_HOLD, ICON_PLAY, "PLAY hold"),
    BTN(BTN_PLAY2, ICON_PLAY, "PLAY twice"), BTN(BTN_PLAY3, ICON_PLAY, "PLAY 3 times"),
    BTN(BTN_MENU, ICON_GEAR, "MENU press"), BTN(BTN_MENU_HOLD, ICON_GEAR, "MENU hold"),
    BTN(BTN_BACK, ICON_PREV, BACK_NAME " press"), BTN(BTN_BACK_HOLD, ICON_PREV, BACK_NAME " hold"),
};
static const set_t g_kmenu[] = {
    BTN(BTN_M_MENU, ICON_GEAR, "MENU press"), BTN(BTN_M_MENU_HOLD, ICON_GEAR, "MENU hold"),
    BTN(BTN_M_BACK_HOLD, ICON_PREV, BACK_NAME " hold"), BTN(BTN_M_PLAY_HOLD, ICON_PLAY, "PLAY hold"),
};
static const set_t g_keys[] = {
    { ICON_NOTE, S_OPEN, 0, 0, "While playing", 0, 0, 0, &pg_set, G_KNP },
    { ICON_LIBRARY, S_OPEN, 0, 0, "In menus", 0, 0, 0, &pg_set, G_KMENU },
    { ICON_CHIP, S_CYCLE, 2, RECHORD_LISTS_REVERSED, "Up in lists", &g_cfg.keys_list, n_vkey },
    { ICON_SPEAKER, S_CYCLE, 2, RECHORD_VOLUME_SWAPPED, "Volume up", &g_cfg.keys_vol, n_vkey },
    { ICON_CLOCK, S_CYCLE, 3, 1, "Hold time", &g_cfg.hold, n_hold },
    { ICON_CHIP, S_CYCLE, 3, 1, "Scroll speed", &g_cfg.scroll, n_scroll },
    { ICON_UPDATE, S_DO, 0, 0, "Reset the buttons", 0, 0, buttons_reset },
};
extern const page_t pg_batt, pg_about, pg_diag, pg_dev;
static const set_t g_power[] = {
#if PANEL_ECHO
    { ICON_MOON, S_DO, 0, 0, "Sleep timer", 0, 0, sleep_next },
#endif
    { ICON_MOON, S_CHOICE, 4, 1, "Auto power off", &g_cfg.auto_off, n_auto },
    { ICON_CHARGE, S_OPEN, 0, 0, "Battery", 0, 0, 0, &pg_batt },
    { ICON_CHIP, S_CYCLE, 2, 0, "CPU clock", &g_cfg.cpu, n_cpu },
};
static const set_t g_usb[] = {
    { ICON_USB, S_DO, 0, 0, "USB disk", 0, 0, ap_usb_disk, 0, 0, 1 },
    { ICON_DAC, S_DO, 0, 0, "USB DAC", 0, 0, ap_usb_dac, 0, 0, 1 },
    { ICON_USB, S_CHOICE, 4, CFG_USB_ASK, "On cable connect", &g_cfg.usb, n_usb },
    { ICON_USBC, S_CYCLE, 2, 0, "USB-C earphones", &g_cfg.usb_out, n_offon },
    { ICON_USBC, S_CYCLE, 2, 0, "USB-C power", &g_cfg.usb_vbus, n_vbus },
    { ICON_CHARGE, S_CYCLE, 3, CFG_DAC_BATTERY, "DAC power", &g_cfg.dac_charge, n_dacp, apply_dacp },
};
static const set_t g_system[] = {
    { ICON_UPDATE, S_DO, 0, 0, "Firmware update", 0, 0, ap_update },
    { ICON_GEAR, S_DO, 0, 0, "Restore defaults", 0, 0, restore_q },
    { ICON_CHECK, S_DO, 0, 0, "Self-test", 0, 0, ap_self_test },
    { ICON_INFO, S_OPEN, 0, 0, "About", 0, 0, 0, &pg_about },
    { ICON_BUG, S_OPEN, 0, 0, "Developer", 0, 0, 0, &pg_set, G_DEV },
};
static const set_t g_dev[] = {
    { ICON_BUG, S_OPEN, 0, 0, "Diagnostics", 0, 0, 0, &pg_diag },
    { ICON_DAC, S_DO, 0, 0, "DAC test", 0, 0, ap_dac_test },
    { ICON_USB, S_DO, 0, 0, "USB console", 0, 0, ap_usb_console },
    { ICON_USBC, S_DO, 0, 0, "USB-C probe", 0, 0, ap_usb_probe },
    { ICON_USB, S_DO, 0, 0, "USB detect", 0, 0, ap_usb_detect },
    { ICON_BT, S_DO, 0, 0, "BT listen (test)", 0, 0, ap_bt_listen },
    { ICON_CHIP, S_INFO, 0, 0, "Keys" },
    { ICON_INFO, S_CYCLE, 2, 0, "Debug strip", &g_cfg.strip, n_offon },
    { ICON_SD, S_DO, 0, 0, "SD card test", 0, 0, ap_sd_test },   /* (above HIFI probe: m40, m32 count up) */
    { ICON_CHIP, S_DO, 0, 0, "HIFI probe (test)", 0, 0, ap_hifi_probe },   /* (Panel TE stays last: m32) */
    { ICON_SUN, S_DO, 0, 0, "Panel TE (test)", 0, 0, ap_te_probe },
};
#define ROWS(t) (uint8_t)(sizeof t / sizeof t[0])   /* (from the table: two branches adding a row each
                                                    * to one literal count left one unreachable) */
static const struct { const char *title; uint8_t icon, n; const set_t *rows; } k_groups[] = {
    { "Settings", ICON_GEAR, ROWS(g_root), g_root }, { "Playback", ICON_PLAY, ROWS(g_playback), g_playback },
    { "Display", ICON_SUN, ROWS(g_display), g_display }, { "Power", ICON_POWER, ROWS(g_power), g_power },
    { "USB", ICON_USB, ROWS(g_usb), g_usb }, { "System", ICON_INFO, ROWS(g_system), g_system },
    { "Developer", ICON_BUG, ROWS(g_dev), g_dev }, { "Buttons", ICON_CHIP, ROWS(g_keys), g_keys },
    { "While playing", ICON_CHIP, ROWS(g_knp), g_knp }, { "In menus", ICON_CHIP, ROWS(g_kmenu), g_kmenu },
#if PANEL_ECHO
    { "Home shows", ICON_HOME, ROWS(g_home), g_home },
#endif
};
#define GRP (k_groups[nav_arg() < ROWS(k_groups) ? nav_arg() : 0])

/* A row's name: with "Volume up" set to the other key, the two VOL keys' rows trade names. */
static const char *set_label(const set_t *s)
{
    return s >= g_knp && s < g_knp + 4 && g_cfg.keys_vol ? g_knp[(s - g_knp) ^ 2].label : s->label;
}
static int set_def(const set_t *s)
{
    return s->field >= g_cfg.btn && s->field < g_cfg.btn + BTN_N ? g_btn_def[s->field - g_cfg.btn] : s->def;
}

static const set_t *s_edit;              /* the setting a choice list / the slider edits */
static uint8_t s_orig;

static const char *set_value(const set_t *s, char *b, int cap)
{
    b[0] = 0;
    switch (s->kind) {
    case S_CYCLE:
    case S_CHOICE:
        if (s->fn == apply_dacp && !board_usb_switchable())
            return "Always charges";   /* (what this board does, whatever is saved; the toast too) */
        return s->names[*s->field < s->n ? *s->field : 0];
    case S_SLIDER:
        snprintf(b, (unsigned)cap, "%u / %u", *s->field, s->n);
        return b;
    case S_THEME:
        return theme_name(*theme_sel()) ? theme_name(*theme_sel()) : "";
    case S_LOOK:                          /* (a bundle on: its name; g_lay_own, ui/layout.c) */
        return g_lay_own && theme_name(*theme_sel()) ? theme_name(*theme_sel()) : n_look[g_cfg.look ? 1 : 0];
    case S_LAYOUT: {
        const char *l = g_cfg.layout[g_cfg.look ? 1 : 0];

        if (g_lay_own && theme_name(*theme_sel()))
            return theme_name(*theme_sel());   /* (the layout in use: the bundle's own, ui/layout.c rule A) */
        return l[0] ? l : "Built-in";
    }
#if PANEL_ECHO
    case S_FONT:
        return g_cfg.font[0] ? g_cfg.font : "Standard";
#endif
    case S_INFO:
        return ap_keys_text();
    }
    if (s->open == &pg_set && s->arg == G_DISPLAY)
        return theme_name(*theme_sel());
    if (s->open == &pg_set && s->arg == G_USB)
        return n_usb[g_cfg.usb & 3u];
    if (s->open == &pg_set && s->arg == G_POWER) {
        snprintf(b, (unsigned)cap, "%u %%", power_battery()->pct10 / 10u);
        return b;
    }
    if (s->open == &pg_bt)
        return bt_state_text(bt_state());
#if PANEL_ECHO
    if (s->fn == sleep_next)
        return sleep_text(b, cap);
#endif
    return b;
}

static int set_count(void) { return GRP.n; }

static void set_row(int i, row_t *r)
{
    const set_t *s = &GRP.rows[i];
    char b[48];

    r->id = (uint16_t)i;
    r->icon = s->icon;
    str_put(r->text, sizeof r->text, set_label(s));
    str_put(r->value, sizeof r->value, set_value(s, b, sizeof b));
    if (s->kind != S_CYCLE && s->kind != S_INFO)
        r->flags = R_CHEV;
    if (s->cable && !ap_cable()) {
        r->flags = R_OFF;
        snprintf(r->value, sizeof r->value, "no cable");
    }
}

static void set_title(char *o, int cap) { str_put(o, (unsigned)cap, GRP.title); }

extern const page_t pg_choice, pg_slider;

static void set_act(int a, int i)
{
    const set_t *s = &GRP.rows[i];
    char b[48];

    if (a == A_OPEN_HOLD) {               /* DEFAULT */
        if (!s->field)
            return;
        *(s->kind == S_THEME ? theme_sel() : s->field) = (uint8_t)set_def(s);
        if (s->kind == S_THEME)
            theme_load_index(s->def), frame_invalidate(), ui_invalidate_all();
        if (s->fn)
            s->fn();
        config_save_later();
        nav_toast(ICON_CHECK, TOAST_TEXT, "%s: %s (default)", set_label(s), set_value(s, b, sizeof b));
        list_row_changed(i);
        return;
    }
    if (a != A_OPEN)
        return;
    log_printf("ui: row %s", s->label);
    if (s->cable && !ap_cable()) {
        nav_toast(ICON_USB, TOAST_WARN, "Connect the cable first");
        return;
    }
    switch (s->kind) {
    case S_CYCLE:
        if (s->field == &g_cfg.play)
            player_cycle_mode();
        else
            *s->field = (uint8_t)((*s->field + 1u) % s->n);
        if (s->fn && s->field != &g_cfg.play)
            s->fn();
        config_save_later();
        nav_toast(s->icon, TOAST_TEXT, "%s: %s", s->label, set_value(s, b, sizeof b));
        list_row_changed(i);
        break;
    case S_LOOK:
        look_list();
        s_edit = s;
        nav_push(&pg_choice, 0);
        break;
    case S_FONT:
    case S_LAYOUT:
        lay_list(s->kind == S_FONT ? LAY_FONTS : 0);
        /* fall through */
    case S_CHOICE:
    case S_THEME:
        s_edit = s;
        nav_push(&pg_choice, 0);
        break;
    case S_SLIDER:
        s_edit = s;
        nav_push(&pg_slider, 0);
        break;
    case S_OPEN:
        nav_push(s->open, s->arg);
        break;
    case S_DO:
        ap_later(s->fn);
        break;
    }
}

static int set_hold(int i)
{
    return np_loaded() || GRP.rows[i < GRP.n ? i : 0].field;
}

const page_t pg_set = {
    .name = "settings", .kind = PK_LIST, .icon = ICON_GEAR, .live = 1, .keys = k_menu, .title_fn = set_title,
    .count = set_count, .row = set_row, .act = set_act, .hold = set_hold,
};

/* The choice list: radio marks, the cursor on the current value; the theme previews as it moves. */
static int s_preview = -1;

static int ch_count(void)
{
    return s_edit->kind == S_THEME ? theme_count() : s_edit->kind >= S_LAYOUT ? g_lay_cnt :
           s_edit->kind == S_LOOK ? 2 + s_bun_n : s_edit->n;
}

static void ch_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->flags = R_RADIO | (i == s_orig ? R_ON : 0);
    str_put(r->text, sizeof r->text, s_edit->kind == S_THEME ? theme_name(i) :
             s_edit->kind >= S_LAYOUT ? g_lay_names[i] :
             s_edit->kind == S_LOOK && i >= 2 ? theme_name_look(s_bun[i - 2] >> 7, s_bun[i - 2] & 0x7F) : s_edit->names[i]);
}

static void ch_title(char *o, int cap) { str_put(o, (unsigned)cap, set_label(s_edit)); }

static void ch_enter(int first)
{
    if (first) {
        s_orig = *(s_edit->kind == S_THEME ? theme_sel() : s_edit->field);
        if (s_edit->kind == S_LOOK) {    /* (the entry on, and all a preview can change) */
            s_look0 = g_cfg.look, s_th0[0] = g_cfg.theme, s_th0[1] = g_cfg.retro_theme;
            s_orig = (uint8_t)bundle_of(g_cfg.look, *theme_sel());
            if (!s_orig)
                s_orig = g_cfg.look ? 1u : 0u;
        }
        s_preview = s_orig;
        nav_set_cursor(s_orig);
    }
}

static void ch_tick(void)
{
    if (s_edit->kind == S_LOOK && nav_cursor() != s_preview) {
        s_preview = nav_cursor();
        look_pick(s_preview);             /* the whole bundle: its Look, theme and layout */
    }
#if PANEL_ECHO
    if (s_edit->kind == S_FONT && nav_cursor() != s_preview) {
        g_lay_pick = (uint8_t)(s_preview = nav_cursor());
        font_pick();                      /* (its list in its own letters) */
    }
#endif
    if (s_edit->kind == S_THEME && nav_cursor() != s_preview) {
        s_preview = nav_cursor();
        theme_load_index(s_preview);      /* the whole screen in that theme (one full frame) */
        ui_invalidate_all();
    }
}

static void ch_act(int a, int i)
{
    if (a == A_OPEN && s_edit->kind == S_LOOK) {
        look_pick(i);
        config_save_later();
    } else if (a == A_OPEN) {
        *(s_edit->kind == S_THEME ? theme_sel() : s_edit->field) = (uint8_t)i;
        if (s_edit->fn)
            s_edit->fn();
        config_save_later();
    } else if (a == A_CANCEL && s_edit->kind == S_LOOK) {
        g_cfg.look = s_look0, g_cfg.theme = s_th0[0], g_cfg.retro_theme = s_th0[1];
        look_set();
        config_save_later();              /* (one that was only shown may have been saved with something else) */
#if PANEL_ECHO
    } else if (a == A_CANCEL && s_edit->kind == S_FONT) {
        g_lay_pick = (uint8_t)s_orig;
        font_pick();
        config_save_later();
#endif
    } else if (a == A_CANCEL && s_edit->kind == S_THEME) {
        theme_apply();                    /* (s_orig: the setting is still it) */
    } else if (a != A_CANCEL) {
        return;
    }
    nav_pop();
}

const page_t pg_choice = {
    .name = "choice", .kind = PK_LIST, .icon = ICON_GEAR, .keys = k_choice, .title_fn = ch_title,
    .count = ch_count, .row = ch_row, .act = ch_act, .enter = ch_enter, .tick = ch_tick,
};

/* The slider (2.2 E), from the layout's [slider]: its label, value, level, min / max, a note. */
static const char *sl_words(const lay_el_t *e, char *b, int cap)
{
    unsigned hi = s_edit->n;

    switch (e->field) {
    case LF_LABEL: return s_edit->label;
    case LF_VALUE: snprintf(b, (unsigned)cap, "%u / %u", *s_edit->field, hi); break;
    case LF_MIN: return "1";
    case LF_MAX: snprintf(b, (unsigned)cap, "%u", hi); break;
    case LF_NOTE: snprintf(b, (unsigned)cap, "Changes apply as you press. CANCEL restores %u / %u.", s_orig, hi); break;
    case LF_RESTORE: snprintf(b, (unsigned)cap, "CANCEL restores %u / %u", s_orig, hi); break;
    default: return "";
    }
    return b;
}

static void sl_draw(void)
{
    lay_ctx_t x = { sl_words, *s_edit->field, 1, s_edit->n, NO_ICON, 0, T->text };

    ui_fill(0, BODY_Y, DISPLAY_W, DISPLAY_H - BODY_Y, T->background);
    lay_screen_draw(LS_SLIDER, &x, 0);
}

static void sl_enter(int first)
{
    if (first)
        s_orig = *s_edit->field;
}

static void sl_act(int a, int i)
{
    int v = *s_edit->field;

    switch (a) {
    case A_VOL_UP:
    case A_VOL_DN:
        v += a == A_VOL_UP ? 1 : -1;
        v = v < 1 ? 1 : v > s_edit->n ? s_edit->n : v;
        break;
    case A_DEFAULT:
        v = s_edit->def;
        break;
    case A_CANCEL:
        v = s_orig;
        /* fall through */
    case A_DONE:
        *s_edit->field = (uint8_t)v;
        if (s_edit->fn)
            s_edit->fn();
        config_save_later();
        nav_pop();
        return;
    default:
        return;
    }
    if (v != *s_edit->field) {
        *s_edit->field = (uint8_t)v;
        if (s_edit->fn)
            s_edit->fn();
        ui_invalidate(0, BODY_Y, DISPLAY_W - 1, DISPLAY_H - 1);   /* (the layout's: anywhere) */
    }
}

static void sl_title(char *o, int cap) { str_put(o, (unsigned)cap, s_edit->label); }

const page_t pg_slider = {
    .name = "slider", .kind = PK_CUSTOM, .icon = ICON_SUN, .keys = k_slider, .title_fn = sl_title,
    .act = sl_act, .enter = sl_enter, .draw = sl_draw,
};

/* Settings > Playback > EQ > Custom: ten bands, a bar each; VOL+/VOL- the band's gain (-12..+12 dB),
 * PLAY the next band, PLAY held the band to 0 dB. Each change is heard at once. Its code is
 * ui/eq_page.c, in an overlay (startup/ap_ovl.c ap_eq). */
static const keydef_t k_eqed[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP },
    { KEY_VOL_DN, IG_DOWN, A_VOL_DN }, { KEY_VOL_DN, IG_REPEAT, A_VOL_DN },
    { KEY_SELECT, IG_TAP, A_DONE }, { KEY_SELECT, IG_HOLD, A_DEFAULT, LINE },
    { KEY_MENU, IG_TAP, A_NP },
    { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};
void ap_eq(int a, int i);
static void eq_draw(void) { ap_eq(-1, 0); }

const page_t pg_eq = {
    .name = "eq", .kind = PK_CUSTOM, .icon = ICON_EQ, .keys = k_eqed, .title = "Custom EQ",
    .act = ap_eq, .draw = eq_draw,
};

/* ---- questions (2.2 Q): a prompt, up to four choices; audio keeps playing ---------------------- */

/* The question's prompt, from the layout's [question]: its icon, two lines (the first in its colour,
 * the text's when it is ordinary), a rule. */
static const char *s_ql[2];

static const char *q_words(const lay_el_t *e, char *b, int cap)
{
    return e->field == LF_LINE1 ? s_ql[0] : e->field == LF_LINE2 ? s_ql[1] : "";
}

void q_prompt(int icon, uint16_t c, const char *l1, const char *l2)
{
    const theme_t *t = T;
    lay_ctx_t x = { q_words, 0, 0, 0, icon, c, c == t->accent ? t->text : c };

    s_ql[0] = l1;
    s_ql[1] = l2;
    ui_fill(0, BODY_Y, DISPLAY_W, 43, t->background);
    lay_screen_draw(LS_QUESTION, &x, 0);
}

/* The cable question (ap_ui.c pushes it on a cable plugged in with usb=ask). */
#define CABLE_ASK_S (PANEL_ECHO ? 20 : 10)
static uint32_t s_q_t0;
static int s_q_left;

static int cq_count(void) { return 3; }
static void cq_row(int i, row_t *r)
{
    static const char *const l[3][2] = { { "USB disk", "computer sees the files" },
                                         { "USB DAC", "play from the computer" }, { "Charge only", "" } };
    static const uint8_t ic[3] = { ICON_USB, ICON_DAC, ICON_CHARGE };

    r->id = (uint16_t)i;
    r->icon = ic[i];
    str_put(r->text, sizeof r->text, l[i][0]);
    if (i == 2)
        snprintf(r->value, sizeof r->value, "keep playing  %d s", s_q_left);
    else
        str_put(r->value, sizeof r->value, l[i][1]);
}
static void cq_draw(void) { q_prompt(ICON_USB, T->accent, "Cable connected", "What should the player do?"); }
static void cq_enter(int first)
{
    if (first) {
        s_q_t0 = time_ms();
        s_q_left = CABLE_ASK_S;
        nav_set_cursor(2);                /* the safe choice */
    }
}
static void cq_choose(int c)
{
    log_printf("usb: cable question: %s", c == 0 ? "disk" : c == 1 ? "dac" : "charge");
    nav_pop();
    ap_cable_choice(c);
}
static void cq_tick(void)
{
    int left = CABLE_ASK_S - (int)((time_ms() - s_q_t0) / 1000u);

    if (!ap_cable()) {
        cq_choose(2);
        return;
    }
    if (left != s_q_left) {
        s_q_left = left;
        if (left <= 0)
            cq_choose(2);                 /* no answer: charge only */
        else
            list_row_changed(2);
    }
}
static void cq_act(int a, int i)
{
    if (a == A_OPEN)
        cq_choose(i);
    else if (a == A_SAFE)
        cq_choose(2);
}

const page_t pg_cable = {
    .name = "cable", .kind = PK_QUESTION, .icon = ICON_USB, .keys = k_question, .title = "USB cable",
    .count = cq_count, .row = cq_row, .act = cq_act, .enter = cq_enter, .draw = cq_draw, .tick = cq_tick,
};

/* The power menu (POWER held 1 s; held on to 2 s: off). */
static int pm_count(void) { return PANEL_ECHO ? 4 : 3; }
static void pm_row(int i, row_t *r)
{
    static const char *const l[] = { "Power off", "Lock keys", "Screen off", "Sleep timer" };
    static const uint8_t ic[] = { ICON_POWER, ICON_LOCK, ICON_MOON, ICON_CLOCK };

    r->id = (uint16_t)i;
    r->icon = ic[i];
    str_put(r->text, sizeof r->text, l[i]);
#if PANEL_ECHO
    if (i == 3)
        sleep_text(r->value, sizeof r->value);
#endif
}
static void pm_draw(void) { q_prompt(ICON_POWER, T->accent, "Power", "Hold POWER on to switch off"); }
static void pm_act(int a, int i)
{
    if (a != A_OPEN) {
        if (a == A_SAFE)
            nav_pop();
        return;
    }
#if PANEL_ECHO
    if (i == 3) {
        sleep_next();                     /* (again: longer) */
        return;
    }
#endif
    nav_pop();
    if (i == 0)
        ap_later(ap_power_off);
    else if (i == 1) {
        g_locked = 1;
        nav_toast(ICON_LOCK, TOAST_TEXT, "Keys locked");
    } else {
        ap_screen(0);
    }
}

const page_t pg_power = {
    .name = "power", .kind = PK_QUESTION, .icon = ICON_POWER, .keys = k_question, .title = "Power",
    .count = pm_count, .row = pm_row, .act = pm_act, .draw = pm_draw,
};

void np_power_menu(void)
{
    if (nav_top() != &pg_power && nav_top() != g_dac_page)
        nav_push(&pg_power, 0);
}

/* Restore defaults? */
static int rq_count(void) { return 2; }
static void rq_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->icon = i ? ICON_CHECK : ICON_WARN;
    str_put(r->text, sizeof r->text, i ? "Keep my settings" : "Restore defaults");
}
static void rq_draw(void)
{
    q_prompt(ICON_WARN, T->warn, "Restore the default settings?", "Volume, folders and the paired device stay");
}
static void rq_enter(int first)
{
    if (first)
        nav_set_cursor(1);
}
static void rq_act(int a, int i)
{
    if (a != A_OPEN && a != A_SAFE)
        return;
    nav_pop();
    if (a == A_OPEN && i == 0) {
        config_defaults();                /* not volume, browse, track or BT (as RECHO) */
        queue_set_mode(g_cfg.play);
        theme_apply();
        power_brightness_changed();
        audio_eq();                       /* (EQ off now, not at the next play) */
        config_save_later();
        ui_invalidate_all();
        nav_toast(ICON_CHECK, TOAST_TEXT, "Settings restored");
    }
}

const page_t pg_restore = {
    .name = "restore", .kind = PK_QUESTION, .icon = ICON_GEAR, .keys = k_question, .title = "Restore defaults",
    .count = rq_count, .row = rq_row, .act = rq_act, .enter = rq_enter, .draw = rq_draw,
};
static void restore_q(void) { nav_push(&pg_restore, 0); }
