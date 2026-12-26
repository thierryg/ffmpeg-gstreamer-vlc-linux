# The FFmpeg API

The command `ffmpeg` is one application of a set of C libraries. This chapter describes these libraries: the structures, the rules of ownership, and the call sequences. [Chapter 8](../08-ffmpeg-programming/README.md) builds complete programs with them. The descriptions apply to FFmpeg 5.1 and later, and differences are marked.

## The libraries

```mermaid
---
title: Dependencies between the FFmpeg libraries
---
flowchart TB
  APP[Your program]:::user --> F[libavformat]:::good
  APP --> C[libavcodec]:::good
  APP --> FI[libavfilter]:::sec
  D[libavdevice]:::hw --> F
  F --> C
  FI --> C
  FI --> SC[libswscale]:::net
  FI --> SR[libswresample]:::net
  C --> U[libavutil]:::kernel
  F --> U
  SC --> U
  SR --> U
```

| Library | Contains | Main objects | Version in FFmpeg 7.1 | in 9.1 |
|---|---|---|--:|--:|
| libavutil | Buffers, frames, options, mathematics, logs, hardware contexts | `AVFrame`, `AVBufferRef`, `AVDictionary` | 59 | 61 |
| libavcodec | Encoders, decoders, parsers, bitstream filters | `AVCodecContext`, `AVPacket` | 61 | 63 |
| libavformat | Containers and protocols | `AVFormatContext`, `AVStream`, `AVIOContext` | 61 | 63 |
| libavfilter | Filter graphs | `AVFilterGraph` | 10 | 12 |
| libavdevice | Capture and output devices, seen as containers | none | 61 | 63 |
| libswscale | Scaling and pixel formats | `SwsContext` | 8 | 10 |
| libswresample | Sample rate, sample format, channels | `SwrContext` | 5 | 7 |

libpostproc left the main sources in FFmpeg 8.

```bash
sudo apt install libavformat-dev libavcodec-dev libavfilter-dev libswscale-dev libswresample-dev
cc prog.c $(pkg-config --cflags --libs libavformat libavcodec libavutil) -o prog
```

> [!IMPORTANT]
> The headers and the library at run time must have the same **major** version. A program compiled for libavcodec 61 does not start with libavcodec 63: the file name `libavcodec.so.61` is different. In C++, include the headers inside `extern "C" { }`.

## The structures

```mermaid
---
title: Main structures and their owners
---
classDiagram
  class AVFormatContext {
    AVStream** streams
    AVIOContext* pb
    int64 duration
    AVDictionary* metadata
  }
  class AVStream {
    int index
    AVRational time_base
    AVCodecParameters* codecpar
    int disposition
  }
  class AVCodecParameters {
    codec_id, format
    extradata
    width, height, ch_layout
  }
  class AVCodecContext {
    const AVCodec* codec
    AVRational time_base
    void* priv_data
  }
  class AVPacket {
    AVBufferRef* buf
    uint8* data
    pts, dts, duration
    flags, stream_index
  }
  class AVFrame {
    AVBufferRef* buf[]
    uint8* data[]
    int linesize[]
    pts, format
  }
  class AVBufferRef {
    AVBuffer* buffer
    data, size
  }
  AVFormatContext *-- AVStream : owns
  AVStream *-- AVCodecParameters : owns
  AVCodecContext ..> AVCodecParameters : copies
  AVFormatContext ..> AVPacket : fills
  AVCodecContext ..> AVFrame : fills
  AVPacket o-- AVBufferRef : references
  AVFrame o-- AVBufferRef : references
```

| Structure | Allocate | Release | Who owns it |
|---|---|---|---|
| `AVFormatContext` (input) | `avformat_open_input` | `avformat_close_input` | You |
| `AVFormatContext` (output) | `avformat_alloc_output_context2` | `avio_closep(&ctx->pb)`, then `avformat_free_context` | You |
| `AVStream`, `AVCodecParameters` | `avformat_new_stream` | With the format context | Format context |
| `AVCodecContext` | `avcodec_alloc_context3` | `avcodec_free_context` | You |
| `AVCodec`, `AVFilter`, `AVInputFormat` | Static constants | Never | Library |
| `AVPacket` | `av_packet_alloc` | `av_packet_unref` (content), `av_packet_free` | You |
| `AVFrame` | `av_frame_alloc` | `av_frame_unref` (content), `av_frame_free` | You |
| `AVDictionary` | `av_dict_set` | `av_dict_free` | You |
| `AVFilterGraph` | `avfilter_graph_alloc` | `avfilter_graph_free` | You; filters inside belong to it |
| `AVBufferRef` | `av_buffer_alloc`, `av_buffer_ref` | `av_buffer_unref` | Each reference has one owner |

Never use `sizeof(AVFrame)` or put these structures on the stack: their size changes in a minor version.

### References

Data is not copied between components. It is counted.

```mermaid
---
title: Life of the memory of one packet
---
sequenceDiagram
  participant B as AVBuffer
  participant P as Your AVPacket
  participant D as Decoder
  P->>B: av_read_frame: count = 1
  D->>B: avcodec_send_packet: count = 2
  P->>B: av_packet_unref: count = 1
  Note over D,B: the packet structure is free for the next read
  D->>B: decoding finished: count = 0, memory returned to the pool
```

| Function | Result |
|---|---|
| `av_frame_ref(dst, src)` | `dst` shares the data; both must be released |
| `av_frame_move_ref(dst, src)` | `dst` takes the data; `src` is empty |
| `av_frame_clone(src)` | New structure, shared data |
| `av_frame_make_writable(f)` | Copies the data only when somebody else has a reference |
| `av_frame_replace(dst, src)` | Releases the content of `dst`, then references `src` (6.0 and later) |

> [!WARNING]
> A frame that you received can also be a reference picture of the decoder. If you draw on it without `av_frame_make_writable()`, the drawing appears in the next pictures.

### Frames in memory

| Field | Video | Audio |
|---|---|---|
| `format` | `enum AVPixelFormat` | `enum AVSampleFormat` |
| `data[i]` | Plane `i` | Channel `i` if planar, all channels in `data[0]` if packed |
| `linesize[i]` | Bytes between two rows, with alignment; can be negative | Size of each plane, only `[0]` |
| `extended_data` | = `data` | Use it when there are more than 8 planar channels |
| `width`, `height` | Visible size (before `crop_*` if the decoder does not apply it) | 0 |
| `nb_samples`, `sample_rate`, `ch_layout` | 0 | Samples per channel, rate, layout |

Read a row with `data[p] + y * linesize[p]`. The height of the chroma planes is `AV_CEIL_RSHIFT(height, desc->log2_chroma_h)`, where `desc = av_pix_fmt_desc_get(format)`. The decoder adds padding for its SIMD code: `linesize` can be equal to `width` with one size and larger with another. Code that uses `width` works in the first test and produces a diagonal picture later.

## Errors

All functions return a negative number for an error. `AVERROR(EINVAL)` transforms a system error; other codes are four letters.

| Code | Meaning | Reaction |
|---|---|---|
| `AVERROR(EAGAIN)` | Not an error: give more input, or take output | Continue the loop |
| `AVERROR_EOF` | No more data | End, then drain |
| `AVERROR_INVALIDDATA` | Damaged data | Count it and continue |
| `AVERROR_DECODER_NOT_FOUND` | Component absent from the build | Report the build |
| `AVERROR_PATCHWELCOME` | Feature not implemented | Other tool |
| `AVERROR_EXIT` | The interrupt callback asked to stop | Stop |
| `AVERROR(ENOMEM)` | No memory | Stop |

`av_err2str(r)` gives the text. It is a C macro with a temporary array; in C++, use `av_strerror()`. The examples of this book use two macros: `CHECK(x)` stops when `x` is negative, and `NEED(p)` stops when a pointer is `NULL`.

## Demultiplex

```mermaid
---
title: Read a media file
---
sequenceDiagram
  participant A as Program
  participant F as libavformat
  participant P as Protocol
  A->>F: avformat_open_input(url)
  F->>P: open, read the first bytes
  F->>F: probe: score of each demuxer
  F->>F: read the header: streams
  A->>F: avformat_find_stream_info
  F->>F: read packets, decode a few if needed
  A->>F: av_find_best_stream
  loop until AVERROR_EOF
    A->>F: av_read_frame(pkt)
    F->>P: read
    F-->>A: packet: stream_index, pts, dts, flags
    A->>A: use, av_packet_unref
  end
  A->>F: avformat_close_input
```

```c file=examples/ffmpeg/c/decode.c tag=open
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
```

- `avformat_open_input` with `NULL` as format detects it. For raw data, pass `av_find_input_format("rawvideo")` and options in an `AVDictionary`.
- `avformat_find_stream_info` can read 5 MB. For live inputs, reduce `probesize` and `analyzeduration`.
- `av_read_frame` returns one complete video frame, or one or more audio frames, never a part.
- `fmt->interrupt_callback` is called during blocking operations. Return 1 to cancel, for example after a time limit. This is the only portable way to stop a blocked network read.

### AVIOContext: read from anywhere

`AVIOContext` is the byte layer. Give it two or three functions and libavformat reads from memory, an archive, or an encrypted store.

```c file=examples/ffmpeg/c/avio_mem.c tag=callbacks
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
```

```c file=examples/ffmpeg/c/avio_mem.c tag=setup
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
```

| Callback | Return value | Without it |
|---|---|---|
| `read_packet` | Bytes read, or `AVERROR_EOF`; never 0 | Not possible to read |
| `write_packet` | Bytes written | Not possible to write |
| `seek` | New position; the size when `whence` is `AVSEEK_SIZE` | MP4 with the index at the end cannot be read; use fragmented MP4 to write |

> [!CAUTION]
> The library may replace the buffer that you gave to `avio_alloc_context()`. Release `ctx->buffer`, not your original pointer, then call `avio_context_free()`.

## Decode

The interface has two functions, *send* and *receive*, because one packet does not always give one frame.

```mermaid
---
title: State machine of a decoder (an encoder is identical with the types exchanged)
---
stateDiagram-v2
  [*] --> Open: avcodec_open2
  Open --> Working: send_packet returns 0
  Working --> Working: receive_frame returns 0
  Working --> Open: receive_frame returns EAGAIN, needs input
  Working --> Full: send_packet returns EAGAIN
  Full --> Working: receive_frame returns 0
  Open --> Draining: send_packet(NULL)
  Working --> Draining: send_packet(NULL)
  Draining --> Draining: receive_frame returns 0
  Draining --> Ended: receive_frame returns EOF
  Ended --> Open: avcodec_flush_buffers
  Ended --> [*]: avcodec_free_context
```

```c file=examples/ffmpeg/c/decode.c tag=decode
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
```

The two calls never return `EAGAIN` at the same time. If you take all frames after each packet, `send_packet` never returns `EAGAIN`, and the loop stays simple.

| Situation | What to do |
|---|---|
| End of the file | Send `NULL`, then receive until `AVERROR_EOF`. Without this step, the last frames are lost |
| Seek | `avcodec_flush_buffers()` |
| Damaged packet | Continue; test `frame->decode_error_flags` and `AV_FRAME_FLAG_CORRUPT` |
| New resolution in the middle | The frame has the new size: compare each frame with the previous one |
| Only key frames | `dec->skip_frame = AVDISCARD_NONKEY` |
| Minimum latency | `dec->flags |= AV_CODEC_FLAG_LOW_DELAY`, `thread_type = FF_THREAD_SLICE` |

### Threads

| `thread_type` | Principle | Added latency | Condition |
|---|---|---|---|
| `FF_THREAD_FRAME` | Several pictures at the same time | `thread_count - 1` pictures | Most codecs |
| `FF_THREAD_SLICE` | Several slices of one picture | None | The stream must contain slices |

`thread_count = 0` uses all processors. One context must be used by one thread at a time; two contexts are independent. Structures that are shared (`AVBufferRef`) have atomic counters.

## Encode

```mermaid
---
title: Encode and multiplex
---
sequenceDiagram
  participant A as Program
  participant E as Encoder
  participant M as Muxer
  A->>M: avformat_alloc_output_context2
  A->>E: alloc, size, format, time_base, options
  A->>E: avcodec_open2
  A->>M: avformat_new_stream, avcodec_parameters_from_context
  A->>M: avio_open, avformat_write_header
  Note over A,M: the muxer can change stream.time_base here
  loop for each frame
    A->>E: avcodec_send_frame, pts in enc.time_base
    E-->>A: avcodec_receive_packet, 0 to n times
    A->>A: av_packet_rescale_ts to stream.time_base
    A->>M: av_interleaved_write_frame
  end
  A->>E: avcodec_send_frame(NULL)
  E-->>A: last packets
  A->>M: av_write_trailer
```

```c file=examples/ffmpeg/c/encode.c tag=video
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
```

Fields to set before `avcodec_open2()`:

| Field | Video | Audio |
|---|---|---|
| Format | `width`, `height`, `pix_fmt` | `sample_fmt`, `sample_rate`, `ch_layout` |
| Time | `time_base`, `framerate` | `time_base` = 1 / sample rate |
| Rate | `bit_rate`, `rc_max_rate`, `rc_buffer_size`, or private `crf` | `bit_rate` |
| Structure | `gop_size`, `max_b_frames` | — |
| Color | `color_range`, `color_primaries`, `color_trc`, `colorspace` | — |
| Container | `AV_CODEC_FLAG_GLOBAL_HEADER` if the muxer has `AVFMT_GLOBALHEADER` | Same |

An audio encoder with a fixed `frame_size` (AAC: 1024) needs frames of exactly this size, except the last one. Use an `AVAudioFifo`, or `av_buffersink_set_frame_size()` at the end of a filter graph.

The formats that an encoder accepts come from `avcodec_get_supported_config()` since 7.1. The older arrays `codec->pix_fmts` and `codec->sample_fmts` do not exist any more in the public headers of 9.1.

## Time

Each object has its own unit of time. Forgetting a conversion is the most frequent error of new programs.

| Object | Time base | Example |
|---|---|---|
| Packet from `av_read_frame` | `stream->time_base` | 1/15360 (MP4), 1/90000 (TS), 1/1000 (MKV) |
| Decoded frame | `dec->pkt_timebase`, equal to that of the stream | Same |
| Frame from a filter | `av_buffersink_get_time_base()` | 1/25 after `fps=25` |
| Frame for an encoder | `enc->time_base`, chosen by you | 1/30, 1/48000 |
| Packet from an encoder | `enc->time_base` | |
| Packet for a muxer | `stream->time_base` **after** `avformat_write_header` | |
| `AVFormatContext.duration`, `start_time` | `AV_TIME_BASE_Q` | 1/1,000,000 |

```c
double  sec = frame->pts * av_q2d(st->time_base);                       /* for display only */
int64_t out = av_rescale_q(frame->pts, st->time_base, enc->time_base);  /* exact integers */
av_packet_rescale_ts(pkt, enc->time_base, st->time_base);               /* pts, dts, duration */
if (av_compare_ts(video_pts, video_tb, audio_pts, audio_tb) <= 0) { /* write video next */ }
```

`AV_NOPTS_VALUE` means "unknown". Always test it before a calculation. `frame->best_effort_timestamp` repairs many damaged files.

## Seek

```c file=examples/ffmpeg/c/decode.c tag=seek
    int64_t target = INT64_MIN;
    if (start > 0) {                  /* go to the key frame before START, then decode up to it */
        target = llrint(start / av_q2d(st->time_base))
               + (st->start_time > 0 ? st->start_time : 0);
        CHECK(av_seek_frame(fmt, si, target, AVSEEK_FLAG_BACKWARD));
        avcodec_flush_buffers(dec);     /* forget the references of the old position */
    }
```

A seek goes to a key frame **before** the target with `AVSEEK_FLAG_BACKWARD`. The program must then decode and discard the frames until the target. `avformat_seek_file()` accepts a minimum and a maximum. `AVSEEK_FLAG_ANY` stops at any frame, with damaged pictures until the next key frame. `AVSEEK_FLAG_BYTE` is for files without an index.

## Filter graphs

```mermaid
---
title: A filter graph in a program
---
flowchart LR
  D[Decoder]:::user -->|av_buffersrc_add_frame_flags| B[buffer]:::hw
  B --> S[scale]:::sec --> P[fps]:::sec --> K[buffersink]:::hw
  K -->|av_buffersink_get_frame| E[Encoder]:::user
```

```c file=examples/ffmpeg/c/transcode.c tag=graph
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
```

- `buffer` (or `abuffer`) must know the format before `avfilter_graph_config()`: size, pixel format, time base, aspect ratio, and hardware frames context if frames are on a GPU.
- With `AV_BUFFERSRC_FLAG_KEEP_REF`, you keep your frame. Without it, the graph takes it.
- After each frame, call `av_buffersink_get_frame()` until `EAGAIN`: `fps` can give zero, one, or several frames.
- At the end, send `NULL` to the source to obtain the last frames.
- If the input format changes, build a new graph.
- `avfilter_graph_dump()` returns a drawing in text; `avfilter_graph_send_command()` changes an option during execution.

## Scale and convert directly

A filter graph is the simplest choice for several operations. For one conversion, call the library.

| | libswscale | libswresample | libavfilter |
|---|---|---|---|
| Object | `SwsContext` | `SwrContext` | `AVFilterGraph` |
| Conversion | Size, pixel format | Rate, format, channels | Everything |
| Internal delay | None | Yes: drain with `NULL` | Depends |
| Simple call | `sws_scale_frame` | `swr_convert_frame` | buffersrc and buffersink |
| Threads | `threads` option | No | Yes |

```c
SwsContext *sws = sws_alloc_context();             /* the public fields exist since FFmpeg 7.1 */
sws->flags = SWS_LANCZOS | SWS_ACCURATE_RND;
sws->threads = 0;
dst->width = 640, dst->height = 360, dst->format = AV_PIX_FMT_RGB24;
CHECK(sws_scale_frame(sws, dst, src));             /* allocates dst, initializes the context */
sws_free_context(&sws);                            /* 8.0 and later; before: sws_freeContext */
```

```c file=examples/ffmpeg/c/resample.c tag=convert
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
```

## Options

Every context has general fields and private options of the component. The names are those of the command line, without the dash.

| Method | Example | When |
|---|---|---|
| Field | `enc->gop_size = 60` | General options |
| `av_opt_set(enc->priv_data, …)` | `"preset"`, `"slow"` | Before opening |
| `AVDictionary` at opening | `avcodec_open2(enc, codec, &opts)` | Options from a configuration file |
| `av_opt_set_from_string` | `"key=value:key2=value2"` | One line of text |
| `av_opt_next` | Enumerate names, types, limits | Build a user interface |

After an opening function, the dictionary contains only the options that nobody recognized. Test this; otherwise a typing error stays silent:

```c
const AVDictionaryEntry *e = NULL;
while ((e = av_dict_iterate(opts, e)))
    fprintf(stderr, "unknown option %s=%s\n", e->key, e->value);
av_dict_free(&opts);
```

## Side data and metadata

| Level | Where | Examples |
|---|---|---|
| Container, stream | `AVDictionary *metadata` | title, language |
| Stream | `codecpar->coded_side_data` (6.1 and later) | Display matrix, mastering display, Dolby Vision configuration |
| Packet | `av_packet_get_side_data()` | New extradata, skip samples, encryption |
| Frame | `av_frame_get_side_data()` | HDR10+, closed captions, motion vectors, regions of interest |

The display matrix is why a phone video is "rotated": `av_display_rotation_get()` gives the angle. A program that ignores it shows the picture on its side. To give more bits to a face, attach `AV_FRAME_DATA_REGIONS_OF_INTEREST` to the frame before the encoder.

## Bitstream filters and parsers

```c file=examples/ffmpeg/c/bsf.c tag=bsf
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
```

Muxers insert the necessary conversions themselves (`h264_mp4toannexb`, `aac_adtstoasc`). You need this API when you send packets to something else, such as an RTP stack or a hardware decoder. FFmpeg 9.1 adds graphs of bitstream filters (`av_bsf_graph_*`), with several inputs and outputs. `av_parser_parse2()` cuts a raw byte stream into frames; the demuxers do this for you.

## Logs

| Function | Purpose |
|---|---|
| `av_log(ctx, level, fmt, …)` | Write a message; `ctx` is any FFmpeg context, or `NULL` |
| `av_log_set_level`, `av_log_get_level` | Threshold used by the default callback |
| `av_log_set_flags(AV_LOG_SKIP_REPEATED)` | Hide repetitions |
| `av_log_set_callback` | Replace the destination |
| `av_log_format_line2` | Format as the default callback does |
| `av_log_default_callback` | Call the original from yours |

```c file=examples/ffmpeg/c/logcb.c tag=callback
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const char *only;                                     /* component to keep, or NULL */
static atomic_int counts[8];                                 /* one counter per severity */

static const char *level_name(int l)
{
    static const char *n[] = {"panic", "fatal", "error", "warning", "info", "verbose", "debug",
                              "trace"};
    return n[av_clip(l / 8, 0, 7)];
}

static void log_json(void *ctx, int level, const char *fmt, va_list ap)
{
    static _Thread_local char pending[2048];                 /* a message can come in pieces */
    char line[1024];
    level &= 0xff;                                           /* bits 8-15 carry a color */
    if (level > av_log_get_level())                         /* the callback receives everything */
        return;
    const AVClass *cls = ctx ? *(const AVClass **)ctx : NULL;
    const char *name = cls ? cls->item_name(ctx) : "app";
    if (only && !strstr(name, only))
        return;
    vsnprintf(line, sizeof line, fmt, ap);
    av_strlcat(pending, line, sizeof pending);
    size_t n = strlen(pending);
    if (!n || (pending[n - 1] != '\n' && n < sizeof pending - 1))
        return;                                              /* wait for the end of the line */
    pending[strcspn(pending, "\r\n")] = 0;
    atomic_fetch_add(&counts[av_clip(level / 8, 0, 7)], 1);

    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);                     /* same clock as journald and dmesg */
    pthread_mutex_lock(&lock);                               /* codecs log from several threads */
    fprintf(stderr, "{\"mono\":%lld.%06ld,\"level\":\"%s\",\"component\":\"%s\","
            "\"object\":\"%p\",\"msg\":\"",
            (long long)t.tv_sec, t.tv_nsec / 1000, level_name(level), name, ctx);
    for (const char *p = pending; *p; p++)
        if (*p == '"' || *p == '\\') fprintf(stderr, "\\%c", *p);
        else if ((unsigned char)*p < 32) fprintf(stderr, "\\u%04x", *p);
        else fputc(*p, stderr);
    fputs("\"}\n", stderr);
    pthread_mutex_unlock(&lock);
    pending[0] = 0;
}
```

The callback is called from all threads, sometimes in the middle of a decode: it must be fast and protected. The level of FFmpeg is **not** applied before your callback, so test it. [LAB-DBG-10](../../labs/LAB-DBG-10/README.md) uses this program.

## What changed between the versions

```mermaid
---
title: Main changes of the API
---
timeline
  5.x (2022) : AVChannelLayout replaces channel masks : AVCodec becomes const : send and receive only
  6.x (2023) : AVFrame.duration : AV_FRAME_FLAG_KEY : coded_side_data
  7.x (2024) : old channel API removed : avcodec_get_supported_config : public SwsContext
  8.x (2025) : avcodec_close removed : FFT functions removed : libpostproc separated
  9.x (2026) : graph of bitstream filters : avcodec_encode_reconfigure : pix_fmts arrays removed
```

| Old code | New code | Old form removed |
|---|---|---|
| `av_register_all()` | Nothing | 5.0 |
| `avcodec_decode_video2`, `avcodec_encode_video2` | `avcodec_send_packet` and `avcodec_receive_frame` | 5.0 |
| `stream->codec` | `stream->codecpar` + own context | 5.0 |
| `av_init_packet` on the stack | `av_packet_alloc` | Deprecated |
| `ctx->channels`, `channel_layout` | `ctx->ch_layout.nb_channels` | 7.0 |
| `frame->key_frame`, `interlaced_frame` | `frame->flags & AV_FRAME_FLAG_KEY` | After 7.1 |
| `frame->pkt_duration` | `frame->duration` | 7.0 |
| `av_stream_get_side_data` | `codecpar->coded_side_data` | After 7.1 |
| `av_fft_*`, `av_mdct_*` | `av_tx_init` | After 7.1 |
| `avcodec_close` | `avcodec_free_context` | After 7.1 |
| `codec->pix_fmts` | `avcodec_get_supported_config` | After 7.1 |

"After 7.1" means that the symbol exists in the 7.1 libraries of the laboratory and not in those of 9.1; this was measured with `nm` on the two builds. To support several versions, test the version of the library:

```c
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
    avcodec_get_supported_config(NULL, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0, &list, &n);
#else
    list = codec->pix_fmts;
#endif
```

## Which level to choose

| Need | Good level |
|---|---|
| One conversion per file, on a server | The `ffmpeg` command, started by your program |
| Access to each picture in Python or C++ | libav*, or a pipe with raw frames |
| A player | libvlc ([Chapter 14](../14-libvlc-api/README.md)) or libmpv |
| A live pipeline that changes during execution | GStreamer ([Chapter 10](../10-gstreamer-api/README.md)) |
| A special container or protocol | libavformat with a custom `AVIOContext` |

> [!NOTE]
> The license of the libraries is LGPL 2.1 or later, but a build with `--enable-gpl` (x264, x265) is GPL, and `--enable-nonfree` cannot be distributed. Check `avcodec_license()` in the product that you ship.

## Summary

- `AVPacket` is compressed, `AVFrame` is raw; both hold counted references.
- Send, then receive until `EAGAIN`; send `NULL` at the end to drain.
- Convert time stamps at each border: demuxer, filter, encoder, muxer.
- Test the options that were not recognized, and use `linesize`, never `width`.
- The major version of headers and libraries must be the same.
