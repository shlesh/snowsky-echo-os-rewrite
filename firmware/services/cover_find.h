/*
 * cover_find.h -- where a song file keeps its album cover. Reads through a callback, a few bytes at a
 * time; no memory of its own.
 */
#ifndef RECHORD_SERVICES_COVER_FIND_H
#define RECHORD_SERVICES_COVER_FIND_H

#include "jpeg.h"

typedef struct {
    uint32_t a, b;                        /* the picture is somewhere in these bytes of the file */
    uint8_t un;                           /* they are an ID3 tag's "unsynchronised" ones (jpeg.h) */
} cover_place_t;

/* Place n (0, 1, ...) of a song of `size` bytes that may hold a picture: 1, or 0 when there is no more.
 * FLAC, MP3, M4A/ALAC, WMA, DSF, WAV, AIFF, APE, WavPack: from what the file says it is, not its name. */
int cover_place(jpg_read_t rd, void *u, uint32_t size, int n, cover_place_t *p);
/* The next JPEG picture in p, 2 KB a call with buf[512] to work in: 1 and p->a is its first byte;
 * 0: not yet; -1: there is none. */
int cover_seek(jpg_read_t rd, void *u, cover_place_t *p, uint8_t *buf);

#endif
