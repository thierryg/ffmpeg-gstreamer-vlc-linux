/* hwpick OUT [ENCODER...]: uses the first H.264 encoder that really works.
 * Default order: h264_nvenc h264_vaapi h264_qsv libx264. */
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>

enum { W = 1280, H = 720 };

static AVFrame *picture(int n)                             /* a moving gray ramp, NV12 */
{
    AVFrame *f = av_frame_alloc();
    f->format = AV_PIX_FMT_NV12, f->width = W, f->height = H, f->pts = n;
    if (av_frame_get_buffer(f, 0) < 0)
        return av_frame_free(&f), NULL;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            f->data[0][y * f->linesize[0] + x] = (uint8_t)(x + y + 4 * n);
    memset(f->data[1], 128, (size_t)f->linesize[1] * H / 2);
    return f;
}

/* BOOK:try */
/* Opens an encoder and encodes "count" pictures. Returns the number of packets, or an error. */
static int encode(const char *name, int count, FILE *out)
{
    const AVCodec *codec = avcodec_find_encoder_by_name(name);
    if (!codec)
        return AVERROR_ENCODER_NOT_FOUND;                  /* not in this build */
    AVCodecContext *c = avcodec_alloc_context3(codec);
    AVBufferRef *dev = NULL, *pool = NULL;
    AVPacket *pkt = av_packet_alloc();
    int packets = 0, r = 0, vaapi = !!strstr(name, "vaapi");
    c->width = W, c->height = H, c->time_base = (AVRational){ 1, 30 }, c->bit_rate = 2000000;
    c->pix_fmt = vaapi ? AV_PIX_FMT_VAAPI : AV_PIX_FMT_NV12;
    if (vaapi) {                                           /* it accepts only GPU surfaces */
        r = av_hwdevice_ctx_create(&dev, AV_HWDEVICE_TYPE_VAAPI, getenv("VAAPI_DEVICE"), NULL, 0);
        if (r >= 0 && (pool = av_hwframe_ctx_alloc(dev))) {
            AVHWFramesContext *h = (AVHWFramesContext *)pool->data;
            h->format = c->pix_fmt, h->sw_format = AV_PIX_FMT_NV12;
            h->width = W, h->height = H, h->initial_pool_size = 20;
            r = av_hwframe_ctx_init(pool);
            c->hw_frames_ctx = av_buffer_ref(pool);
        }
    }
    if (r >= 0)
        r = avcodec_open2(c, codec, NULL);                 /* most failures appear here */
    for (int i = 0; r >= 0 && i <= count; i++) {
        AVFrame *f = i < count ? picture(i) : NULL, *g = NULL;      /* NULL: flush */
        if (f && vaapi) {
            g = av_frame_alloc();
            if ((r = av_hwframe_get_buffer(pool, g, 0)) >= 0)
                r = av_hwframe_transfer_data(g, f, 0);
            g->pts = f->pts;
        }
        if (r >= 0)
            r = avcodec_send_frame(c, g ? g : f);
        while (r >= 0 && avcodec_receive_packet(c, pkt) >= 0) {
            fwrite(pkt->data, 1, (size_t)pkt->size, out);
            av_packet_unref(pkt), packets++;
        }
        av_frame_free(&f), av_frame_free(&g);
    }
    av_packet_free(&pkt), avcodec_free_context(&c), av_buffer_unref(&pool), av_buffer_unref(&dev);
    return r < 0 ? r : packets;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    static char *order[] = { "h264_nvenc", "h264_vaapi", "h264_qsv", "libx264", NULL };
    char **name = argc > 2 ? argv + 2 : order;
    if (argc < 2)
        return fprintf(stderr, "usage: hwpick OUT.h264 [ENCODER...]\n"), 2;
    av_log_set_level(AV_LOG_QUIET);
    for (; *name; name++) {
        FILE *nowhere = fopen("/dev/null", "w");
        int r = encode(*name, 5, nowhere);
        fclose(nowhere);
        printf("%-12s %s\n", *name,
               r == 5 ? "OK" : r >= 0 ? "packets are missing" : av_err2str(r));
        if (r != 5)
            continue;
        FILE *out = fopen(argv[1], "wb");
        printf("selected %s: %d frames\n", *name, out ? encode(*name, 90, out) : -1);
        return out ? fclose(out) : 1;
    }
    return 1;
}
