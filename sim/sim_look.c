/*
 * sim_look.c -- --look FILE: a theme or layout file from the computer on the player's screen, and again each time the
 * file is saved (docs/MAKE_A_LOOK.md). It is copied into the disk image as a person would copy it to the player, so what
 * is shown is what the player will show.
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "services/config.h"
#include "services/fs.h"
#include "sim.h"
#include "theme/theme.h"
#include "ui/layout.h"
#include "ui/nav.h"
#include "ui/ui.h"

static const char *s_path;
static char s_name[THEME_NAME_MAX];
static long long s_mtime = -1;
static uint32_t s_next;

void theme_apply(void);
int ap_config_look(void);

int sim_look(const char *path)
{
    const char *b = path, *e;

    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            b = p + 1;
    e = strrchr(b, '.');
    if (!e || tolower((unsigned char)e[1]) != 't' || e - b >= THEME_NAME_MAX || e == b) {
        sim_log("%s: the name has to end in .txt and have at most %d letters before that", path, THEME_NAME_MAX - 1);
        return -1;
    }
    memcpy(s_name, b, (size_t)(e - b));
    s_path = path;
    return 0;
}

static int put(const char *to, const char *text, size_t n)
{
    fs_file_t *f = fs_open_write(to);

    if (!f || fs_write(f, text, n) != (long)n) {
        fs_close(f);
        return -1;
    }
    return fs_close(f);
}

/* From the firmware's main loop, once its first page is up. */
void sim_look_run(void)
{
    static char text[65536];
    char to[96], sel[128];
    int colours = 0, retro = 0, in_section = 0;
    struct stat st;
    size_t n;
    FILE *f;

    if (!s_path || !nav_top() || (int32_t)(sim_now_ms() - s_next) < 0)
        return;
    s_next = sim_now_ms() + 300u;
    if (stat(s_path, &st) != 0 || (long long)st.st_mtime * 1000003 + st.st_size == s_mtime || !(f = fopen(s_path, "rb")))
        return;
    n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    s_mtime = (long long)st.st_mtime * 1000003 + st.st_size;
    for (char *p = text; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        in_section |= *p == '[';
        colours |= !in_section && *p != '#' && *p != ';' && strcspn(p, "=\n") < strcspn(p, "\n");
        retro |= !in_section && !strncmp(p, "glass", 5);
    }
    fs_mkdir("/Internal/GILB");
    fs_mkdir(THEME_DIR);
    fs_mkdir(THEME_RETRO_DIR);
    fs_mkdir(LAY_DIR);
    snprintf(to, sizeof to, "%s/%s.txt", !colours ? LAY_DIR : retro ? THEME_RETRO_DIR : THEME_DIR, s_name);
    if (colours)                         /* look=, theme= or retro_theme= (a file of colours); layout= */
        snprintf(sel, sizeof sel, "look=%s\n%stheme=%s\n", retro ? "retro" : "modern", retro ? "retro_" : "", s_name);
    else
        snprintf(sel, sizeof sel, "%slayout=%s\n", g_cfg.look ? "retro_" : "", s_name);
    if (put(to, text, n) != 0 || put("/Internal/GILB/LOOK.TXT", sel, strlen(sel)) != 0) {
        sim_log("%s: could not be put into the image (is it full?)", s_path);
        return;
    }
    theme_relist();
    ap_config_look();
    theme_apply();
    config_save_later();
    ui_invalidate_all();
    sim_log("%s: on the screen", s_path);
}
