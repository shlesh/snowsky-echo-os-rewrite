/*
 * test_config.c — host tests for GILB.CFG (RECHORD.CFG before the rename) (services/config.c).
 *
 * Covers the device's finding of 2026-10-18: a line added on the PC during a USB disk session
 * ("hifi=verify") was overwritten by the player's copy at the next save. After a session,
 * config_reload_if_changed() must read an edited file again (and leave an unedited one alone),
 * and the save that follows must keep the PC's edit.
 */
#include "config.h"
#include "fs.h"
#include "fs_host.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int s_checks;
static int s_failures;

#define CHECK(cond) do {                                                   \
    s_checks++;                                                            \
    if (!(cond)) {                                                         \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
        s_failures++;                                                      \
    }                                                                      \
} while (0)

/* config.c's other dependencies, stubbed */
uint32_t time_ms(void) { return 1000u; }
const char *theme_name(int i) { return i == 0 ? "Classic" : NULL; }
int theme_index(const char *name) { return strcmp(name, "Classic") ? -1 : 0; }
const char *theme_name_look(int retro, int i) { return i == 9 ? "A name of 23 characters" : i == 0 ? (retro ? "LCD" : "Classic") : NULL; }
int theme_index_look(int retro, const char *name) { return strcmp(name, retro ? "LCD" : "Classic") ? -1 : 0; }
int ap_config_load(void) { return config_load(); }   /* (the player: through the lay overlay) */

#define FILE_ON_HOST ".work/Internal/GILB.TXT"

static void file_put(const char *text)
{
    FILE *fp = fopen(FILE_ON_HOST, "wb");

    CHECK(fp != NULL);
    if (fp) {
        fputs(text, fp);
        fclose(fp);
    }
}

static void file_append(const char *text)
{
    FILE *fp = fopen(FILE_ON_HOST, "ab");

    CHECK(fp != NULL);
    if (fp) {
        fputs(text, fp);
        fclose(fp);
    }
}

static int file_has(const char *line)
{
    char buf[2048];
    FILE *fp = fopen(FILE_ON_HOST, "rb");
    size_t n;

    if (!fp)
        return 0;
    n = fread(buf, 1, sizeof buf - 1, fp);
    fclose(fp);
    buf[n] = 0;
    return strstr(buf, line) != NULL;
}

static void test_pc_edit_survives(void)
{
    file_put("play=shuffle\nvolume=-20\n");
    CHECK(config_load() == 0);
    CHECK(g_cfg.hifi == 0);
    CHECK(config_save() == 0);                    /* the player's own text: the file is ours now */
    CHECK(config_reload_if_changed() == 0);       /* nothing changed on the PC */

    file_append("hifi=verify\n");                 /* the PC's edit during the disk session */
    CHECK(config_reload_if_changed() == 1);
    CHECK(g_cfg.hifi == 2);                       /* (k_hifi: auto, off, verify) */
    CHECK(config_save() == 0);                    /* the save at power-off */
    CHECK(file_has("hifi=verify\n"));             /* still there (the device lost it) */
    CHECK(config_reload_if_changed() == 0);       /* our save is what the file holds */
}

static void test_pc_changed_a_value(void)
{
    file_put("play=shuffle\nvolume=-20\n");
    CHECK(config_load() == 0);
    CHECK(config_save() == 0);
    file_put("play=normal\nvolume=-30\n");
    CHECK(config_reload_if_changed() == 1);
    CHECK(g_cfg.volume == -30);
    CHECK(config_save() == 0);
    CHECK(file_has("volume=-30\n"));
    CHECK(file_has("play=normal\n"));
}

static void test_pc_deleted_the_file(void)
{
    file_put("play=shuffle\nvolume=-20\n");
    CHECK(config_load() == 0);
    CHECK(config_save() == 0);
    remove(FILE_ON_HOST);
    CHECK(config_reload_if_changed() == 1);       /* the defaults, as at a boot without the file */
}

static void test_buttons(void)
{
    file_put("volume=-20\n");
    CHECK(config_load() == 0);
    CHECK(!memcmp(g_cfg.btn, g_btn_def, sizeof g_cfg.btn));
    CHECK(g_cfg.hold == 1 && g_cfg.scroll == 1);
    CHECK(config_save() == 0);
    CHECK(!file_has("buttons=") && !file_has("hold="));      /* (the defaults are not written) */

    for (int i = 0; i < BTN_N; i++)                          /* every place, kept over a save and a load */
        g_cfg.btn[i] = (uint8_t)((i * 5 + 3) % BA_N);
    g_cfg.btn[BTN_M_PLAY_HOLD] = BA_ROW;
    g_cfg.hold = 2;
    g_cfg.scroll = 0;
    CHECK(config_save() == 0);
    CHECK(file_has("ca\n"));                                 /* (hold long, scroll slow) */
    CHECK(config_load() == 0);
    for (int i = 0; i < BTN_N - 1; i++)
        CHECK(g_cfg.btn[i] == (i * 5 + 3) % BA_N);
    CHECK(g_cfg.btn[BTN_M_PLAY_HOLD] == BA_ROW && g_cfg.hold == 2 && g_cfg.scroll == 0);

    file_put("buttons=z~ay\nhold=x\nscroll=9\n");          /* wrong letters: those places' defaults */
    CHECK(config_load() == 0);
    CHECK(g_cfg.btn[0] == g_btn_def[0] && g_cfg.btn[1] == g_btn_def[1] && g_cfg.btn[2] == BA_NONE);
    CHECK(g_cfg.btn[3] == g_btn_def[3] && g_cfg.btn[4] == g_btn_def[4]);
    CHECK(g_cfg.hold == 1 && g_cfg.scroll == 1);
    file_put("buttons=bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n");   /* (too long) */
    CHECK(config_load() == 0 && g_cfg.btn[BTN_N - 1] == BA_LOUDER && g_cfg.hold == 1);
}

/* The ECHO's own settings: kept, not written while they are as they came, and never beyond what there is to choose. */
static void test_show(void)
{
    static const uint8_t most[SH_N] = { 1, 1, 1, 1, 1, 1, 3, 2, 3 };

    file_put("volume=-20\n");
    CHECK(config_load() == 0 && config_save() == 0 && !file_has("show="));
    for (int i = 0; i < SH_N; i++)
        CHECK(g_cfg.show[i] == 0);
    memcpy(g_cfg.show, most, sizeof most);
    CHECK(config_save() == 0 && file_has("show=bbbbbbdcd\n"));
    CHECK(config_load() == 0 && !memcmp(g_cfg.show, most, sizeof most));
    file_put("show=ccccccedezzzzzzzzzzzzzzzzzzzz\n");      /* one too many everywhere, and too long */
    CHECK(config_load() == 0);
    for (int i = 0; i < SH_N; i++)
        CHECK(g_cfg.show[i] == 0);
    file_put("show=b\n");                                   /* (from an older version: the rest as it came) */
    CHECK(config_load() == 0 && g_cfg.show[0] == 1 && g_cfg.show[1] == 0 && g_cfg.show[SH_N - 1] == 0);
}

/* Every text at its longest and nothing at its default: the file must still fit config_save()'s buffer. */
static void test_longest(void)
{
    config_reset();
    memset(g_cfg.show, 1, sizeof g_cfg.show);
    memset(g_cfg.browse, 'b', sizeof g_cfg.browse - 1);
    memset(g_cfg.track, 't', sizeof g_cfg.track - 1);
    memset(g_cfg.layout[0], 'l', sizeof g_cfg.layout[0] - 1);
    memset(g_cfg.layout[1], 'l', sizeof g_cfg.layout[1] - 1);
    memset(g_cfg.eq_file, 'e', sizeof g_cfg.eq_file - 1);
    memset(g_cfg.bt_name, 'n', sizeof g_cfg.bt_name - 1);
    memset(g_cfg.eq_gain, -12, sizeof g_cfg.eq_gain);
    memset(g_cfg.btn, 0, sizeof g_cfg.btn);
    g_cfg.hold = g_cfg.scroll = 0;
    g_cfg.cursor = 65535, g_cfg.volume = -90, g_cfg.bt_paired = 1, g_cfg.bt_volume = -90, g_cfg.bt_fixed = -6;
    g_cfg.hifi = 2, g_cfg.cpu_b = CFG_CPU_B_STOCK, g_cfg.display = 1, g_cfg.eq = 8, g_cfg.libdata = 1;
    g_cfg.theme = g_cfg.retro_theme = 9;
    CHECK(config_save() == 0);
    {
        struct stat st;

        CHECK(stat(FILE_ON_HOST, &st) == 0);
        printf("longest settings file: %d of 1151 bytes\n", (int)st.st_size);
    }
}

int main(void)
{
    mkdir(".work", 0755);
    mkdir(".work/Internal", 0755);
    fs_host_set_root(".work");

    test_pc_edit_survives();
    test_pc_changed_a_value();
    test_pc_deleted_the_file();
    test_buttons();
    test_show();
    test_longest();

    printf("test_config: %d checks, %d failures\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
