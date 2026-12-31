/*
 * cover.h -- the songs' own album covers (the ECHO). A cover is made once, from the picture inside the
 * song or beside it, at exactly the size it is shown at, and kept as a file; from then on it is read
 * row by row while the screen is drawn (ui/layout.c, ui/nav.c), as a cover56.rgb is.
 *
 * The files: GILB/COVERS/<first digit>/<key>.<side> on the card (or Internal: Settings > Library data),
 * side x side RGB565 rows top down, nothing else in them. The key: the album's name and its folder; of a
 * song without an album name, the song. A refresh of the whole library deletes them all.
 *
 * The work is the cov overlay's (services/cover.c), in the library job's phase window with the job's
 * part of the shared buffer (services/scratch.h): only while no library job runs, 3 ms a pass and only
 * with audio headroom, as the job itself.
 */
#ifndef RECHORD_COVER_H
#define RECHORD_COVER_H

#include "fs.h"

typedef struct {
    fs_ref_t song;
    uint32_t key;
    uint8_t side, on;
} cov_ask_t;
extern cov_ask_t g_cov_ask[2];       /* to be made: Now Playing's, the album grid's */
extern uint8_t g_cov_side;           /* the side of the layout's cover (ui/layout.c says when it draws it) */
extern uint8_t g_cov_new;            /* look again: a cover is ready, or g_cov_side is another */
extern uint8_t g_cov_wipe;           /* delete them all */

/* ---- resident gates (startup/ap_ovl.c) ---- */
/* The song's cover for Now Playing: np_now_t's cover (bit 0: g_np_cover is loaded, bit 1: g_np_cover_hi
 * names its file); 0: none yet, and it is asked for. */
int ap_cov_np(const fs_ref_t *song, const char *album);
void ap_cov_grid(fs_ref_t *out, const fs_ref_t *song, const char *album);   /* size 0: none yet */
void ap_cov_poll(void);              /* every main-loop pass, before the library's */

/* ---- in the overlay ---- */
int cov_np(const fs_ref_t *song, const char *album);
void cov_grid(fs_ref_t *out, const fs_ref_t *song, const char *album);
void cov_step(int stop);             /* stop: the library's job runs, the buffer is its */

#endif
