#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

void die_errno(const char *msg) {
    fprintf(stderr, "%s: %s\n", msg, strerror(errno));
    exit(EXIT_FAILURE);
}

uint64_t parse_uint64_range(const char *str, uint64_t min_val, uint64_t max_val,
                            const char *name) {
    char *end = NULL;
    errno = 0;
    if (str == NULL || str[0] == '\0' || str[0] == '-') {
        fprintf(stderr, "Invalid %s: '%s'\n", name, str ? str : "");
        exit(EXIT_FAILURE);
    }
    unsigned long long val = strtoull(str, &end, 10);
    if (errno != 0) {
        die_errno(name);
    }
    if (*end != '\0' || val < min_val || val > max_val) {
        fprintf(stderr, "Invalid %s: '%s' (expected %llu..%llu)\n",
                name, str,
                (unsigned long long)min_val,
                (unsigned long long)max_val);
        exit(EXIT_FAILURE);
    }
    return (uint64_t)val;
}

int net_listen_tcp(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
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

    if (listen(fd, 16) < 0) {
        die_errno("listen");
    }

    return fd;
}

int net_connect_tcp(const char *host, uint16_t port, const char *cc_algo) {
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    int gai_rc = getaddrinfo(host, port_str, &hints, &res);
    if (gai_rc != 0) {
        fprintf(stderr, "getaddrinfo(%s:%s): %s\n",
                host, port_str, gai_strerror(gai_rc));
        exit(EXIT_FAILURE);
    }

    int fd = -1;
    int last_errno = 0;
    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            last_errno = errno;
            continue;
        }

        /* TCP_CONGESTION must be set before connect() so SYN/handshake uses it. */
        if (cc_algo != NULL) {
            socklen_t len = (socklen_t)strlen(cc_algo);
            if (setsockopt(fd, IPPROTO_TCP, TCP_CONGESTION, cc_algo, len) < 0) {
                die_errno("setsockopt(TCP_CONGESTION)");
            }

            char actual_cc[32];
            memset(actual_cc, 0, sizeof(actual_cc));
            socklen_t actual_len = sizeof(actual_cc);
            if (getsockopt(fd, IPPROTO_TCP, TCP_CONGESTION,
                           actual_cc, &actual_len) < 0) {
                die_errno("getsockopt(TCP_CONGESTION)");
            }

            if (strncmp(actual_cc, cc_algo, sizeof(actual_cc)) != 0) {
                fprintf(stderr,
                        "TCP_CONGESTION mismatch: requested '%s', got '%s'\n",
                        cc_algo, actual_cc);
                exit(EXIT_FAILURE);
            }
        }

        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        last_errno = errno;
        if (close(fd) < 0) {
            die_errno("close");
        }
        fd = -1;
    }

    freeaddrinfo(res);

    if (fd < 0) {
        errno = last_errno ? last_errno : ECONNREFUSED;
        die_errno("connect");
    }

    return fd;
}

void net_send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            die_errno("send");
        }
        sent += (size_t)n;
    }
}
