/* The live value on the HUD: from the collector's reading to the text that is drawn. Pure: no I/O, no clock.
 * Actual data only: no reading, or one that is too old, gives an empty text. */
#ifndef HUD_VALUE_H
#define HUD_VALUE_H

#include "drive_frame.h"

#include <stdint.h>

enum { HUD_VALUE_FAST_STALE_MS = 1500, HUD_VALUE_TEMP_STALE_MS = 5000 };   /* boost and AFR; temperatures: since they were asked for */

typedef struct { char digits[8], name[8], unit[4]; } hud_value_text;   /* digits "": nothing. '*' in unit is the degree sign */

typedef struct {
    int kind, units;          /* VALUE_*; 0 metric, 1 imperial */
    int have, milli;
    uint32_t at;              /* the reading's own time */
    int held, step;           /* the number shown, in its smallest steps: kept until the reading is clearly past it, so noise does not make it flicker */
    unsigned missing;         /* bit per kind: the collector says this car does not give it */
} hud_value;

void hud_value_init(hud_value *v);
/* A change forgets the reading: no old number under a new name. */
void hud_value_want(hud_value *v, int kind, int units);
/* Another kind than wanted is ignored. */
void hud_value_feed(hud_value *v, const struct value_frame *f);
/* The engine off empties it and forgets the reading. */
void hud_value_look(hud_value *v, int engine_on, uint32_t now_ms, hud_value_text *out);
/* 1: this car does not give the wanted value. */
int hud_value_missing(const hud_value *v);
/* The menu name on the HUD, "" for none. */
const char *hud_value_name(int kind);

#endif
