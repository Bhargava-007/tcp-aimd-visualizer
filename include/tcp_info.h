#ifndef TCP_INFO_H
#define TCP_INFO_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>

struct tcp_sampler {
    int sock_fd;
    uint32_t flow_id;
    uint32_t sample_ms;
    pthread_t thread;
    atomic_int stop;
    uint32_t prev_retrans;
};

/* Query getsockopt(TCP_INFO) once and write a row with the given event name. */
void tcp_info_log_once(int sock_fd, uint32_t flow_id, const char *event);

/* Start background sampler thread polling TCP_INFO every sample_ms. */
void tcp_sampler_start(struct tcp_sampler *sampler, int sock_fd,
                       uint32_t flow_id, uint32_t sample_ms);

/* Signal sampler thread to stop and join it (must be called before close). */
void tcp_sampler_stop(struct tcp_sampler *sampler);

#endif /* TCP_INFO_H */
