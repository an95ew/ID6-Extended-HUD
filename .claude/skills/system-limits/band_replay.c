/* Load replay of the colour M band (hud_band.c, ImageAddBitmap): the recorded CDS RPM trace through the real drawing and
 * sender code with a simulated HUD.
 *   band_replay RTT TRACE [PART [LEVEL]]     (the rate limits are the build's: HUD_BAND_GAP_MS, HUD_BAND_BYTES_PER_S)
 *     RTT   ms per call answer (polygons on the car: ~250; pictures on other cars: 320-490; ours unknown)
 *     PART  bytes a call carries at most (--part-bytes), 0 = as large as they get;  LEVEL  --smooth 1..3
 * Pictures go one after another at 7.7 KB/s, then take RTT (car run 10).
 * TRACE: "ms rpm [gear]" lines; without a gear it stays in 3rd. Drawing time is this computer's, not the head unit's. */
#include "hud_band.h"
#include "hud_scene.h"
#include "hud_sender.h"
#include "hud_strip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { MAX_SAMPLES = 400000 };
typedef struct { uint16_t fkt; uint8_t p[2]; uint32_t due; } answer;
static answer q[4096];
static int nq, rtt;
static uint32_t now, free_at;
static unsigned long calls, bytes, sec_bytes, sec_calls, top_bytes, top_calls;

static int sim_send(void *u, const hud_call *c)
{
    (void)u;
    if (nq >= (int)(sizeof q / sizeof q[0])) return -1;
    q[nq].fkt = c->fkt;
    memcpy(q[nq].p, c->p, 2);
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
    uint32_t sec = 0;
    double raw = 0;
    clock_t t0 = 0, spent = 0;
    FILE *f;
    if (argc < 3 || !(f = fopen(argv[2], "r"))) { fputs("usage: band_replay RTT TRACE [PART [LEVEL]]\n", stderr); return 2; }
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
    for (now = T[0]; now < T[n - 1]; now += 10) {
        hud_band_values v = { 0, 3, HUD_MODE_SPORT };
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
        for (j = 0; j < nq;)
            if (q[j].due <= now) {
                answer x = q[j];
                memmove(&q[j], &q[j + 1], (size_t)(nq - j - 1) * sizeof q[0]);
                nq--;
                hud_sender_answer(&s, x.fkt, 0xD, x.p, 2, now);
            } else j++;
        hud_sender_tick(&s, now);
        if (!hud_sender_ready(&s)) continue;
        v.rpm = (int)a.rpm;
        hud_batch_init(&b);
        t0 = clock();
        d.hold = hud_sender_waiting_ms(&s, now) > HUD_BAND_HOLD_MS;
        j = hud_band_frame(&b, &d, &z, &v, now);
        spent += clock() - t0;
        if (j <= 0) continue;
        hud_sender_submit(&s, &b, now);
        pics++;
    }
    printf("rtt %d part %d: engine-on %.0f s | pictures %.2f/s | calls %.1f/s (worst second %lu) | %.0f B/s (worst %lu) | "
           "draw %.2f ms a picture here | errors %u timeouts %u\n", rtt, d.part, active / 1000.0, pics * 1000.0 / active,
           calls * 1000.0 / active, top_calls, bytes * 1000.0 / active, top_bytes, spent * 1000.0 / CLOCKS_PER_SEC / (pics ? pics : 1),
           s.st.errors, s.st.timeouts);
    return 0;
}
