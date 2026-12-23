/* HUD terminal calls on MOST FBlock 0x82/00, OpType 6. Layouts and limits follow the packaged
 * hud-shape-qnx worker; see .claude/stories/hud-redesign/hudterm-protocol.md for where each comes from.
 * Every payload starts with the 2-byte big-endian handle of the instance it draws on. */
#ifndef HUD_PROTO_H
#define HUD_PROTO_H

#include <stddef.h>
#include <stdint.h>

#define HUD_FBLOCK 0x82
#define HUD_INST   0x00
#define HUD_OPTYPE 6                /* StartResultAck */

enum {
    HUD_SET_VISIBILITY    = 0x204,
    HUD_SWITCH_VISIBILITY = 0x20E,
    HUD_TEXT              = 0x210,
    HUD_LINE_COLOR        = 0x218,
    HUD_LINE_WIDTH        = 0x219,
    HUD_FILL_COLOR        = 0x21B,
    HUD_FILL_MODE         = 0x21C,
    HUD_POLYGON           = 0x21D,
    HUD_CIRCLE            = 0x21E,
    HUD_REMOVE_ALL        = 0x220,
    HUD_GET_SIZE          = 0xC04,
    HUD_ADD_BITMAP        = 0xC05,
    HUD_CIRCLE_DIAMETER   = 0xC09
};

enum {
    HUD_MAX_POINTS  = 99,
    HUD_MAX_TEXT    = 32,           /* UTF-16 units before the terminator */
    HUD_MAX_PAYLOAD = 6 + 4 * HUD_MAX_POINTS,
    HUD_MAX_BITMAP  = 1800,         /* ImageAddBitmap payload in one call: the control channel refused more than ~2 KB on a 6WA */
    HUD_MAX_CALLS   = 48,           /* per batch */
    HUD_IN_FLIGHT   = 3,            /* calls awaiting an answer: the factory sender's window */
    HUD_MAX_IN_FLIGHT = 32,         /* the most --in-flight takes (car run 6 W5: 32 answered cleanly, 0 errors) */
    HUD_POLY_KIND   = 3             /* the kind tachBand uses; 2 is also accepted */
};

typedef struct { int16_t x, y; } hud_point;

typedef struct {
    uint16_t fkt;
    uint16_t len;
    uint8_t p[HUD_MAX_PAYLOAD];
    const uint8_t *big;   /* NULL, or the whole payload when it does not fit p (ImageAddBitmap only); p has its start */
} hud_call;

/* The len payload bytes to send. */
const uint8_t *hud_call_bytes(const hud_call *c);

typedef struct {
    unsigned n;
    unsigned together;              /* the last calls of the batch that show it: the sender lets them go only all at once; 0: none */
    hud_call call[HUD_MAX_CALLS];
} hud_batch;

/* 1 when the call passes the same checks the packaged worker applies before sending. */
int hud_call_valid(const hud_call *c);
/* The handle the answer is matched on (first two payload bytes). */
uint16_t hud_call_handle(const hud_call *c);
const char *hud_call_name(uint16_t fkt);

void hud_batch_init(hud_batch *b);
/* Each adder returns 0, or -1 when the batch is full or the call would be refused; the batch is then
   unchanged. */
int hud_set_visibility(hud_batch *b, uint16_t h, int visible);
int hud_switch_visibility(hud_batch *b, uint16_t h, uint16_t h2);
int hud_text(hud_batch *b, uint16_t h, const char *ascii);
/* UTF-8 in, UTF-16BE out. Characters outside the BMP and bad bytes become '?'. -1 over 32 units. */
int hud_text_utf8(hud_batch *b, uint16_t h, const char *utf8);
int hud_line_color(hud_batch *b, uint16_t h, uint8_t color);
int hud_line_width(hud_batch *b, uint16_t h, uint8_t width);
int hud_fill_color(hud_batch *b, uint16_t h, uint8_t color);
int hud_fill_mode(hud_batch *b, uint16_t h, uint8_t mode);
int hud_polygon(hud_batch *b, uint16_t h, uint16_t id, const hud_point *pts, unsigned n);
int hud_remove_all(hud_batch *b, uint16_t h);
int hud_get_size(hud_batch *b, uint16_t h);
/* The 6WB cluster's form, [h][01]; it answers [h][01][w u16][h u16] (JayJay3071/nbt-android-auto). The F54 answers
   ErrorAck "invalid length" to it and takes plain [h] (st1ng/nbtevo-carplay-advanced). */
int hud_get_size_6wb(hud_batch *b, uint16_t h);

/* ImageAddBitmap (0xC05), shown on the reference car since car run 10 (2026-12-23): real RGB, no palette. Payload [h u16][x u16][y u16]
   [4 header bytes][NBT_RLE32]. NBT_RLE32 (JayJay3071/nbt-android-auto docs/CLUSTER-HUDTERMINAL.md, as iDriveDeck
   HUD-Deck sends it to Bosch clusters): pixels A B G R, rows one after another, [0x80|n][px] a run of n = 2..127,
   [n][n px] n = 1..127 literal pixels, then zeros to a multiple of 8 bytes (at least one); A = 0 is transparent.
   Header on a 6WB cluster (JayJay3071): 01 01 00 <picture no.>; HUD-Deck's Bosch header is 01 01 01 01 (ErrorAck 06 04 = wrong byte).
   Pictures show on other surfaces than polygons do: 24/25 on a 6WB cluster, 19/20 on a 6WA. See docs/bmw/windscreen-hud.md. */
/* px: w*h pixels 0xAARRGGBB, row by row. Returns the bytes written, or -1 when they do not fit in cap. */
int hud_rle32(const uint32_t *px, int w, int h, uint8_t *out, int cap);
/* Red, yellow, green, blue, white, orange over w x h: stripes from the top, or bars from the left on a surface under 60 high.
   One call, up to HUD_MAX_BITMAP bytes; a card over HUD_MAX_PAYLOAD lives in one static buffer until the next card.
   -1 when it does not fit or the batch is full. */
int hud_bitmap_test_card(hud_batch *b, uint16_t h, int w, int hgt, const uint8_t hdr[4]);

/* One part of a picture: part no. (1..parts) of parts, moved by x, y from its surface's place. buf: 10 free bytes, then n bytes of
   the RLE32 stream (n a multiple of 8, 10 + n <= HUD_MAX_BITMAP); it must stay untouched until the call is sent. The 6WB joins
   the parts and draws on the last one (BO03 firmware, and seen in the emulator). */
int hud_bitmap_part(hud_batch *b, uint16_t h, int x, int y, int part, int parts, uint8_t *buf, int n);

/* Brings a picture on h_new up, in frame container (0: none), and the undo: container hidden unless it is 0x17, which the app
   itself keeps open; both surfaces hidden and emptied. 0, or -1 when the batch is full. */
int hud_bitmap_show(hud_batch *b, uint16_t h_old, uint16_t h_new, uint16_t container);
int hud_bitmap_undo(hud_batch *b, uint16_t h_old, uint16_t h_new, uint16_t container);

/* One line per call: "fkt name handle len hex…". Returns the bytes written, like snprintf. */
int hud_call_format(const hud_call *c, char *out, size_t cap);

#endif
