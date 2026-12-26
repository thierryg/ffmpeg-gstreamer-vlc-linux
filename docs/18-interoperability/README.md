# Combining FFmpeg, GStreamer, and VLC

Each framework has a strong point: FFmpeg for its codecs and filters, GStreamer for live pipelines and devices, VLC for its ability to open anything. This chapter connects them, between processes and inside one process. It shows the cost of each method, and the memory rules that prevent crashes.

`tests/interop.sh` runs all connections; `tests/interop-bench.sh` measures them. The exceptions are marked.

## Choose a connection

```mermaid
---
title: Where can the two frameworks meet?
---
flowchart TB
  A{"Same process?"}:::sec
  A -->|no| B{"Same machine?"}:::sec
  A -->|yes| M["appsink, appsrc, AVFrame, LibVLC callbacks"]:::good
  B -->|no| N["SRT, RTP, HTTP"]:::net
  B -->|yes| C{"Raw video at a high rate?"}:::sec
  C -->|no| P["Pipe or FIFO: Matroska, NUT, TS"]:::good
  C -->|yes| D{"Both sides use GStreamer?"}:::sec
  D -->|yes| U["unixfdsink, or shmsink"]:::good
  D -->|no| Y["Y4M pipe, PipeWire, or v4l2loopback"]:::good
```

| Method | Copies of each frame | Added latency | Crash isolation | Several readers | Complexity | Frameworks |
|---|--:|---|:-:|:-:|---|---|
| Pipe | 2 (write, read) | One frame + 64 kB | Yes | No | Low | All |
| FIFO | 2 | Same | Yes | No | Low; risk of deadlock | All |
| UDP on loopback | 2 or more, compressed data | Jitter buffer of the reader | Yes | Multicast | Low | All |
| SRT on loopback | 2 or more | `latency`, 120 ms by default | Yes | Yes | Low | All |
| `shmsink` | 1 | About one frame | Yes | Yes | Medium: caps repeated by hand | GStreamer |
| `unixfdsink` | 0 with memfd or DMA-BUF, otherwise 1 | About one frame | Yes | Yes | Low | GStreamer ≥ 1.24 |
| PipeWire | 0 or 1 | One cycle | Yes | Yes | Medium: session needed | GStreamer, applications |
| v4l2loopback | 2 | One or two frames | Yes | Yes | Kernel module, root | All |
| `appsink` to libav | 0 | None | No | — | C code | GStreamer + FFmpeg |
| LibVLC callbacks | 1 | Until the presentation date | No | — | C code | VLC + others |

## Pipes

A pipe needs a format that can be written without going back: Y4M, NUT, Matroska, or MPEG-TS. MP4 does not work, except when it is fragmented.

| Format | Content | Timestamps | FFmpeg | GStreamer | VLC |
|---|---|---|---|---|---|
| Y4M | One raw video stream | Constant rate only | `-f yuv4mpegpipe` | `y4menc`, `y4mdec` | Reads |
| NUT | All raw and compressed streams | Yes | `-f nut` | No | Reads |
| Matroska | Almost all codecs, raw video also | Yes | `-f matroska` | `matroskamux`, `matroskademux` | Both |
| MPEG-TS | Compressed streams | Yes, 90 kHz | `-f mpegts` | `mpegtsmux`, `tsdemux` | Both |
| WAV, raw PCM | Audio | No | `-f s16le` | `wavenc`, `audioparse` | Reads |

```bash
# GStreamer captures, FFmpeg encodes
gst-launch-1.0 -q videotestsrc num-buffers=100 \
  ! video/x-raw,format=I420,width=640,height=360,framerate=25/1 ! y4menc ! fdsink fd=1 |
  ffmpeg -i - -c:v libx264 out.mkv

# FFmpeg decodes, GStreamer processes
ffmpeg -v error -i in.mp4 -an -f yuv4mpegpipe - |
  gst-launch-1.0 -q fdsrc fd=0 ! y4mdec ! x264enc ! h264parse ! matroskamux \
    ! filesink location=out.mkv

# Compressed audio and video, without encoding again
ffmpeg -v error -i in.mp4 -c copy -f matroska - |
  gst-launch-1.0 -q fdsrc fd=0 ! matroskademux name=d \
    d.video_0 ! queue ! h264parse ! mp4mux name=m ! filesink location=out.mp4 \
    d.audio_0 ! queue ! aacparse ! m.

# VLC reads the standard input, or writes to the standard output
ffmpeg -v error -i in.mp4 -c copy -f mpegts - | cvlc - vlc://quit
cvlc -q in.mp4 --sout '#std{access=file,mux=ts,dst=-}' vlc://quit | ffmpeg -i - -c copy out.mkv
```

> [!WARNING]
> Nothing else may write to the standard output. `gst-launch-1.0` needs `-q`, and FFmpeg writes its messages to `stderr`. If a library prints to `stdout`, use another descriptor: `fdsink fd=3 3>&1 >/dev/null`.

VLC lost some frames in these tests: 99 of 100 as a reader, 95 of 100 as a writer. Prefer the two other tools when each frame counts.

Check all the exit codes, not only the last one: `set -o pipefail` in bash.

### Two FIFOs, and a deadlock

Raw video and raw audio can travel in two named pipes.

```mermaid
---
title: Deadlock with one writer and two FIFOs
---
sequenceDiagram
  participant W as One ffmpeg writer
  participant V as v.fifo
  participant A as a.fifo
  participant R as Reader
  R->>V: opens v.fifo, waits for the header
  W->>V: opens v.fifo
  W->>A: opens a.fifo, waits for a reader
  Note over W,R: the writer waits for the reader of a.fifo
  Note over W,R: the reader waits for the first bytes of v.fifo
```

This happened in the first version of our test. Two solutions: one writer process for each FIFO, or one pipe with a container (NUT or Matroska).

```bash
mkfifo v.fifo a.fifo
ffmpeg -v error -y -i in.mp4 -map 0:v -f yuv4mpegpipe v.fifo &
ffmpeg -v error -y -i in.mp4 -map 0:a -f s16le -ar 48000 -ac 1 a.fifo &
ffmpeg -thread_queue_size 64 -i v.fifo \
       -thread_queue_size 64 -f s16le -ar 48000 -ac 1 -i a.fifo -c:v libx264 -c:a libopus out.mkv
```

## Shared memory and file descriptors

```bash
# shmsink: the reader must repeat the caps exactly
gst-launch-1.0 videotestsrc is-live=true ! video/x-raw,format=I420,width=640,height=360 \
  ! shmsink socket-path=/run/user/1000/cam.sock shm-size=20000000 wait-for-connection=false
gst-launch-1.0 shmsrc socket-path=/run/user/1000/cam.sock is-live=true do-timestamp=true \
  ! video/x-raw,format=I420,width=640,height=360,framerate=30/1 ! videoconvert ! autovideosink

# unixfdsink: caps, timestamps, and events are transmitted
gst-launch-1.0 videotestsrc is-live=true ! video/x-raw,format=I420,width=640,height=360 \
  ! unixfdsink socket-path=/run/user/1000/cam.sock
gst-launch-1.0 unixfdsrc socket-path=/run/user/1000/cam.sock ! videoconvert ! autovideosink
```

`unixfdsink` sends the **file descriptor** of the memory, not the pixels. A DMA-BUF from a camera or a VA-API decoder then crosses the process boundary without a copy ([Chapter 28](../28-zero-copy-and-memory-management/README.md)).

### Measured cost

600 frames of 1920×1080 I420 (3.1 MB each), produced and consumed as fast as possible. Each value is the median of 5 runs. Two series are given because the machine was shared with other work. The CPU time includes both processes.

| Link | Frames/s | Data rate | CPU per frame |
|---|--:|--:|--:|
| Same process, `queue` | 1550–2940 | 4.8–9.1 GB/s | 0.35–0.66 ms |
| `shmsink` | 1010–1580 | 3.1–4.9 GB/s | 0.7–0.9 ms |
| `unixfdsink` | 1300–1400 | 4.0–4.3 GB/s | 0.9 ms |
| Y4M pipe, GStreamer to FFmpeg | 270–300 | 0.8–0.9 GB/s | 3.7–4.1 ms |
| Y4M pipe, GStreamer to GStreamer | 170–230 | 0.5–0.7 GB/s | 6.2–8.2 ms |

```mermaid
---
title: Frames per second of each link, 1080p I420, first series
---
xychart-beta
  x-axis ["queue", "shmsink", "unixfdsink", "pipe ffmpeg", "pipe gst"]
  y-axis "frames per second" 0 --> 3000
  bar [2937, 1578, 1396, 298, 234]
```

- The shared-memory methods are 4 to 8 times faster than a pipe, and use 4 to 9 times less CPU.
- The two shared-memory methods are equivalent here: the difference is smaller than the noise.
- A larger block for the reader (`fdsrc blocksize=1048576`) reduced the CPU time by 10 to 27 %, without a clear effect on the rate.

> [!TIP]
> A benchmark trap: the first `gst-launch-1.0` of a new container scans all the plugins. Our first version counted this time in the first line of the table, and the shared memory appeared faster than a single process. Run each command once before you measure.

At 60 frames/s, even the slowest method is sufficient for one 1080p stream, at the cost of 40 to 50 % of a core.

## PipeWire

PipeWire is the common point for desktop applications: a GStreamer pipeline can publish a virtual camera.

```bash
gst-launch-1.0 videotestsrc is-live=true \
  ! video/x-raw,format=YUY2,width=640,height=360,framerate=25/1 \
  ! pipewiresink mode=provide \
    stream-properties="props,media.class=Video/Source,node.name=demo-cam"

gst-launch-1.0 pipewiresrc target-object=demo-cam ! videoconvert ! autovideosink
```

The test ran in a private session (`dbus-run-session`, `pipewire`, `wireplumber`). The FFmpeg builds of the laboratory (7.1 and 9.1) have no PipeWire device or filter; for audio it uses the PulseAudio or ALSA compatibility: `ffmpeg -f pulse -i demo.monitor out.wav`.

## v4l2loopback: a virtual camera for all programs

The kernel module `v4l2loopback` creates a `/dev/videoN` that a program writes and other programs read. Old applications and browsers see a normal camera.

```bash
sudo apt install v4l2loopback-dkms
sudo modprobe v4l2loopback video_nr=42 card_label="Virtual Camera" exclusive_caps=1

ffmpeg -re -i in.mp4 -vf format=yuv420p -f v4l2 /dev/video42
gst-launch-1.0 videotestsrc ! video/x-raw,format=YUY2 ! v4l2sink device=/dev/video42
vlc v4l2:///dev/video42
```

Not tested here: the module is outside the kernel tree, and the laboratory does not load modules on the host. `exclusive_caps=1` is necessary for browsers. With Secure Boot, the module must be signed.

## Local network

```bash
gst-launch-1.0 videotestsrc is-live=true ! x264enc tune=zerolatency key-int-max=25 \
  ! mpegtsmux alignment=7 ! udpsink host=127.0.0.1 port=7000
ffmpeg -i 'udp://127.0.0.1:7000?fifo_size=50000' -c copy rec.mkv
```

UDP separates the lives of the programs: each one can restart at any time. The first seconds are lost until the next key frame. The loopback interface also loses packets, when the reader is slow: enlarge the receive buffer. [Chapter 17](../17-streaming-protocols/README.md) gives the commands for SRT and RTP.

## In one process: GStreamer to libav

The program receives raw frames from an `appsink`, and encodes them with libavcodec. The pixels are not copied: the `AVFrame` borrows the memory of the `GstBuffer`.

```mermaid
---
title: Two reference counts for one memory block
---
flowchart LR
  P["Buffer pool of GStreamer"]:::hw --> B["GstBuffer, mapped for reading"]:::kernel
  B --> H["struct held: GstVideoFrame"]:::sec
  H --> R["AVBufferRef with a free callback"]:::user
  R --> F["AVFrame given to the encoder"]:::good
  F -->|"last unref by x264"| X["release_held(): unmap, unref"]:::sec
  X -->|"returns to the pool"| P
```

```c file=examples/interop/gst_to_libav.c tag=wrap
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
```

```c file=examples/interop/gst_to_libav.c tag=loop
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
```

```text
120 frames, ok
h264,1280,720,120
```

Important points:

- Obtain the line size with `GST_VIDEO_FRAME_PLANE_STRIDE()`. Never calculate it from the width.
- The buffer is marked `AV_BUFFER_FLAG_READONLY`. A filter that wants to write calls `av_frame_make_writable()`, which copies.
- The encoder holds several frames. A **camera** has few buffers: `v4l2src` can starve when x264 keeps 40 of them. Copy the frame in this case, or use `tune=zerolatency`.
- The time base is one nanosecond, the unit of GStreamer.

### In the other direction

To give an `AVFrame` to GStreamer, wrap each `AVBufferRef` with `gst_memory_new_wrapped()` and a destroy function that calls `av_buffer_unref()`. Add a `GstVideoMeta` with the offsets and the strides of FFmpeg, then push the buffer in `appsrc`. The plugin `gst-libav` does exactly this; before you write a bridge, check that `avdec_*` and `avenc_*` are not sufficient.

## In one process: LibVLC to GStreamer

VLC opens the source, for example a disc or an exotic stream, and GStreamer continues with the frames. LibVLC writes directly in the buffers of a GStreamer pool.

```c file=examples/interop/vlc_to_gst.c tag=bridge
static unsigned v_format(void **opaque, char *chroma, unsigned *w, unsigned *h,
                         unsigned *pitches, unsigned *lines)
{
    struct bridge *b = *opaque;
    memcpy(chroma, "I420", 4);
    if (b->want_w) { *w = b->want_w; *h = b->want_h; }
    *w &= ~1u; *h &= ~1u;           /* 4:2:0 needs even sizes */
    gst_video_info_set_format(&b->vi, GST_VIDEO_FORMAT_I420, *w, *h);
    GstCaps *caps = gst_video_info_to_caps(&b->vi);
    gst_app_src_set_caps(b->src, caps);

    b->pool = gst_video_buffer_pool_new();
    GstStructure *cf = gst_buffer_pool_get_config(b->pool);
    gst_buffer_pool_config_set_params(cf, caps, b->vi.size, 4, 0);
    gst_buffer_pool_set_config(b->pool, cf);
    gst_buffer_pool_set_active(b->pool, TRUE);
    gst_caps_unref(caps);
    for (int i = 0; i < 3; i++) {
        pitches[i] = GST_VIDEO_INFO_PLANE_STRIDE(&b->vi, i);
        lines[i]   = GST_VIDEO_INFO_COMP_HEIGHT(&b->vi, i);
    }
    return 4;
}
static void *v_lock(void *opaque, void **planes)    /* LibVLC writes in a buffer of the pool */
{
    struct bridge *b = opaque;
    struct pic *p = g_new0(struct pic, 1);
    gst_buffer_pool_acquire_buffer(b->pool, &p->buf, NULL);
    gst_video_frame_map(&p->vf, &b->vi, p->buf, GST_MAP_WRITE);
    for (int i = 0; i < 3; i++) planes[i] = GST_VIDEO_FRAME_PLANE_DATA(&p->vf, i);
    return p;
}
static void v_unlock(void *opaque, void *id, void *const *planes)
{
    (void)opaque; (void)planes;
    gst_video_frame_unmap(&((struct pic *)id)->vf);
}
static void v_display(void *opaque, void *id)       /* called at the time of presentation */
{
    struct bridge *b = opaque;
    struct pic *p = id;
    GstClockTime now = g_get_monotonic_time() * 1000;
    if (!b->frames++) b->t0 = now;
    GST_BUFFER_PTS(p->buf) = now - b->t0;
    gst_app_src_push_buffer(b->src, p->buf);        /* takes the ownership of the buffer */
    g_free(p);
}
```

```bash
./vlc_to_gst in.mp4 'videoflip method=clockwise ! x264enc ! h264parse ! matroskamux
   ! filesink location=rotated.mkv'
```

```text
99 frames through the bridge, end of stream
h264,360,640,99
```

VLC delivers the frames at the presentation rate and drops late ones: 99 or 100 frames of 100 depending on the run. This bridge suits a live display, not a conversion without loss.

## Memory and time rules

| Rule | FFmpeg | GStreamer | LibVLC |
|---|---|---|---|
| Unit of time | `time_base` of the stream | Nanoseconds | Microseconds (ms in the player API) |
| No timestamp | `AV_NOPTS_VALUE` | `GST_CLOCK_TIME_NONE` | `VLC_TS_INVALID` in modules |
| Reference of a frame | `av_frame_ref()`, `av_frame_unref()` | `gst_buffer_ref()`, `gst_buffer_unref()` | `picture_Hold()`, `picture_Release()` in modules |
| Writable? | `av_frame_make_writable()` | `gst_buffer_make_writable()` | You own the buffers of the callbacks |
| Padding at the end of compressed data | 64 bytes, set to zero | Not guaranteed | Not guaranteed |
| Size of a line | `linesize[]` | `GstVideoMeta`, `GstVideoFrame` | `pitches[]` |

| FFmpeg | GStreamer | VLC | Layout |
|---|---|---|---|
| `yuv420p` | `I420` | `I420` | 3 planes, 8 bits |
| `nv12` | `NV12` | `NV12` | 2 planes, 8 bits |
| `yuyv422` | `YUY2` | `YUYV` | Packed 4:2:2 |
| `p010le` | `P010_10LE` | `P010` | 2 planes, 10 bits, high bits |
| `yuv420p10le` | `I420_10LE` | `I0AL` | 3 planes, 10 bits, low bits |
| `bgr0`, `bgra` | `BGRx`, `BGRA` | `RV32`, `BGRA` | Packed, 32 bits |
| `s16` | `S16LE` | `s16l` | Interleaved PCM |
| `fltp` | `F32LE`, `layout=non-interleaved` | — | Planar float |

> [!CAUTION]
> A compressed packet received from GStreamer must be **copied** before a libav decoder reads it, unless you can prove the padding of 64 bytes (`AV_INPUT_BUFFER_PADDING_SIZE`). The bit readers of the decoders read after the end. The result is a rare and unexplained crash.

Three more risks appear when the frameworks share a process:

1. **Two versions of libavcodec.** LibVLC and `gst-libav` load the library of the system. If your program is linked with another major version, two copies exist in memory. The symbols have versions, so it often works, but objects must never pass from one to the other.
2. **Colors.** Copy also the range, matrix, and transfer function. Without them, the colors are slightly wrong, and nobody finds the reason quickly.
3. **Threads.** Every framework creates one thread per core. Limit them (`threads=`, `max-threads`), or give each framework its own process.

## Summary

- Start with a pipe and a container. Isolation is worth more than a copy.
- Shared memory (`unixfdsink`, `shmsink`) for raw video between GStreamer processes; PipeWire for desktop applications; `v4l2loopback` for programs that only know cameras.
- One FIFO for each stream needs one writer for each FIFO.
- Inside one process, wrap the memory with a free callback on both sides, and copy when a camera has few buffers.
- Convert the time bases, copy the color information, and respect the padding of compressed packets.
