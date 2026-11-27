#include "aimd.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define ASSERT_TRUE(cond)                                                     \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            exit(EXIT_FAILURE);                                               \
        }                                                                     \
    } while (0)

#define ASSERT_NEAR(a, b, eps)                                                \
    do {                                                                      \
        double _a = (a);                                                      \
        double _b = (b);                                                      \
        if (fabs(_a - _b) > (eps)) {                                          \
            fprintf(stderr, "FAIL %s:%d: %.6f != %.6f (eps=%.6f)\n",          \
                    __FILE__, __LINE__, _a, _b, (eps));                       \
            exit(EXIT_FAILURE);                                               \
        }                                                                     \
    } while (0)

static void test_slow_start_growth(void) {
    struct aimd_state st;
    aimd_init(&st, 1.0, 16.0, 1200);
    ASSERT_NEAR(st.cwnd, 1.0, 1e-9);
    ASSERT_NEAR(st.ssthresh, 16.0, 1e-9);

    for (int i = 0; i < 5; i++) {
        aimd_on_ack(&st);
    }
    ASSERT_NEAR(st.cwnd, 6.0, 1e-9);
    ASSERT_TRUE(aimd_cwnd_bytes(&st) == 6 * 1200ULL);
}

static void test_congestion_avoidance_growth(void) {
    struct aimd_state st;
    aimd_init(&st, 10.0, 10.0, 1200);

    /* Over 10 ACKs at cwnd=10, cwnd should grow by ~1 MSS (slightly < 1 due to rising denominator). */
    for (int i = 0; i < 10; i++) {
        aimd_on_ack(&st);
    }
    ASSERT_TRUE(st.cwnd > 10.9 && st.cwnd < 11.01);

    /* Specifically, first ACK in CA adds exactly 1/10 = 0.1. */
    aimd_init(&st, 10.0, 8.0, 1200);
    aimd_on_ack(&st);
    ASSERT_NEAR(st.cwnd, 10.1, 1e-9);
}

static void test_fast_loss_halving(void) {
    struct aimd_state st;
    aimd_init(&st, 20.0, 64.0, 1200);
    aimd_on_dupack_loss(&st);
    ASSERT_NEAR(st.ssthresh, 10.0, 1e-9);
    ASSERT_NEAR(st.cwnd, 10.0, 1e-9);
}

static void test_timeout_reset(void) {
    struct aimd_state st;
    aimd_init(&st, 20.0, 64.0, 1200);
    aimd_on_timeout(&st);
    ASSERT_NEAR(st.ssthresh, 10.0, 1e-9);
    ASSERT_NEAR(st.cwnd, 1.0, 1e-9);
}

static void test_floor_values(void) {
    struct aimd_state st;
    aimd_init(&st, 1.0, 4.0, 1200);
    aimd_on_dupack_loss(&st);
    ASSERT_NEAR(st.ssthresh, 2.0, 1e-9);
    ASSERT_NEAR(st.cwnd, 2.0, 1e-9);

    aimd_init(&st, 1.0, 4.0, 1200);
    aimd_on_timeout(&st);
    ASSERT_NEAR(st.ssthresh, 2.0, 1e-9);
    ASSERT_NEAR(st.cwnd, 1.0, 1e-9);
}

int main(void) {
    test_slow_start_growth();
    test_congestion_avoidance_growth();
    test_fast_loss_halving();
    test_timeout_reset();
    test_floor_values();
    printf("All AIMD unit tests passed.\n");
    return EXIT_SUCCESS;
}
