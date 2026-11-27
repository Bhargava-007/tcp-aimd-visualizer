#include "aimd.h"

static double max_d(double a, double b) {
    return a > b ? a : b;
}

void aimd_init(struct aimd_state *st, double init_cwnd, double init_ssthresh,
               uint32_t mss) {
    st->cwnd = init_cwnd >= 1.0 ? init_cwnd : 1.0;
    st->ssthresh = init_ssthresh >= 2.0 ? init_ssthresh : 2.0;
    st->mss = mss > 0 ? mss : 1200U;
}

void aimd_on_ack(struct aimd_state *st) {
    if (st->cwnd < st->ssthresh) {
        /* Slow start: +1 MSS per ACK (doubles per RTT). */
        st->cwnd += 1.0;
    } else {
        /* Congestion avoidance: +1 MSS per RTT (~ +1/cwnd per ACK). */
        st->cwnd += 1.0 / st->cwnd;
    }
}

void aimd_on_dupack_loss(struct aimd_state *st) {
    st->ssthresh = max_d(st->cwnd / 2.0, 2.0);
    st->cwnd = st->ssthresh;
}

void aimd_on_timeout(struct aimd_state *st) {
    st->ssthresh = max_d(st->cwnd / 2.0, 2.0);
    st->cwnd = 1.0;
}

uint64_t aimd_cwnd_bytes(const struct aimd_state *st) {
    double bytes = st->cwnd * (double)st->mss;
    if (bytes < (double)st->mss) {
        return (uint64_t)st->mss;
    }
    return (uint64_t)bytes;
}
