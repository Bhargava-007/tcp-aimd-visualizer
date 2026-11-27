#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "tcp_info.h"
#include "logger.h"
#include "util.h"

#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/socket.h>

static void query_tcp_info(int sock_fd, struct tcp_info *ti) {
    memset(ti, 0, sizeof(*ti));
    socklen_t len = sizeof(*ti);
    if (getsockopt(sock_fd, IPPROTO_TCP, TCP_INFO, ti, &len) < 0) {
        die_errno("getsockopt(TCP_INFO)");
    }
}

static void log_tcp_info_row(uint32_t flow_id, const struct tcp_info *ti,
                             const char *event) {
    uint64_t cwnd_bytes = (uint64_t)ti->tcpi_snd_cwnd * (uint64_t)ti->tcpi_snd_mss;
    logger_write(flow_id,
                 ti->tcpi_snd_cwnd,
                 cwnd_bytes,
                 ti->tcpi_snd_ssthresh,
                 ti->tcpi_rtt,
                 ti->tcpi_total_retrans,
                 event);
}

void tcp_info_log_once(int sock_fd, uint32_t flow_id, const char *event) {
    struct tcp_info ti;
    query_tcp_info(sock_fd, &ti);
    log_tcp_info_row(flow_id, &ti, event);
}

static void *sampler_thread_fn(void *arg) {
    struct tcp_sampler *sampler = (struct tcp_sampler *)arg;

    while (!atomic_load(&sampler->stop)) {
        time_sleep_ms(sampler->sample_ms);
        if (atomic_load(&sampler->stop)) {
            break;
        }

        struct tcp_info ti;
        query_tcp_info(sampler->sock_fd, &ti);

        const char *event = "sample";
        if (ti.tcpi_total_retrans > sampler->prev_retrans) {
            event = "retrans";
        }
        sampler->prev_retrans = ti.tcpi_total_retrans;

        log_tcp_info_row(sampler->flow_id, &ti, event);
    }

    return NULL;
}

void tcp_sampler_start(struct tcp_sampler *sampler, int sock_fd,
                       uint32_t flow_id, uint32_t sample_ms) {
    struct tcp_info ti;
    query_tcp_info(sock_fd, &ti);

    sampler->sock_fd = sock_fd;
    sampler->flow_id = flow_id;
    sampler->sample_ms = sample_ms;
    sampler->prev_retrans = ti.tcpi_total_retrans;
    atomic_init(&sampler->stop, 0);

    int rc = pthread_create(&sampler->thread, NULL, sampler_thread_fn, sampler);
    if (rc != 0) {
        errno = rc;
        die_errno("pthread_create");
    }
}

void tcp_sampler_stop(struct tcp_sampler *sampler) {
    atomic_store(&sampler->stop, 1);
    int rc = pthread_join(sampler->thread, NULL);
    if (rc != 0) {
        errno = rc;
        die_errno("pthread_join");
    }
}
