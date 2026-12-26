/* avio_mem.c: remultiplex from one memory buffer to another with custom input and output.
 * Usage: avio_mem INPUT OUTPUT.mkv (files are only used to fill and to save the buffers) */
#include <libavformat/avformat.h>
#include <libavutil/file.h>
#include <libavutil/mem.h>
#include <string.h>
#include "ff.h"

/* BOOK:callbacks */
struct mem { uint8_t *data; int64_t size, pos, cap; };

static int mem_read(void *opaque, uint8_t *buf, int n)
{
    struct mem *m = opaque;
    n = FFMIN(n, m->size - m->pos);
    if (n <= 0)
        return AVERROR_EOF;                                  /* never return 0 */
    memcpy(buf, m->data + m->pos, n);
    m->pos += n;
    return n;
}

static int mem_write(void *opaque, const uint8_t *buf, int n)
{
    struct mem *m = opaque;
    if (m->pos + n > m->cap) {
        int64_t cap = FFMAX(m->cap * 2, m->pos + n);
        int r = av_reallocp(&m->data, cap);
        if (r < 0)
            return r;
        m->cap = cap;
    }
    memcpy(m->data + m->pos, buf, n);
    m->pos += n;
    m->size = FFMAX(m->size, m->pos);
    return n;
}

static int64_t mem_seek(void *opaque, int64_t off, int whence)
{
    struct mem *m = opaque;
    switch (whence & ~AVSEEK_FORCE) {
    case AVSEEK_SIZE: return m->size;                        /* a question, not a movement */
    case SEEK_SET: break;
    case SEEK_CUR: off += m->pos; break;
    case SEEK_END: off += m->size; break;
    default: return AVERROR(EINVAL);
    }
    if (off < 0 || off > m->size)
        return AVERROR(EINVAL);
    return m->pos = off;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 3) return fprintf(stderr, "usage: %s INPUT OUTPUT\n", argv[0]), 2;
    uint8_t *map; size_t map_size;
    CHECK(av_file_map(argv[1], &map, &map_size, 0, NULL));

    /* BOOK:setup */
    struct mem in = {.data = map, .size = map_size}, out = {0};
    enum { BUF = 32768 };               /* av_malloc is mandatory: libavformat can replace it */
    AVIOContext *ip = NEED(avio_alloc_context(NEED(av_malloc(BUF)), BUF, 0, &in,
                                              mem_read, NULL, mem_seek));
    AVIOContext *op = NEED(avio_alloc_context(NEED(av_malloc(BUF)), BUF, 1, &out,
                                              NULL, mem_write, mem_seek));
    AVFormatContext *ifmt = NEED(avformat_alloc_context()), *ofmt = NULL;
    ifmt->pb = ip;                      /* sets AVFMT_FLAG_CUSTOM_IO: close does not free pb */
    CHECK(avformat_open_input(&ifmt, NULL, NULL, NULL));
    CHECK(avformat_find_stream_info(ifmt, NULL));
    CHECK(avformat_alloc_output_context2(&ofmt, NULL, "matroska", NULL));
    ofmt->pb = op;
    /* BOOK:end */

    /* BOOK:remux */
    for (unsigned i = 0; i < ifmt->nb_streams; i++) {
        AVStream *o = NEED(avformat_new_stream(ofmt, NULL));
        CHECK(avcodec_parameters_copy(o->codecpar, ifmt->streams[i]->codecpar));
        o->codecpar->codec_tag = 0;
        o->time_base = ifmt->streams[i]->time_base;
    }
    CHECK(avformat_write_header(ofmt, NULL));
    AVPacket *pkt = NEED(av_packet_alloc());
    while (av_read_frame(ifmt, pkt) >= 0) {
        AVStream *i = ifmt->streams[pkt->stream_index], *o = ofmt->streams[pkt->stream_index];
        av_packet_rescale_ts(pkt, i->time_base, o->time_base);
        pkt->pos = -1;
        CHECK(av_interleaved_write_frame(ofmt, pkt));        /* consumes the reference */
    }
    CHECK(av_write_trailer(ofmt));
    /* BOOK:end */
    printf("%zu bytes in, %lld bytes out\n", map_size, (long long)out.size);
    FILE *f = NEED(fopen(argv[2], "wb"));
    fwrite(out.data, 1, out.size, f);
    fclose(f);

    av_packet_free(&pkt);
    avformat_close_input(&ifmt);
    avformat_free_context(ofmt);
    av_freep(&ip->buffer), avio_context_free(&ip);         /* the current buffer, not the first */
    av_freep(&op->buffer), avio_context_free(&op);
    av_freep(&out.data);
    av_file_unmap(map, map_size);
    return 0;
}
