/* resample.c: convert any audio input to raw s16 interleaved PCM on standard output.
 * Usage: resample INPUT RATE LAYOUT > out.pcm        e.g. resample in.mp4 16000 mono */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include "ff.h"

static SwrContext *swr;
static AVChannelLayout layout;
static int rate;

/* BOOK:convert */
static void convert(const AVFrame *f)                       /* NULL: return the delayed samples */
{
    if (!swr) {                         /* configured from the first real frame, not the header */
        CHECK(swr_alloc_set_opts2(&swr, &layout, AV_SAMPLE_FMT_S16, rate,
                                  &f->ch_layout, f->format, f->sample_rate, 0, NULL));
        av_opt_set_int(swr, "filter_size", 64, 0);           /* longer filter, sharper cut */
        CHECK(swr_init(swr));
    }
    int n = swr_get_out_samples(swr, f ? f->nb_samples : 0);          /* upper bound */
    if (n <= 0)
        return;
    uint8_t *out = NULL;
    CHECK(av_samples_alloc(&out, NULL, layout.nb_channels, n, AV_SAMPLE_FMT_S16, 0));
    n = CHECK(swr_convert(swr, &out, n, f ? (const uint8_t **)f->extended_data : NULL,
                          f ? f->nb_samples : 0));
    fwrite(out, 2 * layout.nb_channels, n, stdout);
    av_freep(&out);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 4) return fprintf(stderr, "usage: %s INPUT RATE LAYOUT\n", argv[0]), 2;
    AVFormatContext *fmt = NULL;
    const AVCodec *c = NULL;
    rate = atoi(argv[2]);
    CHECK(av_channel_layout_from_string(&layout, argv[3]));
    CHECK(avformat_open_input(&fmt, argv[1], NULL, NULL));
    CHECK(avformat_find_stream_info(fmt, NULL));
    int si = CHECK(av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &c, 0));
    AVCodecContext *dec = NEED(avcodec_alloc_context3(c));
    CHECK(avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar));
    CHECK(avcodec_open2(dec, c, NULL));
    AVFrame *in = NEED(av_frame_alloc());
    AVPacket *pkt = NEED(av_packet_alloc());
    for (int end = 0; !end;) {
        end = av_read_frame(fmt, pkt) < 0;
        if (end || pkt->stream_index == si) {
            CHECK(avcodec_send_packet(dec, end ? NULL : pkt));
            while (avcodec_receive_frame(dec, in) >= 0)
                convert(in);
        }
        av_packet_unref(pkt);
    }
    if (swr) convert(NULL);
    swr_free(&swr);
    av_packet_free(&pkt), av_frame_free(&in);
    avcodec_free_context(&dec), avformat_close_input(&fmt);
    return 0;
}
