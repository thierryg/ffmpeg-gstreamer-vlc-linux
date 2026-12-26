/* decode.c: demultiplex and decode one stream; print frame statistics.
 * Usage: decode URL [v|a] [START_SECONDS] */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>
#include <math.h>
#include <string.h>
#include "ff.h"

static int frames;

/* BOOK:use */
static void use_frame(const AVFrame *f, AVRational tb)
{
    double t = f->pts == AV_NOPTS_VALUE ? NAN : f->pts * av_q2d(tb);
    if (f->nb_samples) {                                     /* audio, planar float only */
        double sum = 0;
        if (f->format != AV_SAMPLE_FMT_FLTP) { frames++; return; }
        for (int c = 0; c < f->ch_layout.nb_channels; c++)
            for (int i = 0; i < f->nb_samples; i++)
                sum += pow(((float *)f->extended_data[c])[i], 2);
        if (frames++ < 5)
            printf("%8.3f s  %d samples, RMS %.1f dBFS\n", t, f->nb_samples,
                   10 * log10(sum / f->nb_samples / f->ch_layout.nb_channels + 1e-12));
        return;
    }
    uint64_t sum = 0;                                        /* video: mean of the first plane */
    for (int y = 0; y < f->height; y++)
        for (int x = 0; x < f->width; x++)
            sum += f->data[0][y * f->linesize[0] + x];       /* linesize, never width */
    if (frames++ < 5)
        printf("%8.3f s  %dx%d %s type %c, mean luma %.1f, linesize %d\n", t, f->width, f->height,
               av_get_pix_fmt_name(f->format), av_get_picture_type_char(f->pict_type),
               (double)sum / f->width / f->height, f->linesize[0]);
}
/* BOOK:end */

/* BOOK:decode */
/* Send one packet (NULL = end of stream), then take every frame that is ready. */
static void decode(AVCodecContext *dec, const AVPacket *pkt, AVFrame *frame, int64_t skip_until)
{
    int r = avcodec_send_packet(dec, pkt);
    if (r == AVERROR_INVALIDDATA) {                          /* damaged packet: continue */
        fprintf(stderr, "damaged packet ignored\n");
        return;
    }
    CHECK(r);
    while ((r = avcodec_receive_frame(dec, frame)) >= 0) {
        frame->pts = frame->best_effort_timestamp;
        if (frame->pts == AV_NOPTS_VALUE || frame->pts >= skip_until)
            use_frame(frame, dec->pkt_timebase);
        av_frame_unref(frame);
    }
    if (r != AVERROR(EAGAIN) && r != AVERROR_EOF)
        CHECK(r);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 2) return fprintf(stderr, "usage: %s URL [v|a] [START]\n", argv[0]), 2;
    enum AVMediaType type = argc > 2 && argv[2][0] == 'a' ? AVMEDIA_TYPE_AUDIO
                                                            : AVMEDIA_TYPE_VIDEO;
    double start = argc > 3 ? atof(argv[3]) : 0;
    /* BOOK:open */
    AVFormatContext *fmt = NULL;
    const AVCodec *codec = NULL;
    CHECK(avformat_open_input(&fmt, argv[1], NULL, NULL));
    CHECK(avformat_find_stream_info(fmt, NULL));
    int si = CHECK(av_find_best_stream(fmt, type, -1, -1, &codec, 0));
    AVStream *st = fmt->streams[si];

    AVCodecContext *dec = NEED(avcodec_alloc_context3(codec));
    CHECK(avcodec_parameters_to_context(dec, st->codecpar));
    dec->pkt_timebase = st->time_base;                       /* for correct time stamps */
    dec->thread_count = 0;                                   /* 0 = number of processors */
    CHECK(avcodec_open2(dec, codec, NULL));
    /* BOOK:end */

    /* BOOK:seek */
    int64_t target = INT64_MIN;
    if (start > 0) {                  /* go to the key frame before START, then decode up to it */
        target = llrint(start / av_q2d(st->time_base))
               + (st->start_time > 0 ? st->start_time : 0);
        CHECK(av_seek_frame(fmt, si, target, AVSEEK_FLAG_BACKWARD));
        avcodec_flush_buffers(dec);     /* forget the references of the old position */
    }
    /* BOOK:end */

    /* BOOK:loop */
    AVPacket *pkt = NEED(av_packet_alloc());
    AVFrame *frame = NEED(av_frame_alloc());
    int r;
    while ((r = av_read_frame(fmt, pkt)) >= 0) {
        if (pkt->stream_index == si)
            decode(dec, pkt, frame, target);
        av_packet_unref(pkt);           /* the packet owns a reference: release it each time */
    }
    if (r != AVERROR_EOF)
        CHECK(r);
    decode(dec, NULL, frame, target);   /* drain: the decoder still holds delayed frames */
    /* BOOK:end */
    printf("%d frames decoded with %s\n", frames, codec->name);

    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
    return 0;
}
