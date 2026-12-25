/* Reads every HUD value once a second and prints the raw replies: to compare the formulas with an independent reading on a parked car.
 *   value_probe [SECONDS [HOST [PORT]]]      seconds per value (default 60); HOST: a direct gateway, else the MOST tunnel
 * The requests are the app's own (engine_value.c), then the standard values beside them. Only OBD 01 and UDS 22; writes nothing.
 * Not while the app's own reader runs: untick Show Sport Bar and Show camera warning first. */
#include "diag_link.h"
#include "engine_value.h"
#include "gauge_core.h"

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t t0;

static int ask(struct diag_link *l, const struct ev_request *q, unsigned *neg, unsigned char *r)
{
    uint64_t at = bd_mono_ms();
    int i, rc = diag_link_request(l, q->ecu, q->uds, q->n, q->prefix, q->pn, r, 16, 250, neg);
    printf("%7.2f  %02X <", (at - t0) / 1000.0, q->ecu);
    for (i = 0; i < q->n; i++) printf(" %02X", q->uds[i]);
    printf("  >");
    if (rc > 0) for (i = 0; i < rc; i++) printf(" %02X", r[i]);
    else printf(rc == -2 ? " refused %02X" : " no answer (%d)", rc == -2 ? (int)*neg : rc);
    printf("  %u ms", (unsigned)(bd_mono_ms() - at));
    if (rc == -1) { diag_link_drop(l); rc = -3; }
    return rc;
}

int main(int argc, char **argv)
{
    static const char *const name[VALUE_KINDS] = { "", "Boost", "AFR", "Intake air", "Coolant", "Oil", "Transmission" };
    static const unsigned char beside[] = { 0x4F, 0x33, 0x0B, 0x34, 0x24, 0x0C };
    unsigned long secs = argc > 1 ? strtoul(argv[1], 0, 10) : 60;
    struct diag_link_cfg cfg = { argc > 2 ? argv[2] : 0, argc > 3 ? (unsigned)atoi(argv[3]) : 6801, argc > 2 ? DIAG_HSFZ : DIAG_MOST, DIAG_LOOP, "shiftdeck", 1 };
    struct diag_link link;
    struct ev_poll p;
    unsigned char r[16];
    unsigned neg;
    int kind, up = 0;
    unsigned i;
    uint64_t end;
    if (secs < 1 || secs > 120) return 2;
    setvbuf(stdout, 0, _IOLBF, 0);
    diag_link_signals();
    diag_link_init(&link, &cfg);
    t0 = bd_mono_ms();
    ev_init(&p);
    while (diag_running && bd_mono_ms() - t0 < 30000 && !(up = diag_link_up(&link))) { diag_link_tick(&link); poll(0, 0, 100); }
    if (!up) { puts("no link to the car"); diag_link_close(&link); return 1; }
    for (kind = 1; kind < VALUE_KINDS && diag_running && !diag_link_lost(&link); kind++) {
        printf("== %s\n", name[kind]);
        ev_want(&p, 0, kind);
        for (end = bd_mono_ms() + secs * 1000; bd_mono_ms() < end && diag_running && !diag_link_lost(&link);) {
            struct ev_request q;
            struct ev_result out;
            int rc;
            diag_link_tick(&link);
            if (!diag_link_up(&link) || !ev_next(&p, bd_mono_ms(), &q)) { if (p.missing >> kind & 1) break; poll(0, 0, 100); continue; }
            rc = ask(&link, &q, &neg, r);
            ev_answer(&p, &q, rc, neg, r, &out);
            if (out.have_value) printf(out.value.state == VALUE_OK ? "  = %.3f" : out.value.state == VALUE_NO_READING ? "  = no reading" : "  = not on this car", out.value.milli / (kind == VALUE_BOOST ? 100000. : 1000.));
            putchar('\n');
            if (out.have_value) poll(0, 0, 750);
        }
    }
    puts("== Beside them: the standard values (01 ..), five times");
    for (i = 0; i < 5 * sizeof beside && diag_running && !diag_link_lost(&link); i++) {
        struct ev_request q = { 0x12, 2, { 1, 0, 0 }, 2, { 0x41, 0, 0 } };
        diag_link_tick(&link);
        q.uds[1] = q.prefix[1] = beside[i % sizeof beside];
        if (diag_link_up(&link)) { ask(&link, &q, &neg, r); putchar('\n'); }
        poll(0, 0, 250);
    }
    puts("done");
    diag_link_close(&link);
    return 0;
}
