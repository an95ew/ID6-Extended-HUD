/* Smoothness model: how many frames reach the HUD while the revs move, and how far the picture trails the real revs.
 *
 *   depth_model DEPTH RTT TRACE [DT]
 *     DEPTH frames allowed in flight at once (build today: 2 = --pipeline with buffers 31/32)
 *     RTT   ms from a frame's start to its answers (car: ~250; a frame's answers come together)
 *     TRACE "ms rpm" lines from hud-cds.log (extractor in SKILL.md)
 *     DT    optional: feed the trace interpolated every DT ms, a stand-in for a faster CDS
 *
 * The window (calls in flight) isn't modelled: check DEPTH x calls per frame (7..12) <= window (32 proven).
 * Picture = the rpm of the newest answered frame (the model treats answered as visible; the car may differ, see SKILL.md).
 * "Moving" = the raw revs change by more than 400 rpm across +-3 samples (~0.6 s). Engine-on samples only. The model reads
 * ~30 % high against the car (depth 2: 8.4 vs 6.2 fps seen in run 6), so compare runs with each other, not with the car. */
#include "hud_strip.h"

#include <stdio.h>
#include <stdlib.h>

enum { MAX_SAMPLES = 400000, MAX_DEPTH = 64 };

int main(int argc, char **argv)
{
    static uint32_t T[MAX_SAMPLES];
    static double R[MAX_SAMPLES];
    hud_profile p; hud_geom g; hud_anim a; hud_strip_key k, last;
    uint32_t done[MAX_DEPTH], now, last_feed = 0, sample_at = 0;
    double drawn[MAX_DEPTH], raw = 0, vis = 0, mv_err = 0;
    int depth, rtt, dt = 0, n = 0, i = 0, nf = 0, have = 0;
    unsigned long frames = 0, act_ms = 0, mv_ms = 0, mv_frames = 0, lag_sum = 0;
    FILE *f;
    if (argc < 4) { fputs("usage: depth_model DEPTH RTT TRACE [DT]\n", stderr); return 2; }
    depth = atoi(argv[1]); rtt = atoi(argv[2]);
    if (argc > 4) dt = atoi(argv[4]);
    if (depth < 1 || depth > MAX_DEPTH || !(f = fopen(argv[3], "r"))) { fputs("bad DEPTH or TRACE\n", stderr); return 2; }
    while (n < MAX_SAMPLES && fscanf(f, "%u %lf", &T[n], &R[n]) == 2) n++;
    fclose(f);
    if (n < 8) return 2;
    hud_profile_b58(&p);
    hud_geom_split(&g, 120, 72);
    hud_anim_reset(&a);

    for (now = T[0]; now < T[n - 1]; now += 5) {
        int j, moving;
        while (i < n - 1 && T[i + 1] <= now) i++;
        if (dt) {
            if (now - last_feed >= (uint32_t)dt) {
                raw = R[i] + (R[i + 1] - R[i]) * (double)(now - T[i]) / (double)(T[i + 1] - T[i]);
                last_feed = sample_at = now;
            }
        } else if (T[i] != sample_at) { raw = R[i]; sample_at = T[i]; }
        if (raw < 500) continue;
        act_ms += 5;
        hud_anim_step(&a, raw, now);
        a.gear = 3;
        for (j = 0; j < nf;)
            if (done[j] <= now) { vis = drawn[j]; nf--; done[j] = done[nf]; drawn[j] = drawn[nf]; }
            else j++;
        moving = i >= 3 && i < n - 3 && (R[i + 3] - R[i - 3] > 400 || R[i - 3] - R[i + 3] > 400);
        if (moving) { mv_ms += 5; mv_err += a.rpm > vis ? a.rpm - vis : vis - a.rpm; }
        if (nf >= depth) continue;
        k = hud_strip_key_of(&p, &g, &a);
        if (have && hud_strip_key_equal(&k, &last)) continue;
        drawn[nf] = a.rpm;
        done[nf++] = now + (uint32_t)rtt;
        frames++;
        lag_sum += now + (uint32_t)rtt - sample_at;
        if (moving) mv_frames++;
        last = k;
        have = 1;
    }
    printf("depth %d rtt %d data %s: all %.1f fps | revs moving (%.0f s): %.1f fps, picture behind the revs by %.0f rpm "
           "| sample -> answer %.0f ms\n", depth, rtt, dt ? argv[4] : "cds", frames / (act_ms / 1000.0), mv_ms / 1000.0,
           mv_ms ? mv_frames / (mv_ms / 1000.0) : 0.0, mv_ms ? mv_err / (mv_ms / 5.0) : 0.0,
           frames ? (double)lag_sum / frames : 0.0);
    return 0;
}
