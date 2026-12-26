/* ffmpeg-vaapi-transcode.c: decode, scale, and encode on the GPU; no pixel enters system memory.
 * Usage: ffmpeg-vaapi-transcode INPUT OUTPUT [DEVICE [WIDTH [HEIGHT]]] */
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include "../ffmpeg/c/ff.h"

static AVFilterGraph *graph;
static AVFilterContext *src, *sink;
static AVCodecContext *dec, *enc;
static AVFormatContext *in, *out;
static AVStream *ist, *ost;
static AVPacket *pkt, *opkt;

static enum AVPixelFormat only_vaapi(AVCodecContext *c, const enum AVPixelFormat *p)
{
    (void)c;
    for (; *p != AV_PIX_FMT_NONE; p++)
        if (*p == AV_PIX_FMT_VAAPI) return *p;
    return AV_PIX_FMT_NONE;                                /* fail: no silent software fallback */
}

/* BOOK:graph */
/* The surfaces and their pool are known only after the first frame is decoded. */
static void open_graph(const AVFrame *f, int w, int h)
{
    char scale[96];
    graph = NEED(avfilter_graph_alloc());
    src = NEED(avfilter_graph_alloc_filter(graph, avfilter_get_by_name("buffer"), "in"));
    AVBufferSrcParameters *p = NEED(av_buffersrc_parameters_alloc());
    p->format = f->format, p->width = f->width, p->height = f->height;
    p->time_base = ist->time_base;
    p->frame_rate = ist->avg_frame_rate;
    p->color_space = f->colorspace, p->color_range = f->color_range;
    p->hw_frames_ctx = f->hw_frames_ctx;                     /* the graph works on this pool */
    CHECK(av_buffersrc_parameters_set(src, p));
    av_free(p);
    CHECK(avfilter_init_str(src, NULL));
    CHECK(avfilter_graph_create_filter(&sink, avfilter_get_by_name("buffersink"), "out", NULL,
                                       NULL, graph));
    snprintf(scale, sizeof scale, "scale_vaapi=w=%d:h=%d:format=nv12", w, h);
    AVFilterInOut *o = avfilter_inout_alloc(), *i = avfilter_inout_alloc();
    *o = (AVFilterInOut){av_strdup("in"), src, 0, NULL};
    *i = (AVFilterInOut){av_strdup("out"), sink, 0, NULL};
    CHECK(avfilter_graph_parse_ptr(graph, scale, &i, &o, NULL));
    CHECK(avfilter_graph_config(graph, NULL));
    avfilter_inout_free(&i), avfilter_inout_free(&o);
}

static void open_encoder(void)
{
    const AVCodec *c = NEED(avcodec_find_encoder_by_name("hevc_vaapi"));
    enc = NEED(avcodec_alloc_context3(c));
    enc->width = av_buffersink_get_w(sink), enc->height = av_buffersink_get_h(sink);
    enc->time_base = av_buffersink_get_time_base(sink);
    enc->framerate = ist->avg_frame_rate;
    enc->pix_fmt = AV_PIX_FMT_VAAPI;
    enc->hw_frames_ctx = av_buffer_ref(av_buffersink_get_hw_frames_ctx(sink));  /* shared pool */
    enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    av_opt_set_int(enc->priv_data, "qp", 25, 0);
    CHECK(avcodec_open2(enc, c, NULL));
    ost = NEED(avformat_new_stream(out, NULL));
    ost->time_base = enc->time_base;
    CHECK(avcodec_parameters_from_context(ost->codecpar, enc));
    CHECK(avformat_write_header(out, NULL));
}
/* BOOK:end */

static void encode(AVFrame *f)
{
    CHECK(avcodec_send_frame(enc, f));
    while (avcodec_receive_packet(enc, opkt) >= 0) {
        av_packet_rescale_ts(opkt, enc->time_base, ost->time_base);
        opkt->stream_index = 0;
        CHECK(av_interleaved_write_frame(out, opkt));
    }
}

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: %s IN OUT [DEVICE [W [H]]]\n", argv[0]), 2;
    int w = argc > 4 ? atoi(argv[4]) : 1280, h = argc > 5 ? atoi(argv[5]) : 720, n = 0;
    const AVCodec *c = NULL;
    CHECK(avformat_open_input(&in, argv[1], NULL, NULL));
    CHECK(avformat_find_stream_info(in, NULL));
    ist = in->streams[CHECK(av_find_best_stream(in, AVMEDIA_TYPE_VIDEO, -1, -1, &c, 0))];
    dec = NEED(avcodec_alloc_context3(c));
    CHECK(avcodec_parameters_to_context(dec, ist->codecpar));
    CHECK(av_hwdevice_ctx_create(&dec->hw_device_ctx, AV_HWDEVICE_TYPE_VAAPI,
                                 argc > 3 ? argv[3] : NULL, NULL, 0));
    dec->get_format = only_vaapi;
    dec->pkt_timebase = ist->time_base;
    dec->extra_hw_frames = 4;           /* surfaces kept by the graph and the encoder */
    CHECK(avcodec_open2(dec, c, NULL));
    CHECK(avformat_alloc_output_context2(&out, NULL, NULL, argv[2]));
    CHECK(avio_open(&out->pb, argv[2], AVIO_FLAG_WRITE));
    pkt = NEED(av_packet_alloc()), opkt = NEED(av_packet_alloc());
    AVFrame *f = NEED(av_frame_alloc()), *g = NEED(av_frame_alloc());

    for (int end = 0; !end;) {
        end = av_read_frame(in, pkt) < 0;
        if (!end && pkt->stream_index != ist->index) { av_packet_unref(pkt); continue; }
        CHECK(avcodec_send_packet(dec, end ? NULL : pkt));
        av_packet_unref(pkt);
        while (avcodec_receive_frame(dec, f) >= 0) {
            if (!graph) {
                open_graph(f, w, h);
                open_encoder();
            }
            f->pts = f->best_effort_timestamp;
            CHECK(av_buffersrc_add_frame(src, f));
            while (av_buffersink_get_frame(sink, g) >= 0) {
                g->pict_type = AV_PICTURE_TYPE_NONE;
                encode(g), n++;
                av_frame_unref(g);
            }
        }
    }
    if (enc) {
        encode(NULL);
        CHECK(av_write_trailer(out));
    }
    printf("%d frames: decode, scale to %dx%d, encode on the GPU\n", n, w, h);
    av_frame_free(&f), av_frame_free(&g), av_packet_free(&pkt), av_packet_free(&opkt);
    avfilter_graph_free(&graph);
    avcodec_free_context(&enc), avcodec_free_context(&dec);
    avio_closep(&out->pb), avformat_free_context(out), avformat_close_input(&in);
    return n ? 0 : 1;
}
