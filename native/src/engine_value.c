/* The BMW formulas and unit numbers come from ID6 Apps (dme_signal_table.h, egs_signal_table.h, f150_table.h, gauge_core.c),
 * MIT License, Copyright (c) 2026 ID6 Apps contributors. Only the rows read on a car are here: a row joins only that way. */
#include "engine_value.h"

#include <string.h>

enum { DME = 0x12, EGS = 0x18 };
enum { REVS, WHO, AMBIENT, MAP_MAX, READING };
enum { SLOW_AFTER = 3, SLOW_MS = 1000, REST_AFTER = 10, REST_MS = 30000, TEMP_MS = 1000, FAST_MS = 100 /* the HUD shows no more; only a direct gateway is faster */, AMBIENT_MS = 60000 };

/* 22 F150 of the engines with the "dme8ff_r" description (B58 and its relatives; formulas read on a 340i) */
static const uint32_t k_dme[] = {
    0x0F2422, 0x0F2424, 0x0F2426, 0x0F2427, 0x0F2428, 0x0F2429, 0x0F242A, 0x0F242C, 0x0F242E,
    0x0F2460, 0x0F25A0, 0x0F25A2, 0x0F26B4, 0x0F26B8, 0x0F26E0, 0x0F26E4, 0x0F26E8, 0x0F2930,
};
static const struct { uint32_t index; uint16_t did; uint8_t width; int minus, lo, hi; } k_egs[] = {
    { 0x0F14B8, 0xDA12, 2, 48, -48, 180 },   /* GKEB23TU: read on an F34 340i and an F20 M140i */
    { 0x0F25D0, 0x6000, 1, 40, -40, 150 },   /* GSZFBCE: read on a G22 */
};

void ev_init(struct ev_poll *p) { memset(p, 0, sizeof *p); }

void ev_want(struct ev_poll *p, int revs, int kind)
{
    p->revs = revs;
    if (kind < 0 || kind >= VALUE_KINDS) kind = VALUE_OFF;
    if (kind == p->kind) return;
    p->kind = kind;
    p->fails = 0;
    p->due = 0;
}

static void obd(struct ev_request *q, uint8_t pid) { q->ecu = DME; q->n = 2; q->uds[0] = 1; q->uds[1] = pid; }
static void did(struct ev_request *q, uint8_t ecu, unsigned id) { q->ecu = ecu; q->n = 3; q->uds[0] = 0x22; q->uds[1] = (uint8_t)(id >> 8); q->uds[2] = (uint8_t)id; }

static int is_gearbox(const struct ev_poll *p) { return p->kind == VALUE_TRANS; }
/* 1: the engine's own formula; refused once, the standard values take over */
static int own(const struct ev_poll *p) { return p->who[0] > 0 && !p->refused[p->kind]; }

/* The next request for the value */
static void want_value(struct ev_poll *p, uint64_t now, struct ev_request *q)
{
    int unit = is_gearbox(p);
    p->what = READING;
    if (p->who[unit] < 0 && p->who_again[unit] && now >= p->who_again[unit]) p->who[unit] = 0;
    if ((p->kind == VALUE_BOOST || p->kind == VALUE_AFR || unit) && !p->who[unit]) {
        p->what = WHO;
        did(q, unit ? EGS : DME, 0xF150);
        return;
    }
    switch (p->kind) {
    case VALUE_BOOST:
        if (!own(p) && !p->have_max) { p->what = MAP_MAX; obd(q, 0x4F); }
        else if (!p->have_ambient || now - p->ambient_at >= AMBIENT_MS) {
            p->what = AMBIENT;
            if (own(p)) did(q, DME, 0x4201); else obd(q, 0x33);
        } else if (own(p)) did(q, DME, 0x4205);
        else obd(q, 0x0B);
        break;
    case VALUE_AFR:
        if (own(p)) did(q, DME, 0x5889);
        else obd(q, p->refused[VALUE_AFR] - (p->who[0] > 0) > 0 ? 0x24 : 0x34);   /* the wide-band sensor, by current or by voltage */
        break;
    case VALUE_INTAKE: obd(q, 0x0F); break;
    case VALUE_COOLANT: obd(q, 0x05); break;
    case VALUE_OIL: obd(q, 0x5C); break;
    default: did(q, EGS, k_egs[p->who[1] - 1].did); break;
    }
}

int ev_next(struct ev_poll *p, uint64_t now, struct ev_request *q)
{
    int value = p->kind && !(p->missing >> p->kind & 1) && now >= p->due, revs = p->revs && now >= p->rev_due;
    if (!value && !revs) return 0;
    memset(q, 0, sizeof *q);
    if (value && !(revs && p->last_value)) want_value(p, now, q);
    else { p->what = REVS; obd(q, 0x0C); }
    q->pn = q->n;
    q->prefix[0] = q->uds[0] + 0x40;
    q->prefix[1] = q->uds[1];
    q->prefix[2] = q->uds[2];
    p->sent = now;
    p->asked = p->kind;
    return 1;
}

unsigned ev_idle_ms(const struct ev_poll *p, uint64_t now)
{
    uint64_t at = now + 500;
    if (p->revs && p->rev_due < at) at = p->rev_due;
    if (p->kind && !(p->missing >> p->kind & 1) && p->due < at) at = p->due;
    return at > now ? (unsigned)(at - now) : 0;
}

static void frame(struct ev_poll *p, struct ev_result *out, double milli, int state)
{
    out->have_value = 1;
    out->value.magic = VALUE_MAGIC;
    out->value.kind = p->kind;
    out->value.milli = (int32_t)(milli < 0 ? milli - .5 : milli + .5);
    out->value.state = state;
    out->value.sampled_ms = p->sent;
}

/* This source is out: the next one, or this car does not give the value. */
static void refuse(struct ev_poll *p, struct ev_result *out)
{
    int left = p->kind == VALUE_BOOST ? 1 : p->kind == VALUE_AFR ? 2 : 0;
    if (p->who[0] <= 0 && left) left--;
    if (p->kind == VALUE_BOOST) p->have_ambient = 0;   /* from the same source as the pressure */
    if (++p->refused[p->kind] > left) {
        p->missing |= 1u << p->kind;
        frame(p, out, 0, VALUE_NOT_AVAILABLE);
    }
}

static void unknown_unit(struct ev_poll *p, uint64_t again, struct ev_result *out)
{
    int unit = is_gearbox(p);
    p->who[unit] = -1;
    if (!unit && p->who_tried) again = 0;               /* an engine that stays silent about itself is asked again once */
    p->who_tried |= !unit && again;
    p->who_again[unit] = again;
    p->fails = 0;
    if (!unit) return;
    if (again) { p->due = again; p->who[unit] = 0; }   /* silent: try later; a gearbox we do not know: never */
    else p->missing |= 1u << p->kind;
    frame(p, out, 0, VALUE_NOT_AVAILABLE);
}

static void silent(struct ev_poll *p, struct ev_result *out)
{
    ++p->fails;
    if (p->what == WHO && p->fails >= SLOW_AFTER) { unknown_unit(p, p->sent + REST_MS, out); return; }
    if (p->what == MAP_MAX && p->fails >= SLOW_AFTER) { p->have_max = 1; p->map_max = 0; }
    if (p->fails >= REST_AFTER) {
        p->due = p->sent + REST_MS;
        frame(p, out, 0, VALUE_NOT_AVAILABLE);
    } else if (p->fails >= SLOW_AFTER) p->due = p->sent + 2 * SLOW_MS + SLOW_MS;   /* a silent read itself takes up to 2 s */
}

static double u16(const uint8_t *d) { return d[0] * 256.0 + d[1]; }

/* What the bytes behind the prefix mean, in milli units; 0: no reading, -1: not the length this formula knows */
static int decode(const struct ev_poll *p, const uint8_t *d, int n, double *milli)
{
    double x;
    switch (p->kind) {
    case VALUE_BOOST:
        if (own(p)) {
            if (n != 2) return -1;
            x = u16(d) / 128;
            if (x < 20 || x > 450) return 0;
        } else {
            if (n != 1) return -1;
            if (d[0] == 255) return 0;                 /* clipped: more than it can say */
            x = p->map_max > 0 ? d[0] * p->map_max / 255 : d[0];
        }
        *milli = (x - p->ambient) * 1000;
        return 1;
    case VALUE_AFR:
        if (n != (own(p) ? 2 : 4)) return -1;
        x = own(p) ? u16(d) * 16 / 65535 : u16(d) * 2 / 65536;
        if (x < .5 || x > 2 || (!own(p) && u16(d) == 65535)) return 0;
        *milli = x * 14700;
        return 1;
    case VALUE_TRANS: {
        int row = p->who[1] - 1, t;
        if (n != k_egs[row].width) return -1;
        t = (int)(n == 1 ? d[0] : u16(d)) - k_egs[row].minus;
        if (t < k_egs[row].lo || t > k_egs[row].hi) return 0;
        *milli = t * 1000.0;
        return 1;
    }
    default:
        if (n != 1) return -1;
        if (d[0] == 255) return 0;
        *milli = (d[0] - 40) * 1000.0;
        return 1;
    }
}

static void take(struct ev_poll *p, const uint8_t *d, int n, struct ev_result *out)
{
    double x;
    int r;
    unsigned i;
    p->fails = 0;
    switch (p->what) {
    case WHO: {
        uint32_t index = n >= 3 ? (uint32_t)d[n - 3] << 16 | (uint32_t)d[n - 2] << 8 | d[n - 1] : 0;
        int unit = is_gearbox(p);
        if (unit) { for (i = 0; i < sizeof k_egs / sizeof k_egs[0]; i++) if (k_egs[i].index == index) p->who[1] = (int)i + 1; }
        else for (i = 0; i < sizeof k_dme / sizeof k_dme[0]; i++) if (k_dme[i] == index) p->who[0] = 1;
        if (!p->who[unit]) unknown_unit(p, 0, out);
        return;
    }
    case MAP_MAX:
        p->have_max = 1;
        p->map_max = n == 4 ? d[3] * 10.0 : 0;
        return;
    case AMBIENT:
        if (n != (own(p) ? 2 : 1)) { refuse(p, out); return; }
        x = own(p) ? u16(d) / 256 : d[0];
        if (x < 40 || x > 115) { p->due = p->sent + SLOW_MS; return; }
        p->ambient = x;
        p->have_ambient = 1;
        p->ambient_at = p->sent;
        return;
    default:
        r = decode(p, d, n, &x);
        if (r < 0) { refuse(p, out); return; }
        frame(p, out, r > 0 ? x : 0, r > 0 ? VALUE_OK : VALUE_NO_READING);
        p->due = p->sent + (p->kind == VALUE_BOOST || p->kind == VALUE_AFR ? FAST_MS : TEMP_MS);
    }
}

void ev_answer(struct ev_poll *p, const struct ev_request *q, int rc, unsigned negative, const uint8_t *reply, struct ev_result *out)
{
    int busy = rc == -2 && (negative == 0x21 || negative == 0x22);   /* busy, conditions not correct now */
    memset(out, 0, sizeof *out);
    out->rpm = -1;
    p->last_value = p->what != REVS;                    /* turns count what was really sent */
    if (p->what == REVS) {
        if (rc == 4) out->rpm = (reply[2] * 256 + reply[3]) / 4;
        if (rc > 0) { p->rev_fails = 0; p->rev_due = 0; }
        else if (++p->rev_fails >= SLOW_AFTER) p->rev_due = p->sent + SLOW_MS;
        return;
    }
    if (p->kind == VALUE_OFF || p->asked != p->kind) return;   /* the menu changed meanwhile */
    if (rc >= q->pn) take(p, reply + q->pn, rc - q->pn, out);
    else if (rc != -2 || busy) silent(p, out);
    else if (p->what == WHO) unknown_unit(p, 0, out);
    else if (p->what == MAP_MAX) { p->have_max = 1; p->map_max = 0; }
    else refuse(p, out);
}
