/* latency.c: one-way delay and clock offset with four time stamps, as NTP does.
 *   latency serve PORT             CLOCK_SKEW_MS simulates a wrong clock
 *   latency probe HOST PORT COUNT  one probe each 5 ms
 * Message, 32 bytes, big-endian: "LAT1", sequence, t1, t2, t3 (ns since 1970).
 * Build: gcc -O2 -Wall latency.c -o latency */
#include <arpa/inet.h>
#include <endian.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

struct msg {
    char magic[4];
    uint32_t seq;
    uint64_t t1, t2, t3;
};
static int64_t skew;

static int64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec + skew;
}

static int compare(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

/* BOOK:probe */
static int probe(int fd, int count) {
    int64_t *out = calloc((size_t)count, sizeof *out), best = INT64_MAX, offset = 0;
    int n = 0;
    struct timeval wait = {.tv_usec = 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    for (int i = 0; i < count; i++) {
        struct msg m = {
            .magic = "LAT1", .seq = htonl((uint32_t)i), .t1 = htobe64((uint64_t)now())};
        send(fd, &m, sizeof m, 0);
        if (recv(fd, &m, sizeof m, 0) == sizeof m && ntohl(m.seq) == (uint32_t)i) {
            int64_t t4 = now(), t1 = (int64_t)be64toh(m.t1), t2 = (int64_t)be64toh(m.t2),
                    t3 = (int64_t)be64toh(m.t3);
            int64_t rtt = (t4 - t1) - (t3 - t2);
            if (rtt < best) /* the fastest exchange waited in no queue */
                best = rtt, offset = ((t2 - t1) + (t3 - t4)) / 2;
            out[n++] = t2 - t1; /* one-way delay + clock offset */
        }
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, NULL);
    }
    if (!n) return fprintf(stderr, "no answer\n"), 1;
    qsort(out, (size_t)n, sizeof *out, compare);
#define P(q) ((double)(out[(n - 1) * (q) / 100] - offset) / 1e6)
    printf("answers %d/%d, rtt min %.3f ms, clock offset %.3f ms\n", n, count, best / 1e6,
           offset / 1e6);
    printf("one-way p50 %.3f ms, p95 %.3f ms, p99 %.3f ms, max %.3f ms\n", P(50), P(95), P(99),
           P(100));
    free(out);
    return 0;
}
/* BOOK:end */

static int serve(int fd) {
    struct sockaddr_in from;
    socklen_t len = sizeof from;
    struct msg m;
    while (recvfrom(fd, &m, sizeof m, 0, (struct sockaddr *)&from, &len) >= 0) {
        uint64_t t2 = htobe64((uint64_t)now());
        if (!memcmp(m.magic, "LAT1", 4)) {
            m.t2 = t2, m.t3 = htobe64((uint64_t)now());
            sendto(fd, &m, sizeof m, 0, (struct sockaddr *)&from, len);
        }
        len = sizeof from;
    }
    return 1;
}

int main(int argc, char **argv) {
    int client = argc == 5, fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (argc < 3)
        return fprintf(stderr, "usage: latency serve PORT | latency probe HOST PORT COUNT\n"), 2;
    if (getenv("CLOCK_SKEW_MS")) skew = (int64_t)(atof(getenv("CLOCK_SKEW_MS")) * 1e6);
    struct sockaddr_in a = {.sin_family = AF_INET};
    a.sin_port = htons((uint16_t)atoi(argv[client ? 3 : 2]));
    if (client) {
        inet_pton(AF_INET, argv[2], &a.sin_addr);
        connect(fd, (struct sockaddr *)&a, sizeof a);
        return probe(fd, atoi(argv[4]));
    }
    return bind(fd, (struct sockaddr *)&a, sizeof a) ? (perror("bind"), 1) : serve(fd);
}
