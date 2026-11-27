#define _POSIX_C_SOURCE 200809L

#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SEND_BUF_SIZE (64 * 1024)

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s <host> <port> <bytes> [--cc reno|cubic] [--flow-id N]\n",
            prog);
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    const char *host = argv[1];
    uint16_t port = (uint16_t)parse_uint64_range(argv[2], 1, 65535, "port");
    uint64_t total_bytes =
        parse_uint64_range(argv[3], 0, UINT64_MAX, "bytes");

    const char *cc_algo = NULL;
    uint64_t flow_id = 1;

    for (int i = 4; i < argc; i++) {
        if (strcmp(argv[i], "--cc") == 0) {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            cc_algo = argv[++i];
            if (strcmp(cc_algo, "reno") != 0 &&
                strcmp(cc_algo, "cubic") != 0) {
                fprintf(stderr, "Unsupported congestion control: '%s'\n",
                        cc_algo);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--flow-id") == 0) {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            flow_id = parse_uint64_range(argv[++i], 0, UINT32_MAX, "flow-id");
        } else {
            fprintf(stderr, "Unknown argument: '%s'\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    int fd = net_connect_tcp(host, port, cc_algo);

    uint8_t *buf = malloc(SEND_BUF_SIZE);
    if (buf == NULL) {
        die_errno("malloc");
    }
    memset(buf, 'A', SEND_BUF_SIZE);

    uint64_t remaining = total_bytes;
    while (remaining > 0) {
        size_t chunk = remaining > SEND_BUF_SIZE ? SEND_BUF_SIZE
                                                 : (size_t)remaining;
        net_send_all(fd, buf, chunk);
        remaining -= chunk;
    }

    free(buf);
    if (close(fd) < 0) {
        die_errno("close");
    }

    printf("Sent %llu bytes (flow_id=%llu, cc=%s)\n",
           (unsigned long long)total_bytes,
           (unsigned long long)flow_id,
           cc_algo ? cc_algo : "default");
    return EXIT_SUCCESS;
}
