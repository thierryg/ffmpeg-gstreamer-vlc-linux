/* transcode.c: decode, filter, and encode every audio and video stream; copy the others.
 * Usage: transcode INPUT OUTPUT [VIDEO_FILTER [AUDIO_FILTER]] */
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include "ff.h"

struct stream {                         /* one per input stream; dec == NULL means copy */
    AVCodecContext *dec, *enc;
    AVFilterGraph *graph;
    AVFilterContext *src, *sink;
    AVStream *in, *out;
};

static AVFormatContext *ifmt, *ofmt;
static AVFrame *frame, *filtered;
static AVPacket *opkt;

/* BOOK:graph */
static void open_graph(struct stream *s, const char *desc)
{
    char args[512];
    int video = s->dec->codec_type == AVMEDIA_TYPE_VIDEO;
    s->graph = NEED(avfilter_graph_alloc());
    if (video) {
        snprintf(args, sizeof args,
                 "video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:pixel_aspect=%d/%d"
                 ":colorspace=%d:range=%d",
                 s->dec->width, s->dec->height, s->dec->pix_fmt, s->in->time_base.num,
                 s->in->time_base.den, s->dec->sample_aspect_ratio.num,
                 FFMAX(s->dec->sample_aspect_ratio.den, 1), s->dec->colorspace,
                 s->dec->color_range);
    } else {
        char lay[64];
        av_channel_layout_describe(&s->dec->ch_layout, lay, sizeof lay);
        snprintf(args, sizeof args,
                 "time_base=%d/%d:sample_rate=%d:sample_fmt=%s:channel_layout=%s",
                 s->in->time_base.num, s->in->time_base.den, s->dec->sample_rate,
                 av_get_sample_fmt_name(s->dec->sample_fmt), lay);
    }
    CHECK(avfilter_graph_create_filter(&s->src,
                                       avfilter_get_by_name(video ? "buffer" : "abuffer"),
                                       "in", args, NULL, s->graph));
    CHECK(avfilter_graph_create_filter(&s->sink,
                                       avfilter_get_by_name(video ? "buffersink" : "abuffersink"),
                                       "out", NULL, NULL, s->graph));
    /* The names are those of the open ends of the parsed text: seen from the text, the source
     * is an output and the sink is an input. */
    AVFilterInOut *o = NEED(avfilter_inout_alloc()), *i = NEED(avfilter_inout_alloc());
    *o = (AVFilterInOut){av_strdup("in"), s->src, 0, NULL};
    *i = (AVFilterInOut){av_strdup("out"), s->sink, 0, NULL};
    CHECK(avfilter_graph_parse_ptr(s->graph, desc, &i, &o, NULL));
    CHECK(avfilter_graph_config(s->graph, NULL));            /* negotiates the formats */
    avfilter_inout_free(&i);
    avfilter_inout_free(&o);
}
/* BOOK:end */

/* BOOK:encoder */
/* The encoder is configured from the output of the graph, not from the decoder. */
static void open_encoder(struct stream *s)
{
    int video = s->dec->codec_type == AVMEDIA_TYPE_VIDEO;
    const AVCodec *c = NEED(video ? avcodec_find_encoder_by_name("libx264")
                                  : avcodec_find_encoder(AV_CODEC_ID_AAC));
    AVCodecContext *e = s->enc = NEED(avcodec_alloc_context3(c));
    e->time_base = av_buffersink_get_time_base(s->sink);
    if (video) {
        e->width = av_buffersink_get_w(s->sink), e->height = av_buffersink_get_h(s->sink);
        e->pix_fmt = av_buffersink_get_format(s->sink);
        e->framerate = av_buffersink_get_frame_rate(s->sink);
        e->sample_aspect_ratio = av_buffersink_get_sample_aspect_ratio(s->sink);
        e->colorspace = av_buffersink_get_colorspace(s->sink);
        e->color_range = av_buffersink_get_color_range(s->sink);
        av_opt_set(e->priv_data, "crf", "23", 0);
    } else {
        e->sample_fmt = av_buffersink_get_format(s->sink);
        e->sample_rate = av_buffersink_get_sample_rate(s->sink);
        CHECK(av_buffersink_get_ch_layout(s->sink, &e->ch_layout));
        e->bit_rate = 128000;
    }
    if (ofmt->oformat->flags & AVFMT_GLOBALHEADER)
        e->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    CHECK(avcodec_open2(e, c, NULL));
    if (!video)                                             /* AAC wants blocks of 1024 samples */
        av_buffersink_set_frame_size(s->sink, e->frame_size);
    CHECK(avcodec_parameters_from_context(s->out->codecpar, e));
    s->out->time_base = e->time_base;
}
/* BOOK:end */

/* BOOK:pump */
static void encode(struct stream *s, AVFrame *f)
{
    if (f)
        f->pict_type = AV_PICTURE_TYPE_NONE;    /* do not force the picture types of the source */
    CHECK(avcodec_send_frame(s->enc, f));
    while (avcodec_receive_packet(s->enc, opkt) >= 0) {
        opkt->stream_index = s->out->index;
        av_packet_rescale_ts(opkt, s->enc->time_base, s->out->time_base);
        CHECK(av_interleaved_write_frame(ofmt, opkt));
    }
}

static void filter(struct stream *s, AVFrame *f)             /* f == NULL: end of stream */
{
    int r;
    CHECK(av_buffersrc_add_frame_flags(s->src, f, 0));
    while ((r = av_buffersink_get_frame(s->sink, filtered)) >= 0) {
        encode(s, filtered);
        av_frame_unref(filtered);
    }
    if (r == AVERROR_EOF)
        encode(s, NULL);
    else if (r != AVERROR(EAGAIN))
        CHECK(r);
}

static void decode(struct stream *s, AVPacket *pkt)
{
    int r;
    CHECK(avcodec_send_packet(s->dec, pkt));
    while ((r = avcodec_receive_frame(s->dec, frame)) >= 0) {
        frame->pts = frame->best_effort_timestamp;
        filter(s, frame);                                    /* takes the reference */
    }
    if (r == AVERROR_EOF)
        filter(s, NULL);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: %s IN OUT [VF [AF]]\n", argv[0]), 2;
    const char *vf = argc > 3 ? argv[3] : "scale=640:-2", *af = argc > 4 ? argv[4] : "anull";
    char desc[1024];
    av_log_set_level(AV_LOG_WARNING);
    CHECK(avformat_open_input(&ifmt, argv[1], NULL, NULL));
    CHECK(avformat_find_stream_info(ifmt, NULL));
    CHECK(avformat_alloc_output_context2(&ofmt, NULL, NULL, argv[2]));
    struct stream *st = NEED((struct stream *)av_calloc(ifmt->nb_streams, sizeof *st));
    frame = NEED(av_frame_alloc()), filtered = NEED(av_frame_alloc());
    opkt = NEED(av_packet_alloc());

    for (unsigned i = 0; i < ifmt->nb_streams; i++) {
        struct stream *s = &st[i];
        s->in = ifmt->streams[i];
        enum AVMediaType t = s->in->codecpar->codec_type;
        s->out = NEED(avformat_new_stream(ofmt, NULL));
        av_dict_copy(&s->out->metadata, s->in->metadata, 0);
        if (t != AVMEDIA_TYPE_VIDEO && t != AVMEDIA_TYPE_AUDIO) {
            CHECK(avcodec_parameters_copy(s->out->codecpar, s->in->codecpar));
            s->out->codecpar->codec_tag = 0;                /* the tag belongs to the container */
            continue;
        }
        const AVCodec *c = NEED(avcodec_find_decoder(s->in->codecpar->codec_id));
        s->dec = NEED(avcodec_alloc_context3(c));
        CHECK(avcodec_parameters_to_context(s->dec, s->in->codecpar));
        s->dec->pkt_timebase = s->in->time_base;
        s->dec->thread_count = 0;
        CHECK(avcodec_open2(s->dec, c, NULL));
        /* The last filter gives the encoder a format that it accepts. */
        if (t == AVMEDIA_TYPE_VIDEO)
            snprintf(desc, sizeof desc, "%s,format=yuv420p", vf);
        else
            snprintf(desc, sizeof desc,
                     "%s,aformat=sample_fmts=fltp:sample_rates=48000:channel_layouts=stereo", af);
        open_graph(s, desc);
        open_encoder(s);
    }
    if (!(ofmt->oformat->flags & AVFMT_NOFILE))
        CHECK(avio_open(&ofmt->pb, argv[2], AVIO_FLAG_WRITE));
    CHECK(avformat_write_header(ofmt, NULL));

    AVPacket *pkt = NEED(av_packet_alloc());
    while (av_read_frame(ifmt, pkt) >= 0) {
        struct stream *s = &st[pkt->stream_index];
        if (s->dec) {
            decode(s, pkt);
        } else {
            av_packet_rescale_ts(pkt, s->in->time_base, s->out->time_base);
            pkt->pos = -1;
            CHECK(av_interleaved_write_frame(ofmt, pkt));
        }
        av_packet_unref(pkt);
    }
    for (unsigned i = 0; i < ifmt->nb_streams; i++)
        if (st[i].dec)
            decode(&st[i], NULL);       /* the flush runs through decoder, graph, and encoder */
    CHECK(av_write_trailer(ofmt));

    for (unsigned i = 0; i < ifmt->nb_streams; i++) {
        avcodec_free_context(&st[i].dec);
        avcodec_free_context(&st[i].enc);
        avfilter_graph_free(&st[i].graph);
    }
    av_freep(&st);
    av_frame_free(&frame), av_frame_free(&filtered);
    av_packet_free(&pkt), av_packet_free(&opkt);
    if (!(ofmt->oformat->flags & AVFMT_NOFILE))
        avio_closep(&ofmt->pb);
    avformat_free_context(ofmt);
    avformat_close_input(&ifmt);
    return 0;
}
