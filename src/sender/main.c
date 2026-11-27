#define _POSIX_C_SOURCE 200809L

#include "logger.h"
#include "tcp_info.h"
#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SEND_BUF_SIZE (64 * 1024)
#define DEFAULT_SAMPLE_MS 20U

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s <host> <port> <bytes> [--duration S] "
            "[--cc reno|cubic] [--flow-id N] [--log <path>] "
            "[--sample-ms N]\n",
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
    const char *log_path = NULL;
    uint32_t sample_ms = DEFAULT_SAMPLE_MS;
    double duration_s = 0.0;
    int use_duration = 0;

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
        } else if (strcmp(argv[i], "--log") == 0) {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            log_path = argv[++i];
        } else if (strcmp(argv[i], "--sample-ms") == 0) {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            sample_ms = (uint32_t)parse_uint64_range(argv[++i], 1, 60000,
                                                     "sample-ms");
        } else if (strcmp(argv[i], "--duration") == 0) {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                return EXIT_FAILURE;
            }
            duration_s = (double)parse_uint64_range(argv[++i], 1, 86400,
                                                    "duration");
            use_duration = 1;
        } else {
            fprintf(stderr, "Unknown argument: '%s'\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    int fd = net_connect_tcp(host, port, cc_algo);

    struct tcp_sampler sampler;
    if (log_path != NULL) {
        logger_open(log_path);
        tcp_info_log_once(fd, (uint32_t)flow_id, "start");
        tcp_sampler_start(&sampler, fd, (uint32_t)flow_id, sample_ms);
    }

    uint8_t *buf = malloc(SEND_BUF_SIZE);
    if (buf == NULL) {
        die_errno("malloc");
    }
    memset(buf, 'A', SEND_BUF_SIZE);

    struct timespec t_start, t_now;
    time_now_monotonic(&t_start);

    uint64_t bytes_sent = 0;
    if (use_duration) {
        double limit_ms = duration_s * 1000.0;
        for (;;) {
            time_now_monotonic(&t_now);
            if (time_diff_ms(&t_start, &t_now) >= limit_ms) {
                break;
            }
            net_send_all(fd, buf, SEND_BUF_SIZE);
            bytes_sent += SEND_BUF_SIZE;
        }
    } else {
        uint64_t remaining = total_bytes;
        while (remaining > 0) {
            size_t chunk = remaining > SEND_BUF_SIZE ? SEND_BUF_SIZE
                                                     : (size_t)remaining;
            net_send_all(fd, buf, chunk);
            bytes_sent += chunk;
            remaining -= chunk;
        }
    }

    free(buf);

    if (log_path != NULL) {
        tcp_sampler_stop(&sampler);
        tcp_info_log_once(fd, (uint32_t)flow_id, "end");
        logger_close();
    }

    if (close(fd) < 0) {
        die_errno("close");
    }

    time_now_monotonic(&t_now);
    double elapsed_ms = time_diff_ms(&t_start, &t_now);
    printf("Sent %llu bytes in %.3f ms (flow_id=%llu, cc=%s)\n",
           (unsigned long long)bytes_sent,
           elapsed_ms,
           (unsigned long long)flow_id,
           cc_algo ? cc_algo : "default");
    return EXIT_SUCCESS;
}
