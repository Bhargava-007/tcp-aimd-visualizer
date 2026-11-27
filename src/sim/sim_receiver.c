#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SIM_MAX_PAYLOAD 1200
#define SIM_RWND_SEGS 256
#define MAX_FLOWS 64

struct sim_data_pkt {
    uint32_t seq;
    uint32_t flow_id;
    uint32_t len;
    uint8_t payload[SIM_MAX_PAYLOAD];
};

struct sim_ack_pkt {
    uint32_t ack_seq;
    uint32_t rwnd_segs;
};

struct flow_rx_state {
    int active;
    uint32_t flow_id;
    struct sockaddr_storage addr;
    socklen_t addr_len;
    uint32_t expected_seq;
    uint8_t ooo_bitmap[SIM_RWND_SEGS];
    uint64_t bytes_received;
};

static struct flow_rx_state g_flows[MAX_FLOWS];

static struct flow_rx_state *get_or_create_flow(uint32_t flow_id,
                                                const struct sockaddr_storage *addr,
                                                socklen_t addr_len) {
    for (int i = 0; i < MAX_FLOWS; i++) {
        if (g_flows[i].active && g_flows[i].flow_id == flow_id &&
            g_flows[i].addr_len == addr_len &&
            memcmp(&g_flows[i].addr, addr, (size_t)addr_len) == 0) {
            return &g_flows[i];
        }
    }
    for (int i = 0; i < MAX_FLOWS; i++) {
        if (!g_flows[i].active) {
            memset(&g_flows[i], 0, sizeof(g_flows[i]));
            g_flows[i].active = 1;
            g_flows[i].flow_id = flow_id;
            memcpy(&g_flows[i].addr, addr, (size_t)addr_len);
            g_flows[i].addr_len = addr_len;
            return &g_flows[i];
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    uint16_t port = (uint16_t)parse_uint64_range(argv[1], 1, 65535, "port");

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        die_errno("socket");
    }

    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        die_errno("setsockopt(SO_REUSEADDR)");
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        die_errno("bind");
    }

    printf("UDP sim_receiver listening on port %u\n", (unsigned)port);
    fflush(stdout);

    for (;;) {
        struct sim_data_pkt pkt;
        struct sockaddr_storage src;
        socklen_t src_len = sizeof(src);

        ssize_t n = recvfrom(fd, &pkt, sizeof(pkt), 0,
                             (struct sockaddr *)&src, &src_len);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            die_errno("recvfrom");
        }
        if ((size_t)n < 12) {
            continue;
        }

        uint32_t seq = ntohl(pkt.seq);
        uint32_t flow_id = ntohl(pkt.flow_id);
        uint32_t len = ntohl(pkt.len);

        struct flow_rx_state *st = get_or_create_flow(flow_id, &src, src_len);
        if (st == NULL) {
            fprintf(stderr, "Too many concurrent flows (max %d)\n", MAX_FLOWS);
            continue;
        }

        if (len == 0) {
            /* FIN marker from sim_sender. */
            printf("Received %llu bytes (flow_id=%u)\n",
                   (unsigned long long)st->bytes_received, flow_id);
            fflush(stdout);
            st->active = 0;
            continue;
        }

        if (seq == st->expected_seq) {
            st->bytes_received += len;
            st->expected_seq++;
            while (st->ooo_bitmap[st->expected_seq % SIM_RWND_SEGS]) {
                st->ooo_bitmap[st->expected_seq % SIM_RWND_SEGS] = 0;
                st->expected_seq++;
            }
        } else if (seq > st->expected_seq &&
                   (seq - st->expected_seq) < SIM_RWND_SEGS) {
            if (!st->ooo_bitmap[seq % SIM_RWND_SEGS]) {
                st->ooo_bitmap[seq % SIM_RWND_SEGS] = 1;
                st->bytes_received += len;
            }
        }

        struct sim_ack_pkt ack;
        ack.ack_seq = htonl(st->expected_seq);
        ack.rwnd_segs = htonl(SIM_RWND_SEGS);

        if (sendto(fd, &ack, sizeof(ack), 0,
                   (struct sockaddr *)&src, src_len) < 0) {
            if (errno != EINTR) {
                die_errno("sendto");
            }
        }
    }

    if (close(fd) < 0) {
        die_errno("close");
    }
    return EXIT_SUCCESS;
}
