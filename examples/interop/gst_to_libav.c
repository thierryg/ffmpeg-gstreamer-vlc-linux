/* gst_to_libav.c: GStreamer captures and converts, FFmpeg encodes and multiplexes.
 * The frames are not copied: an AVFrame borrows the memory of the GstBuffer.
 *   cc gst_to_libav.c -o gst_to_libav $(pkg-config --cflags --libs gstreamer-app-1.0 \
 *      gstreamer-video-1.0 libavcodec libavformat libavutil)
 *   ./gst_to_libav OUT.mkv [GST_SOURCE] */
#include <gst/app/gstappsink.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

/* BOOK:wrap */
struct held { GstVideoFrame vf; };          /* the mapping and one reference to the buffer */

static void release_held(void *opaque, uint8_t *data)
{
    struct held *h = opaque;
    (void)data;
    gst_video_frame_unmap(&h->vf);          /* also drops the reference taken by the map */
    g_free(h);
}

/* AVFrame that uses the memory of a GstBuffer. x264 keeps frames for its lookahead: the
 * reference count of AVBufferRef keeps the GstBuffer alive for the same time. */
static AVFrame *wrap(GstSample *s, const GstVideoInfo *vi)
{
    GstBuffer *b = gst_sample_get_buffer(s);
    struct held *h = g_new0(struct held, 1);
    if (!gst_video_frame_map(&h->vf, vi, b, GST_MAP_READ)) { g_free(h); return NULL; }
    AVFrame *f = av_frame_alloc();
    f->format = AV_PIX_FMT_YUV420P;
    f->width  = GST_VIDEO_INFO_WIDTH(vi);
    f->height = GST_VIDEO_INFO_HEIGHT(vi);
    for (guint i = 0; i < GST_VIDEO_FRAME_N_PLANES(&h->vf); i++) {
        f->data[i]     = GST_VIDEO_FRAME_PLANE_DATA(&h->vf, i);
        f->linesize[i] = GST_VIDEO_FRAME_PLANE_STRIDE(&h->vf, i);
    }
    f->buf[0] = av_buffer_create(f->data[0], gst_buffer_get_size(b), release_held, h,
                                 AV_BUFFER_FLAG_READONLY);
    f->pts = GST_BUFFER_PTS(b);             /* nanoseconds: time base 1/1000000000 */
    return f;
}
/* BOOK:end */

static int drain(AVCodecContext *c, AVFormatContext *o, AVStream *st, AVPacket *p)
{
    int r;
    while ((r = avcodec_receive_packet(c, p)) >= 0) {
        av_packet_rescale_ts(p, c->time_base, st->time_base);
        p->stream_index = st->index;
        if ((r = av_interleaved_write_frame(o, p)) < 0) return r;
    }
    return r == AVERROR(EAGAIN) || r == AVERROR_EOF ? 0 : r;
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 2) return 2;
    /* BOOK:loop */
    g_autofree char *desc = g_strdup_printf("%s ! videoconvert ! video/x-raw,format=I420 "
        "! appsink name=out max-buffers=8 sync=false", argc > 2 ? argv[2] :
        "videotestsrc num-buffers=120 ! video/x-raw,width=1280,height=720,framerate=30/1");
    GError *err = NULL;
    GstElement *pipe = gst_parse_launch(desc, &err);
    if (err) { g_printerr("%s\n", err->message); return 1; }
    GstAppSink *sink = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(pipe), "out"));
    gst_element_set_state(pipe, GST_STATE_PLAYING);

    AVFormatContext *o = NULL; AVCodecContext *c = NULL; AVStream *st = NULL;
    AVPacket *pkt = av_packet_alloc();
    GstVideoInfo vi; GstSample *s; int n = 0, r = 0;

    while (r >= 0 && (s = gst_app_sink_pull_sample(sink))) {        /* NULL = end of stream */
        if (!c) {                                   /* the caps are known with the first sample */
            gst_video_info_from_caps(&vi, gst_sample_get_caps(s));
            const AVCodec *enc = avcodec_find_encoder_by_name("libx264");
            c = avcodec_alloc_context3(enc);
            c->width = vi.width; c->height = vi.height; c->pix_fmt = AV_PIX_FMT_YUV420P;
            c->time_base = (AVRational){1, 1000000000};
            c->framerate = (AVRational){vi.fps_n, vi.fps_d};
            avformat_alloc_output_context2(&o, NULL, NULL, argv[1]);
            if (o->oformat->flags & AVFMT_GLOBALHEADER) c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            if ((r = avcodec_open2(c, enc, NULL)) < 0) break;
            st = avformat_new_stream(o, NULL);
            avcodec_parameters_from_context(st->codecpar, c);
            st->avg_frame_rate = c->framerate;
            if ((r = avio_open(&o->pb, argv[1], AVIO_FLAG_WRITE)) < 0) break;
            if ((r = avformat_write_header(o, NULL)) < 0) break;
        }
        AVFrame *f = wrap(s, &vi);
        gst_sample_unref(s);                        /* the AVFrame has its own reference */
        r = avcodec_send_frame(c, f);
        av_frame_free(&f);
        if (r >= 0) r = drain(c, o, st, pkt);
        n++;
    }
    if (c && r >= 0) {
        avcodec_send_frame(c, NULL);                /* flush the delayed packets */
        drain(c, o, st, pkt);
        av_write_trailer(o);
    }
    /* BOOK:end */
    g_print("%d frames, %s\n", n, r < 0 ? av_err2str(r) : "ok");
    if (o) avio_closep(&o->pb);
    avformat_free_context(o); avcodec_free_context(&c); av_packet_free(&pkt);
    gst_element_set_state(pipe, GST_STATE_NULL);
    gst_object_unref(sink); gst_object_unref(pipe);
    return r < 0 || !n;
}
