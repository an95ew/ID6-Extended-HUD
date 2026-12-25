/* What is asked for each value, on a stand-in car, and what the answers mean. */
#include "engine_value.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { SILENT = -3 };
static char g_log[4000][12];
static int g_nlog;
static uint64_t g_now;

static struct { char rq[16]; int rc; unsigned nrc; uint8_t r[16]; } g_a[24];
static int g_na;
static void says(const char *rq, const char *bytes, int n) { memset(&g_a[g_na], 0, sizeof g_a[0]); strcpy(g_a[g_na].rq, rq); g_a[g_na].rc = n; memcpy(g_a[g_na++].r, bytes, (size_t)n); }
static void refuses(const char *rq, unsigned nrc) { memset(&g_a[g_na], 0, sizeof g_a[0]); strcpy(g_a[g_na].rq, rq); g_a[g_na].rc = -2; g_a[g_na++].nrc = nrc; }
static void quiet_car(void) { g_na = g_nlog = 0; g_now = 1000; }

/* One round: 1 when something was asked. Unknown requests get no answer. */
static int turn(struct ev_poll *p, struct ev_result *out)
{
    struct ev_request q;
    char hex[12];
    int i, rc = SILENT;
    unsigned nrc = 0;
    uint8_t reply[16] = { 0 };
    if (!ev_next(p, g_now, &q)) return 0;
    assert((q.uds[0] == 0x01 && q.n == 2) || (q.uds[0] == 0x22 && q.n == 3));        /* reads only */
    assert(q.ecu == 0x12 || q.ecu == 0x18);
    assert(q.pn == q.n && q.prefix[0] == q.uds[0] + 0x40 && !memcmp(q.prefix + 1, q.uds + 1, q.n - 1u));
    snprintf(hex, sizeof hex, "%02X", q.ecu);
    for (i = 0; i < q.n; i++) snprintf(hex + 2 + 2 * i, 3, "%02X", q.uds[i]);
    if (g_nlog < 4000) strcpy(g_log[g_nlog++], hex);
    for (i = 0; i < g_na; i++) if (!strcmp(g_a[i].rq, hex)) {
        rc = g_a[i].rc; nrc = g_a[i].nrc;
        if (rc > 0) { memcpy(reply, q.prefix, q.pn); memcpy(reply + q.pn, g_a[i].r, (size_t)rc); rc += q.pn; }
    }
    g_now += rc == SILENT ? 2000 : 260;
    ev_answer(p, &q, rc, nrc, reply, out);
    return 1;
}
static int asked(const char *rq) { int i, n = 0; for (i = 0; i < g_nlog; i++) n += !strncmp(g_log[i], rq, strlen(rq)); return n; }
/* The next value frame within ms, or none */
static int value(struct ev_poll *p, unsigned ms, struct value_frame *v)
{
    uint64_t end = g_now + ms;
    struct ev_result r;
    while (g_now < end) {
        if (!turn(p, &r)) { g_now += 20; continue; }
        if (r.have_value) { *v = r.value; assert(v->magic == VALUE_MAGIC && v->sampled_ms && v->sampled_ms < g_now); return 1; }
    }
    return 0;
}
static int gives(struct ev_poll *p, int kind, int milli)
{
    struct value_frame v;
    return value(p, 5000, &v) && v.kind == kind && v.state == VALUE_OK && v.milli == milli;
}
static int missing(struct ev_poll *p, int kind)
{
    struct value_frame v;
    return value(p, 60000, &v) && v.kind == kind && v.state == VALUE_NOT_AVAILABLE;
}
/* An answer that is no reading says so at once, with every read: the last number must not stay on the HUD. */
static int no_reading(struct ev_poll *p, int kind)
{
    struct value_frame v;
    return value(p, 600, &v) && v.kind == kind && v.state == VALUE_NO_READING && !v.milli;
}
#define B58 says("1222F150", "\x0F\x24\x24", 3)
#define S55 says("1222F150", "\x0F\x1E\xA0", 3)

static void test_known_engine_boost(void)
{
    struct ev_poll p;
    quiet_car(); B58; says("12224205", "\x7D\x00", 2); says("12224201", "\x65\x00", 2);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(gives(&p, VALUE_BOOST, 149000));
    assert(!asked("1201"));
    says("12224205", "\xFF\xFF", 2);                                    /* 512 kPa: not a reading */
    assert(no_reading(&p, VALUE_BOOST) && no_reading(&p, VALUE_BOOST));
}
static void test_unknown_engine_uses_obd(void)
{
    struct ev_poll p;
    quiet_car(); S55; says("12010B", "\xC8", 1); says("120133", "\x64", 1); says("12014F", "\0\0\0\0", 4);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(gives(&p, VALUE_BOOST, 100000) && !asked("122242") && asked("12014F") == 1);
    quiet_car(); S55; says("12010B", "\xC8", 1); says("120133", "\x64", 1); says("12014F", "\0\0\0\x33", 4);   /* 255 means 510 kPa */
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(gives(&p, VALUE_BOOST, 300000));
    quiet_car(); B58; refuses("12224205", 0x31); says("12224201", "\x65\x00", 2);                             /* a known engine that refuses */
    says("12010B", "\xC8", 1); says("120133", "\x64", 1); refuses("12014F", 0x12);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(gives(&p, VALUE_BOOST, 100000));
}
static void test_clipped_map_is_no_reading(void)
{
    struct ev_poll p;
    struct value_frame v;
    quiet_car(); S55; says("12010B", "\xFF", 1); says("120133", "\x64", 1); says("12014F", "\0\0\0\x33", 4);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(value(&p, 5000, &v) && v.state == VALUE_NO_READING && no_reading(&p, VALUE_BOOST));
}
static void test_afr(void)
{
    struct ev_poll p;
    quiet_car(); B58; says("12225889", "\x10\x00", 2);
    ev_init(&p); ev_want(&p, 0, VALUE_AFR);
    assert(gives(&p, VALUE_AFR, 14700));
    says("12225889", "\xFF\xFF", 2);                                    /* lift-off: leaner than the sensor measures */
    assert(no_reading(&p, VALUE_AFR));
    quiet_car(); S55; refuses("120134", 0x12); says("120124", "\x80\x00\0\0", 4);
    ev_init(&p); ev_want(&p, 0, VALUE_AFR);
    assert(gives(&p, VALUE_AFR, 14700) && !asked("12225889") && asked("120134") == 1);
}
static void test_temperatures(void)
{
    struct ev_poll p;
    int n;
    quiet_car(); says("120105", "\x82", 1); says("12010F", "\x46", 1); refuses("12015C", 0x12);
    ev_init(&p); ev_want(&p, 0, VALUE_COOLANT);
    assert(gives(&p, VALUE_COOLANT, 90000) && !asked("1222"));
    n = g_nlog;
    { uint64_t end = g_now + 10000; struct ev_result r; while (g_now < end) if (!turn(&p, &r)) g_now += 20; }
    assert(g_nlog - n >= 9 && g_nlog - n <= 11);                        /* once a second */
    ev_want(&p, 0, VALUE_INTAKE);
    assert(gives(&p, VALUE_INTAKE, 30000));
    ev_want(&p, 0, VALUE_OIL);
    assert(missing(&p, VALUE_OIL));
    n = g_nlog;
    { struct value_frame v; assert(!value(&p, 100000, &v) && g_nlog == n); }   /* refused: never asked again */
}
static void test_trans(void)
{
    struct ev_poll p;
    quiet_car(); says("1822F150", "\x0F\x14\xB8", 3); says("1822DA12", "\x00\x8E", 2);
    ev_init(&p); ev_want(&p, 0, VALUE_TRANS);
    assert(gives(&p, VALUE_TRANS, 94000) && !asked("12"));
    quiet_car(); says("1822F150", "\x0F\x25\xD0", 3); says("18226000", "\x86", 1);
    ev_init(&p); ev_want(&p, 0, VALUE_TRANS);
    assert(gives(&p, VALUE_TRANS, 94000));
    quiet_car(); says("1822F150", "\x0F\x18\x70", 3); says("1822DA12", "\x00\x8E", 2);
    ev_init(&p); ev_want(&p, 0, VALUE_TRANS);
    assert(missing(&p, VALUE_TRANS) && !asked("1822DA12"));
}
static void test_nothing_wanted_nothing_asked(void)
{
    struct ev_poll p;
    struct ev_result r;
    uint64_t end;
    quiet_car(); B58;
    ev_init(&p); ev_want(&p, 0, VALUE_OFF);
    for (end = g_now + 3600000; g_now < end; g_now += 100) assert(!turn(&p, &r));
}
static void test_silent_unit_backs_off(void)
{
    int k;
    for (k = VALUE_BOOST; k < VALUE_KINDS; k++) {
        struct ev_poll p;
        struct value_frame v;
        uint64_t end;
        struct ev_result r;
        quiet_car();
        ev_init(&p); ev_want(&p, 0, k);
        for (end = g_now + 60000; g_now < end; ) if (!turn(&p, &r)) g_now += 20;
        assert(g_nlog <= 25 && g_nlog > 5);
        quiet_car();
        ev_init(&p); ev_want(&p, 0, k);
        assert(value(&p, 60000, &v) && v.state == VALUE_NOT_AVAILABLE && v.kind == k);
        B58; says("1822F150", "\x0F\x14\xB8", 3); says("1822DA12", "\x00\x8E", 2); says("12224205", "\x7D\x00", 2); says("12224201", "\x65\x00", 2);
        says("12225889", "\x10\x00", 2); says("120105", "\x82", 1); says("12010F", "\x46", 1); says("12015C", "\x82", 1);
        says("12010B", "\xC8", 1); says("120133", "\x64", 1); says("120134", "\x80\x00\0\0", 4);
        assert(value(&p, 70000, &v) && v.state == VALUE_OK);            /* it comes back by itself */
    }
}
static void test_busy_is_not_refused(void)
{
    struct ev_poll p;
    quiet_car(); refuses("120105", 0x21);
    ev_init(&p); ev_want(&p, 0, VALUE_COOLANT);
    { struct value_frame v; assert(!value(&p, 1500, &v)); }
    g_na = 0; says("120105", "\x82", 1);
    assert(gives(&p, VALUE_COOLANT, 90000));
}
static void test_ambient_once_a_minute(void)
{
    struct ev_poll p;
    struct ev_result r;
    uint64_t end;
    quiet_car(); B58; says("12224205", "\x7D\x00", 2); says("12224201", "\x65\x00", 2);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    for (end = g_now + 180000; g_now < end; ) if (!turn(&p, &r)) g_now += 20;
    assert(asked("12224201") >= 3 && asked("12224201") <= 4 && asked("12224205") > 650 && asked("1222F150") == 1);
}
static void test_silent_about_itself(void)
{
    struct ev_poll p;
    struct value_frame v;
    uint64_t end;
    int n = 0;
    quiet_car(); says("12010B", "\xC8", 1); says("120133", "\x64", 1); refuses("12014F", 0x12);   /* answers all but 22 F150 */
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    for (end = g_now + 600000; g_now < end; ) n += value(&p, 1000, &v);
    assert(asked("1222F150") == 6 && n > 1000);        /* two tries, then the standard values without pauses */
}
static void test_kind_change_drops_reading(void)
{
    struct ev_poll p;
    struct value_frame v;
    quiet_car(); B58; says("12224205", "\x7D\x00", 2); says("12224201", "\x65\x00", 2); says("120105", "\x82", 1);
    ev_init(&p); ev_want(&p, 0, VALUE_BOOST);
    assert(gives(&p, VALUE_BOOST, 149000));
    {   /* the menu changes while a boost read is under way: its answer is nobody's */
        struct ev_request q;
        struct ev_result r;
        uint8_t reply[8] = { 0x62, 0x42, 0x05, 0x7D, 0 };
        assert(ev_next(&p, g_now, &q));
        ev_want(&p, 0, VALUE_COOLANT);
        ev_answer(&p, &q, 5, 0, reply, &r);
        assert(!r.have_value && r.rpm == -1);
    }
    assert(value(&p, 5000, &v) && v.kind == VALUE_COOLANT);
}
static void test_revs_and_value_take_turns(void)
{
    struct ev_poll p;
    struct ev_result r;
    int i, revs = 0, vals = 0;
    quiet_car(); B58; says("12224205", "\x7D\x00", 2); says("12224201", "\x65\x00", 2); says("12010C", "\x1A\xF8", 2);
    ev_init(&p); ev_want(&p, 1, VALUE_BOOST);
    for (i = 0; i < 40; i++) { assert(turn(&p, &r)); revs += r.rpm == 1726; vals += r.have_value; }
    assert(revs == 20 && vals == 18);
    ev_want(&p, 1, VALUE_OFF);
    for (i = 0; i < 5; i++) assert(turn(&p, &r) && r.rpm == 1726);
}
static void test_silent_revs_keep_trying(void)
{
    struct ev_poll p;
    struct ev_result r;
    uint64_t end;
    quiet_car();
    ev_init(&p); ev_want(&p, 1, VALUE_OFF);
    for (end = g_now + 300000; g_now < end; ) if (!turn(&p, &r)) g_now += 20;
    says("12010C", "\x1A\xF8", 2);
    for (end = g_now + 1100; g_now < end; ) { if (!turn(&p, &r)) g_now += 20; else if (r.rpm == 1726) return; }
    assert(!"the revs come back within about a second");
}

int main(void)
{
    test_known_engine_boost();
    test_unknown_engine_uses_obd();
    test_clipped_map_is_no_reading();
    test_afr();
    test_temperatures();
    test_trans();
    test_nothing_wanted_nothing_asked();
    test_silent_unit_backs_off();
    test_busy_is_not_refused();
    test_ambient_once_a_minute();
    test_silent_about_itself();
    test_kind_change_drops_reading();
    test_revs_and_value_take_turns();
    test_silent_revs_keep_trying();
    puts("test-engine-value: ok");
    return 0;
}
