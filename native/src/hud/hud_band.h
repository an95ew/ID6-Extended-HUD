/* The M band: a bent rev band 0..8, the gear and the driving mode, in real RGB (ImageAddBitmap 0xC05), after the original M band of
 * iDriveDeck's HUD-Deck / nbtevo-hud-sport (MIT). Two picture surfaces of 82/02, both in frame 38 (the terminal's TF12):
 * 39/40 (250x31) carries the flat band and its numbers, 44/45 (184x89) moved 66 px left carries the band's foot, the gear and
 * the mode. A surface goes out only when its picture changed, so a normal frame is one picture. Pure code: no I/O, no clocks.
 * Proven in the emulated 6WB (BO03), not on the car yet: .claude/stories/hud-polish/idrivedeck-bitmap.md. */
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
    HUD_BAND_PARTS = 14, HUD_BAND_SLOTS = 3, HUD_BAND_PART_MIN = 400,
    /* The MOST pipe and the head unit are shared with everything else in the car: at most 4 pictures a second for the revs, and
       after any picture the revs wait until its bytes are paid off at this rate. [inferred] 10 KB/s: about half of the 15-20
       KB/s another 6WB car reached (7 KB in 360-490 ms); ours is unmeasured. A new gear, mode or shift colour may go EVENT_MS earlier. Loads: skill system-limits, band_replay.c. */
    HUD_BAND_GAP_MS = 250, HUD_BAND_BYTES_PER_S = 10000, HUD_BAND_EVENT_MS = 500
};

/* rpm where each zone starts. Stock B58 figures until a log of this car (story hud-polish). shift: all red from here. */
typedef struct { int yellow, red, solid, shift; } hud_band_zones;
typedef struct { int rpm, gear; hud_drive_mode mode; } hud_band_values;   /* gear 0: not shown */

typedef struct {
    int have, left, hot, gear, mode;                   /* what is on the HUD now */
    uint32_t free_ms;                                  /* the revs may send again from here */
    int shown[2], up[2], slot[2];                      /* per surface pair: buffer in front, brought up yet, next send buffer */
    int len[2];                                        /* bytes of the picture last sent, to skip an equal one */
    int part;                                          /* bytes a call carries at most, header included; 0 = HUD_MAX_BITMAP */
    uint8_t last[2][HUD_BAND_BYTES];
    uint8_t out[2][HUD_BAND_SLOTS][HUD_BAND_PARTS][HUD_MAX_BITMAP];   /* calls point here until they are sent */
} hud_band;

void hud_band_zones_default(hud_band_zones *z);
void hud_band_init(hud_band *d);
/* Draws one half (0 top, 1 low) as 0xAARRGGBB, w x h of its surface; black is transparent. */
void hud_band_draw(int half, const hud_band_zones *z, const hud_band_values *v, uint32_t *px);
/* Adds the calls that bring the HUD to v: 0 when nothing changed or it is not time yet, -1 when a picture does not fit (batch unchanged). */
int hud_band_frame(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now_ms);
/* After an error or a timeout: the next frame sends everything again. */
void hud_band_forget(hud_band *d);
/* Hides frame 38 and both pairs and empties them. */
int hud_band_clear(hud_batch *b, hud_band *d);

#endif
