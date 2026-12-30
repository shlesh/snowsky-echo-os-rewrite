/*
 * theme_priv.h — private to firmware/theme/ (built-in table access).
 *
 * Other modules must NOT include this file: they consume theme.h only.
 * It exists so theme.c can enumerate the .c data table without exposing
 * the table layout to the rest of the firmware.
 */
#ifndef THEME_PRIV_H
#define THEME_PRIV_H

#include "theme.h"

int           theme_builtin_count(void);
const char   *theme_builtin_name(int i);   /* NULL if i out of range */
void          theme_builtin_load(int i, theme_t *out);

/* A built-in with every colour given: theme_t's colours in theme_t's order, without what is the same in all */
typedef struct {
    const char *name;
    uint16_t background, surface, text, text_dim, accent, danger, success, header_bg, divider, text_off, on_accent,
             sel_bg, sel_text, value, keybar_bg, key_text, key_hold, key_press, bar_track, bar_fill, badge_bg,
             badge_text, hires, warn, scroll;
    uint16_t radius;
} theme_full_t;

/* Modern's built-ins after the tables above: six colours each, the rest worked out. style: theme.h grad's bits */
enum { SEED_FADE = 4, SEED_OUTLINE = 8 };
typedef struct { const char *name; uint16_t top, foot, text, accent, second; uint8_t style; } theme_seed_t;
int theme_seed_count(void);
const theme_seed_t *theme_seed_get(int i);
void theme_seed_derive(const theme_seed_t *s, theme_t *out);

/* theme_store.c (the device: in an overlay): every theme's name into names, one after another with a NUL
 * each, cap bytes in all (the built-ins, then RECHORD/THEMES/'s files); returns how many. Theme i (named
 * name) into *out: 0, or < 0 (its file could not be read). */
int theme_store_scan(int retro, char *names, int cap);
int theme_store_load(int retro, int i, const char *name, theme_t *out);

/* What theme.c calls: the store through its overlay's gate (startup/ap_ovl.c; < 0 when the
 * overlay cannot be had), or the store itself (the host test). */
int ap_theme_scan(int retro, char *names, int cap);
int ap_theme_load(int retro, int i, const char *name, theme_t *out);

/* Look: Retro's built-ins (themes_builtin.c): name and its three colours (RGB565). */
typedef struct { const char *name; uint16_t glass, ink, highlight; } theme_retro_t;
int theme_retro_count(void);
const theme_retro_t *theme_retro_get(int i);
/* A whole Retro theme from its three colours (theme_store.c). */
void theme_retro_derive(uint16_t glass, uint16_t ink, uint16_t highlight, theme_t *out);

#endif /* THEME_PRIV_H */
