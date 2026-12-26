/* bsf.c: extract the video of an MP4 file as an Annex B stream with a bitstream filter.
 * Usage: bsf INPUT OUTPUT.h264 */
#include <libavcodec/bsf.h>
#include <libavformat/avformat.h>
#include <string.h>
#include "ff.h"

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: %s INPUT OUTPUT\n", argv[0]), 2;
    AVFormatContext *fmt = NULL;
    CHECK(avformat_open_input(&fmt, argv[1], NULL, NULL));
    CHECK(avformat_find_stream_info(fmt, NULL));
    int si = CHECK(av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0));
    AVStream *st = fmt->streams[si];
    /* BOOK:bsf */
    AVBSFContext *bsf = NULL;
    const char *name = st->codecpar->codec_id == AV_CODEC_ID_HEVC ? "hevc_mp4toannexb"
                                                                  : "h264_mp4toannexb";
    CHECK(av_bsf_alloc(NEED(av_bsf_get_by_name(name)), &bsf));
    CHECK(avcodec_parameters_copy(bsf->par_in, st->codecpar));
    bsf->time_base_in = st->time_base;
    CHECK(av_bsf_init(bsf));                                 /* par_out is now valid */

    FILE *out = NEED(fopen(argv[2], "wb"));
    AVPacket *pkt = NEED(av_packet_alloc());
    int end = 0, r, n = 0;
    while (!end) {
        end = av_read_frame(fmt, pkt) < 0;
        if (!end && pkt->stream_index != si) { av_packet_unref(pkt); continue; }
        CHECK(av_bsf_send_packet(bsf, end ? NULL : pkt));    /* takes the reference */
        while ((r = av_bsf_receive_packet(bsf, pkt)) >= 0) {
            n += fwrite(pkt->data, 1, pkt->size, out) > 0;
            av_packet_unref(pkt);
        }
    }
    /* BOOK:end */
    printf("%s: %d packets, extradata %d -> %d bytes\n", name, n, bsf->par_in->extradata_size,
           bsf->par_out->extradata_size);
    fclose(out);
    av_packet_free(&pkt);
    av_bsf_free(&bsf);
    avformat_close_input(&fmt);
    return 0;
}
