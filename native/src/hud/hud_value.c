#include "hud_value.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_name[VALUE_KINDS] = { "", "BOOST", "AFR", "INTAKE", "COOLANT", "OIL", "TRANS" };

const char *hud_value_name(int kind) { return kind > 0 && kind < VALUE_KINDS ? k_name[kind] : ""; }

void hud_value_init(hud_value *v) { memset(v, 0, sizeof *v); }

void hud_value_want(hud_value *v, int kind, int units)
{
    if (kind == v->kind && units == v->units) return;
    v->kind = kind;
    v->units = units;
    v->have = v->held = 0;
}

void hud_value_feed(hud_value *v, const struct value_frame *f)
{
    if (f->kind <= VALUE_OFF || f->kind >= VALUE_KINDS) return;
    if (f->state == VALUE_NOT_AVAILABLE) v->missing |= 1u << f->kind;   /* said once: also when another one is chosen by now */
    else v->missing &= ~(1u << f->kind);
    if (f->kind != v->kind) return;
    if (f->state != VALUE_OK) { v->have = v->held = 0; return; }
    v->have = 1;
    v->milli = f->milli;
    v->at = (uint32_t)f->sampled_ms;
}

int hud_value_missing(const hud_value *v) { return v->missing >> v->kind & 1; }

void hud_value_look(hud_value *v, int engine_on, uint32_t now_ms, hud_value_text *out)
{
    int tenths = v->kind == VALUE_AFR || (v->kind == VALUE_BOOST && !v->units), fast = v->kind == VALUE_BOOST || v->kind == VALUE_AFR, n;
    double x;
    memset(out, 0, sizeof *out);
    if (!engine_on) v->have = 0;
    if (v->have && (int32_t)(now_ms - v->at) > (fast ? HUD_VALUE_FAST_STALE_MS : HUD_VALUE_TEMP_STALE_MS)) v->have = 0;
    if (!v->have) { v->held = 0; return; }
    x = v->kind == VALUE_BOOST ? v->milli / (v->units ? 6894.757 : 10000) : v->kind == VALUE_AFR ? v->milli / 100. : v->units ? v->milli * .0018 + 32 : v->milli / 1000.;
    if (!v->held || fabs(x - v->step) > .6) v->step = (int)floor(x + .5);
    v->held = 1;
    n = v->step;
    if (n > 999 || n < -99) return;   /* no such reading; it would not fit its place */
    if (tenths) snprintf(out->digits, sizeof out->digits, "%s%d.%d", n < 0 ? "-" : "", abs(n) / 10, abs(n) % 10);
    else snprintf(out->digits, sizeof out->digits, "%d", n);
    strcpy(out->name, k_name[v->kind]);
    strcpy(out->unit, v->kind == VALUE_BOOST ? (v->units ? "PSI" : "BAR") : v->kind == VALUE_AFR ? "" : v->units ? "*F" : "*C");
}
