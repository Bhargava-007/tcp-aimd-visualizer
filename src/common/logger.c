#define _POSIX_C_SOURCE 200809L

#include "logger.h"
#include "util.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static FILE *g_log_fp = NULL;
static struct timespec g_start_ts;
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;

static void lock_log(void) {
    int rc = pthread_mutex_lock(&g_log_mutex);
    if (rc != 0) {
        errno = rc;
        die_errno("pthread_mutex_lock");
    }
}

static void unlock_log(void) {
    int rc = pthread_mutex_unlock(&g_log_mutex);
    if (rc != 0) {
        errno = rc;
        die_errno("pthread_mutex_unlock");
    }
}

void logger_open(const char *path) {
    lock_log();
    g_log_fp = fopen(path, "w");
    if (g_log_fp == NULL) {
        unlock_log();
        die_errno("fopen");
    }

    time_now_monotonic(&g_start_ts);

    if (fprintf(g_log_fp,
                "t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event\n") < 0) {
        unlock_log();
        die_errno("fprintf");
    }
    if (fflush(g_log_fp) != 0) {
        unlock_log();
        die_errno("fflush");
    }
    unlock_log();
}

void logger_write(uint32_t flow_id, uint32_t cwnd, uint64_t cwnd_bytes,
                  uint32_t ssthresh, uint32_t rtt_us, uint32_t retrans,
                  const char *event) {
    struct timespec now;
    time_now_monotonic(&now);

    lock_log();
    if (g_log_fp == NULL) {
        unlock_log();
        return;
    }

    double t_ms = time_diff_ms(&g_start_ts, &now);
    if (fprintf(g_log_fp, "%.3f,%u,%u,%llu,%u,%u,%u,%s\n",
                t_ms,
                flow_id,
                cwnd,
                (unsigned long long)cwnd_bytes,
                ssthresh,
                rtt_us,
                retrans,
                event ? event : "sample") < 0) {
        unlock_log();
        die_errno("fprintf");
    }
    unlock_log();
}

void logger_close(void) {
    lock_log();
    if (g_log_fp != NULL) {
        if (fflush(g_log_fp) != 0) {
            unlock_log();
            die_errno("fflush");
        }
        if (fclose(g_log_fp) != 0) {
            g_log_fp = NULL;
            unlock_log();
            die_errno("fclose");
        }
        g_log_fp = NULL;
    }
    unlock_log();
}
