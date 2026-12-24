/* The M band in the look of the BMW M cars' HUD (owner's reference 2026-12-23: BMW M's own film, story hud-polish/g80-look.md).
 * Every shape is a stroke along a line of points. A pixel's coverage is its distance to that line, so edges are smooth without
 * oversampling. All coordinates are the design's 250 x 116; straight edges lie on whole pixels: crisp, and short runs in RLE. */
#include "hud_band.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WHITE  0xF4F4F4u
#define CREAM  0xF0ECC4u
#define RED    0xF0302Fu
#define YELLOW 0xF2D23Cu
#define ORANGE 0xF88818u
#define TRACK  0x484848u   /* the distance bar's empty part */
#define BEND  16
#define SNAP  0.2f
#define MAXPT 48
#define X8    237  /* the end of the scale */
#define UNDER 7.0f /* the fill's middle under the rail's; it is 6 px thick */
#define ZONE  3    /* the yellow and red zone line: from 1 px of glass under the rail into the fill's track */

enum { W = HUD_BAND_W, H = HUD_BAND_H_PX, PIXELS = W * H };
enum { ART, LEVEL, FOOT, GEAR, BAND_SURFACES, SIGN = BAND_SURFACES, DIST, SURFACES };
/* The terminal's order from the top: 25, 24, 40, 39, 45, 44; 24 and 25 are in frame 23, the others in 38 [emulator, BO03 firmware, 2026-12-23]. A moving picture
   - always fills the same box: with a new position or size the firmware can show new pixels at the old place for one redraw;
   - is not higher than its surface (24/25: 27 rows, 39/40: 31, 44/45: 89): the rows below that change one redraw later, so the gear was torn on 25.
   LEVEL is the lights and the straight part in one picture: as two they were 70-100 ms apart on the car (run 12). */
static const struct { uint16_t handle; int dx, dy, x, y, w, h; } k_surface[SURFACES] = {
    { 40, 0, 0, 0, 0, 0, 0 }, { 39, 0, 0, 63, 6, 182, 26 }, { 45, -66, -27, 14, 25, 54, 42 }, { 44, -66, -27, 62, 53, 36, 33 },
    { 25, 0, 0, 116, 53, 118, 26 }, { 24, 0, 0, 116, 60, 118, 26 }
};

typedef struct { float x, y; } pt;
typedef struct { uint32_t *px; int w, h, y0; } canvas;   /* y0: the design row of the picture's first row */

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

/* A thin rail with notches on top, the fill under it. Both run up a flat foot, round a bend and level to 8.
   This gives the line that lies d px under the rail, and its length. */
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
    { '0', "0 0 100 0 100 2 0 2 0 0" }, { '1', "35 0 76 0 76 2" }, { '2', "0 0 100 0 100 1 0 1 0 2 100 2" },
    { '3', "0 0 100 0 100 2 0 2|31 1 100 1" }, { '4', "76 2 76 0 0 3 100 3" }, { '5', "100 0 0 0 0 1 100 1 100 2 0 2" },
    { '6', "100 0 0 0 0 2 100 2 100 1 0 1" }, { '7', "0 0 100 0 100 2" }, { '8', "0 0 100 0 100 2 0 2 0 0|0 1 100 1" },
    { '9', "100 1 0 1 0 0 100 0 100 2 0 2" }, };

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

/* How many whole pixels of the fill's track are left to the end of the scale; -1: nothing is filled. */
static int band_left(int rpm)
{
    pt p[MAXPT];
    float len;
    band_path(p, UNDER, &len);
    return rpm > 0 ? (int)(len - band_at(len, rpm) + .5f) : -1;
}

void hud_band_zones_default(hud_band_zones *z)
{
    z->yellow = 6400;
    z->red = 7000;      /* redline */
    z->shift = 6400;    /* the owner's Shift point (settings blink_rpm) */
    z->limit = 6900;    /* the soft limiter is near 7000, the revs read there a little less */
}

/* 0 none, 1..6 yellow, 7..9 red, 10 all red: over the limit. */
int hud_band_lights(const hud_band_zones *z, int rpm)
{
    int from = z->shift - HUD_BAND_WARN_RPM, k;
    if (rpm < from) return 0;
    if (rpm >= z->limit) return 10;
    if (rpm < z->shift) return 1 + (rpm - from) * 6 / HUD_BAND_WARN_RPM;
    k = (rpm - z->shift) * 3 / (z->limit - z->shift);
    return 7 + (k > 2 ? 2 : k);
}

/* ---- the still pictures, drawn and coded once, before the link opens ---- */

typedef struct { int x, y, w, h, n; uint8_t data[HUD_BAND_STILL]; } coded;   /* cut to the drawn part; data: w, h, the pixels */
static struct {
    int have;
    int yellow, red;                /* the zones the artwork was drawn for */
    float at[PIXELS];               /* per pixel: how far along the fill's track */
    float hole[PIXELS];             /* the glass in the fill: the cuts at every 1000 and around the notches */
    uint8_t edge[PIXELS];           /* how much of the pixel the track covers, 0..255: the artwork darkens the rest, so the fill is sent in flat colours */
    coded still;                    /* the artwork */
    uint8_t cam[26][68], ring[26][68];   /* the warning's camera and limit ring: how much of each pixel they cover, 0..64 */
} k_art;
static uint32_t g_px[PIXELS], g_mask[PIXELS], g_alt[PIXELS];

/* Moves the box x, y, w, h of px (W x H) to its start. */
static void crop(uint32_t *px, int x, int y, int w, int h)
{
    int j;
    for (j = 0; j < h; j++) memmove(&px[j * w], &px[(y + j) * W + x], (size_t)w * sizeof *px);
}

/* Many pixels may take one of two values and look the same (alt): the choice that makes the longest runs. */
static void settle(uint32_t *px, const uint32_t *alt, int n)
{
    int i, k, from;
    for (from = 0; from < n; from = i) {
        uint32_t v[2] = { px[from], alt[from] };
        for (i = from + 1; i < n && i - from < 127; i++) {
            uint32_t both[2];
            int m = 0;
            for (k = 0; k < 2; k++) if (v[k] == px[i] || v[k] == alt[i]) both[m++] = v[k];
            if (!m) break;
            v[0] = both[0]; v[1] = both[m - 1];
        }
        for (k = from; k < i; k++) px[k] = v[0];
    }
}

/* The box of px (0xAARRGGBB, W x H), coded; w 0: the drawn part, its box found here. -1: too long. */
static int code(uint32_t *px, uint32_t *alt, int x, int y, int w, int h, coded *o, int cap)
{
    int n, i, end;
    if (!w) {
        int x0 = W, y0 = H, x1 = 0, y1 = 0;
        for (i = 0; i < PIXELS; i++)
            if (px[i]) {
                if (i % W < x0) x0 = i % W;
                if (i % W >= x1) x1 = i % W + 1;
                if (i / W < y0) y0 = i / W;
                y1 = i / W + 1;
            }
        x = x0; y = y0; w = x1 - x0; h = y1 - y0;
    }
    crop(px, x, y, w, h);
    if (alt) { crop(alt, x, y, w, h); settle(px, alt, w * h); }
    o->x = x; o->y = y; o->w = w; o->h = h;
    o->data[0] = o->data[2] = 0;
    o->data[1] = (uint8_t)w;
    o->data[3] = (uint8_t)h;
    n = hud_rle32(px, w, h, o->data + 4, cap - 8);
    if (n < 0) return -1;
    for (end = 4, i = 0; i < w * h; i += o->data[end] & 127, end += o->data[end] & 128 ? 5 : 1 + 4 * o->data[end]) { }   /* behind the last pixel */
    o->n = end / 8 * 8 + 8;          /* one zero at least, to a multiple of 8 */
    memset(o->data + end, 0, (size_t)(o->n - end));
    return 0;
}

static void solid(uint32_t *px)   /* the HUD keeps 6 bits a colour; black is glass */
{
    int i;
    for (i = 0; i < PIXELS; i++) px[i] = px[i] & 0xFCFCFCu ? (px[i] & 0xFCFCFCu) | 0xFF000000u : 0;
}

enum { FIELD = 19, FIELD_X = 65, FIELD_Y = 17, FIELD_ROWS = 12 };   /* a light: 16 px and a gap of 3, slanted 1 px a row */

/* Rail, notches, numbers, the gaps between the lights, the line of the yellow and the red zone. This picture lies on top. */
static void draw_art(const hud_band_zones *z, uint32_t *px)
{
    static const struct { char c; float x, y; } num[5] = { { '0', 20, 68 }, { '2', 60, 37 }, { '4', 116, 37 }, { '6', 173, 37 }, { '8', 231, 37 } };
    canvas c, m;
    pt rail[MAXPT], fill[MAXPT], under[MAXPT], line[MAXPT];
    float rl, len, l2;
    int i, n = band_path(rail, 0, &rl);
    c.px = px; m.px = g_mask;
    c.w = m.w = W; c.h = m.h = H; c.y0 = m.y0 = 0;
    memset(px, 0, sizeof g_px);
    memset(g_mask, 0, sizeof g_mask);
    band_path(fill, UNDER, &len);
    band_path(under, 10, &l2);
    for (i = 1000; i < 8000; i += 1000) {
        float a = band_at(rl, i), share = i % 2000 ? .43f : .57f;   /* .57: down to the fill, not into it */
        notch(&m, rail, under, n, a, 1, 2, 0xFFFFFFu);
        notch(&m, rail, fill, n, a, share + .17f, 4, 0xFFFFFFu);
        notch(&c, rail, fill, n, a, share, 2, WHITE);
    }
    notch(&c, rail, fill, n, rl - 1, .57f, 2, WHITE);
    band_path(line, 2 + ZONE / 2.0f, &len);
    stroke(&c, line, n, ZONE, band_at(len, z->yellow), band_at(len, z->red) - 2, YELLOW);
    stroke(&c, line, n, ZONE, band_at(len, z->red) + 2, len - 3, RED);
    stroke(&c, rail, n, 2, 0, rl, WHITE);
    for (i = 0; i < 5; i++) glyph(&c, num[i].c, num[i].x, num[i].y, 10, 8, 2, WHITE);
    solid(px);
    for (i = 0; i < PIXELS; i++) {
        float hole = (float)(g_mask[i] & 255) / 255;
        k_art.hole[i] = i % W >= 66 ? hole >= .5f : (float)(int)(hole * 4 + .5f) / 4;   /* sharp on the straight part, soft in the bend */
    }
    for (i = 0; i < 8 * FIELD_ROWS; i++) {
        uint32_t *g = &px[(FIELD_Y - i % FIELD_ROWS) * W + FIELD_X + (i / FIELD_ROWS + 1) * FIELD + i % FIELD_ROWS - 3];
        g[0] = g[3] = 0x80000000u;   /* half of the fields' first and last pixel */
        g[1] = g[2] = 0xFF000000u;
    }
    for (i = 0; i < FIELD_ROWS; i++) px[(FIELD_Y - i) * W + FIELD_X + i] = px[(FIELD_Y - i) * W + FIELD_X + 9 * FIELD - 3 + i] = 0x80000000u;
    /* The soft edge of the fill's track, and round the bend all that is not track, up to the gear */
    for (i = 0; i < PIXELS; i++) {
        int x = i % W - k_surface[FOOT].x, y = i / W - k_surface[FOOT].y;
        int bend = x >= 0 && x < k_surface[FOOT].w && y >= 0 && y < k_surface[FOOT].h && !(i % W >= k_surface[GEAR].x && i / W >= k_surface[GEAR].y);
        if (!px[i] && (k_art.edge[i] || bend)) px[i] = (uint32_t)(255 - k_art.edge[i]) << 24;
    }
}

/* The lights: one slanted bar, yellow and from the seventh field red. The gaps between the nine fields are black in the artwork, which lies on
   top, so the lights are short runs. */
static void draw_lights(int lit, uint32_t *px)
{
    int r, x, to = (lit > 9 ? 9 : lit) * FIELD - 3;
    if (!lit) return;
    for (r = 0; r < FIELD_ROWS; r++)
        for (x = 0; x <= to; x++)
            px[(FIELD_Y - r) * W + FIELD_X + r + x] = lit > 9 || x >= 6 * FIELD - 1 ? RED : YELLOW;   /* the artwork halves the first and the last */
}

/* As blend, for a pixel that the artwork will darken to edge / 255: what would hardly show is left out. */
static void fill(uint32_t *d, uint32_t rgb, float a, int edge) { if (a * (float)edge >= SNAP * 255) blend(d, rgb, a); }

/* The whole bar: the fill with its cuts, 1 px of glass, then the red tip, 2 px, which no cut hides. From yellow on it leaves the zone line's
   rows free, so that line is on top at any revs with glass round it. */
static void draw_bar(int left, uint32_t *px)
{
    pt p[MAXPT];
    float len, end, zone;
    int i;
    memset(px, 0, sizeof g_px);
    if (left < 0) return;
    band_path(p, UNDER, &len);
    end = len - (float)left;
    zone = band_at(len, k_art.yellow) - 1;
    for (i = 24 * W; i < 70 * W; i++) {
        float at = k_art.at[i];
        if (!k_art.edge[i] || at > end + 1 || (at > zone && i < (24 + ZONE) * W)) continue;
        fill(&px[i], CREAM, unit(end - 3 - at + .5f) * (1 - k_art.hole[i]), k_art.edge[i]);
        fill(&px[i], RED, unit(at - (end - 2) + .5f) * unit(end - at + .5f), k_art.edge[i]);
    }
    solid(px);
}

/* The bend's last position: its fill reaches the cut at 2000. */
static int rest_left(void)
{
    pt p[MAXPT];
    float len;
    band_path(p, UNDER, &len);
    return (int)ceilf(len - band_at(len, 2000) - 4);
}

/* Which pixels of a moving picture have a choice (g_alt): one left out because the bend under it (below) shows the same; and glass, black or see-through,
   but only where nothing ever lies under it: not on the bend's track, not on the gear. Pixels under the artwork have none: round a redrawn gear the
   terminal shows them without the artwork for a while. */
static void spare(const uint32_t *px, const uint32_t *below)
{
    int i;
    for (i = 0; i < PIXELS; i++) {
        int gear = i % W >= k_surface[GEAR].x && i / W >= k_surface[GEAR].y;
        g_alt[i] = px[i] ? px[i] : below[i] ? below[i] : k_art.edge[i] || gear ? 0 : 0xFF000000u;
    }
}

/* The bar on two surfaces. Up to the cut at 2000 the bend (FOOT) moves; above, it rests there and the straight part (LEVEL), which lies over it, holds
   every pixel in which the whole bar differs from the resting bend, black where its tip was. So passing the 2 is one picture, both ways. */
static void draw_fill(int what, int left, int lit, uint32_t *px)
{
    static uint32_t bend[PIXELS];
    int i, rest = rest_left();
    draw_bar(what == FOOT && left >= 0 && left < rest ? rest : left, px);
    for (i = 0; i < PIXELS; i++) bend[i] = 0;
    if (what == FOOT) { spare(px, bend); return; }
    if (left < 0 || left >= rest) memset(px, 0, sizeof g_px);
    else {
        draw_bar(rest, bend);
        for (i = 0; i < PIXELS; i++) px[i] = px[i] == bend[i] ? 0 : px[i] | 0xFF000000u;
    }
    draw_lights(lit, px);
    for (i = 0; i < (FIELD_Y + 1) * W; i++) px[i] = px[i] & 0xFCFCFCu ? (px[i] & 0xFCFCFCu) | 0xFF000000u : 0;
    spare(px, bend);
}

static void draw_gear(int gear, uint32_t *px)
{
    canvas c;
    c.px = px; c.w = W; c.h = H; c.y0 = 0;
    memset(px, 0, sizeof g_px);
    if (gear >= 1 && gear <= 9) glyph(&c, (char)('0' + gear), 62, 53, 36, 33, 7, WHITE);   /* height - stroke is even: sharp middle strokes */
    solid(px);
}

/* ---- the area right of the gear: the camera warning (owner 2026-12-23: red camera; orange by the menu) ---- */

/* As high as the gear, and no higher than its surface: of a 38-row picture on 25 the lower rows stayed away in the emulated 6WB (2026-12-23).
   The shapes in 1/16 px and whole numbers: the head unit's processor is slow with fractions. The camera is hud_cam_icon's badge. */
static int in_disc(int x, int y, int cx, int cy, int rr) { x -= cx; y -= cy; return x * x + y * y < rr; }
static int in_box(int x, int y, int a, int b, int c, int d) { return x >= a * 16 && x < c * 16 && y >= b * 16 && y < d * 16; }
static int in_camera(int x, int y)
{
    static const int line[2][3] = { { 16, 3, 24 }, { 20, 7, 20 } };
    int i;
    if (in_box(x, y, 0, 0, 13, 24)) {
        int cx = x < 208 - x ? x : 208 - x, cy = y < 384 - y ? y : 384 - y;
        return cx + cy >= 32 && !in_disc(x, y, 160, 72, 32 * 32) && (!in_disc(x, y, 104, 256, 72 * 72) || in_disc(x, y, 104, 256, 1239));
    }
    for (i = 0; i < 2; i++)
        if (in_box(x, y, line[i][0], line[i][1], line[i][0] + 2, line[i][2]) || in_box(x, y, line[i][0], line[i][2] - 2, 23, line[i][2])) return 1;
    return in_box(x, y, 23, 8, 28, 15);
}

enum { CAM_X = 116, CAM_Y = 54, SIGN_X = 171, SIGN_Y = 66, SIGN_W = 68, SIGN_H = 26,   /* the camera's corner, the middle of the limit ring (radius 13, 3 px thick), their size */
       BAR_Y = 82, BAR_H = 4 };

static void prepare_sign(void)
{
    int x, y, i;
    for (y = 0; y < SIGN_H; y++)
        for (x = 0; x < SIGN_W; x++) {
            int cam = 0, ring = 0;
            for (i = 0; i < 64; i++) {
                int sx = (x + k_surface[SIGN].x) * 16 + i % 8 * 2 + 1, sy = (y + k_surface[SIGN].y) * 16 + i / 8 * 2 + 1;
                cam += in_camera(sx - CAM_X * 16, sy - CAM_Y * 16);
                ring += in_disc(sx, sy, SIGN_X * 16, SIGN_Y * 16, 208 * 208) && !in_disc(sx, sy, SIGN_X * 16, SIGN_Y * 16, 160 * 160);
            }
            k_art.cam[y][x] = (uint8_t)cam;
            k_art.ring[y][x] = (uint8_t)ring;
        }
}

static void draw_sign(int limit, int orange, uint32_t *px)
{
    canvas c;
    char s[4];
    int x, y, n = 0, v, all = 0, w = limit > 99 ? 5 : 6, gap = limit > 99 ? 1 : 2;
    c.px = px; c.w = W; c.h = H; c.y0 = 0;
    memset(px, 0, sizeof g_px);
    for (y = 0; y < SIGN_H; y++)
        for (x = 0; x < SIGN_W; x++) {
            uint32_t *d = &px[(y + k_surface[SIGN].y) * W + x + k_surface[SIGN].x];
            blend(d, orange ? ORANGE : RED, (float)k_art.cam[y][x] / 64);
            blend(d, RED, (float)k_art.ring[y][x] / 64);
        }
    for (v = limit > 999 ? 999 : limit; v; v /= 10) { s[n++] = (char)('0' + v % 10); all += (v % 10 == 1 ? 4 : w) + gap; }
    for (x = SIGN_X - (all - gap) / 2 - (s[n - 1] == '1'); n--; x += (s[n] == '1' ? 4 : w) + gap) glyph(&c, s[n], (float)x + (s[n] == '1' ? .48f : 0), SIGN_Y - 5,   /* the 1 on whole pixels */
                                                                                     s[n] == '1' ? 4 : (float)w, 10, 2, WHITE);
    solid(px);
    for (y = 0; y < k_surface[SIGN].h; y++)   /* black, not clear: it covers the value on 24 */
        for (x = 0; x < k_surface[SIGN].w; x++) px[(y + k_surface[SIGN].y) * W + x + k_surface[SIGN].x] |= 0xFF000000u;
}

/* How many pixels of the distance bar are lit: full at show_m, none at the camera and past it. */
static int dist_px(int dist_m, int show_m)
{
    int all = SIGN_W, px = show_m > 0 ? (dist_m * all + show_m / 2) / show_m : 0;
    return dist_m <= 0 ? 0 : px > all ? all : px;
}

static void draw_dist(int lit, uint32_t *px)
{
    int x, y;
    memset(px, 0, sizeof g_px);
    for (y = 0; y < BAR_H; y++)
        for (x = 0; x < SIGN_W; x++) px[(y + BAR_Y) * W + x + CAM_X] = x < lit ? WHITE : TRACK;
    solid(px);
}

/* ---- the live value in the same place (design approved 2026-12-23) ---- */

/* Letters as k_glyph's strokes, but x and y both in hundredths. */
static const struct { char c; const char *s; } k_abc[] = {
    { 'A', "0 200 0 0 100 0 100 200|0 100 100 100" }, { 'B', "0 0 100 0 100 200 0 200 0 0|0 100 100 100" }, { 'C', "100 0 0 0 0 200 100 200" },
    { 'E', "100 0 0 0 0 200 100 200|0 100 80 100" }, { 'F', "100 0 0 0 0 200|0 100 80 100" }, { 'I', "50 0 50 200" },
    { 'K', "0 0 0 200|100 0 20 100 100 200" }, { 'L', "0 0 0 200 100 200" }, { 'N', "0 200 0 0 100 0 100 200" },
    { 'O', "0 0 100 0 100 200 0 200 0 0" }, { 'P', "0 200 0 0 100 0 100 100 0 100" }, { 'R', "0 200 0 0 100 0 100 100 0 100|50 100 100 200" },
    { 'S', "100 0 0 0 0 100 100 100 100 200 0 200" }, { 'T', "0 0 100 0|50 0 50 200" } };

static void letter(canvas *c, char ch, float x, float y, float w, float h, float t, uint32_t rgb)
{
    size_t i;
    for (i = 0; i < sizeof k_abc / sizeof k_abc[0]; i++)
        if (k_abc[i].c == ch) {
            const char *s = k_abc[i].s;
            float gw = ch == 'I' ? 2 : ch == 'T' ? 8 : w;
            while (*s) {
                pt q[8];
                int n = 0;
                char *e;
                while (*s && *s != '|') {
                    q[n].x = x + t / 2 + (float)strtol(s, &e, 10) / 100 * (gw - t); s = e;
                    q[n++].y = y + t / 2 + (float)strtol(s, &e, 10) / 100 * (h - t) / 2; s = e;
                }
                if (*s) s++;
                glyph_stroke(c, q, n, t, rgb);
            }
        }
}

/* The name over the unit, 8 px high; '*' is the degree sign. */
static void words(canvas *c, const char *s, int x, int y)
{
    static const uint8_t ring[4] = { 6, 9, 9, 6 };
    int i;
    if (*s == '*') {
        for (i = 0; i < 16; i++) if (ring[i / 4] >> i % 4 & 1) c->px[(y + i / 4) * W + x + i % 4] = WHITE;
        x += 6;
        s++;
    }
    for (; *s; x += (*s == 'I' ? 2 : *s == 'T' ? 8 : 7) + 2, s++) letter(c, *s, (float)x, (float)y, 7, 8, 2, WHITE);
}

static void block(uint32_t *px, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) px[(y + j) * W + x + i] = WHITE;
}

enum { DIG_W = 12, DIG_H = 18, DIG_T = 4, DIG_GAP = 2, DOT = 4, DIG_X = 164 /* their right edge */, DIG_Y = 60, NAME_X = 170, UNIT_Y = 70 };

/* digits: the number, with hard edges: fewer bytes, sooner on the HUD. name: its name and unit. */
static void draw_value(const hud_value_text *t, int digits, int name, uint32_t *px)
{
    canvas c;
    const char *s;
    int i, x = DIG_X + DIG_GAP;
    c.px = px; c.w = W; c.h = H; c.y0 = 0;
    memset(px, 0, sizeof g_px);
    if (digits) {
        for (s = t->digits; *s; s++) if (*s != '-') x -= (*s == '.' ? DOT : DIG_W) + DIG_GAP;
        s = t->digits;
        if (*s == '-') { block(px, x - DIG_GAP - DOT - 3, DIG_Y + (DIG_H - DIG_T) / 2, DOT + 3, DIG_T); s++; }
        for (; *s; s++) {
            if (*s == '.') { block(px, x, DIG_Y + DIG_H - DOT, DOT, DOT); x += DOT + DIG_GAP; }
            else { glyph(&c, *s, (float)x, DIG_Y, DIG_W, DIG_H, DIG_T, WHITE); x += DIG_W + DIG_GAP; }
        }
        for (i = DIG_Y * W; i < (DIG_Y + DIG_H) * W; i++) px[i] = (px[i] >> 8 & 255) > 110 ? WHITE : 0;
    }
    if (name) { words(&c, t->name, NAME_X, DIG_Y); words(&c, t->unit, NAME_X, UNIT_Y); }
    solid(px);
}

void hud_band_prepare(const hud_band_zones *z)
{
    int i;
    if (!k_art.have) {
        pt p[MAXPT];
        float len;
        int n = band_path(p, UNDER, &len);
        for (i = 0; i < PIXELS; i++) {
            float d = nearest(p, n, 0, (float)(i % W) + .5f, (float)(i / W) + .5f, &k_art.at[i]);
            d = unit(3 - d + .5f) * unit(k_art.at[i] + .5f);
            k_art.edge[i] = d < SNAP ? 0 : d > 1 - SNAP ? 255 : (uint8_t)(d * 255 + .5f);
        }
        prepare_sign();
    }
    if (!k_art.have || z->yellow != k_art.yellow || z->red != k_art.red) {   /* the shift point changes no artwork */
        draw_art(z, g_px);
        code(g_px, NULL, 0, 0, 0, 0, &k_art.still, HUD_BAND_STILL);
        k_art.yellow = z->yellow;
        k_art.red = z->red;
    }
    k_art.have = 1;
}

/* The whole HUD picture as the terminal lays the surfaces over each other. */
static void lay(uint32_t *px, const uint32_t *over)
{
    int i, s;
    for (i = 0; i < PIXELS; i++) {
        uint32_t a = over[i] >> 24, out = 0;
        if (!a) continue;
        for (s = 0; s < 24; s += 8) out |= ((over[i] >> s & 255) * a + (px[i] >> s & 255) * (255 - a) + 127) / 255 << s;
        px[i] = out | 0xFF000000u;
    }
}

void hud_band_compose(const hud_band_zones *z, const hud_band_values *v, uint32_t *px)
{
    static uint32_t one[PIXELS];
    int lit = hud_band_lights(z, v->rpm), left = band_left(v->rpm);
    hud_band_prepare(z);
    memset(px, 0, sizeof one);
    draw_gear(v->gear, one); lay(px, one);
    draw_fill(FOOT, left, 0, one); lay(px, one);
    draw_fill(LEVEL, left, lit, one); lay(px, one);
    draw_art(z, one); lay(px, one);
}

void hud_band_compose_area(const hud_band_zones *z, const hud_band_side *s, uint32_t *px)
{
    static uint32_t one[PIXELS];
    hud_band_prepare(z);
    if (s->limit > 0) {
        draw_dist(dist_px(s->dist_m, s->show_m), one); lay(px, one);
        draw_sign(s->limit, s->orange, one); lay(px, one);
    } else if (s->value.digits[0]) { draw_value(&s->value, 1, 1, one); lay(px, one); }
}

/* ---- sending ---- */

unsigned hud_band_depth(int level)
{
    static const unsigned depth[HUD_BAND_LEVELS] = { 2, 3, 5 };
    return depth[level < 1 ? 0 : level > HUD_BAND_LEVELS ? HUD_BAND_LEVELS - 1 : level - 1];
}

void hud_band_init(hud_band *d) { memset(d, 0, sizeof *d); d->area = -1; }

void hud_band_forget(hud_band *d)
{
    d->step = d->have = 0;
    d->area = -1;
    memset(d->len, 0, sizeof d->len);
}

static int room_of(const hud_band *d, int most)
{
    int room = d->part && d->part < most ? d->part : most;
    return (room - 10) / 8 * 8;
}

static int hide_area(hud_batch *b, hud_band *d);

static int part_of(hud_batch *b, int k, const coded *c, int part, int parts, uint8_t *o, int n)
{
    if (hud_bitmap_part(b, k_surface[k].handle, k_surface[k].dx + c->x, k_surface[k].dy + c->y, part, parts, o, n)) return -1;
    o[6] = 0x81;   /* cut: the size in front of the pixels */
    return 0;
}

/* The artwork goes out piece by piece. 1: all of it is out. */
static int art_piece(hud_batch *b, hud_band *d)
{
    const coded *c = &k_art.still;
    int room = room_of(d, HUD_BAND_PIECE), at = d->chunk * room, n = c->n - at < room ? c->n - at : room;
    uint8_t *o = d->still + d->chunk * (room + 10);
    memcpy(o + 10, c->data + at, (size_t)n);
    if (part_of(b, ART, c, ++d->chunk, (c->n + room - 1) / room, o, n)) return -1;
    return at + n == c->n;
}

typedef struct { int n, k[4]; coded c[4]; } changes;

/* Draws a small picture; it joins the changes when it differs from the one on the HUD. lit: the lights, for LEVEL. */
static int change(hud_band *d, changes *l, int k, int value, int lit)
{
    coded *c = &l->c[l->n];
    if (k == GEAR) draw_gear(value, g_px);
    else draw_fill(k, value, lit, g_px);
    if (code(g_px, k == GEAR ? NULL : g_alt, k_surface[k].x, k_surface[k].y, k_surface[k].w, k_surface[k].h, c, HUD_BAND_BYTES)) return -1;
    if (d->len[k] == c->n && !memcmp(d->last[k], c->data, (size_t)c->n)) return 0;
    l->k[l->n++] = k;
    return 0;
}

static int see(hud_batch *b, int k, int on) { return hud_set_visibility(b, k_surface[k].handle, on); }

/* The changed pictures, in this order, each in one call. The terminal writes even the first part of a picture into its surface at once, and any
   other redraw may show it (emulator, 2026-12-23): a picture in parts, or several made to finish together, can blink. So nothing visible is ever
   sent in parts (but with --part-bytes), and run_step orders the pictures so that the HUD is true after each of them. */
static int send_changes(hud_batch *b, hud_band *d, const changes *l)
{
    int i, j, at;
    for (i = 0; i < l->n; i++) {
        const coded *c = &l->c[i];
        int k = l->k[i], room = room_of(d, HUD_MAX_BITMAP), parts = (c->n + room - 1) / room;
        uint8_t *o = d->out[k][d->slot[k]];
        for (j = 0, at = 0; j < parts; j++, at += room, o += room + 10) {
            int take = c->n - at < room ? c->n - at : room;
            memcpy(o + 10, c->data + at, (size_t)take);
            if (part_of(b, k, c, j + 1, parts, o, take)) return -1;
        }
        memcpy(d->last[k], c->data, (size_t)c->n);
        d->len[k] = c->n;
        d->slot[k] = (d->slot[k] + 1) % HUD_BAND_SLOTS;
    }
    return 0;
}

/* The bar with its lights: one picture; two when it jumps over the 2: up the bend first, down the straight part first, so it passes the 2 and never has a hole. */
static int change_revs(hud_band *d, changes *l, int left, int lit, int down)
{
    return change(d, l, down ? LEVEL : FOOT, left, lit) | change(d, l, down ? FOOT : LEVEL, left, lit);
}

/* The first picture comes up as one: everything is sent while frame 38 is closed. */
static int start_step(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now)
{
    static changes l;
    int bad = 0, r;
    l.n = 0;
    switch (d->step) {
    case 0:
        d->start = *v;
        bad = hud_set_visibility(b, HUD_BAND_FRAME, 0);
        d->chunk = 0;
        d->step = 1;
        /* fall through */
    case 1:
        r = art_piece(b, d);
        if (r > 0) d->step = 2;
        return bad || r < 0 ? -1 : 0;
    case 2:
        d->left = band_left(d->start.rpm);
        d->lit = hud_band_lights(z, d->start.rpm);
        d->shown = d->lit > 0;
        d->flash_ms = now;
        bad = change_revs(d, &l, d->left, d->lit, 0) || send_changes(b, d, &l) ||
              see(b, ART, 1) || see(b, LEVEL, 1) || see(b, FOOT, 1) || see(b, GEAR, 1);
        d->step = 3;
        return bad ? -1 : 0;
    default:
        d->gear = d->start.gear;
        bad = change(d, &l, GEAR, d->gear, 0) || send_changes(b, d, &l) || hud_set_visibility(b, HUD_BAND_FRAME, 1);
        d->step = 4;
        d->have = 1;
        return bad ? -1 : 0;
    }
}

static int run_step(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now, int debt)
{
    static changes l;
    int left = band_left(v->rpm), lit = hud_band_lights(z, v->rpm), show, lights, event, revs, bad = 0;
    uint32_t flash = d->flash_ms;
    if (d->lit == 10 && v->rpm >= z->limit - HUD_BAND_LIMIT_BACK) lit = 10;
    if (lit == 10 && d->lit != 10) flash = now;
    show = lit == 10 ? !((now - flash) / HUD_BAND_FLASH_MS & 1) : lit > 0;
    lights = show != d->shown || lit != d->lit;
    event = v->gear != d->gear || lights;
    revs = left != d->left && (lit != d->lit || (!d->hold && (event || now - d->sent_ms >= HUD_BAND_GAP_MS)));   /* lights and bar change as one */
    if (event ? debt > HUD_BAND_EVENT_MS : !revs || debt > HUD_BAND_REVS_MS) return 0;
    l.n = 0;
    if (!revs) left = d->left;
    if (revs || lights) bad |= change_revs(d, &l, left, show ? lit : 0, left > d->left);
    if (v->gear != d->gear) bad |= change(d, &l, GEAR, v->gear, 0);
    bad |= send_changes(b, d, &l);
    d->left = left;
    d->gear = v->gear;
    d->shown = show;
    d->lit = lit;
    d->flash_ms = flash;
    return bad ? -1 : 0;
}

/* Every byte sent is a debt, paid off at the budget's rate. */
static int debt_of(const hud_band *d, uint32_t now) { return d->sent_ms ? (int32_t)(d->paid_ms - now) : 0; }

static int pay(const hud_batch *b, unsigned was, hud_band *d, uint32_t now)
{
    uint32_t cost = 0;
    unsigned i;
    for (i = was; i < b->n; i++) cost += b->call[i].len;
    if (debt_of(d, now) <= 0) d->paid_ms = now;
    d->paid_ms += cost * 1000 / HUD_BAND_BYTES_PER_S;
    return (int)(b->n - was);
}

int hud_band_frame(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_values *v, uint32_t now_ms)
{
    unsigned was = b->n;
    int debt = debt_of(d, now_ms), bad;
    hud_band_prepare(z);
    if (d->step < 4) {
        if (d->step && debt > HUD_BAND_REVS_MS) return 0;
        bad = start_step(b, d, z, v, now_ms);
    } else bad = run_step(b, d, z, v, now_ms, debt);
    if (bad) { b->n = was; hud_band_forget(d); return -1; }
    if (b->n == was) return 0;
    bad = pay(b, was, d, now_ms);
    d->sent_ms = now_ms ? now_ms : 1;
    return bad;
}

int hud_band_clear(hud_batch *b, hud_band *d)
{
    int k, area = d->area, bad = 0;
    if (area == 1) { bad = hide_area(b, d); area = 0; }   /* the value belongs to the band and is never there without it; the camera warning stays */
    bad |= hud_set_visibility(b, HUD_BAND_FRAME, 0);
    for (k = 0; k < BAND_SURFACES; k++) bad |= see(b, k, 0);
    for (k = 0; k < BAND_SURFACES; k++) bad |= hud_remove_all(b, k_surface[k].handle);
    b->together = b->n;
    hud_band_forget(d);
    d->area = area;
    return bad ? -1 : 0;
}

/* ---- the area: two surfaces of frame 23, so it also shows without the band ---- */

static int send_area(hud_batch *b, hud_band *d, int k);

/* Only our surfaces, never frame 23: it is the factory nav container, and what else hides with it is not known. With the name on 25, black there first:
   25 covers all of the value, so digits and name go in that one call. The camera's bar goes before the camera. What was loaded into a hidden 25 stays there. */
static int hide_area(hud_batch *b, hud_band *d)
{
    int i, bad = 0;
    unsigned was = b->n;
    if (d->named) {
        for (i = 0; i < PIXELS; i++) g_px[i] = 0xFF000000u;
        bad = send_area(b, d, SIGN);
    }
    d->area = d->named = 0;
    bad |= see(b, DIST, 0) | see(b, SIGN, 0);
    b->together = b->n - was;
    return bad;
}

/* The picture in g_px, into the whole box of surface k, in one call. */
static int send_area(hud_batch *b, hud_band *d, int k)
{
    static coded c;
    uint8_t *o = d->area_out[d->area_slot];
    if (code(g_px, NULL, k_surface[k].x, k_surface[k].y, k_surface[k].w, k_surface[k].h, &c, HUD_MAX_BITMAP - 10)) return -1;
    memcpy(o + 10, c.data, (size_t)c.n);
    d->area_slot = (d->area_slot + 1) % HUD_BAND_SLOTS;
    return part_of(b, k, &c, 1, 1, o, c.n);
}

static int send_dist(hud_batch *b, hud_band *d, int lit)
{
    draw_dist(lit, g_px);
    d->cam_px = lit;
    return send_area(b, d, DIST);
}

static int send_digits(hud_batch *b, hud_band *d, const hud_value_text *t, int name)
{
    draw_value(t, 1, name, g_px);
    d->text = *t;
    d->full = name;
    return send_area(b, d, DIST);
}

/* The camera and its limit go into the hidden 25 in pieces. 1: all of it is there already. */
static int load_cam(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_side *s, int key)
{
    static coded sign;
    int room = room_of(d, HUD_BAND_PIECE), at, n;
    uint8_t *o;
    if (key != d->cam_key) {
        hud_band_prepare(z);
        draw_sign(s->limit, s->orange, g_px);
        if (code(g_px, NULL, k_surface[SIGN].x, k_surface[SIGN].y, k_surface[SIGN].w, k_surface[SIGN].h, &sign, HUD_BAND_CAM_STILL)) return -1;
        d->cam_key = key;
        d->cam_chunk = 0;
    }
    at = d->cam_chunk * room;
    if (at >= sign.n) return 1;
    n = sign.n - at < room ? sign.n - at : room;
    o = d->cam_still + d->cam_chunk * (room + 10);
    memcpy(o + 10, sign.data + at, (size_t)n);
    return part_of(b, SIGN, &sign, ++d->cam_chunk, (sign.n + room - 1) / room, o, n);
}

static int cam_key(const hud_band_side *s) { return s->limit > 0 ? s->limit * 2 + !!s->orange : 0; }
static int same_name(const hud_band *d, const hud_value_text *t) { return !strcmp(d->text.name, t->name) && !strcmp(d->text.unit, t->unit); }

/* One step towards s. Every call leaves the HUD whole: 24 takes over the name before 25 is hidden, and the camera's black covers 24. */
static int area_step(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_side *s, uint32_t now, int debt)
{
    int key = cam_key(s), has = s->value.digits[0] != 0, lit = dist_px(s->dist_m, s->show_m), r;
    int wait = debt > HUD_BAND_EVENT_MS || (d->area_ms && now - d->area_ms < HUD_BAND_CAM_GAP_MS);
    if (d->area < 0 || (d->area == 2 && key != d->cam_key && !has) ||                         /* not known what is on the HUD; gone, or another camera */
        (d->area == 1 && (!has || !same_name(d, &s->value) || (key && !d->named && d->full && now - d->load_ms > HUD_BAND_FROZEN_MS)))) {
        if (d->area) { if (d->area != 1) d->cam_key = 0; return hide_area(b, d); }
    }
    if (wait) return 0;
    if (d->area == 2 && key != d->cam_key) {                                                  /* the value again, under the cover */
        d->area = 1;
        d->named = d->cam_key = 0;
        d->load_ms = now;
        return send_digits(b, d, &s->value, 1) | see(b, SIGN, 0);
    }
    if (key) {
        if (d->area == 2) return lit != d->cam_px ? send_dist(b, d, lit) : 0;
        if (d->area == 1 && d->named) {                                                       /* 25 is needed for the camera */
            hud_value_text t = d->text;
            r = d->full ? 0 : send_digits(b, d, &t, 1);
            d->named = 0;
            d->load_ms = now;
            return r | see(b, SIGN, 0);
        }
        if (d->area == 1 && !d->cam_key) d->load_ms = now;
        r = load_cam(b, d, z, s, key);
        if (r <= 0) return r;
        if (d->area == 1) { r = see(b, SIGN, 1) | send_dist(b, d, lit); b->together = 2; }
        else { r = send_dist(b, d, lit) | hud_set_visibility(b, HUD_BAND_FRAME2, 1) | see(b, SIGN, 1) | see(b, DIST, 1); b->together = 3; }
        d->area = 2;
        return r;
    }
    d->cam_key = 0;
    if (!has) return 0;
    if (!d->area) {
        d->area = 1;
        b->together = 2;
        return send_digits(b, d, &s->value, 1) | see(b, DIST, 1) | hud_set_visibility(b, HUD_BAND_FRAME2, 1);
    }
    if (!d->named) {
        d->named = 1;
        draw_value(&d->text, 0, 1, g_px);
        return send_area(b, d, SIGN) | see(b, SIGN, 1);
    }
    if (!strcmp(d->text.digits, s->value.digits) || d->hold || debt > HUD_BAND_REVS_MS) return 0;
    return send_digits(b, d, &s->value, 0);
}

int hud_band_area(hud_batch *b, hud_band *d, const hud_band_zones *z, const hud_band_side *s, uint32_t now_ms)
{
    unsigned was = b->n;
    int moves = hud_band_area_moves(d, s);
    if (area_step(b, d, z, s, now_ms, debt_of(d, now_ms))) { b->n = was; b->together = 0; d->area = -1; return -1; }
    if (b->n == was) return 0;
    if (moves) d->area_ms = now_ms ? now_ms : 1;
    was = (unsigned)pay(b, was, d, now_ms);
    if (!d->sent_ms) d->sent_ms = now_ms ? now_ms : 1;
    return (int)was;
}

int hud_band_area_moves(const hud_band *d, const hud_band_side *s)
{
    if (d->area < 0 || d->area == 2 || cam_key(s)) return 1;
    return s->value.digits[0] ? !d->area || !d->named || !same_name(d, &s->value) : d->area;
}

int hud_band_event(const hud_band *d, const hud_band_zones *z, const hud_band_values *v)
{
    return d->step < 4 || v->gear != d->gear || d->lit == 10 || hud_band_lights(z, v->rpm) != d->lit;
}

int hud_band_area_clear(hud_batch *b, hud_band *d)
{
    int bad = hide_area(b, d) | hud_remove_all(b, k_surface[SIGN].handle) | hud_remove_all(b, k_surface[DIST].handle);
    d->cam_key = 0;
    b->together = b->n;
    return bad ? -1 : 0;
}
