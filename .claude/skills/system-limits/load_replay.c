/* Load replay: feeds a recorded CDS RPM trace through the real hud_strip + hud_sender code with a simulated HUD
 * (every call answers after RTT ms, op D) and prints what a change costs on the MOST pipe.
 *
 *   load_replay STEP RTT TRACE [HYST]
 *     STEP  readout step in rpm (the build uses 50: hud_rpm_shown)
 *     RTT   ms per call answer (car: ~250)
 *     TRACE "ms rpm" lines (see SKILL.md for the extractor)
 *     HYST  0, or: the readout moves only when the eased rpm is >= HYST away from the shown value
 *
 * Only the key decides when a frame is sent, so the frame and call counts are right for any STEP; the digits drawn
 * inside the frame still come from hud_rpm_shown (same call count). The car's worker loop, window 32, pipelined,
 * buffers 31/32, split layout, palette 3,4,3,4,3,4,4. Engine-on samples only (rpm >= 500). */
#include "hud_strip.h"
#include "hud_sender.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_SAMPLES = 400000 };

typedef struct { uint16_t fkt; uint8_t p[2]; uint32_t due; } answer;
static answer q[4096];
static int nq, rtt = 250;
static uint32_t now;
static unsigned long calls, bytes;

static int sim_send(void *u, const hud_call *c)
{
    (void)u;
    if (nq >= (int)(sizeof q / sizeof q[0])) return -1;
    q[nq].fkt = c->fkt;
    memcpy(q[nq].p, c->p, 2);
    q[nq].due = now + (uint32_t)rtt;
    nq++;
    calls++;
    bytes += c->len;
    return 0;
}

int main(int argc, char **argv)
{
    static uint32_t T[MAX_SAMPLES];
    static double R[MAX_SAMPLES];
    hud_profile p; hud_geom g; hud_handles h; hud_palette pal; hud_sender s; hud_anim a; hud_batch b;
    hud_strip_key k, last;
    int step, hyst = 0, n = 0, i = 0, have = 0, shown = 0, shown_rpm = -1, last_rd = -99, last_dir = 0, pending = 0;
    unsigned long frames = 0, changes = 0, reversals = 0, wait_sum = 0, wait_n = 0, active_ms = 0;
    unsigned max_flight = 0;
    uint32_t pend_at = 0;
    double raw = 0;
    FILE *f;
    if (argc < 4) { fputs("usage: load_replay STEP RTT TRACE [HYST]\n", stderr); return 2; }
    step = atoi(argv[1]);
    rtt = atoi(argv[2]);
    if (argc > 4) hyst = atoi(argv[4]);
    if (step < 1 || !(f = fopen(argv[3], "r"))) { fputs("bad STEP or TRACE\n", stderr); return 2; }
    while (n < MAX_SAMPLES && fscanf(f, "%u %lf", &T[n], &R[n]) == 2) n++;
    fclose(f);
    if (n < 2) return 2;

    hud_profile_b58(&p);
    hud_geom_split(&g, 120, 72);
    hud_handles_default(&h);
    h.buf[0] = 31; h.buf[1] = 32;
    hud_palette_default(&pal);
    pal.base_off = pal.yellow_off = pal.red_off = 3;
    pal.base_on = pal.yellow_on = pal.red_on = pal.ink = 4;
    hud_sender_init(&s, sim_send, NULL);
    hud_sender_set_window(&s, 32);
    hud_sender_set_pipeline(&s, 1);
    hud_anim_reset(&a);

    for (now = T[0]; now < T[n - 1]; now += 10) {
        int j;
        while (i < n && T[i] <= now) raw = R[i++];
        if (raw < 500) continue;
        active_ms += 10;
        hud_anim_step(&a, raw, now);
        a.gear = 3;
        for (j = 0; j < nq;)
            if (q[j].due <= now) {
                answer x = q[j];
                memmove(&q[j], &q[j + 1], (size_t)(nq - j - 1) * sizeof q[0]);
                nq--;
                hud_sender_answer(&s, x.fkt, 0xD, x.p, 2, now);
            } else j++;
        hud_sender_tick(&s, now);
        if ((unsigned)nq > max_flight) max_flight = (unsigned)nq;
        k = hud_strip_key_of(&p, &g, &a);
        {
            int qz = (int)(a.rpm / step + 0.5) * step;
            if (shown_rpm < 0 || !hyst || fabs(a.rpm - shown_rpm) >= hyst) shown_rpm = qz;
            k.rpm = shown_rpm;
        }
        if (have && !hud_strip_key_equal(&k, &last) && !pending) { pending = 1; pend_at = now; }
        if (!hud_sender_ready(&s)) continue;
        if (have && hud_strip_key_equal(&k, &last)) continue;
        hud_batch_init(&b);
        if (hud_strip_frame(&b, &p, &pal, &g, &h, &a, &shown) > 0) { hud_sender_submit(&s, &b, now); frames++; }
        if (pending) { wait_sum += now - pend_at; wait_n++; pending = 0; }
        if (k.rpm != last_rd) {
            int d = k.rpm > last_rd ? 1 : -1;
            if (last_dir && d != last_dir && abs(k.rpm - last_rd) <= step) reversals++;
            last_dir = d;
            changes++;
        }
        last_rd = k.rpm;
        last = k;
        have = 1;
    }
    {
        double sec = active_ms / 1000.0;
        printf("step %d hyst %d rtt %d: engine-on %.0f s | frames %.2f/s | calls %.1f/s | %.0f B/s | readout changes "
               "%.2f/s, back-and-forth %.0f%% | max in flight %u | wait for a free pipe %.0f ms | errors %u timeouts %u\n",
               step, hyst, rtt, sec, frames / sec, calls / sec, bytes / sec, changes / sec,
               100.0 * reversals / (changes ? changes : 1), max_flight, wait_n ? (double)wait_sum / wait_n : 0.0,
               s.st.errors, s.st.timeouts);
    }
    return 0;
}
