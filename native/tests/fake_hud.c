/* hud_most.h without a car: a HUD that takes every call and answers it at once. For the worker's own loop (test_hud_worker.py, check_value). */
#include "hud_most.h"

static hud_answer g_ring[256];
static unsigned g_head, g_tail;

void hud_most_set_instance(uint8_t inst) { (void)inst; }
enum hud_most_rc hud_most_open(int timeout_ms) { (void)timeout_ms; return HUD_MOST_UP; }
int hud_most_send(void *u, const hud_call *c)
{
    hud_answer *a = &g_ring[g_head++ % 256];
    (void)u;
    a->fkt = c->fkt;
    a->op = 0xD;
    a->n = 2;
    a->p[0] = 0;
    a->p[1] = hud_call_bytes(c)[1];
    return 0;
}
int hud_most_poll(hud_answer *out, int max)
{
    int n = 0;
    while (n < max && g_tail != g_head) out[n++] = g_ring[g_tail++ % 256];
    return n;
}
int hud_most_alive(void) { return 0; }
uint16_t hud_most_host(void) { return 0x0101; }
void hud_most_close(void) { }
