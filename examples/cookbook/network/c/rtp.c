/* rtp.c: RTP sender and receiver with the statistics of RFC 3550.
 *   rtp send HOST PORT PACKETS      L16, 48 kHz, mono, one packet each 10 ms, payload type 96
 *   rtp recv PORT [CLOCK_RATE]      stops after 1 s of silence
 * Build: gcc -O2 -Wall rtp.c -o rtp -lm */
#include <arpa/inet.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>

/* BOOK:recv */
static int receive(int fd, double rate) {
    uint8_t p[2048];
    struct timeval wait = {.tv_sec = 10};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    uint32_t first = 0, high = 0, received = 0, reordered = 0; /* extended sequence numbers */
    double jitter = 0, transit = 0;
    for (ssize_t n; (n = recv(fd, p, sizeof p, 0)) > 0;) {
        if (n < 12 || p[0] >> 6 != 2 || (p[1] >= 192 && p[1] < 224))
            continue; /* not RTP, or RTCP */
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        uint16_t seq = (uint16_t)(p[2] << 8 | p[3]);
        uint32_t ts = ntohl(*(uint32_t *)(p + 4));
        double at = (t.tv_sec + t.tv_nsec / 1e9) * rate; /* arrival, in RTP units */
        if (!received++) {
            first = high = seq;
            wait.tv_sec = 1;
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
        } else {
            int16_t step = (int16_t)(seq - (uint16_t)high); /* survives the wrap at 65535 */
            if (step > 0)
                high += (uint32_t)step;
            else
                reordered++;
            double d = remainder(at - ts - transit, 4294967296.0);
            jitter += (fabs(d) - jitter) / 16; /* RFC 3550, section 6.4.1 */
        }
        transit = at - ts;
    }
    uint32_t expected = received ? high - first + 1 : 0;
    printf("received %u, lost %d (%.2f %%), reordered %u, jitter %.2f ms\n", received,
           (int)(expected - received), expected ? 100.0 * (expected - received) / expected : 0,
           reordered, jitter / rate * 1000);
    return !received;
}
/* BOOK:end */

/* BOOK:send */
static void transmit(int fd, int packets) {
    enum { SAMPLES = 480 };
    uint8_t p[12 + SAMPLES * 2] = {0x80, 96}; /* version 2, payload type */
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    for (uint32_t i = 0, ts = 0; i < (uint32_t)packets; i++, ts += SAMPLES) {
        *(uint16_t *)(p + 2) = htons((uint16_t)(65500 + i)); /* wraps soon: a good test */
        *(uint32_t *)(p + 4) = htonl(ts);
        *(uint32_t *)(p + 8) = htonl(0xC0DE); /* SSRC: random in a product */
        for (int k = 0; k < SAMPLES; k++)
            *(uint16_t *)(p + 12 + 2 * k) =
                htons((uint16_t)(int16_t)(8000 * sin(2 * M_PI * 1000 * (ts + k) / 48000)));
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
        send(fd, p, sizeof p, 0);
        if ((t.tv_nsec += 10000000) >= 1000000000)
            t.tv_sec++, t.tv_nsec -= 1000000000; /* absolute times: no drift */
    }
}
/* BOOK:end */

int main(int argc, char **argv) {
    int sender = argc == 5, fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (argc < 3)
        return fprintf(stderr, "usage: rtp send HOST PORT PACKETS | rtp recv PORT [RATE]\n"), 2;
    struct sockaddr_in a = {.sin_family = AF_INET};
    a.sin_port = htons((uint16_t)atoi(argv[sender ? 3 : 2]));
    if (sender) {
        inet_pton(AF_INET, argv[2], &a.sin_addr);
        connect(fd, (struct sockaddr *)&a, sizeof a);
        transmit(fd, atoi(argv[4]));
        return 0;
    }
    if (bind(fd, (struct sockaddr *)&a, sizeof a)) return perror("bind"), 1;
    return receive(fd, argc > 3 ? atof(argv[3]) : 48000);
}
