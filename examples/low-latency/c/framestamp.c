/* framestamp.c: measure the latency of any video chain with a time stamp inside the picture.
 *   framestamp gen  W H FPS FRAMES     raw yuv420p on stdout, in real time
 *   framestamp read W H [SKIP] [CSV]   raw yuv420p on stdin, statistics on stderr
 * The generator writes the time (56 bits of microseconds + 8 bits of checksum) as 64 black or
 * white blocks of 16 x 16 pixels. The pattern survives scaling-free lossy compression.
 * SKIP ignores the first frames (start of the encoder). Both ends need the same clock: the same
 * machine, or two machines synchronized with PTP.
 * Build: gcc -O2 -Wall framestamp.c -o framestamp -lm */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { B = 16, PER_ROW = 32, ROWS = 2 };

static uint64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return t.tv_sec * 1000000ull + t.tv_nsec / 1000;
}

static uint8_t checksum(uint64_t v)          /* CRC-8, polynomial 0x07 */
{
    uint8_t c = 0xff;
    for (int i = 6; i >= 0; i--) {
        c ^= v >> (8 * i);
        for (int k = 0; k < 8; k++) c = c & 0x80 ? c << 1 ^ 7 : c << 1;
    }
    return c;
}

/* BOOK:pattern */
static void stamp(uint8_t *y, int w, uint64_t us)
{
    uint64_t v = (us & ((1ull << 56) - 1)) << 8 | checksum(us & ((1ull << 56) - 1));
    for (int b = 0; b < 64; b++)
        for (int r = 0; r < B; r++)
            memset(y + (b / PER_ROW * B + r) * w + b % PER_ROW * B,
                   v >> (63 - b) & 1 ? 235 : 16, B);
}

static int unstamp(const uint8_t *y, int w, uint64_t *us)
{
    uint64_t v = 0;
    for (int b = 0; b < 64; b++) {
        int sum = 0;                         /* the center of the block: no ringing */
        for (int r = B / 4; r < 3 * B / 4; r++)
            for (int c = B / 4; c < 3 * B / 4; c++)
                sum += y[(b / PER_ROW * B + r) * w + b % PER_ROW * B + c];
        v = v << 1 | (sum > 126 * (B / 2) * (B / 2));
    }
    *us = v >> 8;
    return checksum(*us) == (v & 255);
}
/* BOOK:end */

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
    if (argc < 4 || (*argv[1] == 'g' && argc < 6)) { fprintf(stderr, "see framestamp.c\n"); return 2; }
    int w = atoi(argv[2]), h = atoi(argv[3]);
    size_t size = (size_t)w * h * 3 / 2;
    uint8_t *f = malloc(size);
    if (w < PER_ROW * B || h < ROWS * B || !f) { fprintf(stderr, "minimum size 512 x 32\n"); return 2; }
    setvbuf(stdout, NULL, _IONBF, 0);

    if (*argv[1] == 'g') {
        double fps = atof(argv[4]);
        uint64_t t0 = now_us();
        uint32_t rng = 1;
        for (int n = 0, max = atoi(argv[5]); n < max; n++) {
            for (int y = 0; y < h; y++)      /* moving diagonal and noise: work for the encoder */
                for (int x = 0; x < w; x++) {
                    rng = rng * 1664525 + 1013904223;
                    f[y * w + x] = 60 + ((x + y + 4 * n) >> 1 & 127) + (rng >> 29);
                }
            memset(f + w * h, 110 + n % 40, w * h / 4);
            memset(f + w * h * 5 / 4, 140, w * h / 4);
            uint64_t due = t0 + (uint64_t)(n * 1e6 / fps), t = now_us();
            if (t < due) {
                struct timespec d = { (due - t) / 1000000, (due - t) % 1000000 * 1000 };
                nanosleep(&d, NULL);
            }
            stamp(f, w, now_us());           /* the last operation before the output */
            if (fwrite(f, 1, size, stdout) != size) break;
        }
        return 0;
    }

    /* BOOK:read */
    int skip = argc > 4 ? atoi(argv[4]) : 0, n = 0, bad = 0, total = 0;
    FILE *csv = argc > 5 ? fopen(argv[5], "w") : NULL;
    double *lat = malloc(sizeof *lat * 1000000), sum = 0, dev = 0;
    while (n < 1000000 && fread(f, 1, size, stdin) == size) {
        uint64_t sent, t = now_us();
        if (total++ < skip) continue;
        if (!unstamp(f, w, &sent)) { bad++; continue; }
        lat[n] = (double)(int64_t)(t - sent) / 1000;
        if (n) dev += fabs(lat[n] - lat[n - 1]);         /* packet delay variation */
        if (csv) fprintf(csv, "%d,%.3f\n", total, lat[n]);
        sum += lat[n++];
    }
    if (!n) {
        fprintf(stderr, "no readable frame (%d frames, %d damaged)\n", total, bad);
        return 1;
    }
    qsort(lat, n, sizeof *lat, cmp);
    fprintf(stderr, "frames %d, damaged %d, latency ms: min %.1f p50 %.1f mean %.1f p95 %.1f "
            "p99 %.1f max %.1f, variation %.2f\n", n, bad, lat[0], lat[n / 2], sum / n,
            lat[(int)((n - 1) * .95)], lat[(int)((n - 1) * .99)], lat[n - 1],
            n > 1 ? dev / (n - 1) : 0);
    /* BOOK:end */
    return 0;
}
