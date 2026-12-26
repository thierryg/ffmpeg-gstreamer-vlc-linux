/* probe FILE: duration, bit rate, and one line for each stream. */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>

int main(int argc, char **argv)
{
    if (argc != 2)
        return fprintf(stderr, "usage: probe FILE\n"), 2;
    av_log_set_level(AV_LOG_FATAL);                 /* the return codes are enough */
    /* BOOK:probe */
    AVFormatContext *f = NULL;
    int r = avformat_open_input(&f, argv[1], NULL, NULL);
    if (r >= 0)
        r = avformat_find_stream_info(f, NULL);     /* decodes a little when it is necessary */
    if (r < 0) {
        fprintf(stderr, "%s: %s\n", argv[1], av_err2str(r));
        avformat_close_input(&f);
        return 1;
    }
    double d = f->duration == AV_NOPTS_VALUE ? 0 : (double)f->duration / AV_TIME_BASE;
    printf("%s, %.2f s, %lld kbit/s\n", f->iformat->name, d, (long long)f->bit_rate / 1000);
    for (unsigned i = 0; i < f->nb_streams; i++) {
        const AVCodecParameters *p = f->streams[i]->codecpar;
        printf("#%u %s", i, avcodec_get_name(p->codec_id));
        if (p->codec_type == AVMEDIA_TYPE_VIDEO)
            printf(" %dx%d %s %.2f fps", p->width, p->height,
                   av_get_pix_fmt_name(p->format), av_q2d(f->streams[i]->avg_frame_rate));
        else if (p->codec_type == AVMEDIA_TYPE_AUDIO)
            printf(" %d Hz %d channels", p->sample_rate, p->ch_layout.nb_channels);
        puts("");
    }
    avformat_close_input(&f);
    /* BOOK:end */
    return 0;
}
