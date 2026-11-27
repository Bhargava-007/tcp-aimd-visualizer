#ifndef AIMD_H
#define AIMD_H

#include <stdint.h>

/* Pure AIMD congestion control state machine (cwnd and ssthresh in MSS units). */
struct aimd_state {
    double cwnd;
    double ssthresh;
    uint32_t mss;
};

/* Initialize AIMD state with initial cwnd, ssthresh (in MSS), and MSS bytes. */
void aimd_init(struct aimd_state *st, double init_cwnd, double init_ssthresh,
               uint32_t mss);

/* Update cwnd on receipt of a new (non-duplicate) ACK. */
void aimd_on_ack(struct aimd_state *st);

/* Fast retransmit / 3 dup-ACK loss: ssthresh = max(cwnd/2, 2), cwnd = ssthresh. */
void aimd_on_dupack_loss(struct aimd_state *st);

/* RTO timeout: ssthresh = max(cwnd/2, 2), cwnd = 1. */
void aimd_on_timeout(struct aimd_state *st);

/* Current cwnd in bytes (floored to whole bytes, minimum 1 MSS). */
uint64_t aimd_cwnd_bytes(const struct aimd_state *st);

#endif /* AIMD_H */
