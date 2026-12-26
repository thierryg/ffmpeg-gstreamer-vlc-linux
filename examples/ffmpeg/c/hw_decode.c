/* hw_decode.c: decode with a hardware device and report where each frame really lives.
 * Usage: hw_decode TYPE[:DEVICE] FILE      e.g. vaapi:/dev/dri/renderD128, cuda, qsv, vulkan */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <string.h>
#include <time.h>
#include "ff.h"

/* BOOK:getformat */
/* Called by the decoder, best format first, when the stream parameters are known. */
static enum AVPixelFormat pick(AVCodecContext *c, const enum AVPixelFormat *list)
{
    enum AVPixelFormat want = *(enum AVPixelFormat *)c->opaque;
    for (const enum AVPixelFormat *p = list; *p != AV_PIX_FMT_NONE; p++)
        if (*p == want)
            return want;
    fprintf(stderr, "the hardware refuses this stream (%s, profile %d): software decoding\n",
            avcodec_get_name(c->codec_id), c->profile);
    return avcodec_default_get_format(c, list);
}
/* BOOK:end */

static double now(clockid_t c)
{
    struct timespec t;
    clock_gettime(c, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: %s TYPE[:DEVICE] FILE\n", argv[0]), 2;
    char *dev = strchr(argv[1], ':');
    if (dev) *dev++ = 0;
    /* BOOK:device */
    enum AVHWDeviceType type = av_hwdevice_find_type_by_name(argv[1]);
    if (type == AV_HWDEVICE_TYPE_NONE) {
        fprintf(stderr, "types in this build:");
        while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE)
            fprintf(stderr, " %s", av_hwdevice_get_type_name(type));
        return fputc('\n', stderr), 1;
    }
    AVFormatContext *fmt = NULL;
    const AVCodec *codec = NULL;
    CHECK(avformat_open_input(&fmt, argv[2], NULL, NULL));
    CHECK(avformat_find_stream_info(fmt, NULL));
    int si = CHECK(av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0));

    /* Ask the decoder which pixel format represents a surface of this device. */
    enum AVPixelFormat hwfmt = AV_PIX_FMT_NONE;
    const AVCodecHWConfig *cfg;
    for (int i = 0; (cfg = avcodec_get_hw_config(codec, i)); i++)
        if (cfg->device_type == type && cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
            hwfmt = cfg->pix_fmt;
    if (hwfmt == AV_PIX_FMT_NONE)
        return fprintf(stderr, "%s has no %s support in this build\n", codec->name, argv[1]), 1;

    AVBufferRef *device = NULL;
    CHECK(av_hwdevice_ctx_create(&device, type, dev, NULL, 0));   /* opens the real device */
    AVCodecContext *dec = NEED(avcodec_alloc_context3(codec));
    CHECK(avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar));
    dec->hw_device_ctx = NEED(av_buffer_ref(device));             /* the decoder owns this one */
    dec->opaque = &hwfmt;
    dec->get_format = pick;
    CHECK(avcodec_open2(dec, codec, NULL));
    /* BOOK:end */

    AVPacket *pkt = NEED(av_packet_alloc());
    AVFrame *f = NEED(av_frame_alloc()), *sw = NEED(av_frame_alloc());
    int n = 0, hw = 0, end = 0, r;
    double t0 = now(CLOCK_MONOTONIC), c0 = now(CLOCK_PROCESS_CPUTIME_ID);
    while (!end) {
        end = av_read_frame(fmt, pkt) < 0;
        if (!end && pkt->stream_index != si) { av_packet_unref(pkt); continue; }
        CHECK(avcodec_send_packet(dec, end ? NULL : pkt));
        av_packet_unref(pkt);
        /* BOOK:proof */
        while ((r = avcodec_receive_frame(dec, f)) >= 0) {
            if (f->format == hwfmt && f->hw_frames_ctx) {    /* the only proof of acceleration */
                const AVHWFramesContext *fc = (void *)f->hw_frames_ctx->data;
                if (!hw++) {
                    printf("first frame: %s surface, content %s, pool %dx%d\n",
                           av_get_pix_fmt_name(f->format), av_get_pix_fmt_name(fc->sw_format),
                           fc->width, fc->height);
                    CHECK(av_hwframe_transfer_data(sw, f, 0));      /* copy to system memory */
                    printf("downloaded: %s, %dx%d, linesize %d\n",
                           av_get_pix_fmt_name(sw->format), sw->width, sw->height,
                           sw->linesize[0]);
                    av_frame_unref(sw);
                }
            }
            n++;
            av_frame_unref(f);
        }
        /* BOOK:end */
        if (r != AVERROR(EAGAIN) && r != AVERROR_EOF) CHECK(r);
    }
    double t = now(CLOCK_MONOTONIC) - t0, c = now(CLOCK_PROCESS_CPUTIME_ID) - c0;
    printf("%d frames, %d in hardware, %.0f fps, %.2f s of CPU\n", n, hw, n / t, c);
    av_frame_free(&sw), av_frame_free(&f), av_packet_free(&pkt);
    avcodec_free_context(&dec);
    av_buffer_unref(&device);
    avformat_close_input(&fmt);
    return hw == n ? 0 : 3;
}
