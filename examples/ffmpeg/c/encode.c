/* encode.c: generate pictures and sound, encode them, write a file with two streams.
 * Usage: encode OUTPUT [VIDEO_ENCODER [SECONDS]]. The container comes from the file name. */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <math.h>
#include <string.h>
#include "ff.h"

struct out {
    AVCodecContext *enc;
    AVStream *st;
    AVFrame *frame;
    int64_t next;                       /* time stamp of the next frame, in enc->time_base */
};

/* BOOK:write */
/* Send one frame (NULL = flush) and write every packet that the encoder returns. */
static void encode(AVFormatContext *fmt, struct out *o, AVFrame *frame, AVPacket *pkt)
{
    int r;
    CHECK(avcodec_send_frame(o->enc, frame));
    while ((r = avcodec_receive_packet(o->enc, pkt)) >= 0) {
        av_packet_rescale_ts(pkt, o->enc->time_base, o->st->time_base);
        pkt->stream_index = o->st->index;
        CHECK(av_interleaved_write_frame(fmt, pkt));         /* takes the ownership of pkt */
    }
    if (r != AVERROR(EAGAIN) && r != AVERROR_EOF)
        CHECK(r);
}
/* BOOK:end */

/* BOOK:video */
static void open_video(AVFormatContext *fmt, struct out *o, const char *name)
{
    const AVCodec *c = NEED(avcodec_find_encoder_by_name(name));
    AVCodecContext *e = o->enc = NEED(avcodec_alloc_context3(c));
    e->width = 1280, e->height = 720;
    e->pix_fmt = AV_PIX_FMT_YUV420P;
    e->framerate = (AVRational){30, 1};
    e->time_base = av_inv_q(e->framerate);
    e->gop_size = 60;                                        /* a key frame every 2 s */
    e->colorspace = AVCOL_SPC_BT709, e->color_primaries = AVCOL_PRI_BT709;
    e->color_trc = AVCOL_TRC_BT709, e->color_range = AVCOL_RANGE_MPEG;
    if (fmt->oformat->flags & AVFMT_GLOBALHEADER)            /* MP4, MKV: SPS/PPS in the header */
        e->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    AVDictionary *opt = NULL;                                /* private options of the encoder */
    av_dict_set(&opt, "preset", "medium", 0);
    av_dict_set(&opt, "crf", "23", 0);
    CHECK(avcodec_open2(e, c, &opt));
    av_dict_free(&opt);

    o->st = NEED(avformat_new_stream(fmt, NULL));
    o->st->time_base = e->time_base;                         /* a wish: the muxer may change it */
    o->st->avg_frame_rate = e->framerate;
    CHECK(avcodec_parameters_from_context(o->st->codecpar, e));

    o->frame = NEED(av_frame_alloc());
    o->frame->format = e->pix_fmt, o->frame->width = e->width, o->frame->height = e->height;
    CHECK(av_frame_get_buffer(o->frame, 0));                 /* 0 = best alignment */
}
/* BOOK:end */

/* BOOK:audio */
static void open_audio(AVFormatContext *fmt, struct out *o)
{
    const AVCodec *c = NEED(avcodec_find_encoder(AV_CODEC_ID_AAC));
    AVCodecContext *e = o->enc = NEED(avcodec_alloc_context3(c));
    e->sample_fmt = AV_SAMPLE_FMT_FLTP;                      /* the only format of this encoder */
    e->sample_rate = 48000;
    e->ch_layout = (AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO;
    e->bit_rate = 128000;
    e->time_base = (AVRational){1, e->sample_rate};
    if (fmt->oformat->flags & AVFMT_GLOBALHEADER)
        e->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    CHECK(avcodec_open2(e, c, NULL));
    o->st = NEED(avformat_new_stream(fmt, NULL));
    o->st->time_base = e->time_base;
    CHECK(avcodec_parameters_from_context(o->st->codecpar, e));
    o->frame = NEED(av_frame_alloc());
    o->frame->format = e->sample_fmt, o->frame->sample_rate = e->sample_rate;
    o->frame->nb_samples = e->frame_size;                   /* 1024 for AAC, set by the encoder */
    CHECK(av_channel_layout_copy(&o->frame->ch_layout, &e->ch_layout));
    CHECK(av_frame_get_buffer(o->frame, 0));
}
/* BOOK:end */

/* BOOK:draw */
static AVFrame *next_picture(struct out *o)
{
    AVFrame *f = o->frame;
    CHECK(av_frame_make_writable(f));   /* the encoder may keep a reference to the last frame */
    int n = o->next;
    for (int y = 0; y < f->height; y++)
        for (int x = 0; x < f->width; x++)
            f->data[0][y * f->linesize[0] + x] = 16 + (x + y + 3 * n) % 220;
    for (int y = 0; y < f->height / 2; y++) {
        memset(f->data[1] + y * f->linesize[1], 128 + 60 * sin(n * .05), f->width / 2);
        memset(f->data[2] + y * f->linesize[2], 128 + 60 * cos(n * .05), f->width / 2);
    }
    f->pts = o->next++;
    return f;
}
/* BOOK:end */

static AVFrame *next_sound(struct out *o)
{
    AVFrame *f = o->frame;
    CHECK(av_frame_make_writable(f));
    for (int i = 0; i < f->nb_samples; i++)
        for (int c = 0; c < 2; c++)
            ((float *)f->data[c])[i] =
                .2f * sin(2 * M_PI * 440 * (1 + c) * (o->next + i) / 48000);
    f->pts = o->next;
    o->next += f->nb_samples;
    return f;
}

int main(int argc, char **argv)
{
    if (argc < 2) return fprintf(stderr, "usage: %s OUTPUT [ENCODER [SECONDS]]\n", argv[0]), 2;
    av_log_set_level(AV_LOG_WARNING);
    double len = argc > 3 ? atof(argv[3]) : 5;
    struct out v = {0}, a = {0};
    AVFormatContext *fmt = NULL;
    CHECK(avformat_alloc_output_context2(&fmt, NULL, NULL, argv[1]));
    open_video(fmt, &v, argc > 2 ? argv[2] : "libx264");
    open_audio(fmt, &a);
    /* BOOK:main */
    if (!(fmt->oformat->flags & AVFMT_NOFILE))
        CHECK(avio_open(&fmt->pb, argv[1], AVIO_FLAG_WRITE));
    AVDictionary *opt = NULL;
    av_dict_set(&opt, "movflags", "+faststart", 0);
    CHECK(avformat_write_header(fmt, &opt));                 /* stream time bases are now final */
    av_dict_free(&opt);

    AVPacket *pkt = NEED(av_packet_alloc());
    for (;;) {                                          /* always serve the stream that is late */
        int video = av_compare_ts(v.next, v.enc->time_base, a.next, a.enc->time_base) <= 0;
        struct out *o = video ? &v : &a;
        if (o->next * av_q2d(o->enc->time_base) >= len)
            break;
        encode(fmt, o, video ? next_picture(o) : next_sound(o), pkt);
    }
    encode(fmt, &v, NULL, pkt);                              /* flush the delayed packets */
    encode(fmt, &a, NULL, pkt);
    CHECK(av_write_trailer(fmt));                            /* writes the index of the MP4 */
    /* BOOK:end */
    printf("%s: %lld pictures, %lld samples\n", argv[1], (long long)v.next, (long long)a.next);

    av_packet_free(&pkt);
    for (struct out *o = &v; o; o = o == &v ? &a : NULL)
        av_frame_free(&o->frame), avcodec_free_context(&o->enc);
    if (!(fmt->oformat->flags & AVFMT_NOFILE))
        avio_closep(&fmt->pb);
    avformat_free_context(fmt);
    return 0;
}
