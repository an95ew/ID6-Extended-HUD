/* Every shape is a stroke along a line of points. A pixel's coverage is its distance to that line, so edges are smooth
 * without oversampling. All coordinates are the design's 250 x 116; straight edges lie on whole pixels: crisp, and short runs
 * in the RLE stream (the top picture must fit one call, since it goes out with nearly every frame). */
#include "hud_band.h"

#include <math.h>
#include <string.h>

#define WHITE 0xF4F4F4u
#define RED   0xF0302Fu
#define YELLOW 0xE6C21Eu
#define TRACK 0x383838u   /* the empty part of the track */
#define BEND  16
#define SNAP  0.2f
#define MAXPT 48
#define X8    237  /* the end of the scale */
#define UNDER 7.0f /* the track's middle under the rail's */
#define SEAM  32   /* the design row where the band passes from the top picture to the low one */

typedef struct { float x, y; } pt;
typedef struct { uint32_t *px; int w, h, y0; } canvas;   /* y0: the design row of the picture's first row */

static const uint16_t k_surface[4] = { 39, 40, 44, 45 };   /* half * 2 + layer */

static float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void blend(uint32_t *d, uint32_t rgb, float a)
{
    uint32_t out = 0;
    int s;
    if (a < SNAP) return;     /* a hardly touched or nearly full pixel joins its neighbours' run */
    if (a > 1 - SNAP) a = 1;
    for (s = 0; s < 24; s += 8) {
        float was = (float)(*d >> s & 255), now = (float)(rgb >> s & 255);
        out |= (uint32_t)(was + (now - was) * a + .5f) << s;
    }
    *d = out;
}

/* How far x, y lies from the line, and at which length along it. The first and last piece run on past their ends (not on a
   closed line), so a cut there is square. */
static float nearest(const pt *p, int n, int closed, float x, float y, float *at)
{
    float best = 1e9f, s = 0;
    int i;
    *at = 0;
    for (i = 0; i + 1 < n; i++) {
        float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, l = sqrtf(dx * dx + dy * dy), t, u, ex, ey, d;
        if (l <= 0) continue;
        t = ((x - p[i].x) * dx + (y - p[i].y) * dy) / l;
        u = t < 0 && (i || closed) ? 0 : t > l && (i + 2 < n || closed) ? l : t;
        ex = x - p[i].x - dx / l * u;
        ey = y - p[i].y - dy / l * u;
        d = ex * ex + ey * ey;
        if (d < best) { best = d; *at = s + u; }
        s += l;
    }
    return sqrtf(best);
}

/* Strokes p[0..n), width w, only between the lengths from and to along it; both cuts are square.
   from < 0: a closed line, no cuts. */
static void stroke(canvas *c, const pt *p, int n, float w, float from, float to, uint32_t rgb)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, r = w / 2 + 1;
    int i, x, y, xa, xb, ya, yb, closed = from < 0;
    if (to <= from) return;
    for (i = 0; i < n; i++) {
        x0 = fminf(x0, p[i].x); x1 = fmaxf(x1, p[i].x);
        y0 = fminf(y0, p[i].y); y1 = fmaxf(y1, p[i].y);
    }
    xa = (int)fmaxf(0, floorf(x0 - r)); xb = (int)fminf((float)c->w, ceilf(x1 + r));
    ya = (int)fmaxf((float)c->y0, floorf(y0 - r)); yb = (int)fminf((float)(c->y0 + c->h), ceilf(y1 + r));
    for (y = ya; y < yb; y++)
        for (x = xa; x < xb; x++) {
            float at, best = nearest(p, n, closed, (float)x + .5f, (float)y + .5f, &at);
            blend(&c->px[(y - c->y0) * c->w + x], rgb, unit(w / 2 - best + .5f) * unit(at - from + .5f) * unit(to - at + .5f));
        }
}

static float path_len(const pt *p, int n)
{
    float l = 0;
    int i;
    for (i = 0; i + 1 < n; i++) l += hypotf(p[i + 1].x - p[i].x, p[i + 1].y - p[i].y);
    return l;
}

/* The owner's reference (2026-12-22, M cluster and HUD): a thin rail with notches on top, the fill in its own track under it.
   Both run up a flat foot, round a bend and level to 8. This gives the line that lies d px under the rail, and its length. */
static int band_path(pt *p, float d, float *len)
{
    pt q[MAXPT];
    int i, n = 0;
    q[n].x = 12; q[n++].y = 60;
    for (i = 0; i <= BEND; i++) {
        float t = (float)i / BEND, u = 1 - t;
        q[n].x = u * u * 43 + 2 * u * t * 56 + t * t * 72;
        q[n++].y = u * u * 32 + 2 * u * t * 21 + t * t * 21;
    }
    q[n].x = X8; q[n++].y = 21;
    for (i = 0; i < n; i++) {
        const pt *a = &q[i ? i - 1 : 0], *b = &q[i + 1 < n ? i + 1 : i];
        float l = hypotf(b->x - a->x, b->y - a->y);
        p[i].x = q[i].x - (b->y - a->y) / l * d;
        p[i].y = q[i].y + (b->x - a->x) / l * d;
    }
    *len = path_len(p, n);
    return n;
}

/* 0..2000 rpm run up the foot, 2000..8000 along the level part (29 px per 1000). In whole pixels from
   the end of the scale, so every edge on the level part is crisp. */
static float band_at(float len, int rpm)
{
    float two = len - 174, at;
    if (rpm < 0) rpm = 0;
    if (rpm > 8000) rpm = 8000;
    at = rpm < 2000 ? (float)rpm / 2000 * two : two + (float)(rpm - 2000) * 174 / 6000;
    return rpm ? len - floorf(len - at + .5f) : 0;
}

/* Glyph strokes on a 1 x 2 grid, "x y x y ...", x in hundredths, y 0..2 or 3 = just under the middle; '|' starts the next stroke. */
static const struct { char c; const char *s; } k_glyph[] = {
    { '0', "0 0 100 0 100 2 0 2 0 0" }, { '1', "35 0 75 0 75 2" }, { '2', "0 0 100 0 100 1 0 1 0 2 100 2" },
    { '3', "0 0 100 0 100 2 0 2|30 1 100 1" }, { '4', "78 2 78 0 0 3 100 3" }, { '5', "100 0 0 0 0 1 100 1 100 2 0 2" },
    { '6', "100 0 0 0 0 2 100 2 100 1 0 1" }, { '7', "0 0 100 0 100 2" }, { '8', "0 0 100 0 100 2 0 2 0 0|0 1 100 1" },
    { '9', "100 1 0 1 0 0 100 0 100 2 0 2" }, { 'S', "100 0 0 0 0 1 100 1 100 2 0 2" }, { 'P', "0 2 0 0 100 0 100 1 0 1" },
    { 'O', "0 0 100 0 100 2 0 2 0 0" }, { 'R', "0 2 0 0 100 0 100 1 0 1|45 1 100 2" }, { 'T', "0 0 100 0|50 0 50 2" }, { '+', "0 1 100 1|50 0 50 2" },
};

/* One stroke of a glyph with its corners rounded by r and its open ends run out by t/2. */
static void glyph_stroke(canvas *c, const pt *q, int n, float t, uint32_t rgb)
{
    pt p[MAXPT];
    int i, k, m = 0, closed = n > 2 && q[0].x == q[n - 1].x && q[0].y == q[n - 1].y;
    float r = t * .6f;
    if (closed) {   /* start in the middle of the top side: every corner is then a normal one */
        p[m].x = (q[0].x + q[1].x) / 2; p[m++].y = q[0].y;
    } else {
        float l = hypotf(q[0].x - q[1].x, q[0].y - q[1].y);
        p[m].x = q[0].x + (q[0].x - q[1].x) / l * t / 2;
        p[m++].y = q[0].y + (q[0].y - q[1].y) / l * t / 2;
    }
    for (i = 1; i < n - !closed; i++) {
        const pt *a = &q[i - 1], *b = &q[i], *d = i + 1 < n ? &q[i + 1] : &q[1];
        float la = hypotf(a->x - b->x, a->y - b->y), ld = hypotf(d->x - b->x, d->y - b->y), cut = fminf(r, fminf(la, ld) / 2);
        for (k = 0; k <= 4; k++) {
            float s = (float)k / 4, u = 1 - s;
            pt e, f;
            e.x = b->x + (a->x - b->x) / la * cut; e.y = b->y + (a->y - b->y) / la * cut;
            f.x = b->x + (d->x - b->x) / ld * cut; f.y = b->y + (d->y - b->y) / ld * cut;
            p[m].x = u * u * e.x + 2 * u * s * b->x + s * s * f.x;
            p[m++].y = u * u * e.y + 2 * u * s * b->y + s * s * f.y;
        }
    }
    if (closed) p[m++] = p[0];
    else {
        float l = hypotf(q[n - 1].x - q[n - 2].x, q[n - 1].y - q[n - 2].y);
        p[m].x = q[n - 1].x + (q[n - 1].x - q[n - 2].x) / l * t / 2;
        p[m++].y = q[n - 1].y + (q[n - 1].y - q[n - 2].y) / l * t / 2;
    }
    stroke(c, p, m, t, closed ? -1 : 0, path_len(p, m) + (closed ? 1 : 0), rgb);   /* a closed line has no cut */
}

static void glyph(canvas *c, char ch, float x, float y, float w, float h, float t, uint32_t rgb)
{
    size_t i;
    if (y + h < (float)c->y0 || y > (float)(c->y0 + c->h)) return;
    for (i = 0; i < sizeof k_glyph / sizeof k_glyph[0]; i++)
        if (k_glyph[i].c == ch) {
            const char *s = k_glyph[i].s;
            while (*s) {
                pt q[8];
                int n = 0, gx, gy;
                while (*s && *s != '|') {
                    for (gx = 0; *s >= '0'; s++) gx = gx * 10 + *s - '0';
                    s++;
                    gy = *s++ - '0';
                    if (*s == ' ') s++;
                    q[n].x = x + t / 2 + (float)gx / 100 * (w - t);
                    q[n++].y = y + t / 2 + (gy == 3 ? 1.3f : (float)gy) * (h - t) / 2;
                }
                if (*s) s++;
                glyph_stroke(c, q, n, t, rgb);
            }
        }
}

/* A notch: from the rail into the track, at length at. */
static void notch(canvas *c, const pt *rail, const pt *track, int n, float at, float share, float w, uint32_t rgb)
{
    pt p[2];
    float s = 0;
    int i;
    for (i = 0; i + 2 < n; i++) {
        float l = hypotf(rail[i + 1].x - rail[i].x, rail[i + 1].y - rail[i].y);
        if (s + l >= at) break;
        s += l;
    }
    at = (at - s) / hypotf(rail[i + 1].x - rail[i].x, rail[i + 1].y - rail[i].y);
    p[0].x = rail[i].x + (rail[i + 1].x - rail[i].x) * at;
    p[0].y = rail[i].y + (rail[i + 1].y - rail[i].y) * at;
    p[1].x = p[0].x + (track[i].x + (track[i + 1].x - track[i].x) * at - p[0].x) * share;
    p[1].y = p[0].y + (track[i].y + (track[i + 1].y - track[i].y) * at - p[0].y) * share;
    stroke(c, p, 2, w, 0, path_len(p, 2), rgb);
}

/* How many whole pixels of the track are left to the end of the scale; -1: nothing is filled. */
static int band_left(int rpm)
{
    pt p[MAXPT];
    float len;
    band_path(p, UNDER, &len);
    return rpm > 0 ? (int)(len - band_at(len, rpm) + .5f) : -1;
}

void hud_band_zones_default(hud_band_zones *z)
{
    z->yellow = 5500;   /* rated peak power of the stock engine, 5500..6500 */
    z->red = 6500;
    z->solid = 7000;    /* redline */
    z->shift = 6400;    /* the owner's Shift point (settings blink_rpm) */
}

/* The fixed artwork is drawn once and kept: the band empty, full, and full in the tip's red (they differ only in the track), the
   low picture's text apart, and for every pixel its length along the track. A picture is then one pass that picks per pixel.
   Drawing all of it each time took 8 ms on a Mac, much more on the head unit, which has other work. */
enum { EMPTY, FULL, TIP, LAYERS, PIXELS = HUD_BAND_LOW_W * HUD_BAND_LOW_H };
static struct {
    int have, gear, mode;           /* what art and text were drawn for */
    hud_band_zones z;
    uint32_t art[LAYERS][PIXELS], text[PIXELS], digit[PIXELS];
    float at[PIXELS];
} k_art[2][2];                      /* half; not hot, hot: the shift light costs no drawing */

static canvas canvas_of(int half, uint32_t *px)
{
    canvas c;
    c.px = px;
    c.w = half ? HUD_BAND_LOW_W : HUD_BAND_TOP_W;
    c.h = half ? HUD_BAND_LOW_H : HUD_BAND_TOP_H;
    c.y0 = half ? HUD_BAND_LOW_Y : HUD_BAND_TOP_Y;
    return c;
}

static void art_layer(int half, const hud_band_zones *z, int hot, int layer)
{
    canvas c = canvas_of(half, k_art[half][hot].art[layer]);
    pt rail[MAXPT], p[MAXPT], z2[MAXPT];
    float rl, len, l2, a;
    int i, n = band_path(rail, 0, &rl);
    uint32_t ink = hot ? RED : WHITE;
    memset(c.px, 0, (size_t)(c.w * c.h) * sizeof *c.px);
    band_path(p, UNDER, &len);
    band_path(z2, UNDER - 2, &l2);
    if (layer == EMPTY) {
        stroke(&c, p, n, 8, 0, len, TRACK);
        stroke(&c, z2, n, 4, band_at(l2, z->yellow), band_at(l2, z->red), YELLOW);
        stroke(&c, z2, n, 4, band_at(l2, z->red), l2, RED);
    } else {
        stroke(&c, p, n, 8, 0, len, layer == TIP ? RED : ink);
    }
    for (i = 1000; i <= 8000; i += 1000) {                      /* notches, cut out of the fill */
        float share = i % 2000 ? .5f : .85f;
        a = band_at(rl, i) - (i == 8000 ? 1 : 0);
        notch(&c, rail, p, n, a, share + .15f, 4, 0);
        notch(&c, rail, p, n, a, share, 2, i >= z->solid ? RED : WHITE);
    }
    stroke(&c, rail, n, 2, 0, rl, WHITE);
    stroke(&c, rail, n, 2, band_at(rl, z->solid), rl, RED);
    if (half) memset(c.px, 0, (size_t)(SEAM - HUD_BAND_LOW_Y) * (size_t)c.w * sizeof *c.px);   /* these rows are the top picture's */
    else memset(c.px + (SEAM - HUD_BAND_TOP_Y) * c.w, 0, (size_t)(HUD_BAND_TOP_Y + HUD_BAND_TOP_H - SEAM) * (size_t)c.w * sizeof *c.px);
}

/* Sizes: height - stroke (and width - stroke for T and +) is even, so middle strokes lie on whole pixels and stay sharp. */
static void art_text(int half, int gear, hud_drive_mode mode, int hot)
{
    static const struct { char c; float x, y; } num[5] = { { '0', 20, 68 }, { '2', 60, 37 }, { '4', 116, 37 }, { '6', 173, 37 }, { '8', 231, 37 } };
    canvas c = canvas_of(half, k_art[half][hot].text), g = canvas_of(half, k_art[half][hot].digit);
    int i;
    memset(c.px, 0, (size_t)(c.w * c.h) * sizeof *c.px);
    for (i = 0; i < 5; i++)   /* 8 lies right of 44/45; the others go with the picture that is sent less often */
        if (half == (num[i].c != '8')) glyph(&c, num[i].c, num[i].x, num[i].y, 10, 8, 2, WHITE);
    if (!half) return;
    memset(g.px, 0, (size_t)(g.w * g.h) * sizeof *g.px);
    if (gear >= 1 && gear <= 9) glyph(&g, (char)('0' + gear), 62, 53, 36, 33, 7, hot ? RED : WHITE);
    if (mode == HUD_MODE_SPORT || mode == HUD_MODE_SPORT_PLUS) {
        for (i = 0; i < 5; i++) glyph(&c, "SPORT"[i], 106 + (float)i * 12, 76, 10, 10, 2, RED);
        if (mode == HUD_MODE_SPORT_PLUS) glyph(&c, '+', 168, 77, 8, 8, 2, RED);
    }
}

static void art_for(int half, const hud_band_zones *z, int hot, int gear, hud_drive_mode mode)
{
    int fresh = !k_art[half][hot].have, art = fresh || z->yellow != k_art[half][hot].z.yellow || z->red != k_art[half][hot].z.red ||
        z->solid != k_art[half][hot].z.solid, i;   /* the shift point changes no artwork */
    if (!half) { gear = 0; mode = HUD_MODE_UNKNOWN; }   /* the top picture has neither */
    if (art) for (i = 0; i < LAYERS; i++) art_layer(half, z, hot, i);
    if (art || gear != k_art[half][hot].gear || (int)mode != k_art[half][hot].mode) art_text(half, gear, mode, hot);
    if (fresh) {
        canvas c = canvas_of(half, NULL);
        pt p[MAXPT];
        float len;
        int n = band_path(p, UNDER, &len);
        for (i = 0; i < c.w * c.h; i++)
            nearest(p, n, 0, (float)(i % c.w) + .5f, (float)(i / c.w + c.y0) + .5f, &k_art[half][hot].at[i]);
    }
    k_art[half][hot].have = 1;
    k_art[half][hot].z = *z;
    k_art[half][hot].gear = gear;
    k_art[half][hot].mode = (int)mode;
}

/* left: band_left's value, where the fill ends. layer: ART, FILL, or both in one picture. */
enum { ART, FILL, BOTH };
static void draw_end(int half, int layer, const hud_band_zones *z, int left, int hot, int gear, hud_drive_mode mode, uint32_t *px)
{
    canvas c = canvas_of(half, px);
    pt p[MAXPT];
    float len, end;
    int i, total = c.w * c.h;
    band_path(p, UNDER, &len);
    end = left < 0 ? 0 : len - (float)left;
    art_for(half, z, hot, gear, mode);
    for (i = 0; i < total; i++) {
        uint32_t t = k_art[half][hot].text[i], e = k_art[half][hot].art[EMPTY][i], f = k_art[half][hot].art[FULL][i], v = t ? t : e;
        float room = end - k_art[half][hot].at[i] + .5f;
        int fill = !t && e != f && room > 0;
        if (fill && layer != ART) {
            blend(&v, k_art[half][hot].art[TIP][i], unit(room));
            blend(&v, f, unit(room - 3));       /* the red tip is 3 px long */
        } else if (layer == FILL) v = 0;
        if (!half && hot && !fill && layer != ART && e == YELLOW && room > -3.5f) {   /* the last bit of yellow between two reds: a stray line */
            v = RED;
            fill = 1;
        }
        if (half && layer != ART && k_art[half][hot].digit[i]) v = k_art[half][hot].digit[i];
        v &= 0xFCFCFCu;                         /* the HUD keeps 6 bits a colour; black is glass, but the fill's black covers */
        px[i] = v || (fill && layer == FILL) ? v | 0xFF000000u : 0;
    }
}

void hud_band_draw(int half, const hud_band_zones *z, const hud_band_values *v, uint32_t *px)
{
    draw_end(half, BOTH, z, band_left(v->rpm), v->rpm >= z->shift, v->gear, v->mode, px);
}

void hud_band_layer(int half, int layer, const hud_band_zones *z, const hud_band_values *v, uint32_t *px)
{
    draw_end(half, layer, z, band_left(v->rpm), v->rpm >= z->shift, v->gear, v->mode, px);
}

unsigned hud_band_depth(int level)
{
    static const unsigned depth[HUD_BAND_LEVELS] = { 2, 3, 5 };
    return depth[level < 1 ? 0 : level > HUD_BAND_LEVELS ? HUD_BAND_LEVELS - 1 : level - 1];
}

void hud_band_init(hud_band *d) { memset(d, 0, sizeof *d); }

void hud_band_prepare(const hud_band_zones *z, int gear, hud_drive_mode mode)
{
    int half, hot;
    for (half = 0; half < 2; half++)
        for (hot = 0; hot < 2; hot++) art_for(half, z, hot, gear, mode);
}

void hud_band_forget(hud_band *d)
{
    d->have = 0;
    memset(d->up, 0, sizeof d->up);
}

/* Moves the drawn part of px (w x h) to its start: *x, *y where it was, *w, *h its size now. */
static void crop(uint32_t *px, int *x, int *y, int *w, int *h)
{
    int x0 = *w, y0 = *h, x1 = 0, y1 = 0, i, j;
    for (j = 0; j < *h; j++)
        for (i = 0; i < *w; i++)
            if (px[j * *w + i]) {
                if (i < x0) x0 = i;
                if (i >= x1) x1 = i + 1;
                if (j < y0) y0 = j;
                y1 = j + 1;
            }
    if (!x1) { x0 = y0 = 0; x1 = 2; y1 = 1; }   /* nothing drawn: two clear pixels empty the surface */
    for (j = y0; j < y1; j++) memmove(&px[(j - y0) * (x1 - x0)], &px[j * *w + x0], (size_t)(x1 - x0) * sizeof *px);
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
}

/* A picture is drawn when its last part is in. Two fills that change together would show different colours in between (the owner
   saw it at the 2), so each keeps back a last part of 8 bytes; these go out back to back at the end of the frame. */
enum { TAIL = 8 };
typedef struct { int n; struct { uint16_t h; int x, y, parts; uint8_t type, *o; } p[2]; } tails;

static int send_tails(hud_batch *b, const tails *t)
{
    int i;
    for (i = 0; i < t->n; i++) {
        if (hud_bitmap_part(b, t->p[i].h, t->p[i].x, t->p[i].y, t->p[i].parts, t->p[i].parts, t->p[i].o, TAIL)) return -1;
        t->p[i].o[6] = t->p[i].type;
    }
    return 0;
}

/* One surface's calls. 1 added, 0 the picture is the one already there, -1 no room. */
static int add_picture(hud_batch *b, hud_band *d, int half, int layer, const hud_band_zones *z, const hud_band_values *v, int left, int hot, tails *late)
{
    static uint32_t px[HUD_BAND_LOW_W * HUD_BAND_LOW_H];
    static uint8_t data[sizeof d->last[0]];
    const int room = ((d->part ? d->part : HUD_MAX_BITMAP) - 10) / 8 * 8;
    int n, i, parts, tail, x = 0, y = 0, cut = layer == FILL && !d->whole, k = half * 2 + layer, w = half ? HUD_BAND_LOW_W : HUD_BAND_TOP_W, hgt = half ? HUD_BAND_LOW_H : HUD_BAND_TOP_H;
    uint8_t *o = d->out[k][d->slot[k]];
    draw_end(half, layer, z, left, hot, v->gear, v->mode, px);
    if (cut) {   /* type 0x81: the size in front, then the pixels; zeros up to a multiple of 8 */
        crop(px, &x, &y, &w, &hgt);
        data[0] = data[2] = 0;
        data[1] = (uint8_t)w;
        data[3] = (uint8_t)hgt;
        n = hud_rle32(px, w, hgt, data + 4, HUD_BAND_BYTES - 8);
        if (n > 0) { memset(data + 4 + n, 0, 4); n += 8; }
    } else n = hud_rle32(px, w, hgt, data, HUD_BAND_BYTES);
    if (n < 0 || n > HUD_BAND_PARTS * room) return -1;
    if (d->up[k] && n == d->len[k] && x == d->x[k] && y == d->y[k] && !memcmp(data, d->last[k], (size_t)n)) return 0;
    d->len[k] = n;
    tail = late && layer == FILL && (half || late->n);   /* the level part moving alone needs none */
    if (tail) n -= TAIL;
    parts = (n + room - 1) / room + tail;
    for (i = 0; i * room < n; i++, o += 10 + room) {
        int take = n - i * room < room ? n - i * room : room;
        memcpy(o + 10, data + i * room, (size_t)take);
        if (hud_bitmap_part(b, k_surface[k], (half ? HUD_BAND_LOW_DX : 0) + x, (half ? 0 : HUD_BAND_TOP_Y) + y, i + 1, parts, o, take)) return -1;
        if (cut) o[6] = 0x81;
    }
    if (tail) {
        memcpy(o + 10, data + n, TAIL);
        late->p[late->n].h = k_surface[k];
        late->p[late->n].x = (half ? HUD_BAND_LOW_DX : 0) + x;
        late->p[late->n].y = (half ? 0 : HUD_BAND_TOP_Y) + y;
        late->p[late->n].parts = parts;
        late->p[late->n].type = cut ? 0x81 : 1;
        late->p[late->n++].o = o;
        n += TAIL;
    }
    if (!d->up[k] && hud_set_visibility(b, k_surface[k], 1)) return -1;
    memcpy(d->last[k], data, (size_t)n);
    d->x[k] = x;
    d->y[k] = y;
    d->up[k] = 1;
    d->slot[k] = (d->slot[k] + 1) % HUD_BAND_SLOTS;
    return 1;
}

int hud_band_frame(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now_ms)
{
    static const int order[4] = { 0, 2, 3, 1 };   /* the foot just before the level part: both change colour together */
    int first = !d->have, ups = d->up[0] + d->up[1] + d->up[2] + d->up[3], left, hot, event, k, o;
    unsigned was = b->n, i;
    uint32_t cost = 0;
    tails late = { 0, { { 0, 0, 0, 0, 0, NULL }, { 0, 0, 0, 0, 0, NULL } } };
    if (first && !ups) d->start = *v;
    if (first) v = &d->start;   /* one picture, although its parts leave at different times */
    left = band_left(v->rpm);
    hot = v->rpm >= z->shift;
    event = first || hot != d->hot || v->gear != d->gear || (int)v->mode != d->mode;
    if (!event && left == d->left) return 0;
    if ((!first || ups) && ((!event && (d->hold || now_ms - d->sent_ms < HUD_BAND_GAP_MS)) ||
                   (int32_t)(d->paid_ms - now_ms) > (event ? HUD_BAND_EVENT_MS : HUD_BAND_REVS_MS))) return 0;
    for (o = 0; o < 4; o++)
        if (k = order[o], first ? o == ups : event || k % 2 == FILL)   /* at the start one surface a frame: all at once is 5 KB, too long for a busy link */
            if (add_picture(b, d, k / 2, k % 2, z, v, left, hot, first ? NULL : &late) < 0) { b->n = was; hud_band_forget(d); return -1; }
    if (send_tails(b, &late)) { b->n = was; hud_band_forget(d); return -1; }
    if (first && ups == 3 && hud_set_visibility(b, HUD_BAND_FRAME, 1)) { b->n = was; hud_band_forget(d); return -1; }
    d->have = !first || ups == 3;
    d->left = left;
    d->hot = hot;
    d->gear = v->gear;
    d->mode = (int)v->mode;
    if (b->n > was) {
        for (i = was; i < b->n; i++) cost += b->call[i].len;
        if ((int32_t)(now_ms - d->paid_ms) > 0 || !d->sent_ms) d->paid_ms = now_ms;
        d->paid_ms += cost * 1000 / HUD_BAND_BYTES_PER_S;
        d->sent_ms = now_ms ? now_ms : 1;
    }
    return (int)(b->n - was);
}

int hud_band_clear(hud_batch *b, hud_band *d)
{
    int i, bad = hud_set_visibility(b, HUD_BAND_FRAME, 0);
    for (i = 0; i < 4; i++) bad |= hud_set_visibility(b, k_surface[i], 0);
    for (i = 0; i < 4; i++) bad |= hud_remove_all(b, k_surface[i]);
    hud_band_forget(d);
    return bad ? -1 : 0;
}
