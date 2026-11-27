#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <errno.h>
#include <time.h>

void time_now_monotonic(struct timespec *ts) {
    if (clock_gettime(CLOCK_MONOTONIC, ts) < 0) {
        die_errno("clock_gettime(CLOCK_MONOTONIC)");
    }
}

double time_diff_ms(const struct timespec *start, const struct timespec *end) {
    double sec = (double)(end->tv_sec - start->tv_sec);
    double nsec = (double)(end->tv_nsec - start->tv_nsec);
    return (sec * 1000.0) + (nsec / 1e6);
}

void time_sleep_ms(uint32_t ms) {
    struct timespec req;
    req.tv_sec = (time_t)(ms / 1000U);
    req.tv_nsec = (long)((ms % 1000U) * 1000000L);

    while (nanosleep(&req, &req) < 0) {
        if (errno == EINTR) {
            continue;
        }
        die_errno("nanosleep");
    }
}
