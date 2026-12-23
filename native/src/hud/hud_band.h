/* The M band: a bent rev band 0..8, the gear and the driving mode, in real RGB (ImageAddBitmap 0xC05), after the M cars' HUD.
 * Four picture surfaces of 82/02, all in frame 38 (the terminal's TF12) and all visible at once:
 *   39 the band's still artwork, 40 its moving fill (250x31, the level part);
 *   44 the foot, the numbers, the gear and the mode, 45 the foot's fill (184x89, moved 66 px left).
 * A new picture replaces the old one on its surface, so the revs cost only the small fill; the artwork goes out when the gear, the
 * mode or the shift colour changes. Pure code: no I/O, no clocks.
 * Shown on the car in run 10 (2026-12-23): .claude/stories/hud-polish/car-run-10/README.md. */
#ifndef HUD_BAND_H
#define HUD_BAND_H

#include "hud_proto.h"
#include "hud_scene.h"

enum {
    HUD_BAND_FRAME = 38,
    HUD_BAND_TOP_W = 250, HUD_BAND_TOP_H = 31, HUD_BAND_TOP_Y = 18,   /* design rows 18..48 */
    HUD_BAND_LOW_W = 184, HUD_BAND_LOW_H = 89, HUD_BAND_LOW_Y = 27,   /* design rows 27..115 */
    HUD_BAND_LOW_DX = -66,   /* 44/45 sit 66 px right of 39/40 */
    HUD_BAND_BYTES = 5400,        /* the most one picture may take (seen: 4432) */
    HUD_BAND_PARTS = 14, HUD_BAND_SLOTS = 4, HUD_BAND_PART_MIN = 400,
    /* The MOST pipe and the head unit are shared with everything else in the car: 10 pictures a second at most (the revs come 10
       times a second), and 6 KB/s on average: this car takes pictures one after another at ~7.7 KB/s [car, run 10 C5e], and a longer
       queue runs into the 1.5 s answer timeout. Every byte sent is a debt paid off at that rate; the revs stop while it is above REVS_MS, a new
       gear, mode or shift colour above EVENT_MS. Loads: skill system-limits, band_replay.c. */
    HUD_BAND_GAP_MS = 100, HUD_BAND_BYTES_PER_S = 6000, HUD_BAND_REVS_MS = 200, HUD_BAND_EVENT_MS = 300
};

/* rpm where each zone starts. Stock B58 figures until a log of this car (story hud-polish). shift: all red from here. */
typedef struct { int yellow, red, solid, shift; } hud_band_zones;
typedef struct { int rpm, gear; hud_drive_mode mode; } hud_band_values;   /* gear 0: not shown */

typedef struct {
    int have, left, hot, gear, mode;                   /* what is on the HUD now */
    uint32_t paid_ms, sent_ms;                         /* the debt is paid off here; the last picture went out */
    int part;                                          /* bytes a call carries at most, header included; 0 = HUD_MAX_BITMAP */
    int up[4], slot[4], len[4];                        /* per surface: brought up yet, next send buffer, bytes last sent */
    uint8_t last[4][HUD_BAND_BYTES];                   /* the picture last sent, to skip an equal one */
    uint8_t out[4][HUD_BAND_SLOTS][HUD_BAND_BYTES + 10 * HUD_BAND_PARTS];   /* calls point here until they are sent */
} hud_band;

void hud_band_zones_default(hud_band_zones *z);
void hud_band_init(hud_band *d);
/* Draws the fixed artwork ahead: ~4 s on the head unit [car], so call it before the link is opened, never while answers wait. */
void hud_band_prepare(const hud_band_zones *z, int gear, hud_drive_mode mode);
/* Draws one half (0 top, 1 low) as 0xAARRGGBB, w x h of its surface; black is transparent. */
void hud_band_draw(int half, const hud_band_zones *z, const hud_band_values *v, uint32_t *px);
/* One surface's picture: layer 0 the still artwork, 1 the fill alone. The fill over the artwork is hud_band_draw's picture. */
void hud_band_layer(int half, int layer, const hud_band_zones *z, const hud_band_values *v, uint32_t *px);
/* Adds the calls that bring the HUD to v: 0 when nothing changed or it is not time yet, -1 when a picture does not fit (batch unchanged). */
int hud_band_frame(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now_ms);
/* After an error or a timeout: the next frame sends everything again. */
void hud_band_forget(hud_band *d);
/* Hides frame 38 and the four surfaces and empties them. */
int hud_band_clear(hud_batch *b, hud_band *d);

#endif
