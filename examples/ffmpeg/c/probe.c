/* probe.c: describe a media file, in the way of a small ffprobe. Usage: probe URL */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/pixdesc.h>
#include "ff.h"

int main(int argc, char **argv)
{
    if (argc < 2) return fprintf(stderr, "usage: %s URL\n", argv[0]), 2;
    AVFormatContext *fmt = NULL;
    AVDictionary *opt = NULL;
    av_dict_set(&opt, "probesize", "10M", 0);             /* bytes read to identify the streams */
    CHECK(avformat_open_input(&fmt, argv[1], NULL, &opt));
    for (const AVDictionaryEntry *e = NULL; (e = av_dict_iterate(opt, e));)
        fprintf(stderr, "option not used: %s\n", e->key);   /* what remains was not recognized */
    av_dict_free(&opt);
    CHECK(avformat_find_stream_info(fmt, NULL));

    printf("format %s, duration %.3f s, %lld kbit/s\n", fmt->iformat->name,
           fmt->duration == AV_NOPTS_VALUE ? 0 : fmt->duration / (double)AV_TIME_BASE,
           (long long)fmt->bit_rate / 1000);
    for (const AVDictionaryEntry *e = NULL; (e = av_dict_iterate(fmt->metadata, e));)
        printf("  %s = %s\n", e->key, e->value);

    for (unsigned i = 0; i < fmt->nb_streams; i++) {
        const AVStream *st = fmt->streams[i];
        const AVCodecParameters *p = st->codecpar;
        const char *prof = avcodec_profile_name(p->codec_id, p->profile);
        printf("stream %u: %s %s (%s), time base %d/%d, extradata %d bytes\n", i,
               av_get_media_type_string(p->codec_type), avcodec_get_name(p->codec_id),
               prof ? prof : "-", st->time_base.num, st->time_base.den, p->extradata_size);
        if (p->codec_type == AVMEDIA_TYPE_VIDEO) {
            printf("  %dx%d %s, average %.3f fps, matrix %s, range %s\n", p->width, p->height,
                   av_get_pix_fmt_name(p->format), av_q2d(st->avg_frame_rate),
                   av_color_space_name(p->color_space), av_color_range_name(p->color_range));
            const AVPacketSideData *sd = av_packet_side_data_get(p->coded_side_data,
                p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
            if (sd)
                printf("  rotation %.0f degrees\n", av_display_rotation_get((int32_t *)sd->data));
        } else if (p->codec_type == AVMEDIA_TYPE_AUDIO) {
            char lay[64];
            av_channel_layout_describe(&p->ch_layout, lay, sizeof lay);
            printf("  %d Hz, %s, %s, frame %d samples\n", p->sample_rate, lay,
                   av_get_sample_fmt_name(p->format), p->frame_size);
        }
    }
    avformat_close_input(&fmt);
    return 0;
}
