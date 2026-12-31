/*
 * jpeg.h -- a JPEG picture as a small square of RGB565 rows: the album covers (services/cover.c).
 *
 * Made for a player with 28 KB to spare: no picture is ever held in memory. The picture is read once
 * from top to bottom, decoded at 1/8, 1/4, 1/2 or its full size (the smallest that is still sharp) and
 * averaged into the square as it goes, its middle when it is not square. Work is done in short steps,
 * so music keeps playing; a step is never more than a few blocks or one finished row.
 *
 * Read: baseline and progressive, 8 bits, grey, YCbCr or RGB, any size up to 65535 a side, chroma at
 * full, half or quarter width and full or half height, restart markers. Of a progressive picture its
 * first pass over each component is used, which is plenty at a cover's size.
 * Not read (jpg_step says -1): arithmetic coding, lossless, 12 bits, CMYK.
 */
#ifndef RECHORD_SERVICES_JPEG_H
#define RECHORD_SERVICES_JPEG_H

#include <stdint.h>

#define JPG_MAX 196                       /* the biggest square */
#define JPG_LINES 17                      /* its rows under way: 16 lines of the picture, and one begun */
#define JPG_DCS 768                       /* a progressive picture's first pass: one row of blocks */
#define JPG_POOL 3072                     /* the readers' buffers, shared out between them */

/* Reads n bytes at offset off into buf; returns the bytes read. */
typedef uint32_t (*jpg_read_t)(void *u, uint32_t off, void *buf, uint32_t n);
/* A finished row, top down: w pixels. < 0 ends the picture (jpg_step gives -1). */
typedef int (*jpg_row_t)(void *u, int y, const uint16_t *px, int w);

typedef struct {                          /* bytes, then bits, from one place in the file */
    uint32_t pos, acc;
    uint8_t *b;
    uint16_t cap, i, have;
    uint8_t n, mk, eof, ff;
} jpg_src_t;

typedef struct {
    uint32_t lim[17];                     /* the codes of l bits end below lim[l] (16 bits, left) */
    uint16_t off[17];
    uint8_t v[162];
} jpg_huf_t;

typedef struct {                          /* a scan of the file that is used */
    jpg_src_t s;
    uint8_t n, c[3], dc[3], ss, se, al;
    uint16_t every, left;                 /* units between restart markers, and to the next */
    uint32_t eob;
    int16_t pred[3];
} jpg_scan_t;

typedef struct {
    jpg_read_t rd;
    jpg_row_t row;
    void *u;
    uint32_t end;                         /* the picture's bytes end here (or before) */
    uint32_t skip;
    uint8_t un, st, sof, nc, rgb, n, hmax, vmax, ns, si, sv, got_dc, got_ac, want;
    uint8_t slot[2][4];                   /* the tables by class and id: huf[], 255 none */
    uint8_t used;                         /* huf[] entries a used scan needs */
    uint16_t w, h, every;
    uint16_t mx, my, mcux, mcuy;          /* where it is, and how many units there are */
    int32_t m, ox, oy;                    /* the square in the scaled picture */
    uint32_t step;                        /* sixteenths of a row or column per scaled pixel, << 16 */
    int16_t out, ready;                   /* rows given; rows finished */
    int16_t size;                         /* the square's side: at most what was asked for */
    struct { uint8_t id, h, v, q, ac; uint16_t bw, bh, pw, at; } cp[3];
    jpg_src_t in;                         /* the headers' reader */
    jpg_scan_t sc[6];
    int16_t basis[64];
    int16_t co[64];
    uint16_t qt[4][64];
    jpg_huf_t huf[7];
    int16_t dc[JPG_DCS];
    uint16_t line[JPG_MAX];
    uint16_t sum[JPG_LINES][3][JPG_MAX];
    uint8_t pool[JPG_POOL];
} jpg_t;

/* The picture in [off, end) as a square of `side` (at most JPG_MAX) or, when it is smaller, its own size.
 * un: "unsynchronised" bytes (an ID3 tag's flag): a 0 after every 0xFF is not the picture's. */
void jpg_start(jpg_t *j, jpg_read_t rd, jpg_row_t row, void *u, uint32_t off, uint32_t end, int un, int side);
/* The next piece of work: 0 more to do, 1 done, -1 not a picture that can be shown. */
int jpg_step(jpg_t *j);

#endif
