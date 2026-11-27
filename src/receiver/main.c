#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define RECV_BUF_SIZE (64 * 1024)

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    uint16_t port = (uint16_t)parse_uint64_range(argv[1], 1, 65535, "port");
    int listen_fd = net_listen_tcp(port);

    printf("Receiver listening on port %u\n", (unsigned)port);
    fflush(stdout);

    uint8_t *buf = malloc(RECV_BUF_SIZE);
    if (buf == NULL) {
        die_errno("malloc");
    }

    for (;;) {
        int conn_fd = accept(listen_fd, NULL, NULL);
        if (conn_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            die_errno("accept");
        }

        struct timespec t_start, t_end;
        if (clock_gettime(CLOCK_MONOTONIC, &t_start) < 0) {
            die_errno("clock_gettime");
        }

        uint64_t total_bytes = 0;
        for (;;) {
            ssize_t n = recv(conn_fd, buf, RECV_BUF_SIZE, 0);
            if (n < 0) {
                if (errno == EINTR) {
                    continue;
                }
                die_errno("recv");
            }
            if (n == 0) {
                break;
            }
            total_bytes += (uint64_t)n;
        }

        if (clock_gettime(CLOCK_MONOTONIC, &t_end) < 0) {
            die_errno("clock_gettime");
        }

        if (close(conn_fd) < 0) {
            die_errno("close");
        }

        double elapsed_ms = ((double)(t_end.tv_sec - t_start.tv_sec) * 1000.0) +
                            ((double)(t_end.tv_nsec - t_start.tv_nsec) / 1e6);

        printf("Received %llu bytes in %.3f ms\n",
               (unsigned long long)total_bytes, elapsed_ms);
        fflush(stdout);
    }

    free(buf);
    if (close(listen_fd) < 0) {
        die_errno("close");
    }
    return EXIT_SUCCESS;
}
