/* Load replay of the colour M band (hud_band.c, ImageAddBitmap): the recorded CDS RPM trace through the real drawing and
 * sender code with a simulated HUD.
 *   band_replay RTT TRACE [PART [LEVEL [VALUE [READ]]]]     (the rate limits are the build's: HUD_BAND_GAP_MS, HUD_BAND_BYTES_PER_S)
 *     RTT   ms per call answer (polygons on the car: ~250; pictures on other cars: 320-490; ours unknown)
 *     PART  bytes a call carries at most (--part-bytes), 0 = as large as they get;  LEVEL  --smooth 1..3
 *     VALUE 0 none, 1 boost in bar, 2 in psi: a made-up boost that follows the revs, read every READ ms (260; the car answered in ~78 ms
 *           on 2026-12-24, and the app reads at most every 100 ms), in the worker's order
 * Pictures go one after another at 7.7 KB/s, then take RTT (car run 10).
 * TRACE: "ms rpm [gear]" lines; without a gear it stays in 3rd. Drawing time is this computer's, not the head unit's. */
#include "hud_band.h"
#include "hud_scene.h"
#include "hud_sender.h"
#include "hud_strip.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { MAX_SAMPLES = 400000 };
typedef struct { uint16_t fkt; uint8_t p[2]; uint32_t due, at; int value; } answer;
static answer q[4096];
static int nq, rtt;
static uint32_t now, free_at, tag_at;
static int tag_value;
static double age[2];
static unsigned long aged[2];
static unsigned long calls, bytes, sec_bytes, sec_calls, top_bytes, top_calls;

static int sim_send(void *u, const hud_call *c)
{
    (void)u;
    if (nq >= (int)(sizeof q / sizeof q[0])) return -1;
    q[nq].fkt = c->fkt;
    memcpy(q[nq].p, c->p, 2);
    q[nq].at = tag_at;
    q[nq].value = tag_value;
    if (now > free_at) free_at = now;
    free_at += c->len * 1000u / 7700;
    q[nq++].due = free_at + (uint32_t)rtt;
    calls++; sec_calls++;
    bytes += c->len; sec_bytes += c->len;
    return 0;
}

int main(int argc, char **argv)
{
    static uint32_t T[MAX_SAMPLES];
    static double R[MAX_SAMPLES];
    static int G[MAX_SAMPLES];
    char line[128];
    static hud_band d;
    static hud_batch b;
    hud_band_zones z; hud_sender s; hud_anim a;
    int n = 0, i = 0;
    unsigned long pics = 0, active = 0;
    uint32_t sec = 0, next_read = 0, asked = 0;
    int kind = argc > 5 ? atoi(argv[5]) : 0, every = argc > 6 ? atoi(argv[6]) : 260;
    double boost = 0, was = 0;
    hud_value value;
    hud_band_side side;
    double raw = 0;
    clock_t t0 = 0, spent = 0;
    FILE *f;
    if (argc < 3 || !(f = fopen(argv[2], "r"))) { fputs("usage: band_replay RTT TRACE [PART [LEVEL [VALUE [READ]]]]\n", stderr); return 2; }
    rtt = atoi(argv[1]);
    while (n < MAX_SAMPLES && fgets(line, sizeof line, f)) {
        G[n] = 3;
        if (sscanf(line, "%u %lf %d", &T[n], &R[n], &G[n]) >= 2) n++;
    }
    fclose(f);
    if (n < 2) return 2;
    hud_band_zones_default(&z);
    hud_band_init(&d);
    d.part = argc > 3 ? atoi(argv[3]) : 0;
    hud_sender_init(&s, sim_send, NULL);
    hud_sender_set_window(&s, 16);
    hud_sender_set_depth(&s, hud_band_depth(argc > 4 ? atoi(argv[4]) : 1));
    hud_anim_reset(&a);
    hud_value_init(&value);
    hud_value_want(&value, kind ? VALUE_BOOST : VALUE_OFF, kind == 2);
    for (now = T[0]; now < T[n - 1]; now += 10) {
        hud_band_values v = { 0, 3 };
        int j;
        while (i < n && T[i] <= now) raw = R[i++];
        v.gear = i ? G[i - 1] : 3;
        if (raw < 500) continue;
        active += 10;
        if (now - sec >= 1000) {
            if (sec_bytes > top_bytes) top_bytes = sec_bytes;
            if (sec_calls > top_calls) top_calls = sec_calls;
            sec = now; sec_bytes = sec_calls = 0;
        }
        hud_anim_step(&a, raw, now);
        if (kind && now >= next_read) {   /* the answer to the last read, taken when it was asked; then the next read */
            struct value_frame vf = { VALUE_MAGIC, VALUE_BOOST, 0, VALUE_OK, 0 };
            double to = raw > was ? (raw > 3500 ? 145000 : (raw - 1200) * 60) : -60000;
            vf.milli = (int)boost;
            vf.sampled_ms = asked;
            if (asked) hud_value_feed(&value, &vf);
            boost += (to - boost) * (1 - pow(.6, every / 260.0));
            was = raw;
            asked = now;
            next_read = now + every;
        }
        for (j = 0; j < nq;)
            if (q[j].due <= now) {
                answer x = q[j];
                memmove(&q[j], &q[j + 1], (size_t)(nq - j - 1) * sizeof q[0]);
                nq--;
                if (x.fkt == 0xC05 && x.at) { age[x.value] += now - x.at; aged[x.value]++; }
                hud_sender_answer(&s, x.fkt, 0xD, x.p, 2, now);
            } else j++;
        hud_sender_tick(&s, now);
        if (!hud_sender_ready(&s)) continue;
        v.rpm = (int)raw;   /* as the worker does since the first drive: not eased */
        memset(&side, 0, sizeof side);
        hud_value_look(&value, 1, now, &side.value);
        if (!d.have) memset(&side.value, 0, sizeof side.value);
        hud_batch_init(&b);
        t0 = clock();
        d.hold = hud_sender_waiting_ms(&s, now) > HUD_BAND_HOLD_MS;
        {
            int moves = hud_band_area_moves(&d, &side), step;
            for (j = 0, step = 0; step < 4 && j <= 0; step++) {
                if (step & 1 ? step == 1 && !hud_band_event(&d, &z, &v) : moves != !step) continue;
                tag_value = !(step & 1);
                tag_at = tag_value ? value.at : T[i ? i - 1 : 0];
                j = tag_value ? hud_band_area(&b, &d, &z, &side, now) : hud_band_frame(&b, &d, &z, &v, now);
            }
        }
        spent += clock() - t0;
        if (j <= 0) continue;
        hud_sender_submit(&s, &b, now);
        pics++;
    }
    printf("rtt %d part %d: engine-on %.0f s | pictures %.2f/s | calls %.1f/s (worst second %lu) | %.0f B/s (worst %lu) | "
           "draw %.2f ms a picture here | on the HUD: revs %.0f ms old, value %.0f ms | errors %u timeouts %u\n", rtt, d.part, active / 1000.0, pics * 1000.0 / active,
           calls * 1000.0 / active, top_calls, bytes * 1000.0 / active, top_bytes, spent * 1000.0 / CLOCKS_PER_SEC / (pics ? pics : 1),
           aged[0] ? age[0] / aged[0] : 0, aged[1] ? age[1] / aged[1] : 0,
           s.st.errors, s.st.timeouts);
    return 0;
}
