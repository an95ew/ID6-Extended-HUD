/* The M band: a bent rev band 0..8, the gear and the shift lights, in real RGB (ImageAddBitmap 0xC05), in the look of the BMW M cars'
 * HUD (BMW M's film, owner 2026-12-23). The band is cream with a red tip and never changes colour; the warning is a row of nine
 * slanted fields over it: six yellow, three red from the shift point, all red and flashing over the limit. No driving mode.
 * Five picture surfaces of 82/02, 25 in frame 23, on top, the others in frame 38:
 *   40 rail, notches, numbers, zone lines and, in black, the gaps between the lights: sent once;
 *   25 the bar from 2 on, 45 the bar's bend, 44 the gear, 39 the lights, each always in its own box. Flashing only hides and shows 39.
 * Every picture is one call and the bar is always one picture: below 2000 rpm the bend 45 moves, above it the straight part 25, which also
 * covers the bend's tip. So the HUD never shows a part of a change.
 * The space right of the gear (HUD_BAND_FREE_*) stays empty: the camera warning's place.
 * Pure code: no I/O, no clocks. Not on the car yet in this form. */
#ifndef HUD_BAND_H
#define HUD_BAND_H

#include "hud_proto.h"

enum {
    HUD_BAND_FRAME = 38, HUD_BAND_FRAME2 = 23,
    HUD_BAND_W = 250, HUD_BAND_H_PX = 116,
    HUD_BAND_FREE_X = 104, HUD_BAND_FREE_Y = 50,   /* from here to the right and down nothing is drawn */
    HUD_BAND_STILL = 6000, HUD_BAND_BYTES = 1400,   /* the most a still picture, a moving one may take */
    HUD_BAND_PIECE = 610,        /* one call of a still picture: small, so the revs get through between two */
    HUD_BAND_SLOTS = 6, HUD_BAND_PART_MIN = 400,
    /* The MOST pipe and the head unit are shared with everything else in the car: 10 pictures a second at most (the revs come 10
       times a second), and 6 KB/s on average: this car takes pictures one after another at ~7.7 KB/s [car, run 10 C5e], and a longer
       queue runs into the 1.5 s answer timeout. Every byte sent is a debt paid off at that rate; the revs stop while it is above REVS_MS, a new
       gear or light above EVENT_MS. Loads: skill system-limits, band_replay.c. */
    HUD_BAND_GAP_MS = 100, HUD_BAND_BYTES_PER_S = 6000, HUD_BAND_REVS_MS = 200, HUD_BAND_EVENT_MS = 300,
    HUD_BAND_HOLD_MS = 600,      /* a call waits this long (normal: 250-400): the link is busy, so the revs leave it alone */
    HUD_BAND_WARN_RPM = 700,     /* the first yellow light, before the shift point */
    HUD_BAND_LIMIT_BACK = 100,   /* the flashing ends this far under the limit */
    HUD_BAND_FLASH_MS = 200,     /* on, off: two updates of the revs each, so the rhythm is even */
    HUD_BAND_LEVELS = 3
};

typedef struct { int yellow, red, shift, limit; } hud_band_zones;   /* yellow, red: the zone line on the scale, on top of the bar; shift, limit: the lights */
typedef struct { int rpm, gear; } hud_band_values;                  /* gear 0: not shown */

typedef struct {
    int step, have;                                    /* the start picture: how far, and on the HUD */
    int left, gear;                                    /* what is on the HUD now */
    int lit, shown;                                    /* the lights: which, and whether seen (the flashing) */
    int chunk;                                         /* pieces of the artwork sent */
    hud_band_values start;                             /* the start picture's values: its surfaces go out one after another */
    uint32_t paid_ms, sent_ms, flash_ms;               /* the debt is paid off here; the last picture; start of the flashing */
    int hold;                                          /* set by the caller each time: the link is busy, no revs now */
    int part;                                          /* bytes a call carries at most, header included; 0 = HUD_MAX_BITMAP */
    int slot[5], len[5];                               /* per moving picture: next send buffer, bytes last sent */
    uint8_t last[5][HUD_BAND_BYTES];                   /* the picture last sent, to skip an equal one */
    /* calls point here until they are sent */
    uint8_t out[5][HUD_BAND_SLOTS][HUD_BAND_BYTES + 60];
    uint8_t still[HUD_BAND_STILL + 160];
} hud_band;

void hud_band_zones_default(hud_band_zones *z);
/* Which lights are on: 0 none, 1..6 yellow, 7..9 red too, 10 over the limit: all red, flashing. */
int hud_band_lights(const hud_band_zones *z, int rpm);
/* Smoothness level 1..3 -> pictures under way at once (hud_sender_set_depth). The byte budget and the 10 a second (as often as the
   car sends new revs) are the same on every level. */
unsigned hud_band_depth(int level);
void hud_band_init(hud_band *d);
/* Draws the still pictures ahead: seconds on the head unit, so call it before the link is opened, never while answers wait. */
void hud_band_prepare(const hud_band_zones *z);
/* The whole picture as the driver sees it, HUD_BAND_W x HUD_BAND_H_PX, 0xAARRGGBB; for tests and previews. */
void hud_band_compose(const hud_band_zones *z, const hud_band_values *v, uint32_t *px);
/* Adds the calls that bring the HUD to v: 0 when nothing changed or it is not time yet, -1 when a picture does not fit (batch unchanged). */
int hud_band_frame(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now_ms);
/* After an error or a timeout: the HUD goes dark and comes back whole, as at the start: the artwork needs several calls, and its parts would show. */
void hud_band_forget(hud_band *d);
/* Hides frame 38 and the five surfaces and empties them. */
int hud_band_clear(hud_batch *b, hud_band *d);

#endif
