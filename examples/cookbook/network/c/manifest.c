/* manifest.c: read an HLS or DASH manifest, choose a rendition, download the latest segments.
 *   manifest URL KBPS COUNT OUT
 * Text search, no XML library: enough for the manifests of one known packager.
 * Build: gcc -O2 -Wall manifest.c -o manifest */
#include "http.h"

enum { MAX = 4096, LEN = 1024 };
static char name[MAX][LEN]; /* initialization first, then media */
static int names, inits;

static void add(const char *base, const char *ref, int n) /* relative to the manifest */
{
    int dir = strstr(ref, "://") ? 0 : (int)(strrchr(base, '/') - base) + 1;
    if (names < MAX && n > 0) snprintf(name[names++], LEN, "%.*s%.*s", dir, base, n, ref);
}

static const char *attr(const char *at, const char *end, const char *key) {
    const char *p = strstr(at, key); /* key: ' id="' or ',BANDWIDTH=' */
    return p && p < end ? p + strlen(key) : NULL;
}

/* Best rate below 80 % of the throughput; otherwise the smallest. */
static int better(long rate, long best, long limit) {
    return !best || (rate <= limit ? best > limit || rate > best : best > limit && rate < best);
}

static void hls(const char *url, const char *text) {
    for (const char *p = text, *e; *p; p = *e ? e + 1 : e) {
        e = p + strcspn(p, "\r\n");
        const char *map = attr(p, e, "#EXT-X-MAP:URI=\"");
        if (map)
            add(url, map, (int)strcspn(map, "\"")), inits++;
        else if (*p != '#')
            add(url, p, (int)(e - p));
    }
}

static void expand(const char *url, const char *t, const char *id, int number) {
    char out[LEN] = "", fmt[16];
    for (size_t n = 0; *t && *t != '"' && n < LEN - 64;) {
        int width = 1, used = 0;
        if (!strncmp(t, "$RepresentationID$", 18))
            n += (size_t)sprintf(out + n, "%.*s", (int)strcspn(id, "\""), id), t += 18;
        else if (!strncmp(t, "$Number", 7)) {
            sscanf(t + 7, "%%0%dd%n", &width, &used);
            snprintf(fmt, sizeof fmt, "%%0%dd", width);
            n += (size_t)sprintf(out + n, fmt, number), t += 7 + used + 1;
        } else
            out[n++] = *t++;
    }
    add(url, out, (int)strlen(out));
}

/* BOOK:parse */
static long dash(const char *url, const char *text, long limit) {
    const char *rep = NULL, *id, *t, *end, *v;
    long rate = 0;
    for (const char *p = text; (p = strstr(p, "<Representation ")); p++) {
        end = strchr(p, '>');
        if (attr(p, end, " width=\"") && (v = attr(p, end, " bandwidth=\"")) &&
            better(atol(v), rate, limit))
            rate = atol(v), rep = p;
    }
    if (!rep || !(t = strstr(rep, "<SegmentTemplate"))) /* FFmpeg writes one in each of them */
        return 0;
    id = attr(rep, strchr(rep, '>'), " id=\"");
    end = strchr(t, '>');
    int n = (v = attr(t, end, " startNumber=\"")) ? atoi(v) : 1;
    expand(url, attr(t, end, " initialization=\""), id, 0), inits = 1;
    for (const char *s = t, *stop = strstr(t, "</SegmentTimeline>");
         (s = strstr(s, "<S ")) && s < stop; s++)
        for (int r = (v = attr(s, strchr(s, '>'), " r=\"")) ? atoi(v) : 0; r >= 0; r--)
            expand(url, attr(t, end, " media=\""), id, n++);
    return rate;
}
/* BOOK:end */

int main(int argc, char **argv) {
    size_t size, total = 0;
    char *text = argc == 5 ? http(argv[1], NULL, NULL, &size) : NULL, url[LEN];
    if (!text)
        return fprintf(stderr, "usage: manifest URL KBPS COUNT OUT (or the download failed)\n"),
               2;
    long limit = atol(argv[2]) * 800, rate = 0;
    snprintf(url, sizeof url, "%s", argv[1]);
    if (strncmp(text, "#EXTM3U", 7)) {
        rate = dash(url, text, limit);
    } else {
        const char *best = NULL, *v;
        for (char *p = text; (p = strstr(p, "#EXT-X-STREAM-INF:")); p++) {
            char *e = strchr(p, '\n');
            if (e && ((v = attr(p, e, ":BANDWIDTH=")) || (v = attr(p, e, ",BANDWIDTH="))) &&
                better(atol(v), rate, limit))
                rate = atol(v), best = e + 1;
        }
        if (best) {
            add(argv[1], best, (int)strcspn(best, "\r\n"));
            snprintf(url, sizeof url, "%s", name[--names]);
            free(text);
            text = http(url, NULL, NULL, &size);
        }
        if (text) hls(url, text);
    }
    FILE *f = fopen(argv[4], "wb");
    int media = names - inits, first = media > atoi(argv[3]) ? names - atoi(argv[3]) : inits;
    for (int i = 0; i < names && f; i++) {
        char *b = i < inits || i >= first ? http(name[i], NULL, NULL, &size) : NULL;
        if (b) total += fwrite(b, 1, size, f);
        free(b);
    }
    printf("rendition %ld bit/s, %d of %d segments, %zu bytes\n", rate, names - first, media,
           total);
    free(text);
    return !total || !f || fclose(f);
}
