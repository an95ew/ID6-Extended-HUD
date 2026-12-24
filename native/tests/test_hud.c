#include "hud/hud_proto.h"
#include "hud/hud_scene.h"
#include "hud/hud_sender.h"
#include "hud/hud_app.h"
#include "hud/hud_gear.h"
#include "hud/hud_cds.h"
#include "hud/hud_band.h"
#include "hud/hud_value.h"
#include "hud/hud_cam.h"
#include "drive_frame.h"
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "hud/hud_strip.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const hud_call *last(const hud_batch *b) { return &b->call[b->n - 1]; }

static void test_proto(void) {
    hud_batch b;
    hud_point pts[HUD_MAX_POINTS + 1];
    char line[2048];
    unsigned i;
    memset(pts, 0, sizeof pts);
    hud_batch_init(&b);
    /* The fill colour call seen in the packaged worker's draw(): 00 05 04. */
    assert(hud_fill_color(&b, 5, 4) == 0);
    assert(last(&b)->fkt == 0x21B && last(&b)->len == 3 && !memcmp(last(&b)->p, "\x00\x05\x04", 3));
    assert(hud_set_visibility(&b, 1, 1) == 0 && last(&b)->len == 3 && last(&b)->p[2] == 1);
    assert(hud_switch_visibility(&b, 5, 6) == 0 && !memcmp(last(&b)->p, "\x00\x05\x00\x06", 4));
    assert(hud_remove_all(&b, 6) == 0 && last(&b)->len == 2);
    assert(hud_get_size(&b, 5) == 0 && last(&b)->fkt == 0xC04);
    /* Polygon: handle, id, kind 3, count, then x/y big-endian. */
    pts[0].x = 258; pts[0].y = -2;
    assert(hud_polygon(&b, 5, 0x0102, pts, 1) == 0 && last(&b)->len == 10);   /* the shortest the worker accepts */
    hud_batch_init(&b);
    assert(hud_polygon(&b, 5, 0x0102, pts, 4) == 0);
    assert(last(&b)->len == 22 && last(&b)->p[2] == 1 && last(&b)->p[3] == 2 && last(&b)->p[4] == 3 && last(&b)->p[5] == 4);
    assert(last(&b)->p[6] == 0x01 && last(&b)->p[7] == 0x02 && last(&b)->p[8] == 0xFF && last(&b)->p[9] == 0xFE);
    assert(hud_polygon(&b, 5, 1, pts, HUD_MAX_POINTS) == 0 && last(&b)->len == HUD_MAX_PAYLOAD);
    assert(hud_polygon(&b, 5, 1, pts, HUD_MAX_POINTS + 1) == -1);
    assert(hud_polygon(&b, 5, 1, pts, 0) == -1);
    /* Cyrillic street names: UTF-8 in, UTF-16BE out. */
    assert(hud_text_utf8(&b, 2, "вул.") == 0 && last(&b)->len == 13 &&
           !memcmp(last(&b)->p, "\x00\x02\x00\x04\x32\x04\x43\x04\x3B\x00\x2E\x00\x00", 13));
    assert(hud_text_utf8(&b, 2, "a\xF0\x9F\x9A\x97" "b") == 0 && last(&b)->p[6] == '?' && last(&b)->len == 11);
    /* Text: handle, 0, UTF-16BE, 0000; 32 characters at most. */
    assert(hud_text(&b, 3, "6800") == 0 && last(&b)->len == 13 && !memcmp(last(&b)->p, "\x00\x03\x00\x00\x36\x00\x38", 7));
    assert(hud_text(&b, 3, "") == 0 && last(&b)->len == 5);
    assert(hud_text(&b, 3, "123456789012345678901234567890123") == -1);
    /* Handle 0 is refused, and the batch is left as it was. */
    i = b.n;
    assert(hud_fill_color(&b, 0, 4) == -1 && b.n == i);
    hud_batch_init(&b);
    for (i = 0; i < HUD_MAX_CALLS; i++) assert(hud_remove_all(&b, 5) == 0);
    assert(hud_remove_all(&b, 5) == -1 && b.n == HUD_MAX_CALLS);
    /* The validator refuses what the packaged worker refuses. */
    {
        hud_call c;
        memset(&c, 0, sizeof c);
        c.fkt = HUD_SET_VISIBILITY; c.len = 3; c.p[1] = 1; c.p[2] = 2;
        assert(!hud_call_valid(&c));
        c.fkt = 0x215; c.p[2] = 0;   /* ImageSetRotation is never sent */
        assert(!hud_call_valid(&c));
        c.fkt = HUD_CIRCLE; c.len = 19; c.p[4] = 3;
        c.p[11] = 0x00; c.p[12] = 0x00; c.p[13] = 0x1C; c.p[14] = 0x21;   /* 7201 */
        assert(!hud_call_valid(&c));
        c.p[14] = 0x20;                                                  /* 7200 */
        assert(hud_call_valid(&c));
    }
    hud_batch_init(&b);
    hud_fill_color(&b, 5, 4);
    assert(hud_call_format(&b.call[0], line, sizeof line) > 0 && !strcmp(line, "21B ImageSetFillColor 5 3 000504"));
}

static void test_fields(void) {
    hud_profile p;
    double lo, hi;
    int i;
    hud_profile_b58(&p);
    /* Owner, 2026-11-18: low 0-5000 (from 0 since 2026-11-19, was 1000), middle 5000-6000, tallest 6000 to the 7000 redline; the zones follow the end. */
    assert(p.shift == 7000 && p.yellow == 5000 && p.red == 6000);
    hud_field_span(&p, 0, &lo, &hi);
    assert(lo == 0 && hi > 833 && hi < 834);
    hud_field_span(&p, 5, &lo, &hi);
    assert(hi == 5000);
    hud_field_span(&p, 6, &lo, &hi);
    assert(lo == 5000);
    hud_field_span(&p, 11, &lo, &hi);
    assert(hi == 7000 && lo > 6666 && lo < 6667);
    hud_profile_for_shift(&p, 6800);
    assert(p.yellow == 4800 && p.red == 5800);
    for (i = 0; i < HUD_FIELDS; i++) assert(hud_field_zone(i) == (i < 6 ? 0 : i < 9 ? 1 : 2));
}

static void steady(hud_anim *a, double rpm, uint32_t t) {
    uint32_t k;
    hud_anim_reset(a);
    for (k = 0; k <= 2000; k += 10) hud_anim_step(a, rpm, t - 2000 + k);
}

static unsigned count(const hud_batch *b, uint16_t fkt) {
    unsigned i, n = 0;
    for (i = 0; i < b->n; i++) n += b->call[i].fkt == fkt;
    return n;
}

static void test_anim(void) {
    hud_anim a;
    hud_anim_reset(&a);
    hud_anim_step(&a, 3000, 0);
    assert(a.rpm == 3000);
    hud_anim_step(&a, 6000, 45);
    assert(a.rpm > 4800 && a.rpm < 4950);          /* 1 - 1/e of the way */
    hud_anim_step(&a, 6000, 300);
    assert(a.rpm > 5980);                          /* one step is capped at 200 ms */
    /* Peak hold: stays 400 ms after a drop, then falls at 6000 rpm/s. */
    hud_anim_step(&a, 2000, 310);
    hud_anim_step(&a, 2000, 700);
    assert(a.peak > 5980);
    hud_anim_step(&a, 2000, 800);
    assert(a.peak < 5450 && a.peak > 5340);
    /* Flash: 125 ms on, 125 ms off. */
    a.now_ms = 0; assert(hud_anim_flash_on(&a));
    a.now_ms = 124; assert(hud_anim_flash_on(&a));
    a.now_ms = 125; assert(!hud_anim_flash_on(&a));
    a.now_ms = 250; assert(hud_anim_flash_on(&a));
}

static void check_polygons(const hud_batch *b, const hud_geom *g);

static void test_frames(void) {
    hud_profile p; hud_palette pal; hud_geom g; hud_handles h;
    hud_anim a;
    hud_batch b;
    int shown = 0, worst = 0, n, rpm, gear;
    uint32_t t;
    hud_profile_b58(&p); hud_palette_default(&pal); hud_handles_default(&h);
    hud_geom_split(&g, 120, 72);
    g.merge_pts = 0;   /* one polygon per outline and no RPM readout, so the counts below read field by field */
    g.rpm_h = 0;

    /* Owner 2026-11-19: the bar fills from 0, so idle (800) lights most of the first field and nothing else. */
    steady(&a, 800, 10000);
    {
        hud_strip_key k = hud_strip_key_of(&p, &g, &a);
        assert(k.full == 0 && k.partial_px > 0);
    }
    /* The default palette draws every unlit field grey: one colour change for the twelve. */
    steady(&a, 0, 10000);
    hud_batch_init(&b);
    assert(hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) == 1 + 1 + 12 + 1);
    shown = 0;

    /* The rest uses seven different indices, so every colour change shows. */
    pal.base_off = 1; pal.base_on = 4; pal.yellow_off = 2; pal.yellow_on = 5; pal.red_off = 3; pal.red_on = 6; pal.ink = 7;
    /* Idle: twelve unlit fields in three colours, drawn on the hidden image 6, then switched in. */
    hud_batch_init(&b);
    n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(n == 1 + 3 + 12 + 1 && shown == 1);
    assert(b.call[0].fkt == HUD_REMOVE_ALL && hud_call_handle(&b.call[0]) == 6);
    assert(last(&b)->fkt == HUD_SWITCH_VISIBILITY && !memcmp(last(&b)->p, "\x00\x05\x00\x06", 4));
    /* The next frame draws on 5. */
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(hud_call_handle(&b.call[0]) == 5 && shown == 0);

    /* 6,200 rpm: 9 fields full (6 base, 3 yellow), the first red one partly, 3 unlit. */
    steady(&a, 6200, 10000);
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_POLYGON) == 3 + 9 + 1);
    /* 7,000 rpm, the bar's end, is the shift point. */
    steady(&a, 7000, 10000);
    assert(hud_anim_shifting(&p, &a));
    steady(&a, 6980, 10000);
    assert(!hud_anim_shifting(&p, &a));

    /* Shift point, flash on: every field lit, no unlit backs; off: every field unlit. */
    steady(&a, 7100, 10000);
    assert(hud_anim_shifting(&p, &a) && hud_anim_flash_on(&a));
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_POLYGON) == 12 && count(&b, HUD_FILL_COLOR) == 3);
    steady(&a, 7100, 10125);
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_POLYGON) == 12);

    /* Every frame fits the 48-call batch, at any RPM, gear and flash phase, with a peak marker. */
    for (gear = 0; gear <= 8; gear++)
        for (rpm = 0; rpm <= 7600; rpm += 25)
            for (t = 10000; t < 10250; t += 125) {
                steady(&a, rpm, t);
                a.gear = gear;
                a.peak = rpm + 300;
                hud_batch_init(&b);
                n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
                assert(n > 0 && n <= HUD_MAX_CALLS);
                if (n > worst) worst = n;
            }
    printf("worst frame: %d calls\n", worst);

    /* With the unlit fields on a static image, a frame needs fewer calls. No such image is known yet: 2-4
       are text areas. */
    h.static_backs = 1;
    h.static_h = 7;
    steady(&a, 2500, 10000);   /* three fields exactly */
    hud_batch_init(&b);
    n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_POLYGON) == 2 + 1 && n == 1 + 1 + 3 + 1);
    hud_batch_init(&b);
    assert(hud_strip_static(&b, &p, &pal, &g, &h) == 1 + 3 + 12 && hud_call_handle(&b.call[0]) == 7);

    /* Equal keys mean equal frames, so the worker can skip them. */
    {
        hud_strip_key k1, k2;
        steady(&a, 3000, 10000);
        k1 = hud_strip_key_of(&p, &g, &a);
        k2 = hud_strip_key_of(&p, &g, &a);
        assert(hud_strip_key_equal(&k1, &k2));
        steady(&a, 3200, 10000);
        k2 = hud_strip_key_of(&p, &g, &a);
        assert(!hud_strip_key_equal(&k1, &k2));
    }

    /* Swatches: 16 colours, 1 + 16 x 2 calls. */
    hud_batch_init(&b);
    assert(hud_swatches(&b, 5, &g, 0) == 33 && b.call[1].p[2] == 0 && b.call[31].p[2] == 15);

    /* The split layout fills the HUD's 120x72 image (run 2: 82/02 31/32), peak marker, gear and RPM included, and
       every frame stays inside it. */
    hud_handles_default(&h);   /* backs drawn every frame, as on the car */
    assert(g.x + g.w <= 120 && g.w >= 110 && g.y - 8 >= 0 && g.gear_top > g.y + g.h);
    assert(g.gear_top + g.gear_h <= 72 && g.gear_h >= 28);
    for (gear = 0; gear <= 8; gear++)
        for (rpm = 0; rpm <= 7600; rpm += 50) {
            steady(&a, rpm, 10000);
            a.gear = gear;
            a.peak = rpm + 300;
            hud_batch_init(&b);
            assert(hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) > 0);
            check_polygons(&b, &g);
        }
    /* Run 3: yellow and red came out the same orange on the HUD (no red index), so the zones differ in height:
       at idle every field is drawn, base lowest, red tallest. */
    steady(&a, 0, 10000);
    a.gear = 0;
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    {
        int tops[3] = { 999, 999, 999 }, zone = 0, seen = 0;
        for (n = 0; n < (int)b.n; n++)
            if (b.call[n].fkt == HUD_POLYGON) {
                int y = b.call[n].p[8] << 8 | b.call[n].p[9];
                zone = seen < 6 ? 0 : seen < 9 ? 1 : 2;   /* backs are drawn zone by zone */
                if (y < tops[zone]) tops[zone] = y;
                seen++;
            }
        assert(seen == 12 && tops[0] > tops[1] && tops[1] > tops[2]);
    }

    /* At ~1.5 s per frame (run 2) a 125 ms flash is sampled at random: flash_ms 0 holds the shift state lit. */
    p.flash_ms = 0;
    for (t = 10000; t < 12000; t += 125) {
        steady(&a, 7100, t);
        assert(hud_strip_key_of(&p, &g, &a).flash_on);
    }
    p.flash_ms = 1500;
    steady(&a, 7100, 3000); assert(hud_strip_key_of(&p, &g, &a).flash_on);
    steady(&a, 7100, 1500); assert(!hud_strip_key_of(&p, &g, &a).flash_on);
    hud_profile_b58(&p);
    assert(p.flash_ms == 125);

    /* Run 4 shift cue: lit fields dim (3) through the revs, the whole bar white (4) from the shift point, no backs. */
    hud_palette_default(&pal);
    pal.base_on = pal.yellow_on = pal.red_on = 3;
    pal.shift_on = 4;
    pal.backs = HUD_BACKS_NONE;
    p.flash_ms = 0;
    steady(&a, 0, 10000); a.gear = 0;
    hud_batch_init(&b);
    assert(hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) == 2);          /* idle: RemoveAll + switch, nothing lit */
    steady(&a, 6200, 10000); a.gear = 3;
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_FILL_COLOR) == 2 && count(&b, HUD_POLYGON) == 9 + 1 + 1);   /* 3 for fields, 4 for the "3" */
    steady(&a, 7100, 10000); a.gear = 3;   /* steady() resets the gear */
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    for (n = 0; n < (int)b.n; n++)
        if (b.call[n].fkt == HUD_FILL_COLOR) assert(b.call[n].p[2] == 4);   /* bar and digit white */
    assert(count(&b, HUD_POLYGON) == 12 + 1);
    /* Outline backs: line width 1, line colour base_off, fill 0, then the unlit fields. */
    pal.backs = HUD_BACKS_OUTLINE;
    steady(&a, 0, 10000); a.gear = 0;
    hud_batch_init(&b);
    hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(b.call[1].fkt == HUD_LINE_WIDTH && b.call[2].fkt == HUD_LINE_COLOR && b.call[2].p[2] == pal.base_off);
    assert(b.call[3].fkt == HUD_FILL_COLOR && b.call[3].p[2] == 0 && count(&b, HUD_POLYGON) == 12);
    for (gear = 0; gear <= 8; gear++)
        for (rpm = 0; rpm <= 7600; rpm += 100) {
            steady(&a, rpm, 10000); a.gear = gear; a.peak = rpm + 300;
            hud_batch_init(&b);
            assert(hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) > 0);
        }
    hud_palette_default(&pal);
    hud_profile_b58(&p);

    /* Big swatch bars over the whole 120x72 image: n colours, then a white foot under each. */
    hud_batch_init(&b);
    assert(hud_swatch_bars(&b, 32, &g, 40, 8, 0, 4) == 1 + 8 * 2 + 1 + 8);
    assert(b.call[1].fkt == HUD_FILL_COLOR && b.call[1].p[2] == 40 && b.call[15].p[2] == 47);
    for (n = 0; n < (int)b.n; n++)
        if (b.call[n].fkt == HUD_POLYGON) {
            int k;
            for (k = 0; k < 4; k++) {
                int x = b.call[n].p[6 + 4 * k] << 8 | b.call[n].p[7 + 4 * k];
                int y = b.call[n].p[8 + 4 * k] << 8 | b.call[n].p[9 + 4 * k];
                assert(x >= 0 && x <= 120 && y >= 0 && y <= 72);
            }
        }
    /* Line colour: fill 0 and width 3 first, the index as the line colour, the feet in white for both. */
    hud_batch_init(&b);
    assert(hud_swatch_bars(&b, 32, &g, 0, 4, 1, 4) == 1 + 2 + 4 * 2 + 2 + 4);
    assert(b.call[1].fkt == HUD_FILL_COLOR && b.call[1].p[2] == 0 && b.call[2].fkt == HUD_LINE_WIDTH);
    assert(b.call[3].fkt == HUD_LINE_COLOR && b.call[3].p[2] == 0 && b.call[9].fkt == HUD_LINE_COLOR && b.call[9].p[2] == 3);
    hud_batch_init(&b);
    assert(hud_swatch_bars(&b, 32, &g, 0, 9, 0, 4) == -1 && b.n == 0);
}

static void test_scene(void) {
    hud_settings s;
    hud_state st;
    char text[256];
    hud_settings_default(&s);
    assert(s.shift_rpm == 7000);
    memset(&st, 0, sizeof st);
#define SCENE(sb, al, mode_) (s.sport_bar = sb, s.always = al, st.mode = mode_, hud_scene_select(&s, &st))
    /* The table in menu-spec.md, without Navigation (feature/nav branch). */
    assert(SCENE(1, 0, HUD_MODE_SPORT) == HUD_SCENE_RPM);
    assert(SCENE(1, 0, HUD_MODE_SPORT_PLUS) == HUD_SCENE_RPM);
    assert(SCENE(1, 0, HUD_MODE_COMFORT) == HUD_SCENE_NONE);
    assert(SCENE(1, 0, HUD_MODE_ECO_PRO) == HUD_SCENE_NONE);
    assert(SCENE(1, 1, HUD_MODE_COMFORT) == HUD_SCENE_RPM);
    assert(SCENE(1, 1, HUD_MODE_ECO_PRO) == HUD_SCENE_RPM);
    assert(SCENE(0, 1, HUD_MODE_SPORT) == HUD_SCENE_NONE);
    /* An unreadable driving mode behaves as Comfort. */
    assert(SCENE(1, 0, HUD_MODE_UNKNOWN) == HUD_SCENE_NONE);
    /* The factory navigation always wins. */
    st.factory_nav = 1;
    assert(SCENE(1, 1, HUD_MODE_SPORT) == HUD_SCENE_NONE);
    st.factory_nav = 0;
#undef SCENE

    /* Settings file. */
    hud_settings_default(&s);
    /* nav=, lang=, text= and street_max= are left in the car's settings.txt from the nav builds: ignored */
    assert(hud_settings_parse(&s, "always=1\r\nnav=0\nshift_rpm=6500\nbogus=3\nsport_bar=7\nlang=en\nstreet_max=24\n", 71) == 2);
    assert(s.always == 1 && s.shift_rpm == 6500 && s.sport_bar == 1);
    assert(hud_settings_parse(&s, "shift_rpm=99999\n", 16) == 0 && s.shift_rpm == 6500);
    /* the camera warning: on, 500 m, white by default; the menu's distances and the orange */
    assert(s.cameras == 1 && s.cam_dist == 500 && s.cam_orange == 0);
    assert(hud_settings_parse(&s, "cam_dist=800\ncam_orange=1\ncam_dist=5000\ncam_orange=2\ncameras=0\n", 63) == 3);
    assert(s.cam_dist == 800 && s.cam_orange == 1 && s.cameras == 0);
    /* the latency knobs (car run 6 tunes them by hand): a window of 1..16, merging -1 (the layout's) .. 99 */
    assert(s.in_flight == 32 && s.merge_pts == -1 && s.blink_rpm == 6400);
    assert(hud_settings_parse(&s, "blink_rpm=6600\n", 15) == 1 && s.blink_rpm == 6600);
    assert(hud_settings_parse(&s, "in_flight=8\nmerge_pts=0\nin_flight=33\nmerge_pts=100\n", 51) == 2);
    assert(s.in_flight == 8 && s.merge_pts == 0);
    hud_settings_format(&s, text, sizeof text);
    {
        hud_settings r;
        memset(&r, 0, sizeof r);
        assert(hud_settings_parse(&r, text, strlen(text)) == 12 && !memcmp(&r, &s, sizeof r));
    }
}

static hud_call g_sent[256];
static unsigned g_nsent;
static int g_fail;
static int rec_send(void *u, const hud_call *c) {
    (void)u;
    if (g_fail) return -1;
    g_sent[g_nsent++ % 256] = *c;
    return 0;
}

static void answer(hud_sender *s, unsigned i, uint32_t t) {
    hud_sender_answer(s, g_sent[i].fkt, 0xC, g_sent[i].p, 2, t);
}

static void test_sender(void) {
    hud_sender s;
    hud_batch b, b2;
    unsigned i;
    hud_batch_init(&b);
    for (i = 0; i < 10; i++) hud_fill_color(&b, 5, (uint8_t)i);
    g_nsent = 0;
    hud_sender_init(&s, rec_send, NULL);
    hud_sender_submit(&s, &b, 0);
    assert(g_nsent == HUD_IN_FLIGHT);              /* the window */
    {   /* a wider window (car run 6: --in-flight) sends more before the first answer; it is clamped */
        hud_sender w;
        unsigned before = g_nsent;
        hud_sender_init(&w, rec_send, NULL);
        hud_sender_set_window(&w, 8);
        hud_sender_submit(&w, &b, 0);
        assert(g_nsent - before == 8);
        hud_sender_set_window(&w, 99);
        assert(w.window == HUD_MAX_IN_FLIGHT);
        hud_sender_set_window(&w, 0);
        assert(w.window == 1);
        g_nsent = before;
    }
    answer(&s, 0, 5);
    assert(g_nsent == 4);
    hud_sender_answer(&s, HUD_FILL_COLOR, 0x6, g_sent[1].p, 2, 6);   /* an ack is not the answer */
    assert(g_nsent == 4);
    hud_sender_answer(&s, HUD_POLYGON, 0xC, g_sent[1].p, 2, 6);      /* no such call in flight */
    assert(s.st.strays == 1);
    /* A newer batch waits; a third replaces the second. */
    hud_batch_init(&b2);
    hud_remove_all(&b2, 6);
    hud_sender_submit(&s, &b2, 7);
    hud_sender_submit(&s, &b2, 8);
    assert(s.st.replaced == 1);
    for (i = 1; i < 10; i++) answer(&s, i, 20);
    assert(s.st.done == 1 && s.st.last_batch_ms == 20 && s.st.answers == 10);
    assert(g_nsent == 11 && g_sent[10].fkt == HUD_REMOVE_ALL);
    answer(&s, 10, 25);
    assert(hud_sender_idle(&s) && s.st.done == 2);
    /* Errors count as answers; a silent terminal times the frame out. */
    hud_sender_submit(&s, &b, 100);
    hud_sender_answer(&s, g_sent[11].fkt, 0xF, g_sent[11].p, 2, 101);
    assert(s.st.errors == 1);
    hud_sender_tick(&s, 100 + HUD_ANSWER_TIMEOUT_MS);
    assert(!hud_sender_idle(&s));
    hud_sender_tick(&s, 101 + HUD_ANSWER_TIMEOUT_MS);
    assert(s.st.timeouts == 1 && s.st.failed == 1 && hud_sender_idle(&s));
    /* Car run 4 T0-1.log: one call never answered and no next frame queued, then "392 timeouts" on page 2. The dropped
       frame's calls must not stay in flight and be counted again on every pump. */
    {
        uint32_t t;
        for (t = 120 + HUD_ANSWER_TIMEOUT_MS; t < 10000; t += 20) hud_sender_tick(&s, t);
        assert(s.st.timeouts == 1 && s.st.failed == 1 && s.nflight == 0);
    }
    /* A transport refusal fails the frame. */
    g_fail = 1;
    hud_sender_submit(&s, &b, 3000);
    assert(s.st.failed == 2 && hud_sender_idle(&s));
    g_fail = 0;
    /* OpType 6 is answered with ResultAck (op D) on the car, e.g. ImageGetSize 49 -> 00 31 01 9c 01 49
       (car run 1, A3b). It is the answer, and the whole batch goes out. */
    {
        static const uint8_t size49[6] = { 0x00, 0x31, 0x01, 0x9c, 0x01, 0x49 };
        hud_sender_init(&s, rec_send, NULL);
        g_nsent = 0;
        hud_batch_init(&b2);
        for (i = 49; i < 49 + 5; i++) hud_get_size(&b2, (uint16_t)i);
        hud_sender_submit(&s, &b2, 0);
        hud_sender_answer(&s, HUD_GET_SIZE, 0xD, size49, 6, 3);
        assert(s.st.answers == 1 && s.st.errors == 0 && g_nsent == 4);
        for (i = 1; i < 5; i++) hud_sender_answer(&s, HUD_GET_SIZE, 0xD, g_sent[i].p, 2, 4);
        assert(s.st.done == 1 && s.st.timeouts == 0 && hud_sender_idle(&s));
        /* ProcessingAck (op A) is only a note; ErrorAck (op 9) is an error answer. */
        hud_sender_submit(&s, &b2, 10);
        hud_sender_answer(&s, HUD_GET_SIZE, 0xA, g_sent[5].p, 2, 11);
        assert(s.st.answers == 5);
        hud_sender_answer(&s, HUD_GET_SIZE, 0x9, g_sent[5].p, 2, 12);
        assert(s.st.answers == 6 && s.st.errors == 1);
    }
    /* Car run 6: pipelining. A frame all sent lets the next one start (into the other buffer) before its answers come;
       never more than two overlap, and a timeout drops both. */
    {
        hud_batch a1, a2;
        hud_batch_init(&a1);
        hud_batch_init(&a2);
        for (i = 0; i < 4; i++) { hud_fill_color(&a1, 31, (uint8_t)i); hud_fill_color(&a2, 32, (uint8_t)i); }
        hud_sender_init(&s, rec_send, NULL);
        hud_sender_set_window(&s, 32);
        g_nsent = 0;
        hud_sender_submit(&s, &a1, 0);
        assert(g_nsent == 4 && !hud_sender_ready(&s));    /* not pipelining: wait for the answers */
        hud_sender_set_pipeline(&s, 1);
        assert(hud_sender_ready(&s));
        hud_sender_submit(&s, &a2, 1);
        assert(g_nsent == 8 && !hud_sender_ready(&s) && s.st.batches == 2);
        hud_sender_submit(&s, &a1, 2);                    /* a third waits: no more than two overlap */
        assert(g_nsent == 8);
        for (i = 0; i < 4; i++) answer(&s, i, 250);
        assert(s.st.done == 1 && s.st.last_batch_ms == 250 && g_nsent == 12);   /* a2 is the tail now, a1 goes out */
        for (i = 4; i < 12; i++) answer(&s, i, 260);
        assert(s.st.done == 3 && s.st.strays == 0 && hud_sender_idle(&s));
        hud_sender_submit(&s, &a1, 300);
        hud_sender_submit(&s, &a2, 301);
        assert(s.nflight == 8);
        hud_sender_tick(&s, 302 + HUD_ANSWER_TIMEOUT_MS);
        assert(s.st.timeouts == 1 && s.st.failed == 2 && hud_sender_idle(&s) && s.nflight == 0);
    }
}


/* 1 when segments ab and cd cross at a point inside both (touching ends do not count). */
static int crosses(hud_point a, hud_point b, hud_point c, hud_point d) {
    long d1 = (long)(b.x - a.x) * (c.y - a.y) - (long)(b.y - a.y) * (c.x - a.x);
    long d2 = (long)(b.x - a.x) * (d.y - a.y) - (long)(b.y - a.y) * (d.x - a.x);
    long d3 = (long)(d.x - c.x) * (a.y - c.y) - (long)(d.y - c.y) * (a.x - c.x);
    long d4 = (long)(d.x - c.x) * (b.y - c.y) - (long)(d.y - c.y) * (b.x - c.x);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
}

/* Every polygon in the batch: 3..99 points inside the canvas, no edge crossing another. */
static void check_polygons(const hud_batch *b, const hud_geom *g) {
    unsigned c;
    for (c = 0; c < b->n; c++) {
        const hud_call *k = &b->call[c];
        hud_point q[HUD_MAX_POINTS];
        int n, i, j;
        assert(hud_call_valid(k));
        if (k->fkt != HUD_POLYGON) continue;
        n = k->p[5];
        assert(n >= 3 && n <= HUD_MAX_POINTS);
        for (i = 0; i < n; i++) {
            q[i].x = (int16_t)(k->p[6 + 4 * i] << 8 | k->p[7 + 4 * i]);
            q[i].y = (int16_t)(k->p[8 + 4 * i] << 8 | k->p[9 + 4 * i]);
            assert(q[i].x >= 0 && q[i].x < g->canvas_w && q[i].y >= 0 && q[i].y < g->canvas_h);
        }
        for (i = 0; i < n; i++)
            for (j = i + 2; j < n; j++) {
                if (i == 0 && j == n - 1) continue;
                if (crosses(q[i], q[(i + 1) % n], q[j], q[(j + 1) % n])) {
                    fprintf(stderr, "polygon %u crosses itself at edges %d and %d (n %d, canvas %dx%d, big %d)\n", c, i, j, n, g->canvas_w, g->canvas_h, g->rise);
                    for (i = 0; i < n; i++) fprintf(stderr, " %d,%d", q[i].x, q[i].y);
                    fprintf(stderr, "\n");
                    assert(0);
                }
            }
    }
}

static void test_gear(void) {
    /* 4th gear (1.72) at 4000 rpm: 4000 * 2.04 * 60 / (1.72 * 3.15 * 1000) = 90.4 km/h. */
    assert(hud_gear_estimate(4000, 90.4) == 4);
    assert(hud_gear_estimate(4000, 48.6) == 2);
    assert(hud_gear_estimate(4000, 56.5) == 0);   /* between 2nd and 3rd, more than 12% from both */
    assert(hud_gear_estimate(800, 0) == 0);
    assert(hud_gear_estimate(6000, 5) == 0);   /* clutch slip, far from any ratio */

    /* The car's own values (owner 2026-11-18: actual data only; the gear in D/S, nothing in P, R, N). */
    assert(hud_gear_decode(DRIVE_SRC_OBD, 0x0006) == 0);      /* [car] P */
    assert(hud_gear_decode(DRIVE_SRC_OBD, 0x0105) == 0);      /* not seen yet: nothing, not a guess */
    assert(hud_gear_decode(DRIVE_SRC_CDS, 0x0106) == 0 && hud_gear_decode(DRIVE_SRC_OBD, -1) == 0);
    assert(hud_mode_decode(DRIVE_SRC_CDS, 2) == HUD_MODE_UNKNOWN);
    assert(hud_mode_decode(DRIVE_SRC_CDS, 3) == HUD_MODE_COMFORT && hud_mode_decode(DRIVE_SRC_CDS, 4) == HUD_MODE_SPORT &&
           hud_mode_decode(DRIVE_SRC_CDS, 5) == HUD_MODE_SPORT_PLUS && hud_mode_decode(DRIVE_SRC_CDS, 7) == HUD_MODE_ECO_PRO);
    assert(hud_mode_decode(DRIVE_SRC_OBD, 4) == HUD_MODE_UNKNOWN);   /* the source matters */
    assert(hud_gear_decode(DRIVE_SRC_CDS, 3) == 0 && hud_gear_decode(DRIVE_SRC_CDS, 2) == 0 && hud_gear_decode(DRIVE_SRC_CDS, 1) == 0);
    assert(hud_gear_decode(DRIVE_SRC_CDS, 5) == 1 && hud_gear_decode(DRIVE_SRC_CDS, 6) == 2 && hud_gear_decode(DRIVE_SRC_CDS, 12) == 8);
    assert(hud_gear_decode(DRIVE_SRC_CDS, 13) == 0 && hud_gear_decode(DRIVE_SRC_CDS, 4) == 0);   /* never seen: hidden */
    {
        hud_live l;
        struct drive_frame f = { 0, 850, -1, -1, -1, DRIVE_SRC_OBD, 0 };
        hud_live_init(&l);
        assert(hud_live_rpm(&l, 100) == -1 && hud_live_gear(&l, 100) == 0 && hud_live_mode(&l, 100) == HUD_MODE_UNKNOWN);
        assert(hud_live_feed(&l, &f, 1000) == 0 && hud_live_rpm(&l, 1500) == 850);
        f.rpm = -1;
        f.gear_raw = 0x0006;                       /* a gear-only frame keeps the revs */
        hud_live_feed(&l, &f, 1300);
        assert(hud_live_rpm(&l, 1500) == 850 && l.gear_raw == 6 && hud_live_gear(&l, 1500) == 0);
        assert(hud_live_rpm(&l, 1000 + HUD_DRIVE_STALE_MS) == -1);   /* old revs draw nothing */
        f.gear_raw = -1;
        f.mode_raw = 7;
        f.source = DRIVE_SRC_CDS;
        assert(hud_live_feed(&l, &f, 2000) == 1 && hud_live_feed(&l, &f, 2100) == 0);
        assert(hud_live_mode(&l, 2100) == HUD_MODE_ECO_PRO);          /* [car] run 6 */
        f.mode_raw = 6;
        hud_live_feed(&l, &f, 2200);
        assert(hud_live_mode(&l, 2200) == HUD_MODE_UNKNOWN);          /* unmapped: Comfort rules */
        /* CDS revs win over the collector's while fresh; the collector takes over when CDS goes quiet. */
        f.mode_raw = -1;
        f.rpm = 3000;
        hud_live_feed(&l, &f, 3000);
        f.source = DRIVE_SRC_OBD;
        f.rpm = 2800;
        hud_live_feed(&l, &f, 3100);
        assert(hud_live_rpm(&l, 3100) == 3000);
        hud_live_feed(&l, &f, 3000 + HUD_DRIVE_STALE_MS);
        assert(hud_live_rpm(&l, 3000 + HUD_DRIVE_STALE_MS) == 2800);
    }
    /* Owner 2026-11-18: the bar only with the engine running and the gearbox in D/S/M. */
    assert(hud_live_gate(HUD_SCENE_RPM, 820, 1) == HUD_SCENE_RPM);   /* D, standing at idle: before a launch */
    assert(hud_live_gate(HUD_SCENE_RPM, 0, 1) == HUD_SCENE_NONE);    /* engine off */
    assert(hud_live_gate(HUD_SCENE_RPM, 820, 0) == HUD_SCENE_NONE);  /* P, N, R or a value not mapped yet */
    assert(hud_live_gate(HUD_SCENE_RPM, -1, 3) == HUD_SCENE_NONE);   /* no fresh revs */
    /* --any-gear (car tests only): P/N/R show, but never with the engine off, without fresh revs, or outside the bar's scene */
    assert(hud_live_gate_any_gear(HUD_SCENE_RPM, 820) == HUD_SCENE_RPM);
    assert(hud_live_gate_any_gear(HUD_SCENE_RPM, 0) == HUD_SCENE_NONE);
    assert(hud_live_gate_any_gear(HUD_SCENE_RPM, -1) == HUD_SCENE_NONE);
    assert(hud_live_gate_any_gear(HUD_SCENE_NONE, 820) == HUD_SCENE_NONE);   /* Comfort without Always, factory nav */
}


/* The plugin's CDS probe: cds.txt, the UTF-16 values, the frames it sends the worker. */
static void test_cds(void) {
    static const char cfg[] = "# car run 6\nengine.RPMSpeed rpm 50\r\ndriving.gear gear\n  driving.mode\n"
                              "bad.kind wobble\nbad.interval log 99999\ndriving.speedActual kph 0\n\n";
    static const uint16_t json[] = { '{', '"', 'R', 'P', 'M', 'S', 'p', 'e', 'e', 'd', '"', ':', '8', '5', '0', '}', 0 };
    static const uint16_t none[] = { '{', '}', 0xe9, 0 };
    hud_cds_prop p[HUD_CDS_MAX];
    struct drive_frame f;
    char text[HUD_CDS_TEXT];
    long v;
    int n = hud_cds_parse(cfg, sizeof cfg - 1, p, HUD_CDS_MAX);
    assert(n == 4);
    assert(!strcmp(p[0].name, "engine.RPMSpeed") && p[0].kind == HUD_CDS_RPM && p[0].interval == 50);
    assert(!strcmp(p[1].name, "driving.gear") && p[1].kind == HUD_CDS_GEAR && p[1].interval == 100);
    assert(!strcmp(p[2].name, "driving.mode") && p[2].kind == HUD_CDS_LOG);
    assert(p[3].kind == HUD_CDS_KPH && p[3].interval == 0);
    assert(hud_cds_parse(cfg, sizeof cfg - 1, p, 2) == 2);
    assert(hud_cds_value(json, HUD_CDS_TEXT, text, sizeof text, &v) == 16 && v == 850 && !strcmp(text, "{\"RPMSpeed\":850}"));
    assert(hud_cds_value(none, HUD_CDS_TEXT, text, sizeof text, &v) == 3 && v == -1 && !strcmp(text, "{}?"));
    assert(hud_cds_value(json, 4, text, sizeof text, &v) == 4 && v == -1);   /* bounded */
    assert(hud_cds_value(NULL, 8, text, sizeof text, &v) == 0 && v == -1 && !text[0]);
    assert(!hud_cds_frame(HUD_CDS_LOG, 850, 5, &f) && !hud_cds_frame(HUD_CDS_RPM, -1, 5, &f));
    assert(hud_cds_frame(HUD_CDS_RPM, 850, 5, &f) && f.rpm == 850 && f.kph == -1 && f.gear_raw == -1 && f.mode_raw == -1 &&
           f.source == DRIVE_SRC_CDS && f.sampled_ms == 5);
    assert(hud_cds_frame(HUD_CDS_MODE, 3, 5, &f) && f.mode_raw == 3 && f.rpm == -1);
    assert(sizeof(struct drive_frame) == 32);
}

/* The installed app's logic: settings round trip, toggles, when the worker runs, its command line, conflicts. */
/* The live value: the text for a reading, when it is too old, and that noise does not make it flicker. */
static void feed(hud_value *v, int kind, int milli, uint32_t at) {
    struct value_frame f = { VALUE_MAGIC, kind, milli, VALUE_OK, at };
    hud_value_feed(v, &f);
}
static const char *shows(int kind, int units, int milli) {
    static char out[24];
    hud_value v;
    hud_value_text t;
    hud_value_init(&v);
    hud_value_want(&v, kind, units);
    feed(&v, kind, milli, 1000);
    hud_value_look(&v, 1, 1100, &t);
    snprintf(out, sizeof out, "%s %s %s", t.name, t.digits, t.unit);
    return out;
}
static void test_value(void) {
    hud_value v;
    hud_value_text t;
    hud_settings s, r;
    char buf[512];
    int n;
    assert(!strcmp(shows(VALUE_BOOST, 0, 149000), "BOOST 1.5 BAR") && !strcmp(shows(VALUE_BOOST, 1, 149000), "BOOST 22 PSI"));
    assert(!strcmp(shows(VALUE_BOOST, 0, -60000), "BOOST -0.6 BAR") && !strcmp(shows(VALUE_BOOST, 0, -4000), "BOOST 0.0 BAR"));
    assert(!strcmp(shows(VALUE_BOOST, 1, -3000), "BOOST 0 PSI") && !strcmp(shows(VALUE_BOOST, 0, -160000), "BOOST -1.6 BAR"));
    assert(!strcmp(shows(VALUE_COOLANT, 0, 90000), "COOLANT 90 *C") && !strcmp(shows(VALUE_COOLANT, 1, 90000), "COOLANT 194 *F"));
    assert(!strcmp(shows(VALUE_INTAKE, 1, -25000), "INTAKE -13 *F") && !strcmp(shows(VALUE_AFR, 1, 14700), "AFR 14.7 "));
    assert(!strcmp(shows(VALUE_OIL, 0, 104000), "OIL 104 *C") && !strcmp(shows(VALUE_TRANS, 0, 81000), "TRANS 81 *C"));
    /* noise: kept until clearly past the step */
    hud_value_init(&v);
    hud_value_want(&v, VALUE_BOOST, 0);
    hud_value_look(&v, 1, 900, &t);
    assert(!t.digits[0] && !t.name[0]);
    feed(&v, VALUE_BOOST, 150000, 1000); hud_value_look(&v, 1, 1000, &t); assert(!strcmp(t.digits, "1.5"));
    feed(&v, VALUE_BOOST, 155500, 1000); hud_value_look(&v, 1, 1000, &t); assert(!strcmp(t.digits, "1.5"));
    feed(&v, VALUE_BOOST, 156500, 1000); hud_value_look(&v, 1, 1000, &t); assert(!strcmp(t.digits, "1.6"));
    feed(&v, VALUE_BOOST, 154500, 1000); hud_value_look(&v, 1, 1000, &t); assert(!strcmp(t.digits, "1.6"));
    /* too old */
    hud_value_look(&v, 1, 2499, &t); assert(t.digits[0]);
    hud_value_look(&v, 1, 2501, &t); assert(!t.digits[0] && !t.name[0]);
    feed(&v, VALUE_BOOST, 100000, 3000); hud_value_look(&v, 1, 3100, &t); assert(!strcmp(t.digits, "1.0"));
    /* the engine stops at a light and starts again: no old number */
    hud_value_look(&v, 0, 3200, &t); assert(!t.digits[0]);
    hud_value_look(&v, 1, 3300, &t); assert(!t.digits[0]);
    feed(&v, VALUE_BOOST, 20000, 3400); hud_value_look(&v, 1, 3500, &t); assert(!strcmp(t.digits, "0.2"));
    /* another kind in the menu: empty until its own reading; the other's late frame is ignored */
    hud_value_want(&v, VALUE_OIL, 0); hud_value_look(&v, 1, 3500, &t); assert(!t.digits[0]);
    feed(&v, VALUE_BOOST, 20000, 3500); hud_value_look(&v, 1, 3500, &t); assert(!t.digits[0]);
    {   /* "no reading" empties the place at once; "not on this car" counts for the value it names, whatever is chosen by then */
        struct value_frame f = { VALUE_MAGIC, VALUE_AFR, 0, VALUE_NO_READING, 9000 };
        hud_value w;
        hud_value_init(&w); hud_value_want(&w, VALUE_AFR, 0);
        feed(&w, VALUE_AFR, 12200, 8900); hud_value_look(&w, 1, 9000, &t); assert(!strcmp(t.digits, "12.2"));
        hud_value_feed(&w, &f); hud_value_look(&w, 1, 9000, &t); assert(!t.digits[0] && !hud_value_missing(&w));
        f.kind = VALUE_OIL; f.state = VALUE_NOT_AVAILABLE; hud_value_feed(&w, &f);
        assert(!hud_value_missing(&w)); hud_value_want(&w, VALUE_OIL, 0); assert(hud_value_missing(&w));
    }
    feed(&v, VALUE_OIL, 90000, 3600); hud_value_look(&v, 1, 8500, &t); assert(!strcmp(t.digits, "90"));
    hud_value_look(&v, 1, 8700, &t); assert(!t.digits[0]);
    /* units alone: the same reading in the new unit */
    feed(&v, VALUE_OIL, 90000, 9000); hud_value_want(&v, VALUE_OIL, 1); hud_value_look(&v, 1, 9000, &t); assert(!t.digits[0]);
    feed(&v, VALUE_OIL, 90000, 9100); hud_value_look(&v, 1, 9100, &t); assert(!strcmp(t.digits, "194"));
    /* this car does not give it: remembered when the engine stops, gone when it does give it */
    { struct value_frame f = { VALUE_MAGIC, VALUE_OIL, 0, VALUE_NOT_AVAILABLE, 9200 }; hud_value_feed(&v, &f); }
    hud_value_look(&v, 1, 9200, &t); assert(!t.digits[0] && hud_value_missing(&v));
    hud_value_look(&v, 0, 9300, &t); assert(hud_value_missing(&v));
    hud_value_want(&v, VALUE_BOOST, 0); assert(!hud_value_missing(&v));
    hud_value_want(&v, VALUE_OIL, 0); assert(hud_value_missing(&v));
    feed(&v, VALUE_OIL, 90000, 9400); assert(!hud_value_missing(&v));
    hud_value_want(&v, VALUE_OFF, 0); hud_value_look(&v, 1, 9400, &t); assert(!t.digits[0]);
    /* the settings: off and metric in a file from before; bad values ignored */
    hud_settings_default(&s);
    assert(s.hud_value == 0 && s.units == 0);
    hud_settings_parse(&s, "sport_bar=1\ncam_dist=800\n", 25);
    assert(s.hud_value == 0 && s.units == 0 && s.cam_dist == 800);
    s.hud_value = VALUE_TRANS; s.units = 1;
    n = hud_settings_format(&s, buf, sizeof buf);
    hud_settings_default(&r);
    assert(hud_settings_parse(&r, buf, (size_t)n) == 12 && !memcmp(&r, &s, sizeof r));
    hud_settings_parse(&r, "hud_value=7\nunits=2\n", 20);
    assert(r.hud_value == VALUE_TRANS && r.units == 1);
}
static void test_app(void) {
    char dir[] = "/tmp/hudappXXXXXX", buf[1024], path[300], st[128];
    const char *argv[HUD_APP_MAX_ARGS];
    hud_settings s, r;
    int argc, i, found = 0;
    assert(mkdtemp(dir));
    hud_app_load(&s, dir);                                  /* no file: the installed defaults */
    assert(s.sport_bar == 1 && s.always == 1 && s.cameras == 1 && s.cam_dist == 500 && hud_app_wants_worker(&s));
    hud_app_toggle(&s, HUD_APP_ALWAYS);
    s.shift_rpm = 6400;
    assert(hud_app_save(&s, dir) == 0);
    hud_app_load(&r, dir);
    assert(r.sport_bar == 1 && r.always == 0 && r.cameras == 1 && r.shift_rpm == 6400);
    snprintf(path, sizeof path, "%s/settings.txt.new", dir);
    assert(access(path, F_OK) != 0);                        /* no temporary file left */
    hud_app_toggle(&r, HUD_APP_SPORT_BAR);
    hud_app_toggle(&r, HUD_APP_ALWAYS);                     /* greyed out: no effect while Sport Bar is off */
    assert(r.always == 0);
    assert(hud_app_wants_worker(&r));                       /* the camera warning alone keeps the worker */
    hud_app_status(&r, 1, NULL, 0, st, sizeof st);
    assert(!strcmp(st, "Running: camera warning only"));
    hud_app_toggle(&r, HUD_APP_CAMERAS);
    hud_app_toggle(&r, HUD_APP_CAM_ORANGE);                 /* greyed out: no effect while the warning is off */
    assert(r.cameras == 0 && r.cam_orange == 0 && !hud_app_wants_worker(&r));
    hud_app_status(&r, 0, NULL, 0, st, sizeof st);
    assert(!strcmp(st, "Off"));
    hud_app_toggle(&r, HUD_APP_CAMERAS);
    hud_app_toggle(&r, HUD_APP_CAM_ORANGE);
    assert(r.cameras == 1 && r.cam_orange == 1);
    hud_app_status(&s, 1, NULL, 0, st, sizeof st);
    assert(strstr(st, "Sport and Sport+") && strstr(st, "camera"));   /* run 6: the driving mode comes from CDS */
    hud_app_status(&s, 1, "HudTest", 0, st, sizeof st);
    assert(strstr(st, "HudTest"));

    /* The Shift point page: five values, 6400 by default, the label shows the choice. */
    {
        hud_settings b;
        char label[64];
        hud_app_defaults(&b);
        assert(b.blink_rpm == 6400);
        hud_app_set_blink(&b, 0);
        assert(b.blink_rpm == 6200);
        hud_app_set_blink(&b, 4);
        hud_app_set_blink(&b, 5);                               /* not a choice: unchanged */
        hud_app_set_blink(&b, -1);
        assert(b.blink_rpm == 6600);
        hud_app_blink_label(&b, label, sizeof label);
        assert(!strcmp(label, "Red lights from 6,600 RPM"));
        /* The Warning distance page: 300, 500, 800 m (owner 2026-11-20), 500 by default. */
        hud_app_set_cam_dist(&b, 0);
        assert(b.cam_dist == 300);
        hud_app_set_cam_dist(&b, 2);
        hud_app_set_cam_dist(&b, 3);
        assert(b.cam_dist == 800);
        hud_app_cam_dist_label(&b, label, sizeof label);
        assert(!strcmp(label, "Warning from 800 m before the camera"));
    }
    /* The HUD value page (inside Sport Bar: the value is shown only with the bar, owner 2026-12-24) and the Units page. */
    {
        static const char *const names[VALUE_KINDS] = { "nothing", "Boost", "AFR", "Intake air", "Coolant", "Oil", "Trans temperature" };
        hud_settings b;
        char label[64], want[64];
        hud_app_defaults(&b);
        assert(b.hud_value == VALUE_OFF && b.units == 0);
        for (i = 0; i < VALUE_KINDS; i++) {
            hud_app_set_value(&b, i);
            hud_app_value_label(&b, 0, label, sizeof label);
            if (i) snprintf(want, sizeof want, "On: %s, revs +0.04 s", names[i]);   /* the owner: say the delay where it is turned on */
            else snprintf(want, sizeof want, "Off. When on, revs up to 0.04 s later");
            assert(strlen(label) <= 40);   /* the page cuts longer lines */
            assert(b.hud_value == i && !strcmp(label, want) && strlen(label) <= 40);
        }
        hud_app_value_label(&b, 1, label, sizeof label);
        assert(!strcmp(label, "Not on this car: Trans temperature"));
        hud_app_set_value(&b, VALUE_KINDS); hud_app_set_value(&b, -1);
        assert(b.hud_value == VALUE_TRANS);
        hud_app_toggle(&b, HUD_APP_SPORT_BAR);
        hud_app_set_value(&b, VALUE_BOOST);                    /* greyed out with its parent */
        assert(b.hud_value == VALUE_TRANS && hud_app_wants_worker(&b));
        hud_app_status(&b, 1, NULL, 0, st, sizeof st);
        assert(!strcmp(st, "Running: camera warning only"));
        hud_app_toggle(&b, HUD_APP_CAMERAS);
        assert(!hud_app_wants_worker(&b));                     /* the value alone starts nothing */
        hud_app_toggle(&b, HUD_APP_SPORT_BAR);
        hud_app_status(&b, 1, NULL, 0, st, sizeof st);
        assert(!strcmp(st, "Running: bar and value"));
        hud_app_toggle(&b, HUD_APP_CAMERAS);
        hud_app_status(&b, 1, NULL, 0, st, sizeof st);
        assert(!strcmp(st, "Running: bar, value, camera warning"));
        hud_app_toggle(&b, HUD_APP_ALWAYS);
        hud_app_status(&b, 1, NULL, 0, st, sizeof st);
        assert(!strcmp(st, "Sport and Sport+: bar, value, camera"));
        hud_app_toggle(&b, HUD_APP_CAMERAS);
        hud_app_status(&b, 1, NULL, 0, st, sizeof st);
        assert(!strcmp(st, "Sport and Sport+: bar, value"));
        hud_app_units_label(&b, label, sizeof label);
        assert(!strcmp(label, "Units: Metric (bar, C, m)"));
        hud_app_set_units(&b, 1); hud_app_set_units(&b, 2); hud_app_set_units(&b, -1);
        hud_app_units_label(&b, label, sizeof label);
        assert(b.units == 1 && !strcmp(label, "Units: Imperial (psi, F, ft)"));
        for (i = 0; i < 3; i++) {
            static const char *const ft[3] = { "1,000", "1,600", "2,600" };
            hud_app_set_cam_dist(&b, i);
            hud_app_cam_dist_label(&b, label, sizeof label);
            snprintf(want, sizeof want, "Warning from %s ft before the camera", ft[i]);
            assert(!strcmp(label, want) && strlen(label) <= 40);
        }
    }
    /* The App information page: the release from the build, the camera list's country, size and date from cameras.txt */
    {
        char label[128], line[256];
        const char *txt = "# ExtendedHUD speed cameras\n# country Ukraine\n# iso UA\n# date 2026-11-19\n# 3 fixed\n50.1 30.2 50 10\n"
                          "  50.2 30.3 110 -1\r\n\n50.3 30.4 50 200\n";
        hud_cams_meta m;
        FILE *f;
        memset(&m, 0, sizeof m);
        hud_app_cameras_line(&m, "# date 2026-11-19\r\n");
        hud_app_cameras_line(&m, "# country United Kingdom \n");
        hud_app_cameras_line(&m, "# iso GB\n");
        hud_app_cameras_line(&m, "# date 19.11.2026\n");              /* not YYYY-MM-DD: ignored */
        hud_app_cameras_line(&m, "51.5 -0.1 30 90");
        assert(m.count == 1 && !strcmp(m.date, "2026-11-19") && !strcmp(m.country, "United Kingdom") && !strcmp(m.iso, "GB"));
        hud_app_version_label(label, sizeof label);
        assert(!strcmp(label, "Version " HUD_APP_VERSION ", released " HUD_APP_RELEASED));
        hud_app_cameras_label(dir, label, sizeof label);
        assert(!strcmp(label, "Speed cameras: no list installed"));
        snprintf(path, sizeof path, "%s/cameras.txt", dir);
        assert((f = fopen(path, "w")) && fputs(txt, f) >= 0 && fclose(f) == 0);
        hud_app_cameras_label(dir, label, sizeof label);
        assert(!strcmp(label, "Speed cameras: UA-3-2026-11-19"));   /* one short line: the page cuts long text (car run 8) */
        assert((f = fopen(path, "w")) && fputs("# country Ukraine\n# date 2026-11-19\n50.1 30.2 50 10\n", f) >= 0 && fclose(f) == 0);
        hud_app_cameras_label(dir, label, sizeof label);
        assert(!strcmp(label, "Speed cameras: Ukraine-1-2026-11-19"));   /* a list from before "# iso" */
        assert((f = fopen(path, "w")) && fputs("50.1 30.2 50 10\n", f) >= 0 && fclose(f) == 0);
        hud_app_cameras_label(dir, label, sizeof label);
        assert(!strcmp(label, "Speed cameras: ?-1-?"));
        remove(path);
        /* the shipped list names its country and date (tools/cameras_build.py) */
        memset(&m, 0, sizeof m);
        assert((f = fopen("plugin/cameras.txt", "r")));
        while (fgets(line, sizeof line, f)) hud_app_cameras_line(&m, line);
        fclose(f);
        assert(m.count > 0 && strlen(m.date) == 10 && m.country[0] && strlen(m.iso) == 2);   /* any country (update-speedcam-db) */
    }
    argc = hud_app_worker_argv(HUD_APP_DIR, "169.254.21.3", buf, sizeof buf, argv, HUD_APP_MAX_ARGS);
    assert(argc > 10 && argv[argc] == NULL);
    assert(!strcmp(argv[0], HUD_APP_DIR "/hud-sportbar-qnx"));
    for (i = 1; i < argc - 1; i++) {
        if (!strcmp(argv[i], "--scene")) { assert(!strcmp(argv[i + 1], "band")); found |= 1; }
        if (!strcmp(argv[i], "--smooth")) { assert(!strcmp(argv[i + 1], "1")); found |= 16; }   /* the shortest delay, first drive 2026-12-23 */
        if (!strcmp(argv[i], "--pipeline")) found |= 32;                          /* car run 6 W5 */
        assert(strcmp(argv[i], "--in-flight") && strcmp(argv[i], "--merge"));   /* settings.txt tunes these live */
        if (!strcmp(argv[i], "--collector")) { assert(!strcmp(argv[i + 1], HUD_APP_DIR "/shift-deck-qnx")); found |= 2; }
        if (!strcmp(argv[i], "--host")) { assert(!strcmp(argv[i + 1], "169.254.21.3")); found |= 4; }
        if (!strcmp(argv[i], "--most-inst")) { assert(!strcmp(argv[i + 1], "2")); found |= 8; }
        if (!strcmp(argv[i], "--cameras")) { assert(!strcmp(argv[i + 1], HUD_APP_DIR "/cameras.txt")); found |= 64; }
        assert(strcmp(argv[i], "--text-clear") && strcmp(argv[i], "--text-visible"));   /* no nav in this build */
    }
    assert(found == 127);
    for (i = 0; i < argc; i++)   /* test flags: never in the app (--seconds would end the live worker) */
        assert(strcmp(argv[i], "--any-gear") && strcmp(argv[i], "--seconds") && strcmp(argv[i], "--cam-demo"));
    assert(hud_app_worker_argv(HUD_APP_DIR, "x", buf, 20, argv, HUD_APP_MAX_ARGS) == -1);

    assert(hud_app_conflict(dir) == NULL);
    snprintf(path, sizeof path, "%s/HudTest", dir);
    assert(mkdir(path, 0700) == 0);
    assert(!strcmp(hud_app_conflict(dir), "HudTest"));
    rmdir(path);
    snprintf(path, sizeof path, "%s/settings.txt", dir);
    remove(path);
    rmdir(dir);
}

/* Even-odd fill of one polygon at pixel centre (px + .5, py + .5). */
static int inside(const hud_point *pt, int n, int px, int py) {
    int i, j, in = 0;
    double x = px + 0.5, y = py + 0.5;
    for (i = 0, j = n - 1; i < n; j = i++)
        if ((pt[i].y > y) != (pt[j].y > y) &&
            x < pt[j].x + (double)(pt[i].x - pt[j].x) * (y - pt[j].y) / (pt[i].y - pt[j].y)) in = !in;
    return in;
}

/* The picture a batch leaves on a w x h canvas: each polygon paints its inside in the pen colour, later over earlier. */
static void raster(const hud_batch *b, int w, int h, unsigned char *px) {
    unsigned c;
    int colour = 0, i, x, y;
    memset(px, 0, (size_t)(w * h));
    for (c = 0; c < b->n; c++) {
        const hud_call *k = &b->call[c];
        hud_point q[HUD_MAX_POINTS];
        if (k->fkt == HUD_FILL_COLOR) colour = k->p[2];
        if (k->fkt != HUD_POLYGON) continue;
        for (i = 0; i < k->p[5]; i++) {
            q[i].x = (int16_t)(k->p[6 + 4 * i] << 8 | k->p[7 + 4 * i]);
            q[i].y = (int16_t)(k->p[8 + 4 * i] << 8 | k->p[9 + 4 * i]);
        }
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                if (inside(q, k->p[5], x, y)) px[y * w + x] = (unsigned char)colour;
    }
}

/* Car run 7 (2026-11-19): a polygon painted over another one did not show on the HUD (the partly lit field stayed dark).
   Returns how many pixels more than one polygon of the batch paints. */
static int overlap_px(const hud_batch *b, int w, int h) {
    static unsigned char hits[480 * 180];
    unsigned c;
    int i, x, y, n = 0;
    memset(hits, 0, sizeof hits);
    for (c = 0; c < b->n; c++) {
        const hud_call *k = &b->call[c];
        hud_point q[HUD_MAX_POINTS];
        if (k->fkt != HUD_POLYGON) continue;
        for (i = 0; i < k->p[5]; i++) {
            q[i].x = (int16_t)(k->p[6 + 4 * i] << 8 | k->p[7 + 4 * i]);
            q[i].y = (int16_t)(k->p[8 + 4 * i] << 8 | k->p[9 + 4 * i]);
        }
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                if (inside(q, k->p[5], x, y) && hits[y * w + x]++ == 1) n++;
    }
    return n;
}

/* Car run 6 W1-W3 (IMG_9797..9799): the HUD draws a polygon's edges too, so a join along a bottom line that crosses
   empty space shows as a thin line (it ran from the gear to the RPM). Returns 1 if a horizontal edge has a pixel
   with nothing painted on either side of it, from row y_min down. */
static int bare_join(const hud_batch *b, const unsigned char *px, int w, int h, int y_min) {
    unsigned c;
    int i, n, x, y, x0, x1;
    for (c = 0; c < b->n; c++) {
        const hud_call *k = &b->call[c];
        if (k->fkt != HUD_POLYGON) continue;
        n = k->p[5];
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            int ya = k->p[8 + 4 * i] << 8 | k->p[9 + 4 * i], yb = k->p[8 + 4 * j] << 8 | k->p[9 + 4 * j];
            int xa = k->p[6 + 4 * i] << 8 | k->p[7 + 4 * i], xb = k->p[6 + 4 * j] << 8 | k->p[7 + 4 * j];
            if (ya != yb || ya < y_min) continue;
            y = ya;
            x0 = xa < xb ? xa : xb;
            x1 = xa < xb ? xb : xa;
            for (x = x0; x < x1 && x < w; x++)
                if (!(y > 0 && y - 1 < h && px[(y - 1) * w + x]) && !(y < h && px[y * w + x])) {
                    fprintf(stderr, "bare join: polygon %u, y %d, x %d..%d (at %d)\n", c, y, x0, x1, x);
                    return 1;
                }
        }
    }
    return 0;
}

/* 2026-11-18 split layout: a dim track, the lit fields white, the gear on the left and the RPM on the right under it,
   one polygon per digit. */
static void test_split(void) {
    /* The 3 x 5 cells of each digit, row by row, as the keyhole polygons must fill them. */
    static const char *k_cells[10] = { "111101101101111", "001001001001001", "111001111100111", "111001111001111",
                                       "101101111001001", "111100111001111", "111100111101111", "111001001001001",
                                       "111101111101111", "111101111001111" };
    hud_profile p;
    hud_palette pal;
    hud_geom g;
    hud_handles h;
    hud_anim a;
    hud_batch b;
    hud_point pt[HUD_DIGIT_PTS];
    int d, n, cx, cy, rpm, gear, shown = 0, worst = 0;

    for (d = 0; d <= 9; d++) {
        /* w 30, h 50, t 10: every cell is 10 x 10. */
        n = hud_digit_poly(d, 0, 0, 30, 50, 10, pt);
        assert(n >= 4 && n <= HUD_DIGIT_PTS);
        for (cy = 0; cy < 5; cy++)
            for (cx = 0; cx < 3; cx++) {
                int want = k_cells[d][cy * 3 + cx] == '1', x, y;
                for (y = cy * 10; y < cy * 10 + 10; y++)
                    for (x = cx * 10; x < cx * 10 + 10; x++) assert(inside(pt, n, x, y) == want);
            }
    }
    assert(hud_rpm_shown(0) == 0 && hud_rpm_shown(4224) == 4200 && hud_rpm_shown(4226) == 4250);

    hud_profile_b58(&p);
    p.flash_ms = 0;
    hud_palette_default(&pal);
    pal.base_on = pal.yellow_on = pal.red_on = pal.shift_on = pal.ink = 4;   /* lit like the factory speed */
    pal.base_off = pal.yellow_off = pal.red_off = 3;                          /* the whole track dim */
    pal.backs = HUD_BACKS_FILL;
    hud_handles_default(&h);
    hud_geom_split(&g, 120, 72);
    assert(g.gear_cx - g.gear_h * 6 / 11 / 2 == g.x && g.rpm_x1 == g.x + g.w && g.rpm_h < g.gear_h);

    /* 4th at 4200, merged: 2 pens; the unlit fields and the lit ones are a polygon each, each digit its own (2026-11-18: a
       call answers in ~260 ms, the owner wants the HUD as fresh as the factory speed). */
    steady(&a, 4224, 10000);
    a.gear = 4;
    hud_batch_init(&b);
    n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    assert(count(&b, HUD_FILL_COLOR) == 2 && count(&b, HUD_POLYGON) == 7 && n == 1 + 2 + 7 + 1);
    /* No polygon paints over another, at any revs (1500: the second field partly lit, car run 7). */
    for (rpm = 0; rpm <= 7600; rpm += 25) {
        steady(&a, rpm, 10000);
        a.gear = 4;
        a.peak = rpm + 300;
        hud_batch_init(&b);
        assert(hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) > 0);
        if (overlap_px(&b, 120, 72)) { fprintf(stderr, "overlap at %d rpm: %d px\n", rpm, overlap_px(&b, 120, 72)); assert(0); }
    }
    /* ... and paints exactly what one polygon per outline paints, for every frame of the sweep below. */
    {
        static unsigned char one[120 * 72], merged[120 * 72];
        hud_geom g1 = g;
        hud_batch b1;
        g1.merge_pts = 0;
        for (gear = 0; gear <= 8; gear += 4)
            for (rpm = 0; rpm <= 7600; rpm += 50) {
                int s1 = 0, s2 = 0;
                steady(&a, rpm, 10000);
                a.gear = gear;
                a.peak = rpm + 300;
                hud_batch_init(&b1);
                hud_batch_init(&b);
                assert(hud_strip_frame(&b1, &p, &pal, &g1, &h, &a, &s1) > 0 && hud_strip_frame(&b, &p, &pal, &g, &h, &a, &s2) > 0);
                raster(&b1, 120, 72, one);
                raster(&b, 120, 72, merged);
                assert(!memcmp(one, merged, sizeof one));
                assert(!bare_join(&b, one, 120, 72, g.y + g.h + 1));   /* the digits' row; the bar's joins sit on its base */
                assert(count(&b, HUD_POLYGON) <= 8);
            }
        steady(&a, 4224, 10000);
        a.gear = 4;
        hud_batch_init(&b);
        n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
    }
    check_polygons(&b, &g);
    /* The gear's left edge is the strip's, the last digit ends on its right edge. */
    {
        unsigned c, i;
        int x0 = 999, x1 = -1;
        for (c = 0; c < b.n; c++)
            if (b.call[c].fkt == HUD_POLYGON)
                for (i = 0; i < b.call[c].p[5]; i++) {
                    int x = b.call[c].p[6 + 4 * i] << 8 | b.call[c].p[7 + 4 * i], y = b.call[c].p[8 + 4 * i] << 8 | b.call[c].p[9 + 4 * i];
                    if (y > g.y + g.h) { if (x < x0) x0 = x; if (x > x1) x1 = x; }
                }
        assert(x0 == g.x && x1 == g.x + g.w);
    }
    /* Every frame fits a batch with room to spare: about the run-4 frame (~24 calls, ~1.85 s on the car). */
    for (gear = 0; gear <= 8; gear++)
        for (rpm = 0; rpm <= 7600; rpm += 25) {
            steady(&a, rpm, 10000);
            a.gear = gear;
            a.peak = rpm + 300;
            hud_batch_init(&b);
            n = hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown);
            assert(n > 0 && n <= 12);   /* car run 6: a polygon per digit, so one round needs a window of 12+ */
            check_polygons(&b, &g);
            if (n > worst) worst = n;
        }
    printf("split layout: worst frame %d calls\n", worst);
    /* A new readout is a new frame; the same 50 is not. */
    {
        hud_strip_key k1, k2;
        steady(&a, 3010, 10000); k1 = hud_strip_key_of(&p, &g, &a);
        steady(&a, 3020, 10000); k2 = hud_strip_key_of(&p, &g, &a);
        assert(k1.rpm == 3000 && k2.rpm == 3000);
        steady(&a, 3100, 10000); k2 = hud_strip_key_of(&p, &g, &a);
        assert(k2.rpm == 3100 && !hud_strip_key_equal(&k1, &k2));
    }
}

/* ---- speed cameras (story speed-cameras, owner's rules 2026-11-19) ---- */

/* A fix m metres north and e east of 50.45 N 30.50 E, heading h (-1 = take it from the track). */
static hud_geo_fix fix_at(double north, double east, int h)
{
    hud_geo_fix f;
    f.lat_e6 = 50450000 + (int32_t)(north * 1e6 / 111320.0);
    f.lon_e6 = 30500000 + (int32_t)(east * 1e6 / (111320.0 * 0.63700));
    f.heading = h;
    f.valid = 1;
    return f;
}

static hud_cam cam_at(double north, double east, int limit, int dir)
{
    hud_geo_fix f = fix_at(north, east, 0);
    hud_cam c;
    c.lat_e6 = f.lat_e6;
    c.lon_e6 = f.lon_e6;
    c.limit = (int16_t)limit;
    c.dir = (int16_t)dir;
    return c;
}

/* Drives north from `from` to `to` metres in 5 m steps; returns the distance shown at `at` (or -9999 if none then),
   and the first and last positions where an alert was on. */
static int g_show_m;   /* the menu's Warning distance for drive_north, 0 = the default */

static int drive_north(const hud_cam *cams, int n, int from, int to, int heading, int at, int *on_from, int *on_to)
{
    hud_cam_track t;
    int m, shown_at = -9999;
    hud_cam_track_init(&t);
    if (g_show_m) t.show_m = g_show_m;
    *on_from = *on_to = -9999;
    for (m = from; m <= to; m += 5) {
        hud_geo_fix f = fix_at(m, 0, heading);
        hud_cam_track_update(&t, cams, n, &f);
        if (t.active) { if (*on_from == -9999) *on_from = m; *on_to = m; }
        if (m == at && t.active) shown_at = t.dist_m;
    }
    return shown_at;
}

static void test_cameras(void)
{
    hud_cam cams[8];
    int n, a, b, d;
    const char *txt = "# lat lon limit dir\n50.479648646 30.453529090 50 123\n  50.4 30.5 110 -1\nbad line\n91 30 50 0\n"
                      "50.5 30.6 70\n50.5 30.6 70 360\nnan 30.6 70 0\n50.5 inf 70 0\n";
    n = hud_cams_parse(txt, strlen(txt), cams, 8);
    assert(n == 3);
    assert(cams[0].lat_e6 == 50479649 && cams[0].lon_e6 == 30453529 && cams[0].limit == 50 && cams[0].dir == 123);
    assert(cams[1].limit == 110 && cams[1].dir == -1 && cams[2].dir == -1 && cams[2].limit == 70);

    /* a camera 1000 m up the road on our (right) side, watching northbound: on from 500 m before to 50 m after */
    cams[0] = cam_at(1000, 8, 50, 0);
    d = drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == 500 && b == 1050 && d >= 295 && d <= 305);
    /* the menu's Warning distance (owner 2026-11-20): 300 m and 800 m before, still 50 m after */
    g_show_m = 300;
    drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == 700 && b == 1050);
    g_show_m = 800;
    d = drive_north(cams, 1, 0, 1200, 0, 200, &a, &b);
    assert(a == 200 && b == 1050 && d >= 795 && d <= 805);
    g_show_m = 0;
    /* the same camera watching southbound (the other carriageway's): never */
    cams[0] = cam_at(1000, -8, 50, 180);
    drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == -9999);
    /* a pair on an undivided road (the police list's 116 such cameras): only ours */
    cams[0] = cam_at(1000, -9, 70, 180);
    cams[1] = cam_at(1020, 9, 50, 0);
    drive_north(cams, 2, 0, 1200, 0, 700, &a, &b);
    assert(a == 520 && b == 1070);
    {
        hud_cam_track t;
        hud_geo_fix f = fix_at(800, 0, 0);
        hud_cam_track_init(&t);
        assert(hud_cam_track_update(&t, cams, 2, &f) && t.active && t.idx == 1 && t.limit == 50);
        f = fix_at(800, 0, -1);
        f.valid = 0;   /* GPS gone stale: the alert ends */
        assert(hud_cam_track_update(&t, cams, 2, &f) && !t.active);
    }
    /* no direction in the list: shown either way (until the open-data file gives one) */
    cams[0] = cam_at(1000, 8, 90, -1);
    drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == 500);
    /* a camera behind us or off to the side of our road: never */
    cams[0] = cam_at(300, 200, 50, -1);
    drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == -9999);
    /* a parallel road 250 m to the side: inside the 30 deg cone from 450 m on, but never ours (review 2026-11-21) */
    cams[0] = cam_at(1000, 250, 50, -1);
    g_show_m = 800;
    drive_north(cams, 1, 0, 1200, 0, 700, &a, &b);
    assert(a == -9999);
    /* 55 m off at 100 m ahead loses to the one on our road at 120 m: the nearest, not the least along */
    {
        hud_cam_track t;
        hud_geo_fix f = fix_at(900, 0, 0);
        cams[0] = cam_at(1000, 55, 50, -1);
        cams[1] = cam_at(1020, 5, 70, -1);
        hud_cam_track_init(&t);
        assert(hud_cam_track_update(&t, cams, 2, &f) && t.active && t.idx == 1);
    }
    g_show_m = 0;
    /* car run 9: the fix jumps 77 m sideways for a second 80 m before the camera; the alert stays and comes back right */
    {
        hud_cam_track t;
        int m;
        cams[0] = cam_at(1000, 8, 50, 0);
        hud_cam_track_init(&t);
        for (m = 0; m <= 920; m += 5) { hud_geo_fix f = fix_at(m, 0, 0); hud_cam_track_update(&t, cams, 1, &f); }
        assert(t.active);
        { hud_geo_fix f = fix_at(925, 77, 0); hud_cam_track_update(&t, cams, 1, &f); }
        assert(t.active && t.idx == 0);
        { hud_geo_fix f = fix_at(930, 0, 0); hud_cam_track_update(&t, cams, 1, &f); }
        assert(t.active && t.dist_m >= 69 && t.dist_m <= 71);
    }
    /* no heading from CDS: the track gives one after 12 m */
    cams[0] = cam_at(1000, 8, 50, 0);
    drive_north(cams, 1, 0, 1200, -1, 700, &a, &b);
    assert(a == 500 && b == 1050);
    /* turning off before the camera: the alert ends (by direction, before it is 100 m off its line) */
    {
        hud_cam_track t;
        int m;
        hud_cam_track_init(&t);
        for (m = 0; m <= 700; m += 5) { hud_geo_fix f = fix_at(m, 0, 0); hud_cam_track_update(&t, cams, 1, &f); }
        assert(t.active);
        for (m = 5; m <= 120 && t.active; m += 5) { hud_geo_fix f = fix_at(700, m, 90); hud_cam_track_update(&t, cams, 1, &f); }
        assert(!t.active);
    }
    /* turning 90 deg onto a side street just 40 m before the camera: drops at once by direction, does not linger */
    {
        hud_cam_track t;
        hud_geo_fix f = fix_at(960, 0, 0);
        cams[0] = cam_at(1000, 8, 50, 0);
        hud_cam_track_init(&t);
        assert(hud_cam_track_update(&t, cams, 1, &f) && t.active);
        f = fix_at(960, 15, 90);   /* across is 40 m (< 60), along is -7 m (> -50), but heading is 90 deg off dir 0 */
        assert(hud_cam_track_update(&t, cams, 1, &f) && !t.active);
    }
    /* the track's own bearing is kept next to a CDS heading (car run 8 G1 logs both): driving east with a mirrored CDS 270 */
    {
        hud_cam_track t;
        hud_geo_fix f = fix_at(0, 0, 270);
        hud_cam_track_init(&t);
        hud_cam_track_update(&t, cams, 0, &f);
        assert(t.track_heading == -1 && t.heading == 270);
        f = fix_at(0, 15, 270);
        hud_cam_track_update(&t, cams, 0, &f);
        assert(t.track_heading == 90 && t.heading == 270);
        f = fix_at(0, 30, -1);   /* no CDS heading: the track's */
        hud_cam_track_update(&t, cams, 0, &f);
        assert(t.heading == 90);
        f.valid = 0;
        hud_cam_track_update(&t, cams, 0, &f);
        assert(t.track_heading == -1 && t.heading == -1);
    }
    /* realistic GPS replay: Kyiv Pivnichnyi Bridge pair (eastbound row 6 = 65 deg vs westbound row 9 = 242 deg),
       cross-street rejection, curved approach with derived heading, and consecutive cameras */
    {
        /* real coordinates and bearings from native/plugin/cameras.txt rows 6 and 9 */
        hud_cam bridge[3] = {
            { 50492109, 30540926, 50, 65 },    /* row 6 to left bank (ENE) */
            { 50492322, 30540826, 50, 242 },   /* row 9 to right bank (WSW) */
            { 50492109, 30540926, 70, 155 },   /* perpendicular cross-street at same spot */
        };
        hud_cam_track t;
        int step, hit_idx = -1, hit_count = 0, first_d = -9999, last_d = -9999;
        double rad = 65.0 * 3.14159265358979323846 / 180.0;
        /* drive eastbound (bearing 65) from 700 m before row 6 to 150 m past, no CDS heading (derived from track) */
        hud_cam_track_init(&t);
        for (step = -700; step <= 150; step += 15) {
            hud_geo_fix f;
            double e = step * sin(rad), no = step * cos(rad);
            f.lat_e6 = bridge[0].lat_e6 + (int32_t)(no * 1e6 / 111320.0);
            f.lon_e6 = bridge[0].lon_e6 + (int32_t)(e * 1e6 / (111320.0 * cos(50.4921 * 3.14159265358979323846 / 180.0)));
            f.heading = -1;
            f.valid = 1;
            hud_cam_track_update(&t, bridge, 3, &f);
            if (t.active) {
                if (hit_idx < 0) { hit_idx = t.idx; first_d = t.dist_m; }
                assert(t.idx == 0);   /* never row 9 (oncoming) and never #2 (cross-street) */
                last_d = t.dist_m;
                hit_count++;
            }
        }
        assert(hit_idx == 0 && hit_count > 20 && first_d >= 480 && first_d <= 505 && last_d <= -35 && last_d >= -55);
        /* drive westbound (bearing 242): only row 9 fires */
        hit_idx = -1; hit_count = 0;
        rad = 242.0 * 3.14159265358979323846 / 180.0;
        hud_cam_track_init(&t);
        for (step = -700; step <= 150; step += 15) {
            hud_geo_fix f;
            double e = step * sin(rad), no = step * cos(rad);
            f.lat_e6 = bridge[1].lat_e6 + (int32_t)(no * 1e6 / 111320.0);
            f.lon_e6 = bridge[1].lon_e6 + (int32_t)(e * 1e6 / (111320.0 * cos(50.4923 * 3.14159265358979323846 / 180.0)));
            f.heading = -1;
            f.valid = 1;
            hud_cam_track_update(&t, bridge, 3, &f);
            if (t.active) {
                if (hit_idx < 0) hit_idx = t.idx;
                assert(t.idx == 1);
                hit_count++;
            }
        }
        assert(hit_idx == 1 && hit_count > 20);
        /* two consecutive northbound cameras 800 m apart: first shows and clears, then second shows */
        cams[0] = cam_at(1000, 8, 50, 0);
        cams[1] = cam_at(1800, 8, 90, 0);
        {
            int seen0 = 0, seen1 = 0, m;
            hud_cam_track_init(&t);
            for (m = 0; m <= 2000; m += 10) {
                hud_geo_fix f = fix_at(m, 0, 0);
                hud_cam_track_update(&t, cams, 2, &f);
                if (t.active && t.idx == 0) seen0++;
                if (t.active && t.idx == 1) seen1++;
            }
            assert(seen0 > 40 && seen1 > 40);
        }
    }

    /* the pictures: every call valid, every point on the 120 x 72 canvas, polygons within the 51-point size proven on the car */
    {
        hud_palette pal;
        hud_handles hh;
        hud_batch bt;
        int shown = 0, i, j, polys = 0, limits[3] = { 50, 110, 7 };
        hud_palette_default(&pal);
        pal.ink = 4;
        hud_handles_default(&hh);
        hh.buf[0] = 31;
        hh.buf[1] = 32;
        for (j = 0; j < 3; j++) {
            hud_batch_init(&bt);
            pal.alert = 9;
            n = hud_cam_frame(&bt, &pal, &hh, limits[j], j == 2 ? -20 : 320, 500, &shown);
            assert(n > 0 && n <= 18 && (unsigned)n == bt.n);
            for (i = 0, polys = 0; i < n; i++) {
                const hud_call *c = &bt.call[i];
                assert(hud_call_valid(c));
                if (c->fkt == 0x21D) {
                    unsigned k, np = c->p[5];
                    polys++;
                    assert(np >= 3 && np <= 64);
                    for (k = 0; k < np; k++) {
                        int x = (int16_t)(c->p[6 + 4 * k] << 8 | c->p[7 + 4 * k]), y = (int16_t)(c->p[8 + 4 * k] << 8 | c->p[9 + 4 * k]);
                        assert(x >= 0 && x < 120 && y >= 0 && y < 72);
                    }
                }
            }
            /* icon 7 + ring + digits (+ the distance bar before the camera) */
            assert(polys == 7 + 1 + (limits[j] >= 100 ? 3 : limits[j] >= 10 ? 2 : 1) + (j == 2 ? 0 : 1));
            assert(bt.call[1].fkt == 0x21B && bt.call[1].p[2] == 9);   /* the camera in the red */
            assert(last(&bt)->fkt == 0x20E);
            assert(overlap_px(&bt, 120, 72) == 0);   /* car run 7: no overlapping polygons on 82/02 */
        }
        printf("camera alert: %d calls a frame\n", (int)bt.n);
        /* Orange camera warning (menu, owner 2026-11-20): the camera and the limit sign in 5, the distance bar in the ink */
        pal.alert = 0;
        pal.cam = 5;
        hud_batch_init(&bt);
        n = hud_cam_frame(&bt, &pal, &hh, 50, 400, 800, &shown);
        assert(n > 0 && n <= 18 && overlap_px(&bt, 120, 72) == 0);
        {
            uint8_t pen = 0, bar_pen = 0;
            int polys5 = 0, bar_w = 0;
            for (i = 0; i < n; i++) {
                const hud_call *c = &bt.call[i];
                if (c->fkt == 0x21B) pen = c->p[2];
                if (c->fkt != 0x21D) continue;
                if (pen == 5) polys5++;
                if (c->p[5] == 4 && (c->p[8] << 8 | c->p[9]) == 62) { bar_pen = pen; bar_w = (c->p[10] << 8 | c->p[11]) - 4; }
            }
            assert(polys5 == 7 + 1 + 2 && bar_pen == 4);
            assert(bar_w == 112 * 400 / 800);   /* the bar is full at the warning distance */
        }
    }
    /* with the bar: the badge and the limit replace the revs' readout; the gear in the red past the Shift point */
    {
        hud_profile p;
        hud_palette pal;
        hud_geom g;
        hud_handles hh;
        hud_anim an;
        hud_batch b0, b1;
        int shown = 0, i, red_pens = 0;
        hud_profile_b58(&p);
        hud_palette_default(&pal);
        pal.base_on = pal.yellow_on = pal.red_on = pal.ink = 4;
        pal.base_off = pal.yellow_off = pal.red_off = 3;
        pal.alert = 9;
        hud_geom_split(&g, 120, 72);
        hud_handles_default(&hh);
        hh.buf[0] = 31;
        hh.buf[1] = 32;
        hud_anim_reset(&an);
        for (i = 0; i < 200; i++) hud_anim_step(&an, 3200, (uint32_t)(i * 25));
        an.gear = 3;
        hud_batch_init(&b0);
        assert(hud_strip_frame(&b0, &p, &pal, &g, &hh, &an, &shown) > 0);
        an.cam_limit = 110;
        hud_batch_init(&b1);
        assert(hud_strip_frame(&b1, &p, &pal, &g, &hh, &an, &shown) > 0);
        assert(overlap_px(&b1, 120, 72) == 0);   /* car run 7: no overlapping polygons with camera badge + limit */
        /* 3200 shows four digits, 110 three, plus the badge's five shapes and one pen each way */
        assert(b1.n == b0.n - 4 + 5 + 3 + 2);
        for (i = 0; i < (int)b1.n; i++) if (b1.call[i].fkt == 0x21B && b1.call[i].p[2] == 9) red_pens++;
        assert(red_pens == 1 && b1.n <= 24);
        {
            hud_strip_key k0, k1;
            k1 = hud_strip_key_of(&p, &g, &an);
            an.cam_limit = 0;
            k0 = hud_strip_key_of(&p, &g, &an);
            assert(!hud_strip_key_equal(&k0, &k1) && k1.rpm == -1 && k1.cam_limit == 110);
        }
        /* past the Shift point the blinking gear is red; without a known red it stays in the ink (today's look) */
        an.gear_alert = 1;
        hud_batch_init(&b1);
        assert(hud_strip_frame(&b1, &p, &pal, &g, &hh, &an, &shown) > 0);
        for (i = 0, red_pens = 0; i < (int)b1.n; i++) if (b1.call[i].fkt == 0x21B && b1.call[i].p[2] == 9) red_pens++;
        assert(red_pens == 1);
        pal.alert = 0;
        hud_batch_init(&b1);
        assert(hud_strip_frame(&b1, &p, &pal, &g, &hh, &an, &shown) > 0);
        for (i = 0, red_pens = 0; i < (int)b1.n; i++) if (b1.call[i].fkt == 0x21B && b1.call[i].p[2] == 9) red_pens++;
        assert(red_pens == 0);
        printf("split layout with a camera: %u calls\n", (unsigned)b1.n);
        /* Orange camera warning: the badge and the limit in 5, the bar and the gear as before */
        pal.cam = 5;
        an.gear_alert = 0;
        an.cam_limit = 110;
        hud_batch_init(&b1);
        assert(hud_strip_frame(&b1, &p, &pal, &g, &hh, &an, &shown) > 0 && overlap_px(&b1, 120, 72) == 0);
        {
            uint8_t pen = 0;
            int orange = 0, white = 0;
            for (i = 0; i < (int)b1.n; i++) {
                if (b1.call[i].fkt == 0x21B) pen = b1.call[i].p[2];
                if (b1.call[i].fkt == 0x21D) { if (pen == 5) orange++; else if (pen == 4) white++; }
            }
            assert(orange == 5 + 3 && white > 0 && b1.n <= 24);   /* five badge shapes, 1-1-0 */
        }
    }
    /* CDS: the car's JSON position and heading into the GPS frame (names and format still to be seen on the car) */
    {
        hud_cds_geo geo;
        struct geo_frame gf;
        hud_cds_prop pr[4];
        double v;
        const char *cfg = "navigation.GPSPosition gps 500\nnavigation.GPSExtendedInfo heading 500\n";
        memset(&geo, 0, sizeof geo);
        geo.heading = -1;
        assert(hud_cds_parse(cfg, strlen(cfg), pr, 4) == 2 && pr[0].kind == HUD_CDS_GPS && pr[1].kind == HUD_CDS_HEADING);
        assert(!hud_cds_geo_frame(&geo, 5, &gf));
        assert(hud_cds_json_num("{\"a\":1,\"latitude\": 50.4501}", "latitude", &v) && v > 50.45 && v < 50.4502);
        assert(!hud_cds_json_num("{\"platitude\":1}", "latitude", &v));
        assert(!hud_cds_geo_take(&geo, HUD_CDS_GPS, "{\"GPSPosition\":{\"latitude\":0,\"longitude\":0}}"));
        assert(hud_cds_geo_take(&geo, HUD_CDS_GPS, "{\"GPSPosition\":{\"latitude\":50.479649,\"longitude\":30.453529,\"altitude\":171}}"));
        /* BMW CDS GPSExtendedInfo.heading is CCW from North (BimmerGestalt/AAIdrive: 90=W -> 270 CW, 270=E -> 90 CW) */
        assert(hud_cds_geo_take(&geo, HUD_CDS_HEADING, "{\"GPSExtendedInfo\":{\"altitude\":171,\"heading\":90,\"speed\":12}}"));
        assert(hud_cds_geo_frame(&geo, 5, &gf) && gf.heading == 270);
        assert(hud_cds_geo_take(&geo, HUD_CDS_HEADING, "{\"GPSExtendedInfo\":{\"altitude\":171,\"heading\":270,\"speed\":12}}"));
        assert(hud_cds_geo_frame(&geo, 5, &gf) && gf.heading == 90);
        assert(hud_cds_geo_take(&geo, HUD_CDS_HEADING, "{\"GPSExtendedInfo\":{\"altitude\":171,\"heading\":100,\"speed\":12}}"));
        assert(hud_cds_geo_frame(&geo, 5, &gf) && gf.heading == 260);
        assert(hud_cds_geo_take(&geo, HUD_CDS_HEADING, "{\"GPSExtendedInfo\":{\"altitude\":171,\"heading\":180,\"speed\":12}}"));
        assert(hud_cds_geo_frame(&geo, 5, &gf) && gf.heading == 180);
        assert(hud_cds_geo_take(&geo, HUD_CDS_HEADING, "{\"GPSExtendedInfo\":{\"altitude\":171,\"heading\":359.7,\"speed\":12}}"));
        assert(hud_cds_geo_frame(&geo, 5, &gf) && gf.magic == GEO_MAGIC && gf.lat_e6 == 50479649 && gf.lon_e6 == 30453529);
        assert(gf.heading == 0 && sizeof gf == 40 && sizeof(struct drive_frame) == 32);
        {
            struct drive_frame df;
            assert(!hud_cds_frame(HUD_CDS_GPS, 50, 5, &df));
        }
    }
    /* settings: cameras on by default, red unknown */
    {
        hud_settings st;
        hud_settings_default(&st);
        assert(st.cameras == 1 && st.red == 0);
        assert(hud_settings_parse(&st, "cameras=0\nred=9\nred=300\n", 24) == 2 && st.cameras == 0 && st.red == 9);
    }
    /* real shipped plugin/cameras.txt: parses all 426 cameras, directed bearings populated, Pivnichnyi Bridge pair fires one-way */
    {
        static char buf[64 * 1024];
        static hud_cam real[HUD_CAM_MAX];
        FILE *fp = fopen("plugin/cameras.txt", "r");
        assert(fp != NULL);
        {
            size_t len = fread(buf, 1, sizeof buf, fp);
            int nr = hud_cams_parse(buf, len, real, HUD_CAM_MAX), directed = 0, lines = 0, i;
            hud_cam_track t;
            int step, seen5 = 0, seen8 = 0;
            double rad = 65.0 * 3.14159265358979323846 / 180.0;
            fclose(fp);
            for (i = 0; i < (int)len; i++)   /* every data line parses (426 on 2026-11-19; the police list grows) */
                if ((i == 0 || buf[i - 1] == '\n') && buf[i] != '#' && buf[i] != '\n') lines++;
            assert(len < sizeof buf && nr == lines && nr >= 426);
            for (i = 0; i < nr; i++) {
                assert(real[i].lat_e6 > 44000000 && real[i].lat_e6 < 53000000);
                assert(real[i].lon_e6 > 22000000 && real[i].lon_e6 < 41000000);
                assert(real[i].limit >= 50 && real[i].limit <= 110);
                if (real[i].dir >= 0) directed++;
            }
            assert(directed * 10 >= nr * 8);   /* 376 of 426 on 2026-11-19 */
            /* row 6 (idx 5) = Pivnichnyi Bridge eastbound (~65 deg), row 9 (idx 8) = westbound (~242 deg) */
            assert(real[5].dir >= 55 && real[5].dir <= 75 && real[8].dir >= 232 && real[8].dir <= 252);
            hud_cam_track_init(&t);
            for (step = -650; step <= 120; step += 15) {
                hud_geo_fix f;
                double e = step * sin(rad), no = step * cos(rad);
                f.lat_e6 = real[5].lat_e6 + (int32_t)(no * 1e6 / 111320.0);
                f.lon_e6 = real[5].lon_e6 + (int32_t)(e * 1e6 / (111320.0 * cos(50.4921 * 3.14159265358979323846 / 180.0)));
                f.heading = 65;
                f.valid = 1;
                hud_cam_track_update(&t, real, nr, &f);
                if (t.active) {
                    if (t.idx == 5) seen5++;
                    if (t.idx == 8) seen8++;
                }
            }
            assert(seen5 > 25 && seen8 == 0);
            printf("real cameras.txt: %d parsed, %d directed\n", nr, directed);
        }
    }
}

/* NBT_RLE32 back to pixels, for the round trip; -1 on a bad stream. */
static int rle32_decode(const uint8_t *d, int n, uint32_t *px, int max) {
    int at = 0, k = 0;
    while (at < n && k < max) {
        int c = d[at++], m = c & 0x7F, j;
        if (!c) break;
        for (j = 0; j < m; j++) {
            const uint8_t *q = d + at + ((c & 0x80) ? 0 : 4 * j);
            if (k >= max || at + 4 > n) return -1;
            px[k++] = (uint32_t)q[0] << 24 | (uint32_t)q[3] << 16 | (uint32_t)q[2] << 8 | q[1];
        }
        at += (c & 0x80) ? 4 : 4 * m;
    }
    return k;
}

static void test_bitmap(void) {
    static const uint8_t hdr[4] = { 1, 1, 1, 1 };
    uint32_t px[400], back[120 * 72];
    uint8_t out[1024];
    hud_batch b;
    hud_call c;
    int n, i;
    /* A A A B: a run of 3, one literal, zeros to 16; pixels A B G R */
    px[0] = px[1] = px[2] = 0xFFFF0000u;
    px[3] = 0x80112233u;
    n = hud_rle32(px, 4, 1, out, sizeof out);
    assert(n == 16);
    assert(!memcmp(out, "\x83\xff\x00\x00\xff\x01\x80\x33\x22\x11\0\0\0\0\0\0", 16));
    /* 200 equal: runs of 127 and 73 */
    for (i = 0; i < 200; i++) px[i] = 0xFF00FF00u;
    n = hud_rle32(px, 200, 1, out, sizeof out);
    assert(n == 16 && out[0] == 0xFF && out[5] == (0x80 | 73) && out[10] == 0);
    /* three different: one literal packet of 3 */
    px[0] = 1; px[1] = 2; px[2] = 3;
    n = hud_rle32(px, 3, 1, out, sizeof out);
    assert(n == 16 && out[0] == 3);
    assert(hud_rle32(px, 3, 1, out, 8) == -1);       /* does not fit */
    /* the card on 120 x 72 (82/02 31/32): one valid call under the payload limit, six stripes back from the stream */
    hud_batch_init(&b);
    assert(hud_bitmap_test_card(&b, 32, 120, 72, hdr) == 0 && b.n == 1);
    assert(b.call[0].fkt == 0xC05 && b.call[0].len <= HUD_MAX_PAYLOAD && hud_call_valid(&b.call[0]));
    assert(!memcmp(b.call[0].p, "\x00\x20\0\0\0\0\x01\x01\x01\x01", 10));
    n = rle32_decode(b.call[0].p + 10, b.call[0].len - 10, back, 120 * 72);
    assert(n == 120 * 72);
    assert(back[0] == 0xFFFF0000u && back[119] == 0xFFFF0000u && back[11 * 120] == 0xFFFF0000u);
    assert(back[12 * 120] == 0xFFFFFF00u && back[30 * 120 + 5] == 0xFF00FF00u && back[40 * 120] == 0xFF0000FFu);
    assert(back[50 * 120] == 0xFFFFFFFFu && back[71 * 120 + 119] == 0xFFFF8000u);
    printf("bitmap card 120x72: %u bytes\n", b.call[0].len);
    /* the three surfaces of car steps C5a, C5c, C5d: over the normal payload, sent from the big buffer */
    {
        static const struct { int h, w, hgt; } sf[3] = { { 25, 250, 27 }, { 20, 250, 116 }, { 45, 184, 89 } };
        static uint32_t all[250 * 116];
        char line[64];
        for (i = 0; i < 3; i++) {
            const hud_call *k = &b.call[0];
            int w = sf[i].w, last = w * sf[i].hgt - 1;
            hud_batch_init(&b);
            assert(hud_bitmap_test_card(&b, (uint16_t)sf[i].h, w, sf[i].hgt, hdr) == 0 && b.n == 1);
            assert(k->big && k->len > HUD_MAX_PAYLOAD && k->len <= HUD_MAX_BITMAP && hud_call_valid(k));
            assert(hud_call_handle(k) == sf[i].h && !memcmp(hud_call_bytes(k), k->p, 10));
            assert(rle32_decode(hud_call_bytes(k) + 10, k->len - 10, all, last + 1) == last + 1);
            assert(all[0] == 0xFFFF0000u && all[last] == 0xFFFF8000u);
            assert(all[w - 1] == (sf[i].hgt < 60 ? 0xFFFF8000u : 0xFFFF0000u));
            assert(hud_call_format(k, line, sizeof line) > 2 * k->len);
            printf("bitmap card %dx%d: %u bytes\n", w, sf[i].hgt, k->len);
        }
        /* everything shown is hidden again; frame 0x17 stays, the app keeps it open */
        hud_batch_init(&b);
        assert(hud_bitmap_show(&b, 19, 20, 16) == 0 && b.n == 3);
        assert(!memcmp(b.call[0].p, "\x00\x14\x01", 3) && !memcmp(b.call[1].p, "\x00\x13\x00\x14", 4));
        assert(!memcmp(b.call[2].p, "\x00\x10\x01", 3));
        hud_batch_init(&b);
        assert(hud_bitmap_undo(&b, 19, 20, 16) == 0 && b.n == 5);
        assert(b.call[0].fkt == 0x204 && !memcmp(b.call[0].p, "\x00\x10\x00", 3));
        assert(b.call[1].fkt == 0x204 && !memcmp(b.call[1].p, "\x00\x14\x00", 3));
        assert(b.call[2].fkt == 0x204 && !memcmp(b.call[2].p, "\x00\x13\x00", 3));
        assert(b.call[3].fkt == 0x220 && b.call[4].fkt == 0x220);
        hud_batch_init(&b);
        assert(hud_bitmap_undo(&b, 24, 25, 0x17) == 0 && b.n == 4 && b.call[0].p[1] == 25);
    }
    /* a big surface does not fit one call */
    hud_batch_init(&b);
    assert(hud_bitmap_test_card(&b, 23, 309, 200, hdr) == -1 && b.n == 0);
    /* validity: header plus data padded to 8 */
    c.fkt = HUD_ADD_BITMAP;
    c.big = NULL;
    memset(c.p, 0, sizeof c.p);
    c.p[1] = 5;
    c.len = 18;
    assert(hud_call_valid(&c));
    c.len = 19;
    assert(!hud_call_valid(&c));
    c.len = 10;
    assert(!hud_call_valid(&c));
    assert(!strcmp(hud_call_name(0xC05), "ImageAddBitmap"));
}

/* Car run 10, C5e (2026-12-23): the car takes pictures one after another at ~7.7 KB/s (1794 B in ~235 ms). Our limit was
 * 10 KB/s, so the queue grew past the 1.5 s answer timeout. A hard drive over such a link must not time out. */
static struct { uint16_t fkt; uint8_t p[2]; uint32_t due; } g_link[256];
static unsigned g_nlink;
static uint32_t g_link_now, g_link_free, g_link_rate, g_link_ms;
static int link_send(void *u, const hud_call *c) {
    (void)u;
    assert(g_nlink < 256);
    if ((int32_t)(g_link_now - g_link_free) > 0) g_link_free = g_link_now;
    g_link_free += c->len * 1000u / g_link_rate;
    g_link[g_nlink].fkt = c->fkt;
    memcpy(g_link[g_nlink].p, c->p, 2);
    g_link[g_nlink++].due = g_link_free + g_link_ms;
    return 0;
}
/* The closing calls of a batch leave all at once or not yet. */
static void test_sender_together(void) {
    static hud_sender s;
    static hud_batch b;
    uint8_t p[2] = { 0, 1 };
    int i;
    g_nlink = 0;
    g_link_rate = 1000000;
    hud_batch_init(&b);
    for (i = 1; i <= 9; i++) hud_set_visibility(&b, (uint16_t)i, 1);
    b.together = 3;
    hud_sender_init(&s, link_send, NULL);
    hud_sender_set_window(&s, 7);
    hud_sender_submit(&s, &b, 0);
    assert(s.sent == 6);                        /* one place free: not for a part of the three */
    hud_sender_answer(&s, 0x204, 0xD, p, 2, 10);
    assert(s.sent == 6);
    p[1] = 2;
    hud_sender_answer(&s, 0x204, 0xD, p, 2, 20);
    assert(s.sent == 9);
    hud_sender_init(&s, link_send, NULL);       /* a window smaller than the group must not block for ever */
    hud_sender_set_window(&s, 2);
    hud_sender_submit(&s, &b, 0);
    for (i = 1; i <= 9; i++) { p[1] = (uint8_t)i; hud_sender_answer(&s, 0x204, 0xD, p, 2, 10); }
    assert(hud_sender_idle(&s) && s.st.done == 1);
}
/* Pipelining deeper than two: three frames under way, answers matched to the oldest first; a timeout drops all. */
static void test_sender_depth(void) {
    static hud_sender s;
    static hud_batch b;
    uint8_t p[2] = { 0, 40 };
    int i;
    g_nlink = 0;
    g_link_rate = 1000000;
    hud_batch_init(&b);
    hud_fill_color(&b, 40, 4);
    hud_sender_init(&s, link_send, NULL);
    hud_sender_set_window(&s, 16);
    hud_sender_set_depth(&s, 3);
    for (i = 0; i < 4; i++) hud_sender_submit(&s, &b, (uint32_t)(i * 10));
    assert(s.st.calls == 3 && s.nflight == 3 && !hud_sender_ready(&s) && hud_sender_waiting_ms(&s, 100) == 100);
    hud_sender_answer(&s, 0x21B, 0xD, p, 2, 250);
    assert(s.st.done == 1 && s.st.last_batch_ms == 250 && s.st.calls == 4 && hud_sender_waiting_ms(&s, 260) == 250);
    for (i = 0; i < 3; i++) hud_sender_answer(&s, 0x21B, 0xD, p, 2, 300);
    assert(s.st.done == 4 && s.st.strays == 0 && hud_sender_idle(&s) && hud_sender_waiting_ms(&s, 400) == 0);
    for (i = 0; i < 3; i++) hud_sender_submit(&s, &b, 500);
    hud_sender_tick(&s, 501 + HUD_ANSWER_TIMEOUT_MS);
    assert(s.st.timeouts == 1 && s.st.failed == 3 && hud_sender_idle(&s));
}

/* A stand-in for the terminal: joins the parts of each picture, draws on the last one, keeps visibility. */
static struct { uint8_t data[6000]; int n, shown, have, x, y, w, h; uint32_t px[250 * 116]; } g_surf[64];
enum { SEAM_RPM = 2140 };
static int g_whole = 1, g_draws, g_box[64][4];
static void term_take(const hud_batch *b, unsigned from) {
    unsigned i;
    for (i = from; i < b->n; i++) {
        const uint8_t *p = hud_call_bytes(&b->call[i]);
        int k = p[1], n = b->call[i].len;
        assert(hud_call_valid(&b->call[i]) && p[0] == 0 && k < 64);
        assert(b->call[i].fkt != 0x204 || k != 23 || p[2]);   /* 23 is the factory nav container: shown, as ever, but never hidden */
        if (b->call[i].fkt == 0x204) g_surf[k].shown = p[2];
        else if (b->call[i].fkt == 0x220) g_surf[k].have = 0;
        else {
            assert(b->call[i].fkt == 0xC05 && p[6] == 0x81 && p[9] == 1 && n > 10);
            if (p[7] == 1) g_surf[k].n = 0;
            assert(g_surf[k].n + n - 10 <= (int)sizeof g_surf[k].data);
            memcpy(g_surf[k].data + g_surf[k].n, p + 10, (size_t)n - 10);
            g_surf[k].n += n - 10;
            assert(p[8] == 1 || !g_whole || !g_surf[k].shown || !g_surf[k < 26 ? 23 : 38].shown);   /* nothing visible comes in parts */
            if (p[7] < p[8]) continue;
            g_surf[k].x = (int16_t)(p[2] << 8 | p[3]) + (k > 43 ? 66 : 0);
            g_surf[k].y = (int16_t)(p[4] << 8 | p[5]) + (k > 43 ? 27 : 0);
            g_surf[k].w = g_surf[k].data[0] << 8 | g_surf[k].data[1];
            g_surf[k].h = g_surf[k].data[2] << 8 | g_surf[k].data[3];
            assert(rle32_decode(g_surf[k].data + 4, g_surf[k].n - 4, g_surf[k].px, g_surf[k].w * g_surf[k].h) == g_surf[k].w * g_surf[k].h);
            assert(k == 40 || !g_surf[k].have || !memcmp(g_box[k], &g_surf[k].x, sizeof g_box[k]));   /* always the same box */
            memcpy(g_box[k], &g_surf[k].x, sizeof g_box[k]);
            assert(k == 40 || g_surf[k].h <= (k < 26 ? 27 : k < 41 ? 31 : 89));   /* the rows below the surface's own change late */
            g_surf[k].have = 1;
            g_draws++;
        }
    }
}
static void term_picture(uint32_t *out) {   /* what the driver sees, 250 x 116 */
    static const uint8_t order[6] = { 44, 45, 39, 40, 24, 25 };   /* bottom first */
    int i, x, y, s;
    memset(out, 0, 250 * 116 * sizeof *out);
    for (i = 0; i < 6; i++) {
        int k = order[i];
        if (!g_surf[k].have || !g_surf[k].shown || !g_surf[k < 26 ? 23 : 38].shown) continue;
        for (y = 0; y < g_surf[k].h; y++)
            for (x = 0; x < g_surf[k].w; x++) {
                uint32_t v = g_surf[k].px[y * g_surf[k].w + x], a = v >> 24, *d = &out[(y + g_surf[k].y) * 250 + x + g_surf[k].x], o = 0;
                assert(x + g_surf[k].x < 250 && y + g_surf[k].y < 116);
                if (!a) continue;
                for (s = 0; s < 24; s += 8) o |= ((v >> s & 255) * a + (*d >> s & 255) * (255 - a) + 127) / 255 << s;
                *d = o | 0xFF000000u;
            }
    }
}
static int same_picture(const uint32_t *a, const uint32_t *b) {
    int i;
    for (i = 0; i < 250 * 116; i++) if ((a[i] & 0xFFFFFF) != (b[i] & 0xFFFFFF)) return 0;
    return 1;
}
/* Lit pixels of the bar's pictures where the HUD is black. The artwork does not always cover them: when the gear is redrawn, the terminal also redraws 3 rows above
   it and 2 columns left of it without the artwork, and a cream corner showed there at every gear change (drive of 2026-12-24, reproduced on the emulated 6WB).
   Not counted: the bend's resting tip, which the straight part covers itself, and the gaps between the lights (rows 0..17), far from any other surface. */
static int hidden_colour(const uint32_t *hud) {
    int x, y, n = 0;
    for (y = 18; y < 116; y++)
        for (x = 0; x < 250; x++) {
            uint32_t v = 0;
            int k;
            for (k = 45; k > 0; k = k == 45 ? 39 : 0) {   /* 39 lies on 45 */
                int i = x - g_surf[k].x, j = y - g_surf[k].y;
                if (i < 0 || j < 0 || i >= g_surf[k].w || j >= g_surf[k].h) continue;
                if (g_surf[k].px[j * g_surf[k].w + i] >> 24) v = g_surf[k].px[j * g_surf[k].w + i];
            }
            n += (v & 0xFFFFFF) && !(hud[y * 250 + x] & 0xFFFFFF);
        }
    return n;
}
static int is_red(uint32_t v) { return (v >> 16 & 255) > 90 && (v >> 8 & 255) * 3 < (v >> 16 & 255); }

/* The M band in the G80 look: what is drawn. */
static void test_band_look(void) {
    static uint32_t p[250 * 116], q[250 * 116];
    hud_band_zones z;
    hud_band_values v = { 3700, 3 };
    int r, i, x, y;
#define AT(x, y) (p[(y) * 250 + (x)] & 0xFFFFFFu)
    hud_band_zones_default(&z);
    hud_band_compose(&z, &v, p);
    assert(AT(80, 27) == 0xF0ECC4 && AT(140, 27) == 0 && AT(140, 21) == 0xF4F4F4);     /* cream fill; nothing where it is empty; the rail */
    assert(AT(80, 55) == 0xF4F4F4 && AT(92, 27) == 0);                                  /* the gear is white; a cut at 3000 */
    assert(AT(140, 24) == 0 && AT(85, 24) == 0 && AT(200, 27) == 0);
    for (r = 0, i = -1; r <= 7300; r += 10) {                                           /* the lights: in order, one at a time, never back */
        int l = hud_band_lights(&z, r);
        assert(l >= (i < 0 ? 0 : i) && l <= (i < 0 ? 0 : i) + 1);
        i = l;
    }
    assert(i == 10 && !hud_band_lights(&z, 5690) && hud_band_lights(&z, 5700) == 1 && hud_band_lights(&z, 6399) == 6 && hud_band_lights(&z, 6400) == 7 &&
           hud_band_lights(&z, 6899) == 9 && hud_band_lights(&z, 6900) == 10);
    for (r = 0; r <= 7200; r += 50) {
        int reds = 0, creams = 0;
        v.rpm = r;
        hud_band_compose(&z, &v, p);
        for (y = HUD_BAND_FREE_Y; y < 116; y++) for (x = HUD_BAND_FREE_X; x < 250; x++) assert(AT(x, y) == 0);   /* the camera's place */
        for (x = 66; x < 236; x++) { reds += is_red(AT(x, 27)); creams += AT(x, 27) == 0xF0ECC4; }
        if (r > 2500) for (y = 28; y < 30; y++) for (x = 58; x < 62; x++) assert(AT(x, y) == 0xF0ECC4);   /* no seam before the cut at 2000 */
        if (r > 2100) {   /* the tip is whole, wherever it is: no cut hides it */
            int end = 0, tall;
            for (i = 0, y = 25; y < 31; y++) for (x = 60; x < 238; x++) if (y > 25 || x < 190) { i += is_red(AT(x, y)); if (is_red(AT(x, y))) end = x; }
            tall = end < 190 ? 12 : end == 190 ? 10 : 8;                                /* under the zone line the bar is 4 px high */
            assert(i >= 9 - (tall < 12) && (r < 2400 || i == tall));
        }
        for (x = 190; x < 236; x++) {                                                   /* the zone line lies on top of the bar at any revs: 3 px, glass round it */
            uint32_t want = x > 190 && x < 206 ? 0xF0D03C : x > 209 && x < 234 ? 0xF0302C : 0;
            if (x >= 206 && x <= 209) continue;                                         /* the notch at 7000 */
            for (y = 23; y < 26; y++) assert(AT(x, y) == want || x > 233);
            assert(AT(x, 26) == 0 && (AT(x, 22) == 0 || x > 233));
        }
        assert(reds <= 2 && (r < 2600 || creams > (r - 2000) * 174 / 6000 - 22));       /* never a red band, at any revs: only its tip */
        assert(AT(80, 55) == 0xF4F4F4);                                                 /* nor a red gear */
        if (!hud_band_lights(&z, r)) for (y = 0; y < 18; y++) for (x = 0; x < 250; x++) assert(AT(x, y) == 0);
        assert(AT(140, 18) == 0 && AT(140, 19) == 0);                                   /* glass between the lights and the rail */
    }
    for (r = 1; r <= 8; r++) {   /* down the middle of a digit only full white or nothing; 1, 4 and 7 have no middle stroke there */
        v.gear = r;
        if (r == 1 || r == 4 || r == 7) continue;
        hud_band_compose(&z, &v, p);
        for (i = 53; i < 86; i++) assert(AT(80, i) == 0 || AT(80, i) == 0xF4F4F4);
    }
    v.gear = 0; v.rpm = 0;
    hud_band_compose(&z, &v, p);
    v.gear = 3;
    hud_band_compose(&z, &v, q);
    for (y = 53; y < 86; y++) for (x = 62; x < 98; x++) assert(AT(x, y) == 0);
    assert(!same_picture(p, q));
#undef AT
}

static unsigned band_over_link(int level, uint32_t rate, uint32_t ms) {
    static hud_band d;
    static hud_batch b;
    static hud_sender s;
    unsigned long bytes = 0;
    unsigned k;
    hud_band_zones z;
    uint32_t t;
    hud_band_zones_default(&z);
    hud_band_init(&d);
    g_nlink = 0;
    g_link_free = 0;
    g_link_rate = rate;
    g_link_ms = ms;
    hud_sender_init(&s, link_send, NULL);
    hud_sender_set_window(&s, 16);
    hud_sender_set_depth(&s, hud_band_depth(level));
    for (t = 1000; t < 61000; t += 10) {   /* 3000..7000 rpm in 0.8 s, then the next gear */
        hud_band_values v = { 3000 + (int)(t % 800) * 5, 1 + (int)(t / 800 % 8) };
        g_link_now = t;
        while (g_nlink && (int32_t)(t - g_link[0].due) >= 0) {
            uint16_t fkt = g_link[0].fkt;
            uint8_t p[2] = { g_link[0].p[0], g_link[0].p[1] };
            memmove(&g_link[0], &g_link[1], --g_nlink * sizeof g_link[0]);
            hud_sender_answer(&s, fkt, 0xD, p, 2, t);
        }
        hud_sender_tick(&s, t);
        hud_batch_init(&b);
        if (hud_sender_ready(&s)) d.hold = hud_sender_waiting_ms(&s, t) > HUD_BAND_HOLD_MS;
        if (hud_sender_ready(&s) && hud_band_frame(&b, &d, &z, &v, t) > 0) {
            for (k = 0; k < b.n; k++) bytes += b.call[k].len;
            hud_sender_submit(&s, &b, t);
        }
    }
    assert(s.st.timeouts == 0 && s.st.strays == 0 && s.st.errors == 0);
    assert(bytes < 61 * HUD_BAND_BYTES_PER_S);   /* every level inside the budget the car ran cleanly */
    return s.st.done;
}
/* A picture's bytes are the band's delay (40 ms + bytes / 7.7 KB/s on the car): the soft edges stay in the artwork, the fill is flat runs. Before: 904 and 808 B. */
static void test_band_small(void) {
    static hud_band d;
    static hud_batch b;
    hud_band_zones z;
    hud_band_values v = { 600, 3 };
    uint32_t now = 1000;
    unsigned i, sum = 0, n = 0;
    hud_band_zones_default(&z);
    hud_band_init(&d);
    while (!d.have) { hud_batch_init(&b); assert(hud_band_frame(&b, &d, &z, &v, now += 500) >= 0); }
    for (v.rpm = 600; v.rpm < 7000; v.rpm += 20) {
        hud_batch_init(&b);
        assert(hud_band_frame(&b, &d, &z, &v, now += 500) >= 0);
        for (i = 0; i < b.n; i++) {
            int bend = hud_call_handle(&b.call[i]) == 45;
            if (b.call[i].fkt != 0xC05) continue;
            assert(b.call[i].len <= (bend ? 610 : 700));
            if (bend) { sum += b.call[i].len; n++; }
        }
    }
    printf("bend: %u pictures, %u B on average\n", n, sum / n);
    assert(n >= 30 && sum / n < 480);
}
static void test_band_slow_link(void) {
    static const uint32_t link[3][2] = { { 7700, 250 }, { 7700, 400 }, { 4500, 400 } };   /* as measured; slow answers; the car busy with other things */
    unsigned n[3][3];
    int i, l;
    for (i = 0; i < 3; i++)
        for (l = 0; l < 3; l++) {
            n[i][l] = band_over_link(l + 1, link[i][0], link[i][1]);
            printf("band over %u B/s, %u ms: level %d %.1f pictures/s\n", link[i][0], link[i][1], l + 1, n[i][l] / 60.0);
        }
    assert(n[0][0] > 200 && n[0][1] > n[0][0] && n[0][2] > n[0][1]);
}
static hud_band_side side_cam(int limit, int dist, int orange) {
    hud_band_side s;
    memset(&s, 0, sizeof s);
    s.limit = limit; s.dist_m = dist; s.show_m = 500; s.orange = orange;
    return s;
}
static hud_band_side side_value(const char *digits, const char *name, const char *unit) {
    hud_band_side s;
    memset(&s, 0, sizeof s);
    s.show_m = 500;
    strcpy(s.value.digits, digits); strcpy(s.value.name, name); strcpy(s.value.unit, unit);
    return s;
}
/* The camera warning: comes up whole, shrinks its bar, goes; alone and with the band, which it never disturbs. */
static void test_band_area(void) {
    static uint32_t want[250 * 116], got[250 * 116], none[250 * 116];
    static hud_band d;
    static hud_batch b;
    hud_band_zones z;
    hud_band_values v = { 3000, 3 };
    hud_band_side s, nothing = side_cam(0, 0, 0);
    uint32_t now = 5000;
    unsigned i;
    int r, n, with, seen, reds = 0;
    hud_band_zones_default(&z);
    for (with = 0; with < 2; with++) {
        memset(g_surf, 0, sizeof g_surf);
        g_surf[25].shown = g_surf[24].shown = g_surf[23].shown = 1;         /* left behind by a worker that died */
        hud_band_init(&d);
        hud_batch_init(&b);
        assert(hud_band_area(&b, &d, &z, &nothing, now += 500) == 2);       /* so it hides them first, and only once */
        term_take(&b, 0);
        assert(!g_surf[25].shown && !g_surf[24].shown);
        hud_batch_init(&b);
        assert(hud_band_area(&b, &d, &z, &nothing, now += 500) == 0);
        while (with && !d.have) { hud_batch_init(&b); assert(hud_band_frame(&b, &d, &z, &v, now += 500) >= 0); term_take(&b, 0); }
        memset(none, 0, sizeof none);
        if (with) hud_band_compose(&z, &v, none);
        for (r = 500, seen = 0; r >= -50; r -= 10) {                        /* 50, then another camera with 130 at once, orange */
            s = side_cam(r > 200 ? 50 : 130, r, r <= 200);
            memcpy(want, none, sizeof want);
            hud_band_compose_area(&z, &s, want);
            for (n = 0; n < 12; n++) {
                hud_batch_init(&b);
                assert(hud_band_area(&b, &d, &z, &s, now += 200) >= 0);
                term_take(&b, 0);
                term_picture(got);                                          /* after every batch: all of it or nothing */
                if (d.area != 2) assert(same_picture(got, none));
                else assert(same_picture(got, want)), seen++;
                for (i = 0; i < b.n; i++) assert(b.call[i].len <= HUD_BAND_PIECE);
                if (d.area == 2) { hud_batch_init(&b); assert(hud_band_area(&b, &d, &z, &s, now += 200) == 0); break; }
            }
            assert(n < 12);
        }
        assert(seen == 56);
        if (with) {   /* the band clears, the warning stays; the band comes back */
            hud_batch_init(&b); assert(!hud_band_clear(&b, &d)); term_take(&b, 0);
            term_picture(got);
            memset(want, 0, sizeof want);
            s = side_cam(130, -50, 1);
            hud_band_compose_area(&z, &s, want);
            assert(same_picture(got, want));
        }
        hud_band_forget(&d);                                                /* an error: hidden, then whole again */
        s = side_cam(90, 300, 0);
        for (n = 0; d.area != 2; n++) {
            hud_batch_init(&b); assert(hud_band_area(&b, &d, &z, &s, now += 200) >= 0 && n < 12); term_take(&b, 0);
            if (d.area != 2) assert(!g_surf[25].shown && !g_surf[24].shown);
        }
        hud_batch_init(&b);
        assert(hud_band_area(&b, &d, &z, &nothing, now += 10) == 2 && b.together == 2);   /* it goes at once */
        term_take(&b, 0);
        hud_batch_init(&b); assert(!hud_band_area_clear(&b, &d)); term_take(&b, 0);
        assert(!g_surf[24].have && !g_surf[25].have && !g_surf[24].shown && !g_surf[25].shown);
    }
    /* the owner's red camera, its place, and nothing of it over the gear or the scale */
    memset(want, 0, sizeof want);
    s = side_cam(50, 500, 0);
    hud_band_compose_area(&z, &s, want);
    for (i = 0; i < 250 * 116; i++) {
        if (want[i] & 0xFFFFFF) assert((int)(i % 250) >= HUD_BAND_FREE_X && (int)(i / 250) >= HUD_BAND_FREE_Y);
        reds += is_red(want[i]);
    }
    for (r = 0; r < 4; r++) {   /* the limits in the list: every digit on whole pixels, white or nothing on its middle rows, none touching the ring */
        static const int limits[4] = { 50, 70, 90, 110 };
        int x, y, from = 250, to = 0;
        memset(got, 0, sizeof got);
        s = side_cam(limits[r], 500, 0);
        hud_band_compose_area(&z, &s, got);
        for (y = 63; y < 65; y++) for (x = 163; x < 179; x++) assert(!(got[y * 250 + x] & 0xFFFFFF) || (got[y * 250 + x] & 0xFFFFFF) == 0xF4F4F4);
        for (y = 61; y < 71; y++) for (x = 161; x < 181; x++) if ((got[y * 250 + x] & 0xFF) > 200) { from = x < from ? x : from; to = x > to ? x : to; }
        assert(from >= 164 && to <= 177 && abs(from + to + 1 - 2 * 171) <= 1);   /* in the middle of the ring */
    }
    assert(reds > 350 && is_red(want[56 * 250 + 118]) && is_red(want[54 * 250 + 170]) && (want[83 * 250 + 183] & 0xFFFFFF) == 0xF4F4F4);
}
/* The value and the camera share the area. After every single call the HUD shows one whole picture of the allowed ones. */
static uint32_t g_ok[8][250 * 116];
static int g_nok;
static void allow(const hud_band_zones *z, const hud_band_side *s, const uint32_t *under) {
    assert(g_nok < 8);
    memcpy(g_ok[g_nok], under, sizeof g_ok[0]);
    if (s) hud_band_compose_area(z, s, g_ok[g_nok]);
    g_nok++;
}
static void allow_cam(const hud_band_zones *z, hud_band_side s, const uint32_t *under) {
    int i;
    allow(z, &s, under);
    allow(z, &s, under);   /* and without its bar, which comes one call later */
    for (i = 82 * 250; i < 86 * 250; i++) if (i % 250 >= 116) g_ok[g_nok - 1][i] = under[i];
}
static int area_go(hud_band *d, const hud_band_zones *z, const hud_band_side *s, uint32_t now) {
    static uint32_t got[250 * 116];
    static hud_batch b, one;
    unsigned i;
    int k, n;
    hud_batch_init(&b);
    n = hud_band_area(&b, d, z, s, now);
    assert(n >= 0);
    for (i = 0; i < b.n; i++) {
        assert(b.call[i].len <= HUD_MAX_BITMAP);
        hud_batch_init(&one); one.call[0] = b.call[i]; one.n = 1;
        term_take(&one, 0);
        term_picture(got);
        for (k = 0; k < g_nok && !same_picture(got, g_ok[k]); k++) { }
        assert(k < g_nok);
    }
    return n;
}
static int area_shows(const hud_band_zones *z, const hud_band_side *s, const uint32_t *under) {
    static uint32_t got[250 * 116], want[250 * 116];
    memcpy(want, under, sizeof want);
    hud_band_compose_area(z, s, want);
    term_picture(got);
    return same_picture(got, want);
}
static void test_band_value(void) {
    static const char *const text[][3] = { { "-0.6", "BOOST", "BAR" }, { "22", "BOOST", "PSI" }, { "14.7", "AFR", "" }, { "266", "COOLANT", "*F" }, { "104", "TRANS", "*C" }, { "-13", "INTAKE", "*F" }, { "90", "OIL", "*C" } };
    static uint32_t none[250 * 116], px[250 * 116];
    static hud_band d;
    static hud_batch b;
    hud_band_zones z;
    hud_band_values v = { 3000, 3 };
    hud_band_side a = side_value("1.4", "BOOST", "BAR"), a2 = side_value("-0.6", "BOOST", "BAR"), o = side_value("104", "OIL", "*C"), c = side_cam(50, 500, 0), c2 = side_cam(90, 300, 0), nothing = side_cam(0, 0, 0);
    uint32_t now = 5000;
    int with, k, n, i;
    unsigned m;
    hud_band_zones_default(&z);
    c.value = c2.value = a.value;
    for (k = 0; k < (int)(sizeof text / sizeof *text); k++) {   /* inside its place, and the digits clear of the name */
        hud_band_side s = side_value(text[k][0], text[k][1], text[k][2]);
        int lit = 0;
        memset(px, 0, sizeof px);
        hud_band_compose_area(&z, &s, px);
        for (i = 0; i < 250 * 116; i++) if (px[i] & 0xFFFFFF) {
            assert(i % 250 >= 116 && i % 250 < 234 && i / 250 >= 60 && i / 250 < 78 && (i % 250 < 164 || i % 250 >= 170));
            lit += i % 250 < 164;
        }
        assert(lit > 150);
    }
    for (with = 0; with < 2; with++) for (k = 1; k <= 24; k++) {   /* every change, broken off after k batches by the next one */
        memset(g_surf, 0, sizeof g_surf);
        hud_band_init(&d);
        while (with && !d.have) { hud_batch_init(&b); assert(hud_band_frame(&b, &d, &z, &v, now += 500) >= 0); term_take(&b, 0); }
        memset(none, 0, sizeof none);
        if (with) hud_band_compose(&z, &v, none);
        g_nok = 0;
        allow(&z, NULL, none); allow(&z, &a, none);
        for (n = 0; n < 6; n++) area_go(&d, &z, &a, now += 300);
        assert(area_shows(&z, &a, none) && !hud_band_area_moves(&d, &a) && area_go(&d, &z, &a, now += 300) == 0);
        allow(&z, &a2, none);
        assert(!hud_band_area_moves(&d, &a2));
        hud_batch_init(&b);                                     /* the digits alone: one small call */
        d.hold = 1; assert(hud_band_area(&b, &d, &z, &a2, now += 300) == 0); d.hold = 0;
        assert(hud_band_area(&b, &d, &z, &a2, now += 300) == 1 && b.call[0].len <= 850);
        term_take(&b, 0);
        assert(area_shows(&z, &a2, none));
        area_go(&d, &z, &a, now += 300);
        allow_cam(&z, c, none);
        for (n = 0; n < k; n++) area_go(&d, &z, &c, now += 200);                 /* a camera, gone after k batches */
        if (k > 12) assert(area_shows(&z, &c, none));
        for (n = 0; n < 6; n++) area_go(&d, &z, &a, now += 200);
        assert(area_shows(&z, &a, none));
        for (n = 0; n < 12; n++) area_go(&d, &z, &c, now += 200);
        for (n = 0; n < k; n++) area_go(&d, &z, &a, now += 200);                 /* back after k batches */
        allow_cam(&z, c2, none);
        for (n = 0; n < 20; n++) area_go(&d, &z, &c2, now += 200);               /* another one */
        assert(area_shows(&z, &c2, none));
        g_nok = 0; allow(&z, NULL, none); allow(&z, &a, none); allow(&z, &o, none); allow_cam(&z, c2, none);
        for (n = 0; n < k % 9; n++) area_go(&d, &z, &a, now += 200);
        for (n = 0; n < 8; n++) area_go(&d, &z, &o, now += 200);                 /* another value in the menu */
        assert(area_shows(&z, &o, none));
        for (n = 0; n < k; n++) area_go(&d, &z, &c2, now += 200);
        hud_band_forget(&d);                                                     /* an error at any moment */
        if (with) while (!d.have) { hud_batch_init(&b); assert(hud_band_frame(&b, &d, &z, &v, now += 500) >= 0); term_take(&b, 0); }
        for (n = 0; n < 9; n++) area_go(&d, &z, &o, now += 200);
        assert(area_shows(&z, &o, none));
        for (n = 0; n < 3; n++) area_go(&d, &z, &nothing, now += 200);           /* the engine stops */
        assert(area_shows(&z, &nothing, none) && !g_surf[24].shown && !g_surf[25].shown);
    }
    for (n = 0; n < 6; n++) area_go(&d, &z, &o, now += 200);   /* it belongs to the bar: both go in one batch, and it is never there without the bar */
    hud_batch_init(&b); assert(!hud_band_clear(&b, &d)); term_take(&b, 0);
    assert(d.area == 0 && !g_surf[24].shown && !g_surf[25].shown && b.call[0].fkt == 0xC05 && b.call[0].len <= 200);   /* the first call, small, takes digits and name away together */
    /* a slow load: the number stands still, but not for long */
    memset(none, 0, sizeof none);
    memset(g_surf, 0, sizeof g_surf); hud_band_init(&d);
    g_nok = 0; allow(&z, NULL, none); allow(&z, &a, none); allow_cam(&z, c, none);
    for (n = 0; n < 6; n++) area_go(&d, &z, &a, now += 300);
    area_go(&d, &z, &c, now += 300); area_go(&d, &z, &c, now += 300);
    assert(area_shows(&z, &a, none));
    area_go(&d, &z, &c, now += 1600);
    assert(area_shows(&z, &nothing, none));
    for (n = 0; n < 12; n++) area_go(&d, &z, &c, now += 300);
    assert(area_shows(&z, &c, none));
    /* what goes first */
    d.step = 4; d.gear = 3; d.lit = 0;
    v.rpm = 3000; v.gear = 3; assert(!hud_band_event(&d, &z, &v));
    v.gear = 4; assert(hud_band_event(&d, &z, &v));
    v.gear = 3; v.rpm = z.shift; assert(hud_band_event(&d, &z, &v));
    /* the prices */
    for (n = 0, k = -16; k <= 266; k++) {
        hud_band_side s = side_value("", "COOLANT", "*F");
        snprintf(s.value.digits, sizeof s.value.digits, "%d", k);
        hud_band_init(&d); d.area = 0;
        hud_batch_init(&b); assert(hud_band_area(&b, &d, &z, &s, now += 1000) > 0);
        for (m = 0; m < b.n; m++) if ((int)b.call[m].len > n) n = b.call[m].len;
    }
    printf("value: digits with the longest name at most %d bytes\n", n);
    assert(n <= HUD_MAX_BITMAP);
}
/* What is sent, played into the stand-in terminal: the HUD always shows one whole picture. */
static void test_band(void) {
    static uint32_t want[250 * 116], got[250 * 116];
    static hud_band d;
    static hud_batch b;
    hud_band_zones z;
    hud_band_values v = { 3000, 3 };
    uint32_t now = 5000;
    unsigned i, big = 0, bytes;
    int r, n, on, off, x, k, was = 3000;
    hud_band_zones_default(&z);
    memset(g_surf, 0, sizeof g_surf);
    g_surf[23].shown = 1;                                                   /* the app keeps frame 23 open */
    hud_band_init(&d);
    /* the start: nothing is seen until all of it is there; a change meanwhile waits */
    for (r = 0; !d.have; r++) {
        hud_batch_init(&b);
        assert(hud_band_frame(&b, &d, &z, &v, now += 200) >= 0 && r < 20);
        term_take(&b, 0);
        term_picture(got);
        v.gear = 5; v.rpm = 6500;
        if (!d.have) for (i = 0; i < 250 * 116; i++) assert(got[i] == 0);
    }
    v.gear = 3; v.rpm = 3000;
    hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
    hud_batch_init(&b);
    v.rpm = 3005;                                                           /* the same pixels: nothing to send */
    assert(hud_band_frame(&b, &d, &z, &v, now += 1000) == 0 && b.n == 0);
    /* through all revs, up and down, with gear changes: after every batch the HUD shows exactly the picture of these values */
    for (r = 0; r < 3000; r++) {
        int up = r % 60 < 40;
        hud_batch_init(&b);
        v.rpm = up ? 1500 + r % 60 * 135 + r % 7 * 9 : 6765 - (r % 60 - 39) * 250;
        if (r % 13 == 0) v.gear = 1 + r % 8;
        n = hud_band_frame(&b, &d, &z, &v, now += 1000);
        assert(n >= 0);
        for (i = 0, bytes = 0; i < b.n; i++) bytes += b.call[i].len;
        if (bytes > big) big = bytes;
        for (i = 0, k = 0; i < b.n; i++) k |= (hud_call_handle(&b.call[i]) == 39) | (hud_call_handle(&b.call[i]) == 45) << 1;
        assert(k < 3 || (was < SEAM_RPM) != (v.rpm < SEAM_RPM));   /* the bar is one picture unless it jumps over the 2 */
        was = v.rpm;
        for (i = b.n, bytes = 0; i-- > 0;) bytes |= hud_call_handle(&b.call[i]) == 39;
        hud_band_compose(&z, &v, want);
        for (i = 0; i < b.n; i++) {   /* also if the terminal redraws between any two calls: never a light without its revs */
            hud_batch one;
            hud_batch_init(&one);
            one.call[one.n++] = b.call[i];
            term_take(&one, 0);
            term_picture(got);
            {   /* one bar, no hole: one tip, and cream all the way before it */
                int tip = 0, y;
                for (y = 24; y < 70; y++) for (x = 0; x < 237; x++) tip += (y > 25 || (y == 25 && x < 190)) && is_red(got[y * 250 + x]) && x + y > 72;   /* rows 23..25 from 190 on: the zone line */
                assert(tip >= 8 && tip <= 18);
            }
            if (!bytes) continue;
            for (x = 235; x > 66 && (got[27 * 250 + x] & 0xFFFFFF) != 0xF0ECC4; x--) { }
            for (n = 0, k = 0; k < 9; k++) n += (got[12 * 250 + 73 + k * 19] & 0xFFFFFF) != 0;
            assert(!n || x >= 66 + (5700 + (n - 1) * 116 - (n == 9 ? 100 : 0) - 2000) * 174 / 6000 - 8);
            {   /* and never a bar without its lights (car run 12: 70-100 ms apart at a gear change) */
                uint32_t row[2][250];
                memcpy(row[0], &got[12 * 250], sizeof row[0]);
                memcpy(row[1], &got[28 * 250], sizeof row[1]);
                if (!memcmp(row[1], &want[28 * 250], sizeof row[1])) assert(!memcmp(row[0], &want[12 * 250], sizeof row[0]));
            }
        }
        term_picture(got);
        hud_band_compose(&z, &v, want);
        assert(same_picture(got, want));
        assert(!hidden_colour(want));
    }
    printf("largest batch in a drive: %u B\n", big);
    /* the bar with all its lights is one small picture */
    for (r = 5750; r < 7000; r += 60) {
        v.rpm = r; hud_batch_init(&b);
        hud_band_frame(&b, &d, &z, &v, now += 1000);
        for (i = 0, bytes = 0; i < b.n; i++) if (hud_call_handle(&b.call[i]) == 39) bytes += b.call[i].len;
        assert(bytes > 0 && bytes < 860);
        if (r < 6900) term_take(&b, 0);
        else break;
    }
    term_take(&b, 0);
    term_picture(got);
    hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
    for (r = 1, on = off = 0; r <= 100; r++) {
        hud_batch_init(&b);
        hud_band_frame(&b, &d, &z, &v, now + (uint32_t)r * 20);
        for (i = 0; i < b.n; i++) assert(b.call[i].fkt == 0xC05 && hud_call_handle(&b.call[i]) == 39);   /* the flash is the same one picture */
        term_take(&b, 0);
        term_picture(got);
        if (got[12 * 250 + 73]) on++; else off++;
    }
    now += 2000;
    assert(on >= 45 && on <= 55 && on + off == 100);
    v.rpm = 6650; hud_batch_init(&b); hud_band_frame(&b, &d, &z, &v, now += 1000); term_take(&b, 0);   /* back under the limit: the normal row */
    term_picture(got); hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
    for (r = 0; r < 20; r++) { hud_batch_init(&b); assert(hud_band_frame(&b, &d, &z, &v, now += 100) == 0); }
    /* the link is busy: the revs wait, a new gear does not */
    v.rpm = 5000; hud_batch_init(&b); hud_band_frame(&b, &d, &z, &v, now += 1000); term_take(&b, 0);
    d.hold = 1; v.rpm = 4500; hud_batch_init(&b);
    assert(hud_band_frame(&b, &d, &z, &v, now += 1000) == 0);
    v.gear = v.gear % 8 + 1;
    assert(hud_band_frame(&b, &d, &z, &v, now += 1000) > 0 && hud_call_handle(&b.call[0]) == 44);
    term_take(&b, 0);
    v.rpm = 6100; hud_batch_init(&b);                                       /* nor do the lights, and they take the bar with them */
    assert(hud_band_frame(&b, &d, &z, &v, now += 1000) > 0);
    term_take(&b, 0);
    term_picture(got); hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
    v.rpm = 4500; hud_batch_init(&b); hud_band_frame(&b, &d, &z, &v, now += 1000); term_take(&b, 0);
    d.hold = 0;
    /* the pipe is shared: at most 10 pictures a second, a gear change does not wait for that */
    hud_batch_init(&b); v.rpm = 5100; assert(hud_band_frame(&b, &d, &z, &v, now += 2000) == 1);
    v.rpm = 5400; assert(hud_band_frame(&b, &d, &z, &v, now + 99) == 0 && hud_band_frame(&b, &d, &z, &v, now + 100) == 1);
    v.gear = v.gear % 8 + 1; assert(hud_band_frame(&b, &d, &z, &v, now + 101) > 0);
    term_take(&b, 0);
    /* after an error everything goes out again, unseen; then it is back as one */
    hud_band_forget(&d);
    v.rpm = 4000;
    for (r = 0; !d.have; r++) {
        hud_batch_init(&b);
        assert(hud_band_frame(&b, &d, &z, &v, now += 1000) > 0 && r < 20);
        term_take(&b, 0);
        term_picture(got);
        if (!d.have) for (i = 0; i < 250 * 116; i++) assert(got[i] == 0);
    }
    term_picture(got); hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
    hud_batch_init(&b);
    assert(hud_band_clear(&b, &d) == 0 && b.n == 9 && !memcmp(b.call[0].p, "\x00\x26\x00", 3));
    term_take(&b, 0);
    for (r = 0; r < 64; r++) assert(!g_surf[r].have && (r == 23 || !g_surf[r].shown));
    {   /* the worst case, a new gear every 100 ms through all revs for 30 s, stays near the budget */
        unsigned long all = 0;
        now += 5000;
        for (r = 0; r < 300; r++) {
            v.gear = 1 + r % 8;
            v.rpm = 1000 + r * 777 % 6200;
            hud_batch_init(&b);
            assert(hud_band_frame(&b, &d, &z, &v, now + (uint32_t)r * 100) >= 0);
            for (i = 0; i < b.n; i++) all += b.call[i].len;
        }
        assert(all > 150000 && all < (30 + 2) * HUD_BAND_BYTES_PER_S);
        now += 40000;
    }
    /* --part-bytes: the same picture in small calls, for a car whose control channel refuses long ones */
    memset(g_surf, 0, sizeof g_surf);
    hud_band_init(&d);
    d.part = 438;
    g_whole = 0;
    v.rpm = 1700; v.gear = 3;
    while (!d.have) {
        hud_batch_init(&b);
        assert(hud_band_frame(&b, &d, &z, &v, now += 1000) > 0);
        for (i = 0; i < b.n; i++) assert(b.call[i].len <= 438);
        term_take(&b, 0);
    }
    term_picture(got); hud_band_compose(&z, &v, want);
    assert(same_picture(got, want));
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);   /* what was printed is there also when an assert stops us */
    test_band_look();
    test_band();
    test_band_area();
    test_band_value();
    test_band_small();
    test_band_slow_link();
    test_sender_depth();
    test_sender_together();
    test_proto();
    test_bitmap();
    test_fields();
    test_anim();
    test_frames();
    test_scene();
    test_sender();
    test_value();
    test_app();
    test_gear();
    test_cds();
    test_split();
    test_cameras();
    puts("hud tests passed");
    return 0;
}
