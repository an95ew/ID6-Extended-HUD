/* Sends a batch call by call, at most HUD_IN_FLIGHT awaiting an answer, and matches answers by
 * (function, handle). Transport-free: the caller gives it a send function and feeds answers and the clock.
 * Single-threaded; the MOST binding serializes access. */
#ifndef HUD_SENDER_H
#define HUD_SENDER_H

#include "hud_proto.h"

#include <stdint.h>

enum { HUD_ANSWER_TIMEOUT_MS = 1500, HUD_MAX_DEPTH = 5 };

typedef int (*hud_send_fn)(void *u, const hud_call *c);   /* 0 when handed to the transport */

typedef struct {
    unsigned batches, done, replaced, failed;
    unsigned calls, answers, errors, timeouts, strays;
    uint32_t last_batch_ms, max_batch_ms;
} hud_sender_stats;

typedef struct {
    hud_send_fn send;
    void *u;
    hud_batch cur, next;
    int have_cur, have_next;
    unsigned sent;                   /* calls of cur handed to the transport */
    unsigned answered;
    /* Pipelining (car run 6): once cur is all sent, the next batch starts while cur's answers are still coming; cur
       becomes a tail, of which only the count is left. */
    unsigned depth;                  /* batches that may overlap: 1 no pipelining */
    unsigned ntail;
    struct { unsigned n, answered; uint32_t started; uint8_t seq; } tail[HUD_MAX_DEPTH - 1];   /* oldest first */
    uint8_t seq;                     /* cur's number; a call in flight carries its batch's */
    struct { uint16_t fkt, handle; uint32_t at; uint8_t seq; } flight[HUD_MAX_IN_FLIGHT];
    unsigned nflight;
    unsigned window;                 /* calls awaiting an answer at most: HUD_IN_FLIGHT unless set */
    uint32_t started;
    hud_sender_stats st;
} hud_sender;

void hud_sender_init(hud_sender *s, hud_send_fn send, void *u);
/* Queues a batch. While one is in progress the newest waiting batch replaces the older one, so a slow
   HUD shows the latest frame instead of falling behind. */
void hud_sender_submit(hud_sender *s, const hud_batch *b, uint32_t now_ms);
/* An answer from the terminal. op 0xC (Result) counts as done, 0x9/0xF (error) as done with an error. */
void hud_sender_answer(hud_sender *s, uint16_t fkt, uint8_t op, const uint8_t *p, unsigned n, uint32_t now_ms);
/* Sends what the window allows and expires calls older than HUD_ANSWER_TIMEOUT_MS. */
void hud_sender_tick(hud_sender *s, uint32_t now_ms);
int hud_sender_idle(const hud_sender *s);
/* 1 when a new batch would start at once: idle, or (pipelining) the current batch is all sent and nothing waits. */
int hud_sender_ready(const hud_sender *s);
/* Off by default. On: at most two batches overlap, the older one only awaiting answers. The terminal works the calls
   in order (car run 6: a frame's answers come back together), so a frame's SwitchVisibility lands before the next
   frame clears the other buffer. */
void hud_sender_set_pipeline(hud_sender *s, int on);
/* 1..HUD_MAX_DEPTH batches overlap; 2 is what pipelining means everywhere else. More only for batches that need no second
   buffer (the M band's pictures): not tried on the car yet. */
void hud_sender_set_depth(hud_sender *s, unsigned n);
/* How long the oldest call has been waiting for its answer; 0: none is. Grows when the link is busy, whoever keeps it busy. */
uint32_t hud_sender_waiting_ms(const hud_sender *s, uint32_t now_ms);
/* 1..HUD_MAX_IN_FLIGHT. Run-5 logs: one call answers in ~260 ms whatever the window, so the window sets the throughput. */
void hud_sender_set_window(hud_sender *s, unsigned n);

#endif
