/* logcb.c: route the messages of FFmpeg to structured JSON lines, with a filter by component.
 * Usage: logcb URL [LEVEL [COMPONENT]]      e.g. logcb file.mp4 debug h264 */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avstring.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "ff.h"

/* BOOK:callback */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const char *only;                                     /* component to keep, or NULL */
static atomic_int counts[8];                                 /* one counter per severity */

static const char *level_name(int l)
{
    static const char *n[] = {"panic", "fatal", "error", "warning", "info", "verbose", "debug",
                              "trace"};
    return n[av_clip(l / 8, 0, 7)];
}

static void log_json(void *ctx, int level, const char *fmt, va_list ap)
{
    static _Thread_local char pending[2048];                 /* a message can come in pieces */
    char line[1024];
    level &= 0xff;                                           /* bits 8-15 carry a color */
    if (level > av_log_get_level())                         /* the callback receives everything */
        return;
    const AVClass *cls = ctx ? *(const AVClass **)ctx : NULL;
    const char *name = cls ? cls->item_name(ctx) : "app";
    if (only && !strstr(name, only))
        return;
    vsnprintf(line, sizeof line, fmt, ap);
    av_strlcat(pending, line, sizeof pending);
    size_t n = strlen(pending);
    if (!n || (pending[n - 1] != '\n' && n < sizeof pending - 1))
        return;                                              /* wait for the end of the line */
    pending[strcspn(pending, "\r\n")] = 0;
    atomic_fetch_add(&counts[av_clip(level / 8, 0, 7)], 1);

    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);                     /* same clock as journald and dmesg */
    pthread_mutex_lock(&lock);                               /* codecs log from several threads */
    fprintf(stderr, "{\"mono\":%lld.%06ld,\"level\":\"%s\",\"component\":\"%s\","
            "\"object\":\"%p\",\"msg\":\"",
            (long long)t.tv_sec, t.tv_nsec / 1000, level_name(level), name, ctx);
    for (const char *p = pending; *p; p++)
        if (*p == '"' || *p == '\\') fprintf(stderr, "\\%c", *p);
        else if ((unsigned char)*p < 32) fprintf(stderr, "\\u%04x", *p);
        else fputc(*p, stderr);
    fputs("\"}\n", stderr);
    pthread_mutex_unlock(&lock);
    pending[0] = 0;
}
/* BOOK:end */

static int parse_level(const char *s)
{
    for (int l = AV_LOG_PANIC; l <= AV_LOG_TRACE; l += 8)
        if (!strcmp(s, level_name(l))) return l;
    return AV_LOG_INFO;
}

int main(int argc, char **argv)
{
    if (argc < 2) return fprintf(stderr, "usage: %s URL [LEVEL [COMPONENT]]\n", argv[0]), 2;
    av_log_set_level(argc > 2 ? parse_level(argv[2]) : AV_LOG_INFO);
    only = argc > 3 ? argv[3] : NULL;
    av_log_set_callback(log_json);                          /* process-wide: set it once, early */

    AVFormatContext *fmt = NULL;
    int r = avformat_open_input(&fmt, argv[1], NULL, NULL);
    if (r < 0) {
        av_log(NULL, AV_LOG_ERROR, "cannot open %s: %s\n", argv[1], av_err2str(r));
        return 1;
    }
    r = avformat_find_stream_info(fmt, NULL);
    const AVCodec *codec = NULL;
    int si = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    int n = 0;
    if (si >= 0) {
        AVCodecContext *dec = NEED(avcodec_alloc_context3(codec));
        AVPacket *pkt = NEED(av_packet_alloc());
        AVFrame *f = NEED(av_frame_alloc());
        avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar);
        CHECK(avcodec_open2(dec, codec, NULL));
        while (av_read_frame(fmt, pkt) >= 0) {
            if (pkt->stream_index == si && avcodec_send_packet(dec, pkt) >= 0)
                while (avcodec_receive_frame(dec, f) >= 0) n++;
            av_packet_unref(pkt);
        }
        avcodec_send_packet(dec, NULL);
        while (avcodec_receive_frame(dec, f) >= 0) n++;
        av_frame_free(&f), av_packet_free(&pkt), avcodec_free_context(&dec);
    }
    avformat_close_input(&fmt);
    printf("%d frames, %d errors, %d warnings\n", n, counts[AV_LOG_ERROR / 8],
           counts[AV_LOG_WARNING / 8]);
    return 0;
}
