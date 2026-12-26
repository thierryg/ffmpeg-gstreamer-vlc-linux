/* ST 2110-20 (RFC 4175) sender: 4:2:2 10-bit video, one frame paced over the active picture time.
 *
 *   st2110_20 WIDTH HEIGHT FPS FRAMES HOST PORT < frames.uyvp
 *   st2110_20 plan WIDTH HEIGHT FPS           prints the numbers of ST 2110-21, sends nothing
 *
 * The input is packed: 2 pixels in 5 bytes, U Y V Y, big-endian ("UYVP" in GStreamer).
 */
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

enum { PAYLOAD = 1260, HEAD = 12 + 2 + 6 };     /* RTP + extended sequence + one line header */

/* BOOK:plan */
/* Numbers of ST 2110-21, for a progressive picture and standard UDP packets (1500). */
static void plan(int w, int h, double fps)
{
    double active = 1080.0 / 1125, frame = 1 / fps;
    int per_line = (w * 5 / 2 + PAYLOAD - 1) / PAYLOAD;            /* one line = whole packets */
    int n = per_line * h;
    double cmax_n = n / (43200 * active * frame), vrx_n = n / (27000 * frame);
    double cmax_w = n / (21600 * frame), vrx_w = n / (300 * frame);
#define MAX(a, b) ((int)(a) > (int)(b) ? (int)(a) : (int)(b))
    printf("payload rate       %.3f Gbit/s\n", w * h * 20.0 * fps / 1e9);
    printf("packets per frame  %d (%.0f packets/s)\n", n, n * fps);
    printf("packet spacing     %.2f us (gapped), %.2f us (linear)\n",
           active * frame / n * 1e6, frame / n * 1e6);
    printf("narrow sender      burst at the switch CMAX %d, receiver buffer VRXFULL %d packets\n",
           MAX(4, cmax_n), MAX(8, vrx_n));
    printf("wide sender        burst at the switch CMAX %d, receiver buffer VRXFULL %d packets\n",
           MAX(16, cmax_w), MAX(720, vrx_w));
    printf("time in the buffer %.0f us (narrow), %.0f us (wide)\n",
           MAX(8, vrx_n) * active * frame / n * 1e6, MAX(720, vrx_w) * active * frame / n * 1e6);
}
/* BOOK:end */

static int64_t now_ns(clockid_t c)
{
    struct timespec t;
    clock_gettime(c, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* BOOK:packet */
/* One packet: RTP, high part of the sequence number, then one line segment (RFC 4175). */
static size_t packet(uint8_t *p, uint32_t seq, uint32_t ts, int last, int line, int offset,
                     const uint8_t *pixels, int bytes)
{
    p[0] = 0x80;
    p[1] = (uint8_t)(last << 7 | 112);                     /* marker = last packet of the frame */
    *(uint16_t *)(p + 2) = htons((uint16_t)seq);
    *(uint32_t *)(p + 4) = htonl(ts);                      /* 90 kHz, from the PTP time */
    *(uint32_t *)(p + 8) = htonl(0x2110);
    *(uint16_t *)(p + 12) = htons((uint16_t)(seq >> 16));  /* 16 bits last less than 1 s here */
    *(uint16_t *)(p + 14) = htons((uint16_t)bytes);
    *(uint16_t *)(p + 16) = htons((uint16_t)line);         /* bit 15: second field */
    *(uint16_t *)(p + 18) = htons((uint16_t)offset);       /* pixels; bit 15: another header */
    memcpy(p + HEAD, pixels, (size_t)bytes);
    return (size_t)(HEAD + bytes);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "plan")) {
        plan(atoi(argv[2]), atoi(argv[3]), atof(argv[4]));
        return 0;
    }
    if (argc != 7)
        return fprintf(stderr, "usage: see the source\n"), 2;
    int w = atoi(argv[1]), h = atoi(argv[2]), frames = atoi(argv[4]);
    double fps = atof(argv[3]);
    size_t stride = (size_t)w * 5 / 2;
    int fd = socket(AF_INET, SOCK_DGRAM, 0), buf = 8 << 20;
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[6])) };
    inet_pton(AF_INET, argv[5], &to.sin_addr);
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &buf, sizeof buf);
    if (connect(fd, (struct sockaddr *)&to, sizeof to))
        return perror("connect"), 1;
    uint8_t *frame = malloc(stride * (size_t)h), pkt[HEAD + PAYLOAD];
    int per_line = (int)((stride + PAYLOAD - 1) / PAYLOAD), total = per_line * h;
    int64_t period = (int64_t)(1e9 / fps), start = now_ns(CLOCK_TAI) / period * period + 2 * period;
    int64_t late_max = 0;
    uint32_t seq = 65000;                                  /* soon the 16-bit part wraps */

    /* BOOK:pace */
    for (int f = 0; f < frames && fread(frame, stride * (size_t)h, 1, stdin) == 1; f++) {
        int64_t t0 = start + f * period;                   /* frames start on multiples of T */
        uint32_t ts = (uint32_t)((__int128)t0 * 90000 / 1000000000);
        for (int n = 0; n < total; n++) {
            int64_t due = t0 + (int64_t)((double)period * 1080 / 1125 * n / total);
            while (now_ns(CLOCK_TAI) < due) { }            /* 4 us: too short for a sleep */
            int64_t late = now_ns(CLOCK_TAI) - due;
            if (late > late_max)
                late_max = late;
            int line = n / per_line, off = n % per_line * PAYLOAD;
            int len = (int)stride - off < PAYLOAD ? (int)stride - off : PAYLOAD;
            size_t size = packet(pkt, seq++, ts, n == total - 1, line, off / 5 * 2,
                                 frame + (size_t)line * stride + off, len);
            send(fd, pkt, size, 0);
        }
    }
    /* BOOK:end */
    printf("sent %u packets, worst delay of a packet %.1f us\n", seq - 65000, late_max / 1e3);
    free(frame);
    return 0;
}
