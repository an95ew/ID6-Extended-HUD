/* What to read for the one live value on the HUD, and what the answer means. Pure: no I/O, no clock.
 * Only OBD service 01 and UDS 22, both reads. A BMW formula (22 ...) is used only on an engine or gearbox on which it was read on a car;
 * every other car gets the standard OBD values, or "not available". A reading out of range or clipped is no reading. */
#ifndef ENGINE_VALUE_H
#define ENGINE_VALUE_H

#include "drive_frame.h"

#include <stdint.h>

struct ev_request { uint8_t ecu, n, uds[3], pn, prefix[3]; };
struct ev_result { int rpm; int have_value; struct value_frame value; };   /* rpm -1: none */

struct ev_poll {
    int revs, kind;
    int what, asked, last_value;       /* the request under way and its kind; the last one was for the value: turns with the revs */
    uint64_t sent, due, rev_due;
    unsigned fails, rev_fails;         /* no answer, in a row */
    unsigned missing;                  /* bit per kind: this car does not give it */
    int who[2];                        /* engine, gearbox: 0 not asked, 1.. known (its row), -1 unknown */
    uint64_t who_again[2];             /* unknown because it was silent: ask again from here */
    int who_tried;
    int refused[VALUE_KINDS];          /* sources of this kind refused so far */
    int have_ambient, have_max;
    double ambient, map_max;           /* kPa; map_max: what 01 0B's 255 means, 0 = 1 kPa a step */
    uint64_t ambient_at;
};

void ev_init(struct ev_poll *p);
/* A new kind forgets the old one's failures; who the units are stays. */
void ev_want(struct ev_poll *p, int revs, int kind);
/* 1: send out, then give the answer to ev_answer; 0: nothing due. */
int ev_next(struct ev_poll *p, uint64_t now, struct ev_request *out);
/* How long nothing will be due, at most 500 ms. */
unsigned ev_idle_ms(const struct ev_poll *p, uint64_t now);
/* rc and negative as from diag_link_request (not -1: after a lost link start again with ev_init). */
void ev_answer(struct ev_poll *p, const struct ev_request *q, int rc, unsigned negative, const uint8_t *reply, struct ev_result *out);

#endif
