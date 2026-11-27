#define _POSIX_C_SOURCE 200809L

#include "aimd.h"
#include "logger.h"
#include "util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netdb.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define SIM_MSS 1200U
#define SIM_RING_SIZE 1024U
#define MIN_RTO_MS 200.0
#define MAX_RTO_MS 60000.0
#define DEFAULT_DURATION_S 10.0
#define DEFAULT_SAMPLE_MS 20U

struct sim_data_pkt {
    uint32_t seq;
    uint32_t flow_id;
    uint32_t len;
    uint8_t payload[SIM_MSS];
};

struct sim_ack_pkt {
    uint32_t ack_seq;
    uint32_t rwnd_segs;
};

struct seg_meta {
    uint32_t seq;
    int valid;
    int retransmitted;
    struct timespec sent_ts;
};

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s <host> <port> [--duration S] [--flow-id N] "
            "[--log <path>] [--sample-ms N]\n",
            prog);
}

static int connect_udp(const char *host, uint16_t port) {
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;

    struct addrinfo *res = NULL;
    int rc = getaddrinfo(host, port_str, &hints, &res);
    if (rc != 0) {
        fprintf(stderr, "getaddrinfo(%s:%s): %s\n", host, port_str,
                gai_strerror(rc));
        exit(EXIT_FAILURE);
    }

    int fd = -1;
    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            continue;
        }
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        if (close(fd) < 0) {
            die_errno("close");
        }
        fd = -1;
    }
    freeaddrinfo(res);

    if (fd < 0) {
        die_errno("connect(UDP)");
    }
    return fd;
}

static void send_segment(int fd, uint32_t seq, uint32_t flow_id, uint32_t len) {
    struct sim_data_pkt pkt;
    pkt.seq = htonl(seq);
    pkt.flow_id = htonl(flow_id);
    pkt.len = htonl(len);
    if (len > 0) {
        memset(pkt.payload, 'S', len);
    }

    size_t wire_len = 12U + (size_t)len;
    ssize_t n = send(fd, &pkt, wire_len, 0);
    if (n < 0) {
        if (errno == EINTR || errno == ECONNREFUSED) {
            return;
        }
        die_errno("send(UDP)");
    }
}

static void add_ms_to_ts(struct timespec *dst, const struct timespec *src,
                         double ms) {
    long add_ns = (long)(ms * 1e6);
    dst->tv_sec = src->tv_sec + (add_ns / 1000000000L);
    dst->tv_nsec = src->tv_nsec + (add_ns % 1000000000L);
    if (dst->tv_nsec >= 1000000000L) {
        dst->tv_sec += 1;
        dst->tv_nsec -= 1000000000L;
    }
}

static void log_aimd(uint32_t flow_id, const struct aimd_state *st,
                     double srtt_ms, uint32_t retrans, const char *event) {
    uint32_t cwnd_segs = (uint32_t)floor(st->cwnd);
    if (cwnd_segs < 1) {
        cwnd_segs = 1;
    }
    uint32_t ssthresh_segs = (uint32_t)floor(st->ssthresh);
    uint32_t rtt_us = srtt_ms > 0.0 ? (uint32_t)(srtt_ms * 1000.0) : 0U;
    logger_write(flow_id, cwnd_segs, aimd_cwnd_bytes(st), ssthresh_segs,
                 rtt_us, retrans, event);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    const char *host = argv[1];
    uint16_t port = (uint16_t)parse_uint64_range(argv[2], 1, 65535, "port");
    double duration_s = DEFAULT_DURATION_S;
    uint32_t flow_id = 1;
    const char *log_path = NULL;
    uint32_t sample_ms = DEFAULT_SAMPLE_MS;

    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
            duration_s = (double)parse_uint64_range(argv[++i], 1, 86400,
                                                    "duration");
        } else if (strcmp(argv[i], "--flow-id") == 0 && i + 1 < argc) {
            flow_id = (uint32_t)parse_uint64_range(argv[++i], 0, UINT32_MAX,
                                                   "flow-id");
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            log_path = argv[++i];
        } else if (strcmp(argv[i], "--sample-ms") == 0 && i + 1 < argc) {
            sample_ms = (uint32_t)parse_uint64_range(argv[++i], 1, 60000,
                                                     "sample-ms");
        } else {
            fprintf(stderr, "Unknown or incomplete argument: '%s'\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    int fd = connect_udp(host, port);

    struct aimd_state st;
    aimd_init(&st, 1.0, 64.0, SIM_MSS);

    if (log_path != NULL) {
        logger_open(log_path);
        log_aimd(flow_id, &st, 0.0, 0U, "start");
    }

    struct seg_meta ring[SIM_RING_SIZE];
    memset(ring, 0, sizeof(ring));

    struct timespec start_ts, last_sample_ts, rto_start_ts, next_send_ts;
    time_now_monotonic(&start_ts);
    last_sample_ts = start_ts;
    rto_start_ts = start_ts;
    next_send_ts = start_ts;

    uint32_t base_seq = 0;
    uint32_t next_seq = 0;
    uint32_t rwnd_segs = 256;
    uint32_t dup_acks = 0;
    uint32_t retrans_total = 0;
    uint64_t bytes_acked = 0;

    int have_rtt = 0;
    double srtt_ms = 0.0;
    double rttvar_ms = 0.0;
    double rto_ms = 1000.0;

    for (;;) {
        struct timespec now;
        time_now_monotonic(&now);
        double elapsed_ms = time_diff_ms(&start_ts, &now);
        if (elapsed_ms >= duration_s * 1000.0) {
            break;
        }

        /* Send new segments up to min(cwnd, rwnd). */
        uint32_t win_segs = (uint32_t)floor(st.cwnd);
        if (win_segs < 1) {
            win_segs = 1;
        }
        if (win_segs > rwnd_segs) {
            win_segs = rwnd_segs;
        }
        if (win_segs > SIM_RING_SIZE - 1) {
            win_segs = SIM_RING_SIZE - 1;
        }

        while ((next_seq - base_seq) < win_segs) {
            if (have_rtt && time_diff_ms(&next_send_ts, &now) < 0.0) {
                break;
            }
            send_segment(fd, next_seq, flow_id, SIM_MSS);
            struct seg_meta *m = &ring[next_seq % SIM_RING_SIZE];
            m->seq = next_seq;
            m->valid = 1;
            m->retransmitted = 0;
            m->sent_ts = now;
            if (base_seq == next_seq) {
                rto_start_ts = now;
            }
            next_seq++;
            if (have_rtt) {
                double gap_ms = (srtt_ms / (double)win_segs) * 0.9;
                if (gap_ms > 5.0) {
                    gap_ms = 5.0;
                }
                add_ms_to_ts(&next_send_ts, &now, gap_ms);
            }
        }

        int poll_ms = (int)(sample_ms < 10U ? sample_ms : 10U);
        if ((next_seq - base_seq) < win_segs && have_rtt) {
            poll_ms = 1;
        }
        struct pollfd pfd = { .fd = fd, .events = POLLIN, .revents = 0 };
        int prc = poll(&pfd, 1, poll_ms);
        if (prc < 0) {
            if (errno == EINTR) {
                continue;
            }
            die_errno("poll");
        }

        time_now_monotonic(&now);

        if (prc > 0 && (pfd.revents & POLLIN)) {
            for (;;) {
                struct sim_ack_pkt ack;
                ssize_t n = recv(fd, &ack, sizeof(ack), MSG_DONTWAIT);
                if (n < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK ||
                        errno == EINTR) {
                        break;
                    }
                    if (errno == ECONNREFUSED) {
                        break;
                    }
                    die_errno("recv(UDP)");
                }
                if ((size_t)n < sizeof(ack)) {
                    continue;
                }

                uint32_t ack_seq = ntohl(ack.ack_seq);
                rwnd_segs = ntohl(ack.rwnd_segs);
                if (rwnd_segs == 0) {
                    rwnd_segs = 1;
                }

                if (ack_seq > base_seq) {
                    uint32_t newly_acked = ack_seq - base_seq;
                    bytes_acked += (uint64_t)newly_acked * SIM_MSS;

                    /* Karn's algorithm: update RTT from newest non-retransmitted segment. */
                    uint32_t last_acked = ack_seq - 1;
                    struct seg_meta *m = &ring[last_acked % SIM_RING_SIZE];
                    if (m->valid && m->seq == last_acked && !m->retransmitted) {
                        double rtt_sample = time_diff_ms(&m->sent_ts, &now);
                        if (!have_rtt) {
                            srtt_ms = rtt_sample;
                            rttvar_ms = rtt_sample / 2.0;
                            have_rtt = 1;
                        } else {
                            double err = fabs(srtt_ms - rtt_sample);
                            rttvar_ms = 0.75 * rttvar_ms + 0.25 * err;
                            srtt_ms = 0.875 * srtt_ms + 0.125 * rtt_sample;
                        }
                        rto_ms = srtt_ms + 4.0 * rttvar_ms;
                        if (rto_ms < MIN_RTO_MS) {
                            rto_ms = MIN_RTO_MS;
                        }
                        if (rto_ms > MAX_RTO_MS) {
                            rto_ms = MAX_RTO_MS;
                        }
                    }

                    for (uint32_t s = base_seq; s < ack_seq; s++) {
                        ring[s % SIM_RING_SIZE].valid = 0;
                        aimd_on_ack(&st);
                    }
                    base_seq = ack_seq;
                    if (next_seq < base_seq) {
                        next_seq = base_seq;
                    }
                    dup_acks = 0;
                    rto_start_ts = now;
                } else if (ack_seq == base_seq && base_seq < next_seq) {
                    dup_acks++;
                    if (dup_acks == 3) {
                        aimd_on_dupack_loss(&st);
                        retrans_total++;
                        struct seg_meta *m = &ring[base_seq % SIM_RING_SIZE];
                        m->retransmitted = 1;
                        send_segment(fd, base_seq, flow_id, SIM_MSS);
                        rto_start_ts = now;
                        if (log_path != NULL) {
                            log_aimd(flow_id, &st, srtt_ms, retrans_total,
                                     "loss");
                        }
                    }
                }
            }
        }

        /* Check RTO expiration. */
        if (base_seq < next_seq && time_diff_ms(&rto_start_ts, &now) >= rto_ms) {
            aimd_on_timeout(&st);
            retrans_total++;
            rto_ms *= 2.0;
            if (rto_ms > MAX_RTO_MS) {
                rto_ms = MAX_RTO_MS;
            }
            struct seg_meta *m = &ring[base_seq % SIM_RING_SIZE];
            m->retransmitted = 1;
            send_segment(fd, base_seq, flow_id, SIM_MSS);
            /* Reset next_seq to base_seq + 1 on RTO so cwnd=1 is not blocked by old in-flight seqs. */
            next_seq = base_seq + 1;
            rto_start_ts = now;
            if (log_path != NULL) {
                log_aimd(flow_id, &st, srtt_ms, retrans_total, "timeout");
            }
        }

        /* Periodic CSV sample. */
        if (log_path != NULL &&
            time_diff_ms(&last_sample_ts, &now) >= (double)sample_ms) {
            log_aimd(flow_id, &st, srtt_ms, retrans_total, "sample");
            last_sample_ts = now;
        }
    }

    /* Send FIN marker (len=0) so sim_receiver logs completion. */
    send_segment(fd, next_seq, flow_id, 0);

    if (log_path != NULL) {
        log_aimd(flow_id, &st, srtt_ms, retrans_total, "end");
        logger_close();
    }

    if (close(fd) < 0) {
        die_errno("close");
    }

    struct timespec end_ts;
    time_now_monotonic(&end_ts);
    double total_ms = time_diff_ms(&start_ts, &end_ts);
    printf("Sim sent %llu bytes acked in %.3f ms (flow_id=%u, retrans=%u)\n",
           (unsigned long long)bytes_acked, total_ms, flow_id, retrans_total);
    return EXIT_SUCCESS;
}
