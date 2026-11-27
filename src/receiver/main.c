#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define RECV_BUF_SIZE (64 * 1024)

struct conn_arg {
    int conn_fd;
};

static void *handle_connection(void *arg) {
    struct conn_arg *ca = (struct conn_arg *)arg;
    int conn_fd = ca->conn_fd;
    free(ca);

    uint8_t *buf = malloc(RECV_BUF_SIZE);
    if (buf == NULL) {
        die_errno("malloc");
    }

    struct timespec t_start, t_end;
    time_now_monotonic(&t_start);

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

    time_now_monotonic(&t_end);

    if (close(conn_fd) < 0) {
        die_errno("close");
    }
    free(buf);

    double elapsed_ms = time_diff_ms(&t_start, &t_end);
    printf("Received %llu bytes in %.3f ms\n",
           (unsigned long long)total_bytes, elapsed_ms);
    fflush(stdout);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    uint16_t port = (uint16_t)parse_uint64_range(argv[1], 1, 65535, "port");
    int listen_fd = net_listen_tcp(port);

    printf("Receiver listening on port %u\n", (unsigned)port);
    fflush(stdout);

    for (;;) {
        int conn_fd = accept(listen_fd, NULL, NULL);
        if (conn_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            die_errno("accept");
        }

        struct conn_arg *ca = malloc(sizeof(*ca));
        if (ca == NULL) {
            die_errno("malloc");
        }
        ca->conn_fd = conn_fd;

        pthread_t tid;
        int rc = pthread_create(&tid, NULL, handle_connection, ca);
        if (rc != 0) {
            errno = rc;
            die_errno("pthread_create");
        }
        rc = pthread_detach(tid);
        if (rc != 0) {
            errno = rc;
            die_errno("pthread_detach");
        }
    }

    if (close(listen_fd) < 0) {
        die_errno("close");
    }
    return EXIT_SUCCESS;
}
