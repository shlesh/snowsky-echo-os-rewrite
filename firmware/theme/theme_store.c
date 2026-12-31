/*
 * theme_store.c -- the themes the picker offers: the built-ins (themes_builtin.c), then each
 * GILB/THEMES/<name>.txt on Internal (theme_file.c's key=value format; GILB's Land's theme
 * editor writes them). Look: Retro has its own: the Retro built-ins (themes_builtin.c, three
 * colours each), then GILB/THEMES/RETRO/<name>.txt, whose glass, ink and highlight (default:
 * LCD's) make the whole theme (theme_retro_derive); any other key the file names still applies.
 * In the viz overlay with the built-in table and the parser (startup/ap_ovl.c ap_theme_scan /
 * ap_theme_load), so main memory keeps only the current theme and the names (theme.c).
 *
 * A file theme starts from Classic and overrides what the file names: a file of one line is a
 * whole theme, and a typo costs that line only. Its name is the file's (without .txt); a name longer
 * than THEME_NAME_MAX - 1 (23 bytes), a file named as a built-in, a second file of the same name, or one
 * whose name does not fit the list any more (THEME_NAMES bytes in all) is left out. Files are listed by name.
 */
#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "theme_priv.h"
#include "services/log.h"
#include "services/fs.h"

static struct {
    char *names, *files, *end, *cap;     /* one after another, a NUL each; files: after the built-ins */
    int n;
} S;

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int name_cmp(const char *a, const char *b)   /* ASCII case-insensitive */
{
    while (*a && lower((unsigned char)*a) == lower((unsigned char)*b))
        a++, b++;
    return lower((unsigned char)*a) - lower((unsigned char)*b);
}

/* Built-in i's name, NULL after the last */
static const char *theme_store_name(int retro, int i)
{
    const theme_seed_t *s;

    if (retro)
        return i < theme_retro_count() ? theme_retro_get(i)->name : NULL;
    if (i < theme_builtin_count())
        return theme_builtin_name(i);
    s = theme_seed_get(i - theme_builtin_count());
    return s ? s->name : NULL;
}

static int found(const char *name, int is_dir)
{
    size_t len = strlen(name), k;
    char stem[THEME_NAME_MAX];
    char *at;

    if (is_dir || len < 5 || name[len - 4] != '.' || lower(name[len - 3]) != 't' || lower(name[len - 2]) != 'x' ||
        lower(name[len - 1]) != 't' || name[0] == '.')
        return 0;                        /* (not a .txt; "._x.txt": a Mac's resource file) */
    /* A name of THEME_NAME_MAX bytes or more (without .txt) is skipped, as layout.c skips one: cut to fit,
     * it was listed and then failed to load (the path is built from the cut name). F1, 2026-11-30. */
    if (len - 4 > sizeof stem - 1)
        return 0;
    k = len - 4;
    memcpy(stem, name, k);
    stem[k] = 0;
    for (at = S.names; at < S.end; at += strlen(at) + 1)
        if (!name_cmp(at, stem))
            return 0;                    /* (a built-in's name, or there already) */
    if ((size_t)(S.cap - S.end) < k + 1 || S.n > 250)
        return 0;
    for (at = S.files; at < S.end && name_cmp(at, stem) < 0; at += strlen(at) + 1)
        ;                                /* (by name) */
    memmove(at + k + 1, at, (size_t)(S.end - at));
    memcpy(at, stem, k + 1);
    S.end += k + 1;
    S.n++;
    return 0;
}

int theme_store_scan(int retro, char *names, int cap)
{
    const char *b;

    S.names = S.end = names;
    S.cap = names + cap;
    for (S.n = 0; (b = theme_store_name(retro, S.n)) != NULL; S.n++)
        S.end += snprintf(S.end, (size_t)(S.cap - S.end), "%s", b) + 1;   /* (they fit: tests/test_theme.c) */
    S.files = S.end;
    (void)fs_list_dir_each(retro ? THEME_RETRO_DIR : THEME_DIR, found);   /* (no folder: the built-ins alone) */
    return S.n;
}

int theme_store_load(int retro, int i, const char *name, theme_t *out)
{
    char path[72], text[1024];
    fs_file_t *f;
    long n;

    if (retro && i < theme_retro_count()) {
        const theme_retro_t *b = theme_retro_get(i);

        theme_retro_derive(b->glass, b->ink, b->highlight, out);
        str_put(out->name, sizeof out->name, b->name);
        return 0;
    }
    if (!retro && i < theme_builtin_count()) {
        theme_builtin_load(i, out);
        return 0;
    }
    if (!retro && i < theme_builtin_count() + theme_seed_count()) {
        const theme_seed_t *b = theme_seed_get(i - theme_builtin_count());

        theme_seed_derive(b, out);
        str_put(out->name, sizeof out->name, b->name);
        return 0;
    }
    snprintf(path, sizeof path, "%s/%s.txt", retro ? THEME_RETRO_DIR : THEME_DIR, name);
    if (!(f = fs_open_read(path)))
        return -1;
    n = fs_read(f, text, sizeof text - 1);
    fs_close(f);
    if (n < 0)
        return -1;
    text[n] = 0;                         /* (a longer file: its first 1023 bytes) */
    if (retro) {                         /* its three colours (glass, ink, highlight: theme_file.c), the rest
                                            worked out from them, then whatever else it names */
        const theme_retro_t *b = theme_retro_get(0);

        out->background = b->glass;
        out->text = b->ink;
        out->sel_bg = 0x0001u;           /* (not named: the ink; 0x0001, #000008, stands for that) */
        (void)theme_file_parse(text, out);
        theme_retro_derive(out->background, out->text, out->sel_bg == 0x0001u ? out->text : out->sel_bg, out);
    } else {
        theme_builtin_load(0, out);
    }
    (void)theme_file_parse(text, out);
    str_put(out->name, sizeof out->name, name);
    return 0;
}
