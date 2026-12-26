/* srt_ts.c: send or receive a file through SRT with libsrt, and print the statistics.
 *   srt_ts recv PORT LATENCY_MS > out.ts            listener
 *   srt_ts send HOST PORT LATENCY_MS KBPS < in.ts   caller
 * SRT_PASS in the environment enables AES-128 (10 to 79 characters).
 * Build: gcc -O2 -Wall srt_ts.c -o srt_ts $(pkg-config --cflags --libs srt) */
#include <arpa/inet.h>
#include <srt/srt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { CHUNK = 1316 };

static int fail(const char *w) { fprintf(stderr, "%s: %s\n", w, srt_getlasterror_str()); return 1; }

/* BOOK:options */
static void options(SRTSOCKET s, int latency)
{
    int live = SRTT_LIVE;
    const char *pass = getenv("SRT_PASS");
    srt_setsockflag(s, SRTO_TRANSTYPE, &live, sizeof live);     /* sets the live defaults */
    srt_setsockflag(s, SRTO_LATENCY, &latency, sizeof latency); /* both directions */
    if (pass)
        srt_setsockflag(s, SRTO_PASSPHRASE, pass, (int)strlen(pass));
}

static void stats(SRTSOCKET s, const char *who)
{
    SRT_TRACEBSTATS b;
    if (srt_bstats(s, &b, 0) == SRT_ERROR) return;
    fprintf(stderr, "%s: rtt %.1f ms, sent %lld, retransmitted %d, received %lld, "
            "lost %d, too late %d, undecrypted %d, bandwidth %.0f Mbit/s\n", who, b.msRTT,
            (long long)b.pktSentTotal, b.pktRetransTotal, (long long)b.pktRecvTotal,
            b.pktRcvLossTotal, b.pktRcvDropTotal, b.pktRcvUndecryptTotal, b.mbpsBandwidth);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    char buf[CHUNK];
    int recv = argc == 4 && *argv[1] == 'r', n;
    if (!recv && argc != 6) { fprintf(stderr, "see the comment in srt_ts.c\n"); return 2; }

    srt_startup();
    SRTSOCKET s = srt_create_socket();
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(atoi(argv[recv ? 2 : 3])) };
    options(s, atoi(argv[recv ? 3 : 4]));
    if (recv) {
        /* BOOK:listener */
        if (srt_bind(s, (void *)&a, sizeof a) == SRT_ERROR || srt_listen(s, 1) == SRT_ERROR)
            return fail("listen");
        SRTSOCKET c = srt_accept(s, NULL, NULL);
        if (c == SRT_INVALID_SOCK) return fail("accept");
        while ((n = srt_recvmsg(c, buf, sizeof buf)) > 0) {      /* one message = one chunk */
            fwrite(buf, 1, n, stdout);
            static int count;
            if (++count % 500 == 0) stats(c, "receiver");
        }
        stats(c, "receiver, final");
        srt_close(c);
        /* BOOK:end */
    } else {
        double step = CHUNK * 8 / atof(argv[5]) * 1e6;           /* ns per chunk */
        struct timespec t;
        inet_pton(AF_INET, argv[2], &a.sin_addr);
        if (srt_connect(s, (void *)&a, sizeof a) == SRT_ERROR) return fail("connect");
        clock_gettime(CLOCK_MONOTONIC, &t);
        while ((n = (int)fread(buf, 1, sizeof buf, stdin)) > 0) {
            if (srt_sendmsg2(s, buf, n, NULL) == SRT_ERROR) return fail("send");
            t.tv_nsec += (long)step;
            while (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
        }
        struct timespec w = { 2, 0 };                            /* let the last ARQ finish */
        nanosleep(&w, NULL);
        stats(s, "sender, final");
    }
    srt_close(s);
    srt_cleanup();
    return 0;
}
