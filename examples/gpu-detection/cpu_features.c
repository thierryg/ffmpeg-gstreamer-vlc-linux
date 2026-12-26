/* cpu_features.c: CPU features at run time, and what they bring to one pixel loop.
 *   gcc -O3 cpu_features.c -o cpu_features        (x86-64 and ARM64) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__aarch64__)
#include <asm/hwcap.h>
#include <sys/auxv.h>
#endif

enum { W = 1920, H = 1080, N = W * H / 64 * 64 };

/* BOOK:clones */
/* One source, several machine versions: the loader picks one at startup (IFUNC). */
#if defined(__x86_64__)
__attribute__((target_clones("default", "sse4.1", "avx2", "arch=x86-64-v4")))
#endif
void blend(uint8_t *restrict d, const uint8_t *a, const uint8_t *b, int alpha, int n)
{
    for (int i = 0; i < n; i++)
        d[i] = (a[i] * alpha + b[i] * (256 - alpha) + 128) >> 8;
}

__attribute__((optimize("no-tree-vectorize"), noinline))
void blend_scalar(uint8_t *restrict d, const uint8_t *a, const uint8_t *b, int alpha, int n)
{
    for (int i = 0; i < n; i++)
        d[i] = (a[i] * alpha + b[i] * (256 - alpha) + 128) >> 8;
}
/* BOOK:end */

static double ms(void (*f)(uint8_t *restrict, const uint8_t *, const uint8_t *, int, int),
                 uint8_t *d, const uint8_t *a, const uint8_t *b)
{
    double best = 1e9;
    for (int r = 0; r < 30; r++) {
        struct timespec s, e;
        clock_gettime(CLOCK_MONOTONIC, &s);
        f(d, a, b, 77, N);
        clock_gettime(CLOCK_MONOTONIC, &e);
        double t = (e.tv_sec - s.tv_sec) * 1e3 + (e.tv_nsec - s.tv_nsec) / 1e6;
        if (t < best) best = t;
    }
    return best;
}

int main(void)
{
    /* BOOK:detect */
#if defined(__x86_64__)
#define F(x) if (__builtin_cpu_supports(x)) printf(" %s", x)
    __builtin_cpu_init();
    F("mmx"); F("sse"); F("sse2"); F("sse3"); F("ssse3"); F("sse4.1"); F("sse4.2");
    F("avx"); F("avx2"); F("avx512f"); F("avx512bw"); F("avx512vnni");
#elif defined(__aarch64__)
    unsigned long h = getauxval(AT_HWCAP), h2 = getauxval(AT_HWCAP2);
    printf("%s%s%s%s", h & HWCAP_ASIMD ? " neon" : "", h & HWCAP_ASIMDDP ? " dotprod" : "",
           h & HWCAP_SVE ? " sve" : "", h2 & HWCAP2_SVE2 ? " sve2" : "");
#endif
    /* BOOK:end */
    uint8_t *a = aligned_alloc(64, N), *b = aligned_alloc(64, N);
    uint8_t *c = aligned_alloc(64, N), *d = aligned_alloc(64, N);
    for (int i = 0; i < N; i++) { a[i] = i * 7; b[i] = i * 13; }
    double s = ms(blend_scalar, c, a, b), v = ms(blend, d, a, b);
    printf("\nblend of a %dx%d plane: scalar %.2f ms, dispatched %.2f ms, x%.1f, identical: %s\n",
           W, H, s, v, s / v, memcmp(c, d, N) ? "NO" : "yes");
    return memcmp(c, d, N) != 0;
}
