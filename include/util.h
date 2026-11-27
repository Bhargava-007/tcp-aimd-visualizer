#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

/* Print msg with strerror(errno) to stderr and exit non-zero. */
void die_errno(const char *msg);

/* Parse unsigned integer in [min, max]; exits non-zero on invalid input. */
uint64_t parse_uint64_range(const char *str, uint64_t min_val, uint64_t max_val,
                            const char *name);

/* Monotonic clock helpers (CLOCK_MONOTONIC). */
void time_now_monotonic(struct timespec *ts);
double time_diff_ms(const struct timespec *start, const struct timespec *end);
void time_sleep_ms(uint32_t ms);

/* Create, bind (SO_REUSEADDR), and listen on a TCP IPv4/IPv6 wildcard socket. */
int net_listen_tcp(uint16_t port);

/*
 * Resolve host:port, create TCP socket, set TCP_CONGESTION (if cc_algo != NULL)
 * and verify with getsockopt BEFORE calling connect().
 */
int net_connect_tcp(const char *host, uint16_t port, const char *cc_algo);

/* Send exactly len bytes, handling partial writes and EINTR. */
void net_send_all(int fd, const void *buf, size_t len);

#endif /* UTIL_H */
