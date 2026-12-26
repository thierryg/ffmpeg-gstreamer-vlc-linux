/* srt.c: MPEG-TS over SRT with libsrt.
 *   srt listen PORT LATENCY_MS > out.ts
 *   srt call HOST PORT LATENCY_MS < in.ts      the input gives the speed (ffmpeg -re)
 * SRT_PASS in the environment enables the encryption.
 * Build: gcc -O2 -Wall srt.c -o srt $(pkg-config --cflags --libs srt) */
#include <arpa/inet.h>
#include <srt/srt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { CHUNK = 1316 }; /* 7 packets of 188 bytes */

static int fail(const char *what) {
    return fprintf(stderr, "%s: %s\n", what, srt_getlasterror_str()), 1;
}

/* BOOK:srt */
static SRTSOCKET make(int latency) {
    SRTSOCKET s = srt_create_socket();
    const char *pass = getenv("SRT_PASS");
    srt_setsockflag(s, SRTO_LATENCY, &latency, sizeof latency);
    if (pass) srt_setsockflag(s, SRTO_PASSPHRASE, pass, (int)strlen(pass));
    return s;
}

static int listener(struct sockaddr_in *me, int latency) {
    char b[CHUNK];
    SRTSOCKET s = make(latency);
    if (srt_bind(s, (struct sockaddr *)me, sizeof *me) == SRT_ERROR ||
        srt_listen(s, 1) == SRT_ERROR)
        return fail("listen");
    SRTSOCKET c = srt_accept(s, NULL, NULL); /* inherits the options of s */
    if (c == SRT_INVALID_SOCK) return fail("accept");
    for (int n; (n = srt_recvmsg(c, b, sizeof b)) > 0;) /* error = connection closed */
        fwrite(b, 1, (size_t)n, stdout);
    return srt_close(c) == SRT_ERROR;
}
/* BOOK:end */

static int call(struct sockaddr_in *to, int latency) {
    char b[CHUNK];
    SRTSOCKET s = make(latency);
    if (srt_connect(s, (struct sockaddr *)to, sizeof *to) == SRT_ERROR) return fail("connect");
    for (size_t n; (n = fread(b, 1, sizeof b, stdin)) > 0;)
        if (srt_sendmsg2(s, b, (int)n, NULL) == SRT_ERROR) return fail("send");
    usleep(((unsigned)latency + 200) * 1000); /* the last retransmissions */
    SRT_TRACEBSTATS st;
    srt_bstats(s, &st, 0);
    fprintf(stderr, "sent %lld packets, retransmitted %d, rtt %.1f ms\n",
            (long long)st.pktSentTotal, st.pktRetransTotal, st.msRTT);
    return srt_close(s) == SRT_ERROR;
}

int main(int argc, char **argv) {
    if (argc < 4)
        return fprintf(stderr, "usage: srt listen PORT LATENCY | srt call HOST PORT LATENCY\n"),
               2;
    int caller = argc == 5;
    struct sockaddr_in a = {.sin_family = AF_INET};
    a.sin_port = htons((uint16_t)atoi(argv[caller ? 3 : 2]));
    srt_startup();
    if (caller) inet_pton(AF_INET, argv[2], &a.sin_addr);
    int r = caller ? call(&a, atoi(argv[4])) : listener(&a, atoi(argv[3]));
    srt_cleanup();
    return r;
}
