/*
 * ap_bt.c -- Bluetooth in the UI: the "Bluetooth" screen on the main menu, the
 * glue between drivers/bt_jieli.c and the player (earphone keys, the separate
 * BT volume, CY0 on play/pause) and the settings (on at boot, the remembered
 * device). Stock's behaviour it follows: work/stock_boot/08_bluetooth.md §1.3, §3.
 *
 * Screen rows (the list template, ui/nav.c):
 *   Bluetooth   Off / Starting / On / Scanning / Connecting / Connected / No module
 *               (PLAY toggles the module; on: the remembered device is connected
 *               (stock seg84:0307a13e: CL06) or, with none, a scan starts (CS00))
 *   <remembered device>   Connected / Connecting / Paired (PLAY: connect, or disconnect)
 *   <found devices>       up to 6 (PLAY: connect: CL06 + MAC)
 *   Scan for devices      found N (PLAY: CS00, 3 s)
 *   Volume      Player / Fixed -6 dB / Fixed 0 dB (PLAY: the next): fixed holds the DAC at that level while
 *               connected, so the module's own converter gets a full signal (volume keys change nothing)
 *   Disconnect  (connected: CT00)
 *   Forget      (a remembered device: our settings only -- stock sends the module
 *               nothing to forget, seg84:0307ae40)
 * The ECHO also remembers the three used before (each with its volume; PLAY changes over to them), and has:
 *   If they disconnect   Pause (and play on when they are back) / Play on
 *   Their buttons        On / Off
 */
#include <stdio.h>
#include <string.h>

#include "drivers/bt_jieli.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/usb_uac.h"
#include "services/bt_keys.h"
#include "services/config.h"
#include "services/log.h"
#include "services/power.h"
#include "services/queue.h"
#include "audio/audio.h"
#include "player.h"
#include "ui/ui.h"
#include "ui/nav.h"
#include "services/ovl.h"              /* OVL_TEXT: functions in overlays */

enum { ROW_POWER, ROW_PAIRED, ROW_SCAN, ROW_DEV, ROW_DISCONNECT, ROW_FORGET, ROW_LEVEL, ROW_LOST, ROW_KEYS, ROW_TEST };

typedef struct {
    uint8_t kind, idx;
} bt_row_t;

#define ROWS (PANEL_ECHO ? 8 + BT_MORE + BT_SCAN_MAX : 5 + BT_SCAN_MAX)
#define ROWS_AFTER (PANEL_ECHO ? 7 : 4)     /* the rows below the devices */
static bt_row_t s_rows[ROWS];
static int s_nrows;
static uint32_t s_shown_seq;
static int s_after_on;                  /* the screen turned it on: connect or scan once it is up */
static int s_routed;                    /* the volume is the BT volume now */
static int s_jack_db, s_bt_db;
/* New headphones' volume. They have an amplifier and a volume of their own: at a socket's -40 dB next to nothing comes. */
#define NEW_DB (PANEL_ECHO ? -20 : s_jack_db)
static int s_ext = -1;                  /* bt_app_external() */
#if PANEL_ECHO
static bt_dev_t s_to;                   /* connect to these once the module is on and has let the others go, */
static uint8_t s_to_in;                 /* after this many ticks more (0: to none) */
static uint8_t s_held;                  /* paused because the headphones went */
#endif

extern const page_t pg_bt;
void ap_bt_row(int i, row_t *r), ap_bt_act(int a, int i);   /* startup/ap_ovl.c */
void bt_sound_test(void);                /* startup/ap_ui.c */

static int same_mac(const uint8_t *a, const uint8_t *b) { return !memcmp(a, b, BT_MAC_LEN); }

static void dev_label(char *out, int cap, const uint8_t *mac, const char *name)
{
    char m[18];

    bt_mac_text(mac, m);
    str_put(out, (unsigned)cap, name && name[0] ? name : m);
}

static int here(const uint8_t *mac)
{
    bt_state_t st = bt_state();

    return (st == BT_CONNECTED || st == BT_CONNECTING) && same_mac(bt_peer()->mac, mac);
}

#if PANEL_ECHO
/* The place of (mac) among those used before; if they are not there, a free one or the oldest's. */
static cfg_bt_t *place(const uint8_t *mac)
{
    cfg_bt_t *d = g_cfg.bt_more;

    while (d < g_cfg.bt_more + BT_MORE - 1 && d->on && !same_mac(d->mac, mac))
        d++;
    return d;
}

/* Headphones' row by their address: the mark stays on them as they move up. */
#define DEV_ID(m) ((uint16_t)(ROW_PAIRED << 8 | ((m)[3] ^ (m)[4] ^ (m)[5])))

static int known(const uint8_t *mac)
{
    const cfg_bt_t *d = place(mac);

    return d->on && same_mac(d->mac, mac);
}
#endif

/* The rows (DESIGN 1.2): Bluetooth, the remembered device, the devices found, Scan for devices,
 * Disconnect, Forget. Each has an id (kind, index), so the cursor stays on its row as they come. */
static int build(void)
{
    bt_state_t st = bt_state();

    s_nrows = 0;
    s_rows[s_nrows++].kind = ROW_POWER;
    if (g_cfg.bt_paired) {
        s_rows[s_nrows].idx = 0;
        s_rows[s_nrows++].kind = ROW_PAIRED;
    }
#if PANEL_ECHO
    for (int i = 0; i < BT_MORE && g_cfg.bt_more[i].on; i++) {
        s_rows[s_nrows].idx = (uint8_t)(i + 1);
        s_rows[s_nrows++].kind = ROW_PAIRED;
    }
#endif
    for (int i = 0; i < bt_scan_count() && s_nrows < ROWS - ROWS_AFTER; i++) {
        if (g_cfg.bt_paired && same_mac(bt_scan_dev(i)->mac, g_cfg.bt_mac))
            continue;                   /* (the remembered row has it) */
#if PANEL_ECHO
        if (known(bt_scan_dev(i)->mac))
            continue;
#endif
        s_rows[s_nrows].kind = ROW_DEV;
        s_rows[s_nrows++].idx = (uint8_t)i;
    }
    s_rows[s_nrows++].kind = ROW_SCAN;
    s_rows[s_nrows++].kind = ROW_LEVEL;
#if PANEL_ECHO
    s_rows[s_nrows++].kind = ROW_LOST;
    s_rows[s_nrows++].kind = ROW_KEYS;
#endif
#if PANEL_ECHO
    if (st == BT_CONNECTED)
        s_rows[s_nrows++].kind = ROW_TEST;
#endif
    if (st == BT_CONNECTED || st == BT_CONNECTING)
        s_rows[s_nrows++].kind = ROW_DISCONNECT;
    if (g_cfg.bt_paired)
        s_rows[s_nrows++].kind = ROW_FORGET;
    return s_nrows;
}

const char *bt_state_text(bt_state_t st)
{
    static const char *const k[] = { "Off", "Starting\xE2\x80\xA6", "No module", "On", "Scanning\xE2\x80\xA6",
                                     "Connecting\xE2\x80\xA6", "Connected" };

    return st <= BT_CONNECTED ? k[st] : "?";
}

/* The page's rows and keys are the libtag overlay's (startup/ap_ovl.c ap_bt_row, ap_bt_act). */
OVL_TEXT(libtag) void bt_row(int i, row_t *r)
{
    const bt_row_t *b = &s_rows[i < s_nrows ? i : 0];
    bt_state_t st = bt_state();

    r->id = (uint16_t)(b->kind << 8 | b->idx);
    switch (b->kind) {
    case ROW_POWER:
        r->icon = ICON_BT;
        snprintf(r->text, sizeof r->text, "Bluetooth");
        str_put(r->value, sizeof r->value, bt_state_text(st));
        break;
    case ROW_PAIRED: {
        const uint8_t *mac = g_cfg.bt_mac;
        const char *name = g_cfg.bt_name;

#if PANEL_ECHO
        if (b->idx) {
            mac = g_cfg.bt_more[b->idx - 1].mac;
            name = g_cfg.bt_more[b->idx - 1].name;
        }
        r->id = DEV_ID(mac);
#endif
        r->icon = ICON_HEADPHONES;
        dev_label(r->text, sizeof r->text, mac, name);
        str_put(r->value, sizeof r->value, here(mac) ? bt_state_text(st) : "Paired");
        break;
    }
#if PANEL_ECHO
    case ROW_LOST:
        r->icon = ICON_PAUSE;
        snprintf(r->text, sizeof r->text, "If they disconnect");
        snprintf(r->value, sizeof r->value, g_cfg.show[SH_LOST] ? "Play on" : "Pause");
        break;
    case ROW_KEYS:
        r->icon = ICON_CHIP;
        snprintf(r->text, sizeof r->text, "Their buttons");
        snprintf(r->value, sizeof r->value, g_cfg.show[SH_BTKEYS] ? "Off" : "On");
        break;
    case ROW_TEST:
        r->icon = ICON_CHECK;
        snprintf(r->text, sizeof r->text, "Sound test");
        break;
#endif
    case ROW_DEV: {
        const bt_dev_t *d = bt_scan_dev(b->idx);

        r->icon = ICON_HEADPHONES;
        if (d) {
            dev_label(r->text, sizeof r->text, d->mac, d->name);
#if PANEL_ECHO
            r->id = DEV_ID(d->mac);
#endif
            if (here(d->mac))
                str_put(r->value, sizeof r->value, bt_state_text(st));
        }
        break;
    }
    case ROW_SCAN:
        r->icon = ICON_UPDATE;
        snprintf(r->text, sizeof r->text, "Scan for devices");
        if (st == BT_SCANNING)
            snprintf(r->value, sizeof r->value, "Scanning\xE2\x80\xA6");
        else if (bt_scan_count())
            snprintf(r->value, sizeof r->value, "found %d", bt_scan_count());
        break;
    case ROW_LEVEL:
        r->icon = ICON_SPEAKER;
        snprintf(r->text, sizeof r->text, "Volume");
        if (g_cfg.bt_fixed > 0)
            snprintf(r->value, sizeof r->value, "Player");
        else
            snprintf(r->value, sizeof r->value, "Fixed %d dB", g_cfg.bt_fixed);
        break;
    case ROW_DISCONNECT:
        r->icon = ICON_POWER;
        snprintf(r->text, sizeof r->text, "Disconnect");
        break;
    case ROW_FORGET:
        r->icon = ICON_WARN;
        snprintf(r->text, sizeof r->text, "Forget");
#if PANEL_ECHO
        dev_label(r->value, sizeof r->value, g_cfg.bt_mac, g_cfg.bt_name);
#endif
        break;
    }
}

static void power_on(void)
{
    g_cfg.bt = 1;                       /* stock's toggle: settings +0x34b */
    s_after_on = 1;
    bt_power(1);
    config_save_later();
}

#if PANEL_ECHO
/* Connect to (mac): bt_app_tick() does it, once the module is on and the others are gone. */
OVL_TEXT(libtag) static void change_to(const uint8_t *mac, const char *name)
{
    bt_state_t st = bt_state();

    memcpy(s_to.mac, mac, BT_MAC_LEN);
    str_put(s_to.name, sizeof s_to.name, name);
    s_to_in = 1;
    if (st == BT_OFF || st == BT_NO_MODULE) {
        power_on();
    } else if (st == BT_CONNECTED || st == BT_CONNECTING) {
        s_to_in = 50;                   /* (half a second more for the module) */
        bt_disconnect();
    }
}
#endif

OVL_TEXT(libtag) void bt_act(int a, int i)
{
    const bt_row_t *r;
    bt_state_t st = bt_state();

    if (a != A_OPEN || i >= build())
        return;
    r = &s_rows[i];
    {
        static row_t lr;                /* (the row's own words in the log: "bt: ui: Disconnect") */

        bt_row(i, &lr);
        log_printf("bt: ui: %s", r->kind == ROW_SCAN ? "Scan" : lr.text);
    }
    switch (r->kind) {
    case ROW_POWER:
        if (st == BT_OFF || st == BT_NO_MODULE) {
            power_on();
        } else {
            g_cfg.bt = 0;
            s_after_on = 0;
#if PANEL_ECHO
            s_to_in = 0;
#endif
            bt_power(0);
            config_save_later();
        }
        break;
#if PANEL_ECHO
    case ROW_PAIRED:
    case ROW_DEV: {
        const cfg_bt_t *m = r->idx ? &g_cfg.bt_more[r->idx - 1] : 0;
        const bt_dev_t *d = r->kind == ROW_DEV ? bt_scan_dev(r->idx) : 0;
        const uint8_t *mac = d ? d->mac : m ? m->mac : g_cfg.bt_mac;

        s_to_in = 0;
        if (here(mac))
            bt_disconnect();
        else if (d || r->kind == ROW_PAIRED)
            change_to(mac, d ? d->name : m ? m->name : g_cfg.bt_name);
        break;
    }
    case ROW_LOST:
    case ROW_KEYS:
        g_cfg.show[r->kind == ROW_LOST ? SH_LOST : SH_BTKEYS] ^= 1;
        config_save_later();
        break;
    case ROW_TEST:
        bt_sound_test();
        break;
#else
    case ROW_PAIRED:
        if (st == BT_OFF || st == BT_NO_MODULE)
            power_on();
        else if (here(g_cfg.bt_mac))
            bt_disconnect();
        else if (st == BT_ON || st == BT_SCANNING)
            bt_connect(g_cfg.bt_mac, g_cfg.bt_name);
        break;
    case ROW_DEV: {
        const bt_dev_t *d = bt_scan_dev(r->idx);

        if (d && here(d->mac))
            bt_disconnect();
        else if (d)
            bt_connect(d->mac, d->name);
        break;
    }
#endif
    case ROW_SCAN:
        bt_scan();
        break;
    case ROW_LEVEL:                     /* Player -> Fixed -6 dB -> Fixed 0 dB -> Player */
        g_cfg.bt_fixed = (int8_t)(g_cfg.bt_fixed > 0 ? -6 : g_cfg.bt_fixed < 0 ? 0 : 1);
        if (s_routed && g_cfg.bt_fixed > 0)   /* (back to the player's: the BT volume it had) */
            s_bt_db = audio_set_volume_db(g_cfg.bt_volume == CFG_BT_VOLUME_UNSET ? NEW_DB : g_cfg.bt_volume);
        log_printf("bt: volume to the module: %s %d dB", g_cfg.bt_fixed > 0 ? "player" : "fixed", g_cfg.bt_fixed);
        config_save_later();
        break;
    case ROW_DISCONNECT:
        bt_disconnect();
        break;
    case ROW_FORGET:
        if (st == BT_CONNECTED || st == BT_CONNECTING)
            bt_disconnect();
        g_cfg.bt_paired = 0;
        memset(g_cfg.bt_mac, 0, sizeof g_cfg.bt_mac);
        g_cfg.bt_name[0] = 0;
#if PANEL_ECHO
        if (g_cfg.bt_more[0].on) {      /* the ones before them move up */
            const cfg_bt_t *m = g_cfg.bt_more;

            g_cfg.bt_paired = 1;
            memcpy(g_cfg.bt_mac, m->mac, sizeof m->mac);
            memcpy(g_cfg.bt_name, m->name, sizeof m->name);
            g_cfg.bt_volume = m->vol > 0 ? CFG_BT_VOLUME_UNSET : m->vol;
            memmove(&g_cfg.bt_more[0], &g_cfg.bt_more[1], (BT_MORE - 1) * sizeof *m);
            g_cfg.bt_more[BT_MORE - 1].on = 0;
        }
#endif
        config_save_later();
        break;
    }
    nav_live_now();
}


static const keydef_t k_bt[] = {
    { KEY_UP, IG_DOWN, A_UP }, { KEY_UP, IG_REPEAT, A_UP },
    { KEY_DOWN, IG_DOWN, A_DOWN }, { KEY_DOWN, IG_REPEAT, A_DOWN },
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_GO_NP, LINE },
    { KEY_MENU, IG_TAP, A_NP }, { KEY_MENU, IG_HOLD, A_OPTIONS, LINE },
    { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME, LINE },
    { 0 }
};

const page_t pg_bt = {
    .name = "bluetooth", .kind = PK_LIST, .icon = ICON_BT, .live = 1, .keys = k_bt, .title = "Bluetooth",
    .count = build, .row = ap_bt_row, .act = ap_bt_act,
};

/* ---- glue ---------------------------------------------------------------------- */

#if PANEL_ECHO
/* These are the headphones now; the ones until now go to the front of those used before. */
static void remember(const bt_dev_t *dev)
{
    if (g_cfg.bt_paired && !same_mac(g_cfg.bt_mac, dev->mac)) {
        cfg_bt_t *m = g_cfg.bt_more, *d = place(dev->mac);
        int vol = known(dev->mac) && d->vol <= 0 ? d->vol : CFG_BT_VOLUME_UNSET;

        memmove(m + 1, m, (size_t)((char *)d - (char *)m));
        m->on = 1;
        m->vol = (int8_t)(g_cfg.bt_volume <= 0 ? g_cfg.bt_volume : 1);
        memcpy(m->mac, g_cfg.bt_mac, sizeof m->mac);
        memcpy(m->name, g_cfg.bt_name, sizeof m->name);
        g_cfg.bt_volume = (int16_t)vol;
        g_cfg.bt_name[0] = 0;
    }
    memcpy(g_cfg.bt_mac, dev->mac, BT_MAC_LEN);
    if (dev->name[0])
        str_put(g_cfg.bt_name, sizeof g_cfg.bt_name, dev->name);
    g_cfg.bt_paired = 1;
    config_save_later();
}

static void tell(const bt_dev_t *dev, int tone, const char *what)
{
    char n[BT_NAME_MAX + 1];

    dev_label(n, sizeof n, dev->mac, dev->name);
    nav_toast(ICON_HEADPHONES, tone, "%s: %s", what, n);
}
#endif

void bt_event(int ev, const bt_dev_t *dev)
{
    switch (ev) {
#if PANEL_ECHO
    case BT_EV_PAIRED:
        remember(dev);
        break;
    case BT_EV_CONNECTED:
        if (!g_cfg.bt_paired || !same_mac(g_cfg.bt_mac, dev->mac) || (dev->name[0] && strcmp(g_cfg.bt_name, dev->name)))
            remember(dev);
        tell(dev, TOAST_TEXT, "Connected");
        if (s_held && player_get_state() == PLAYER_PAUSED)
            player_play();
        s_held = 0;
        break;
    case BT_EV_DISCONNECTED:            /* (a USB DAC's host plays on: its sound is not the player's to stop) */
        if (!g_cfg.show[SH_LOST] && s_ext < 0 && player_get_state() == PLAYER_PLAYING) {
            player_pause();
            s_held = 1;
        }
        tell(dev, TOAST_TEXT, "Disconnected");
        break;
    case BT_EV_CONNECT_FAILED:
        tell(dev, TOAST_WARN, "No answer");
        break;
#else
    case BT_EV_PAIRED:                  /* CLOK: stock copies it to a settings slot (+0x349) */
        memcpy(g_cfg.bt_mac, dev->mac, BT_MAC_LEN);
        str_put(g_cfg.bt_name, sizeof g_cfg.bt_name, dev->name);
        g_cfg.bt_paired = 1;
        config_save_later();
        break;
    case BT_EV_CONNECTED:
        if (!g_cfg.bt_paired || !same_mac(g_cfg.bt_mac, dev->mac) || strcmp(g_cfg.bt_name, dev->name)) {
            memcpy(g_cfg.bt_mac, dev->mac, BT_MAC_LEN);   /* (stock: CQO updates +0x23e/+0x328) */
            if (dev->name[0])
                str_put(g_cfg.bt_name, sizeof g_cfg.bt_name, dev->name);
            g_cfg.bt_paired = 1;
            config_save_later();
        }
        break;
#endif
    case BT_EV_NO_MODULE:               /* seg84: timeout -> +0x34b = 0 */
#if PANEL_ECHO
        s_to_in = 0;
#endif
        g_cfg.bt = 0;
        s_after_on = 0;
        config_save_later();
        break;
    case BT_EV_IDLE_OFF:                /* ram:03067a0c: +0x34a = +0x34b = 0. [ours] the setting stays
                                         * on and the next play wakes it (bt_wake): stock's off left a
                                         * device's later boots without Bluetooth (2026-10-17) */
    default:
        break;
    }
}

/* The USB DAC session (ap_ui.c): 1 = the host streams, 0 = it does not, -1 = no session (the
 * player's state). The module's audio comes from the DAC's analog output (GPIO2.0), the DAC's
 * own unmute keeps that path when connected (dac_cs43131.c), so the host's audio reaches the
 * earphones; the module needs only to be served, told the source is playing (CY0+30, else it
 * stays muted: the device, 2026-10-17, played the USB DAC on the jack only), and its keys sent
 * to the host. */

OVL_TEXT(usbdac) void bt_app_external(int streaming)
{
    s_ext = streaming;
}

/* Earphone keys (services/bt_keys.h): stock's gates -- pause only while playing,
 * play only while paused (seg84 0307b67c), previous/next with a track open. In a USB DAC
 * session they are the host's media keys. */
void bt_keys_action(int action, uint32_t t_ms)
{
    int st = player_get_state();

    (void)t_ms;
#if PANEL_ECHO
    if (g_cfg.show[SH_BTKEYS])
        return;                         /* Settings > Bluetooth > Their buttons: Off */
#endif
    power_activity();
    if (s_ext >= 0 && action >= BT_KEY_PAUSE && action <= BT_KEY_NEXT) {
        if (action == BT_KEY_PAUSE || action == BT_KEY_PLAY)
            usb_uac_key(USB_UAC_PLAY_PAUSE);
        else
            usb_uac_key(action == BT_KEY_PREV ? USB_UAC_PREV : USB_UAC_NEXT);
        return;
    }
    switch (action) {
    case BT_KEY_PAUSE:
        if (st == PLAYER_PLAYING)
            player_pause();
        break;
    case BT_KEY_PLAY:
        if (st == PLAYER_PAUSED)
            player_play();
        break;
    case BT_KEY_PREV:
        if (st == PLAYER_PLAYING || st == PLAYER_PAUSED)
            player_prev();              /* (the start of this track after 3 s, as seg33) */
        break;
    case BT_KEY_NEXT:
        if (st == PLAYER_PLAYING || st == PLAYER_PAUSED)
            player_next();
        break;
    case BT_KEY_PLAY_MODE:              /* (settings by sequence: services/bt_keys.h) */
        log_printf("bt: keys: %s", queue_mode_name(player_cycle_mode()));
        break;
    case BT_KEY_VOL_UP:
    case BT_KEY_VOL_DOWN:
        if (bt_routed()) {              /* the active volume is the BT volume (volume_follow keeps it) */
            int db = audio_get_volume_db() + (action == BT_KEY_VOL_UP ? BT_SEQ_DB : -BT_SEQ_DB);

            player_set_volume(db < -90 ? -90 : db > 0 ? 0 : db);
            log_printf("bt: keys: %d dB", audio_get_volume_db());
        }
        break;
    default:
        break;
    }
}

/* The separate BT volume (stock settings +0x15, "BT Volume"): connected -> the active volume
 * is the BT volume (seg84:0307b0f6 +0x12 = +0x15), disconnected -> the jack's again (+0x13). */
static void volume_follow(void)
{
    int routed = bt_routed();

    if (routed && !s_routed) {
        s_jack_db = audio_get_volume_db();
        s_bt_db = g_cfg.bt_fixed <= 0 ? g_cfg.bt_fixed : g_cfg.bt_volume == CFG_BT_VOLUME_UNSET ? NEW_DB : g_cfg.bt_volume;
        s_bt_db = audio_set_volume_db(s_bt_db);
        log_printf("bt: volume %d dB (BT), jack %d dB", s_bt_db, s_jack_db);
    } else if (!routed && s_routed) {
        audio_set_volume_db(s_jack_db);
        g_cfg.volume = (int16_t)s_jack_db;
        log_printf("bt: volume %d dB (jack)", s_jack_db);
    } else if (routed && g_cfg.bt_fixed <= 0) {
        if (audio_get_volume_db() != g_cfg.bt_fixed) {   /* fixed: held there (a volume key changes nothing) */
            s_bt_db = audio_set_volume_db(g_cfg.bt_fixed);
            g_cfg.volume = (int16_t)s_jack_db;
        }
    } else if (routed && audio_get_volume_db() != s_bt_db) {
        s_bt_db = audio_get_volume_db();   /* a volume key while connected: the BT volume */
        g_cfg.bt_volume = (int16_t)s_bt_db;
        g_cfg.volume = (int16_t)s_jack_db; /* (player_set_volume wrote the active one there) */
        config_save_later();
    }
    s_routed = routed;
}

void bt_app_init(void)
{
    bt_keys_init();
    if (g_cfg.bt) {                     /* boot auto-on (stock seg21 0307a4d2, from +0x34b) */
        log_printf("bt: on at boot%s", g_cfg.bt_paired ? ", reconnecting" : "");
        bt_autostart(g_cfg.bt_paired ? g_cfg.bt_mac : 0, g_cfg.bt_name);
    }
}

void bt_app_tick(void)
{
    static int s_live;                  /* the last tick did the work below */
    static int s_was_playing;
    int in_screen = nav_top() == &pg_bt;
    bt_state_t st = bt_state();
    int playing;

    /* Wanted and paired: a start of the source (a track, a USB DAC host streaming) brings a lost
     * link back (bt_wake: the module on again after its idle time, or a reconnect now). */
    if (g_cfg.bt && g_cfg.bt_paired) {
        playing = s_ext >= 0 ? s_ext > 0 : player_get_state() == PLAYER_PLAYING;
        if (playing && !s_was_playing) {
#if PANEL_ECHO
            s_held = 0;                 /* (started here meanwhile: nothing to play on with) */
#endif
            bt_wake(g_cfg.bt_mac, g_cfg.bt_name);
        }
        s_was_playing = playing;
        st = bt_state();
    }

    /* Off (the default) and not on its screen: nothing can happen, so nothing is done -- the
     * work below (the player's state, the time, the framer) cost core A 3-4 instructions per
     * audio frame on every tick (m3, QEMU -icount 2) for a module that is not even powered. */
    if ((st == BT_OFF || st == BT_NO_MODULE) && !in_screen && !s_routed && !s_after_on) {
        if (s_live) {
            s_live = 0;
            bt_ui_active(0);
        }
        return;
    }
    s_live = 1;
    bt_ui_active(in_screen);
    bt_set_playing(s_ext >= 0 ? s_ext : player_get_state() == PLAYER_PLAYING);
    bt_poll();
    bt_keys_poll(time_ms());
    volume_follow();
    st = bt_state();
#if PANEL_ECHO
    if (s_to_in && (st == BT_ON || st == BT_SCANNING) && !bt_busy()) {
        s_after_on = 0;
        if (!--s_to_in)
            bt_connect(s_to.mac, s_to.name);
    }
#endif
    if (s_after_on && st != BT_STARTING) {
        s_after_on = 0;
        if (st == BT_ON) {
            if (g_cfg.bt_paired)
                bt_connect(g_cfg.bt_mac, g_cfg.bt_name);   /* seg84:0307a13e with +0x349 != 0 */
            else
                bt_scan();                                   /* seg84 0307a2a6: CS00 */
        }
    }
    if (bt_seq() != s_shown_seq) {      /* what the screen shows changed: its rows now */
        s_shown_seq = bt_seq();
        nav_live_now();
    }
}
