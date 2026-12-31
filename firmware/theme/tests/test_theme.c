/*
 * test_theme.c — host test for the ReChord theme module.
 *
 * Verifies:
 *   1. every built-in theme exists, is named, and has a valid palette
 *      (readable text/accent vs background, distinct semantic colors);
 *   2. theme_load_named() installs a theme case-insensitively, unknown
 *      names fail WITHOUT clobbering the current theme;
 *   3. the file parser round-trips a sample theme file: every field written
 *      to the file comes back unchanged, unknown/garbage lines are skipped,
 *      and a partial file overrides only the keys it contains;
 *   4. theme_set()/theme_get() identity;
 *   5. the DESIGN.md 5.1 tokens: five Modern built-ins in order (Pink last), sample values; Look:
 *      Retro's own list (LCD, Amber, Green LCD, Mono), LCD worked out from its three colours,
 *      readable pairs, selection by index and name, `#RRGGBB` and the
 *      `bg`/`ok` key aliases in files.
 *
 * Compile (host):
 *   cc -Wall -Werror -O2 -o test_theme \
 *      firmware/theme/tests/test_theme.c firmware/theme/theme.c \
 *      firmware/theme/themes_builtin.c firmware/theme/theme_file.c
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../theme.h"
#include "../theme_priv.h"
#include "services/fs.h"

/* services/log.c's, which is not in this test (its own is services/tests/test_log.c) */
void str_put(char *d, unsigned long cap, const char *t) { snprintf(d, cap, "%s", t ? t : ""); }

/* The device asks theme_store.c through an overlay (startup/ap_ovl.c); here it is linked in, on a made-up folder. */
static const char *const *g_files;       /* the folder's files, NULL at the end */

int ap_theme_scan(int retro, char *names, int cap) { return theme_store_scan(retro, names, cap); }
int ap_theme_load(int retro, int i, const char *name, theme_t *out) { return theme_store_load(retro, i, name, out); }

int fs_list_dir_each(const char *path, int (*fn)(const char *name, int is_dir))
{
    for (int i = 0; !strstr(path, "RETRO") && g_files && g_files[i]; i++)
        if (fn(g_files[i], 0))
            break;
    return 0;
}
fs_file_t *fs_open_read(const char *path) { return strstr(path, "/Mine.txt") ? (fs_file_t *)1 : NULL; }
long fs_read(fs_file_t *f, void *buf, unsigned long n) { (void)f; (void)n; strcpy(buf, "accent=#FF0000\n"); return 15; }
int fs_close(fs_file_t *f) { (void)f; return 0; }

/* WCAG contrast of two RGB565 colours, times 100 */
static double lum(uint16_t c)
{
    double v[3] = { (c >> 11) / 31.0, ((c >> 5) & 63) / 63.0, (c & 31) / 31.0 };

    for (int i = 0; i < 3; i++)
        v[i] = v[i] <= 0.03928 ? v[i] / 12.92 : pow((v[i] + 0.055) / 1.055, 2.4);
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}
static int contrast(uint16_t a, uint16_t b)
{
    double x = lum(a), y = lum(b);

    return (int)(100.0 * ((x > y ? x : y) + 0.05) / ((x > y ? y : x) + 0.05));
}

static int failures = 0;

#define CHECK(cond, name) do { \
    if (cond) { printf("  PASS: %s\n", name); } \
    else { printf("  FAIL: %s\n", name); failures++; } \
} while (0)

/* Sample theme exercising every key the parser knows. Values are chosen
 * distinct so a mix-up between fields is caught. */
static const char sample_theme[] =
    "# ReChord sample theme\n"
    "; second comment style\n"
    "\n"
    "name = Round Trip\n"
    "background = 0x1234\n"
    "surface=0x2345\n"
    "text = 0x3456\n"
    "text_dim=0x4567\n"
    "accent = 0x5678\n"
    "danger = 0x6789\n"
    "success=0x789A\n"
    "spacing = 7\n"
    "radius=3\n"
    "font_id = 5\n"
    "unknown_key = 42\n"
    "this line has no equals sign\n"
    "background = not_a_number\n"
    "spacing = 9\n";

int main(void)
{
    int i, j, n;

    /* ---- 1. built-in themes ---------------------------------------- */
    n = theme_count();
    CHECK(n >= 3, "at least 3 built-in themes");
    CHECK(theme_name(0) != 0 && theme_name(0)[0] != '\0',
          "theme_name(0) is a non-empty string");
    CHECK(theme_name(-1) == 0 && theme_name(n) == 0,
          "theme_name() returns NULL out of range");

    for (i = 0; i < n; i++) {
        char label[96];
        const char *name = theme_name(i);
        const theme_t *t;
        int unique = 1;

        CHECK(name != 0 && name[0] != '\0', "built-in name is non-empty");

        /* Names are unique (a settings list keyed by name needs that). */
        for (j = 0; j < n; j++)
            if (j != i && name && theme_name(j) &&
                strcmp(name, theme_name(j)) == 0)
                unique = 0;
        snprintf(label, sizeof label, "built-in %d name is unique", i);
        CHECK(unique, label);

        snprintf(label, sizeof label, "built-in %d '%s' loads", i,
                 name ? name : "?");
        CHECK(theme_load_named(name) == 0, label);

        t = theme_get();
        snprintf(label, sizeof label, "built-in %d palette is valid", i);
        CHECK(theme_validate(t) == 0, label);
        snprintf(label, sizeof label,
                 "built-in %d keeps its name after load", i);
        CHECK(strcmp(t->name, name) == 0, label);
        snprintf(label, sizeof label,
                 "built-in %d: text and accent contrast the background", i);
        CHECK(t->text != t->background && t->accent != t->background, label);
        snprintf(label, sizeof label,
                 "built-in %d: danger and success are distinct", i);
        CHECK(t->danger != t->success, label);
    }

    /* Built-in themes must actually differ from each other. */
    theme_load_named("Classic");
    {
        uint16_t classic_bg = theme_get()->background;
        uint16_t classic_accent = theme_get()->accent;
        CHECK(theme_load_named("Paper") == 0 &&
              theme_get()->background != classic_bg,
              "Paper background differs from Classic");
        CHECK(theme_load_named("Night") == 0 &&
              theme_get()->accent != classic_accent,
              "Night accent differs from Classic");
    }

    /* ---- 2. named load --------------------------------------------- */
    CHECK(theme_load_named("paper") == 0 &&
          strcmp(theme_get()->name, "Paper") == 0,
          "theme_load_named() is case-insensitive");
    {
        uint16_t before = theme_get()->background;
        CHECK(theme_load_named("NoSuchTheme") < 0,
              "unknown theme name reports an error");
        CHECK(theme_get()->background == before,
              "failed load leaves the current theme untouched");
    }

    /* ---- 3. file parser round-trip --------------------------------- */
    {
        theme_t t;
        const char *path = "theme_test_sample.theme";
        FILE *f;

        memset(&t, 0, sizeof t);
        n = theme_file_parse(sample_theme, &t);
        /* 12 known keys survive (the malformed background line is skipped;
         * spacing appears twice and is counted twice — spacing=9 wins). */
        CHECK(n == 12, "parser applied exactly the well-formed keys");
        CHECK(strcmp(t.name, "Round Trip") == 0, "name round-trips");
        CHECK(t.background == 0x1234 && t.surface == 0x2345 &&
              t.text == 0x3456 && t.text_dim == 0x4567 &&
              t.accent == 0x5678 && t.danger == 0x6789 &&
              t.success == 0x789A, "all palette fields round-trip");
        CHECK(t.spacing == 9, "duplicate key: last value wins");
        CHECK(t.radius == 3 && t.font_id == 5, "metrics round-trip");
        CHECK(theme_validate(&t) == 0, "parsed theme validates");

        /* Round-trip through the runtime slot. */
        theme_set(&t);
        CHECK(memcmp(theme_get(), &t, sizeof t) == 0,
              "theme_set()/theme_get() is identity");

        /* File loader == parser on the same bytes. */
        f = fopen(path, "w");
        CHECK(f != 0, "sample theme file created");
        if (f) {
            theme_t from_file;
            fputs(sample_theme, f);
            fclose(f);

            memset(&from_file, 0, sizeof from_file);
            CHECK(theme_file_load(path, &from_file) == 12,
                  "theme_file_load() applies the same keys");
            CHECK(memcmp(&from_file, &t, sizeof t) == 0,
                  "file loader round-trips the sample theme");
            remove(path);
        }
    }

    /* ---- 4. partial override semantics ------------------------------ */
    {
        theme_t t;
        uint16_t old_text;

        CHECK(theme_load_named("Classic") == 0, "reload Classic as base");
        t = *theme_get();
        old_text = t.text;
        CHECK(theme_file_parse("background=0x0000\n", &t) == 1,
              "one-key file applies one key");
        CHECK(t.background == 0x0000, "override writes the key present");
        CHECK(t.text == old_text, "override preserves keys not present");
    }

    /* ---- 5. DESIGN.md 5.1 tokens and selection ---------------------- */
    {
        static const char *const order[] = { "Classic", "Paper", "Night", "Contrast", "Pink" };
        theme_t t;
        int k;

        CHECK(theme_builtin_count() == 5 && theme_count() == 5 + theme_seed_count(), "five full tables, then the seeds");
        for (k = 0; k < 5; k++)
            CHECK(theme_name(k) && strcmp(theme_name(k), order[k]) == 0, "built-in order");
        CHECK(theme_index("contrast") == 3 && theme_index("PAPER") == 1, "theme_index is case-insensitive");
        CHECK(theme_index("Sepia") < 0 && theme_index(0) < 0, "theme_index of an unknown name");
        CHECK(theme_load_index(3) == 0 && strcmp(theme_get()->name, "Contrast") == 0, "theme_load_index");
        CHECK(theme_load_index(theme_count()) < 0 && theme_load_index(-1) < 0 &&
              strcmp(theme_get()->name, "Contrast") == 0, "out of range leaves the current theme");
        CHECK(theme_builtin(0) && strcmp(theme_builtin(0)->name, "Classic") == 0 && theme_builtin(5) == 0,
              "theme_builtin");
        /* sample values (8-bit tokens quantised to RGB565) */
        CHECK(theme_builtin(0)->sel_bg == 0x2B37 && theme_builtin(0)->value == 0x6DBF &&
              theme_builtin(0)->keybar_bg == 0x18E4 && theme_builtin(0)->hires == 0xED89, "Classic tokens");
        CHECK(theme_builtin(1)->header_bg == 0xEF3A && theme_builtin(1)->sel_bg == 0x9AC2, "Paper tokens");
        CHECK(theme_builtin(2)->text == 0xAD56 && theme_builtin(2)->sel_bg == 0x1A6F, "Night tokens");
        CHECK(theme_builtin(3)->accent == 0xFEA0 && theme_builtin(3)->divider == 0xFFFF &&
              theme_builtin(3)->sel_text == 0x0000, "Contrast tokens");
        for (k = 0; k < 5; k++) {
            const theme_t *b = theme_builtin(k);

            CHECK(b->sel_text != b->sel_bg && b->key_text != b->keybar_bg && b->on_accent != b->accent &&
                  b->badge_text != b->badge_bg && b->text != b->header_bg && b->bar_fill != b->bar_track,
                  "readable token pairs");
        }
        /* Look: Retro's own list; LCD from its three colours as the table had it */
        theme_set_look(1);
        CHECK(theme_count() == 4 && !strcmp(theme_name(0), "LCD") && !strcmp(theme_name(3), "Mono") &&
              theme_index("green lcd") == 2 && theme_index("Classic") < 0, "Retro's list");
        CHECK(theme_index_look(0, "Pink") == 4 && !strcmp(theme_name_look(0, 0), "Classic"), "Modern's, asked from Retro");
        CHECK(theme_load_index(0) == 0 && theme_get()->background == 0xC69C && theme_get()->surface == 0xBE3B &&
              theme_get()->text == 0x218F && theme_get()->sel_bg == 0x218F && theme_get()->sel_text == 0xC69C &&
              theme_get()->text_off == 0x8CB7 && !strcmp(theme_get()->name, "LCD"), "LCD worked out");
        theme_retro_derive(0xC69C, 0x218F, 0xFFFF, &t);
        CHECK(t.sel_bg == 0xFFFF && t.sel_text == 0x218F, "a light highlight: the ink on it");
        theme_set_look(0);
        CHECK(theme_count() == 5 + theme_seed_count() && theme_load_index(0) == 0, "back to Modern's");
        /* the seeds: every pair of colours that meets on the screen can be read, at the top and at the foot */
        for (k = 0; k < theme_seed_count(); k++) {
            const char *n = theme_seed_get(k)->name;
            struct { const char *what; uint16_t a, b; int min; } p[20];
            int c = 0;

            CHECK(theme_load_index(5 + k) == 0 && !strcmp(theme_get()->name, n) && theme_index(n) == 5 + k, "a seed loads by its place and name");
            CHECK(theme_validate(theme_get()) == 0, "a seed is a valid theme");
            t = *theme_get();
#define PAIR(w, x, y, m) (p[c].what = w, p[c].a = x, p[c].b = y, p[c++].min = m)
            PAIR("text", t.text, t.background, 700);
            PAIR("text at the foot", t.text, t.background2, 700);
            PAIR("text on a surface", t.text, t.surface, 600);
            PAIR("dim text", t.text_dim, t.background, 400);
            PAIR("dim text at the foot", t.text_dim, t.background2, 400);
            PAIR("disabled text", t.text_off, t.background, 200);
            PAIR("accent", t.accent, t.background, 400);
            PAIR("accent at the foot", t.accent, t.background2, 380);
            PAIR("on the accent", t.on_accent, t.accent, 400);
            PAIR("second accent", t.bar_fill, t.background, 250);
            PAIR("the bar on its track", t.bar_fill, t.bar_track, 180);
            PAIR("badge", t.badge_text, t.badge_bg, 450);
            PAIR("error", t.danger, t.background, 350);
            PAIR("ok", t.success, t.background, 350);
            PAIR("warning", t.warn, t.background, 350);
            if (t.grad & 8u) {
                PAIR("the chosen row (outline)", t.sel_text, t.background2, 380);
            } else {
                PAIR("the chosen row", t.sel_text, t.sel_bg, 400);
                if (t.grad & 4u) {        /* fades: rows from the surface with the text on it, cells from the accent */
                    uint16_t mid = (uint16_t)(((t.sel_bg & 0xF7DE) >> 1) + ((t.sel_bg2 & 0xF7DE) >> 1));

                    PAIR("a faded row's foot", t.text, t.sel_bg2, 450);
                    PAIR("the middle of a faded cell", t.sel_text, mid, 350);
                }
            }
            while (c--) {
                int v = contrast(p[c].a, p[c].b);

                if (v < p[c].min)
                    printf("   %s, %s: %d.%02d of %d.%02d\n", n, p[c].what, v / 100, v % 100, p[c].min / 100, p[c].min % 100);
                CHECK(v >= p[c].min, "a readable pair");
            }
        }
        /* files: listed by name after the built-ins, a built-in's name and doubles left out, no more than fit */
        {
            static const char *const some[] = { "Zebra.txt", "mine.TXT", "Alpha.txt", "classic.txt", "Synthwave.txt",
                                                "._x.txt", "no.png", "Zebra.txt", "This name is far too long.txt", NULL };
            static char many_n[64][16];
            static const char *many[65];
            int base = 5 + theme_seed_count(), fits;

            g_files = some;
            CHECK(theme_relist() == 0 && theme_count() == base + 3, "three files taken");
            CHECK(!strcmp(theme_name(base), "Alpha") && !strcmp(theme_name(base + 1), "mine") &&
                  !strcmp(theme_name(base + 2), "Zebra") && theme_index("zebra") == base + 2, "by name, after the built-ins");
            CHECK(!strcmp(theme_name(base - 1), theme_seed_get(theme_seed_count() - 1)->name) && theme_name(base + 3) == 0, "the built-ins stay");
            CHECK(theme_load_named("Alpha") < 0, "a file that cannot be read");
            for (k = 0; k < 64; k++) {
                snprintf(many_n[k], sizeof many_n[k], "Theme %02d.txt", 63 - k);
                many[k] = many_n[k];
            }
            g_files = many;
            CHECK(theme_relist() == 0, "a folder of 64");
            fits = theme_count() - base;
            printf("   %d built-ins, %d more files named \"Theme 00\" fit\n", base, fits);
            CHECK(fits >= 11 && fits < 64, "as many files as before fit, and no more than there is room");
            for (k = 1; k < fits; k++)
                CHECK(strcmp(theme_name(base + k - 1), theme_name(base + k)) < 0, "a full list is in order");
            g_files = NULL;
            CHECK(theme_relist() == 0 && theme_count() == base, "the folder gone");
        }
        /* files: #RRGGBB, aliases, new keys */
        t = *theme_builtin(0);
        CHECK(theme_file_parse("glass=#9BBC0F\nink=#0F380F\nhighlight=#306230\n", &t) == 3 && t.background == 0x9DE1 &&
              t.text == 0x09C1 && t.sel_bg == 0x3306, "Retro's three keys");
        t = *theme_builtin(0);
        CHECK(theme_file_parse("sel_bg = #2A66BE\nbg=#000000\nok = #00FF00\nscroll=0x1234\n"
                               "warn = #12345\nhires=#GG0000\n", &t) == 4,
              "four good colour lines, two bad ones skipped");
        CHECK(t.sel_bg == 0x2B37 && t.background == 0x0000 && t.success == 0x07E0 && t.scroll == 0x1234,
              "#RRGGBB quantised, bg/ok aliases");
        CHECK(t.warn == theme_builtin(0)->warn && t.hires == theme_builtin(0)->hires, "bad colours left alone");
    }

    printf("\n%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
