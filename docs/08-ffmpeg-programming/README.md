# Programming with FFmpeg

This chapter builds complete programs with the API of [Chapter 7](../07-ffmpeg-api/README.md): first in C, then the same small application in C++, Go, Python, Rust, and Node.js. All programs are in `examples/ffmpeg/`. The test `tests/ffmpeg-c.sh` runs the C programs with FFmpeg 7.1 and 9.1 and checks the memory with Valgrind; `tests/ffmpeg-bindings.sh` runs the others.

| Program | Shows | Result in the laboratory |
|---|---|---|
| `probe.c` | Open and describe | Two streams, 5.013 s |
| `decode.c` | Decode, exact seek, drain | First frame at exactly 3.500 s |
| `encode.c` | Create a file with picture and sound | 150 pictures, 240,640 samples |
| `transcode.c` | Decode, filter graph, encode, copy the audio | 640×360, 25 frames/s, 125 frames |
| `avio_mem.c` | Remux in memory | 415,241 → 411,836 bytes, identical pictures |
| `resample.c` | Sound for speech recognition | 80,213 samples at 16 kHz |
| `bsf.c` | Bitstream filter | 150 packets |
| `logcb.c` | Logs in JSON | 15 errors on a damaged file |
| `hw_decode.c` | Hardware decoding with proof | [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) |

```bash
cd examples/ffmpeg/c && make
bin/encode test.mp4
bin/decode test.mp4 v 3.5
```

## Decode

The main loop is short because the function `decode()` of the previous chapter does the work.

```c file=examples/ffmpeg/c/decode.c tag=loop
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
```

```c file=examples/ffmpeg/c/decode.c tag=use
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
```

```text
   3.500 s  1280x720 yuv420p type B, ...
45 frames decoded with h264
```

The last call, with `NULL`, is not optional: with B-frames and frame threads, the decoder still holds several pictures at the end of the file.

## Encode

The program writes two streams. It must choose which one comes next: always the one that is late.

```mermaid
---
title: The interleaving loop of encode.c
---
flowchart TB
  A{{av_compare_ts: is the video late?}} -->|Yes| V[Draw a picture, send to the video encoder]:::user
  A -->|No| S[Compute 1024 samples, send to the audio encoder]:::user
  V --> W[Rescale, av_interleaved_write_frame]:::good
  S --> W
  W --> E{{Duration reached?}}
  E -->|No| A
  E -->|Yes| F[Flush both encoders, av_write_trailer]:::good
```

```c file=examples/ffmpeg/c/encode.c tag=draw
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
```

```c file=examples/ffmpeg/c/encode.c tag=write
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
```

```c file=examples/ffmpeg/c/encode.c tag=main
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
```

`av_frame_make_writable()` is necessary at each picture, because the encoder keeps references to the previous ones for the prediction.

## Transcode

```mermaid
---
title: Data flow of transcode.c
---
flowchart LR
  I[Demuxer]:::good -->|video packets| D[Decoder]:::user --> G[scale, fps]:::sec --> E[Encoder]:::user --> M[Muxer]:::good
  I -->|audio packets, copied and rescaled| M
```

The encoder is opened **after** the first filtered frame. At this moment, the size, the format, and the time base are certain.

```c file=examples/ffmpeg/c/transcode.c tag=encoder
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
```

```c file=examples/ffmpeg/c/transcode.c tag=pump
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
```

To make a program that never stops on real files, add:

| Case | Reaction |
|---|---|
| The resolution changes in the middle | Free the graph and build a new one with the new size; the encoder stays |
| A stream has no packets for a long time | `av_interleaved_write_frame` keeps the others in memory: send `NULL` data or limit `max_interleave_delta` |
| Damaged packets | Count, continue, stop after a limit |
| The user cancels | `interrupt_callback`, then write the trailer: the file stays readable |
| Different start times | Subtract the same offset from all streams |

## Remux in memory

```c file=examples/ffmpeg/c/avio_mem.c tag=remux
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
```

The output is fragmented MP4 (`movflags=frag_keyframe+empty_moov`), which does not need to go back to write the index. A web server can send it while it is produced.

## A program with several threads

One thread is enough for a file. A player or a live server separates the stages, with limited queues between them:

```mermaid
---
title: Threads of a player
---
flowchart LR
  R[Reader thread]:::good -->|video packets, max 2 s| V[Video decoder]:::user
  R -->|audio packets, max 2 s| A[Audio decoder]:::user
  V -->|3 frames| D[Display at PTS]:::hw
  A -->|100 ms| S[Sound card: master clock]:::hw
  S -.->|current time| D
```

- Give a **limit** to each queue, in duration rather than in packets. Without a limit, a paused player reads the complete file into memory.
- The sound card is the reference. The video waits, or drops a picture, to follow it.
- For a seek, increase a serial number, empty the queues, and flush the decoders. A packet with an old serial number is ignored.
- `AVThreadMessageQueue` of libavutil is a ready queue for this.

## The same application in six languages

The application decodes the video, compares each picture with the previous one, and prints the cuts. All versions print the same result:

```text
cut at 1.000 s (difference 75.6)
cut at 2.000 s (difference 153.3)
90 frames, 2 cuts
```

| Language | Library | Type | FFmpeg versions | Memory | Good for |
|---|---|---|---|---|---|
| C | libav* | Native | All | Manual | Everything |
| C++ | libav* with `unique_ptr` | Native | All | Automatic | Applications, engines |
| Python | PyAV 19 | Cython, FFmpeg inside the wheel | The one in the wheel (9.x) | Automatic | Science, AI |
| Go | go-astiav 0.43 | cgo | 9.0 and later for this version | `Free()` | Servers |
| Rust | ffmpeg-next 7.1 | FFI with safe types | Same major version as the crate | Automatic | Safe services |
| Node.js | Pipe to `ffmpeg` | Process | All | Not concerned | Web servers |
| Node.js | node-av 7 | Native addon, FFmpeg inside | The one in the package | `free()`, `using` | Access to frames |

[Chapter 16](../16-language-bindings/README.md) compares the bindings of the three frameworks.

### C++

There is no official C++ interface, and none is necessary: a `unique_ptr` with the right function gives automatic release.

```cpp file=examples/ffmpeg/cpp/ffmpeg.hpp tag=raii
// One deleter for every libav* function of the form void f(T **).
template <auto Free> struct Deleter {
    template <class T> void operator()(T *p) const { Free(&p); }
};
using Packet  = std::unique_ptr<AVPacket, Deleter<av_packet_free>>;
using Frame   = std::unique_ptr<AVFrame, Deleter<av_frame_free>>;
using Codec   = std::unique_ptr<AVCodecContext, Deleter<avcodec_free_context>>;
using Input   = std::unique_ptr<AVFormatContext, Deleter<avformat_close_input>>;
using Scaler  = std::unique_ptr<SwsContext, decltype([](SwsContext *s) { sws_freeContext(s); })>;

// An std::error_category for AVERROR codes: they become normal C++ errors.
struct Category : std::error_category {
    const char *name() const noexcept override { return "ffmpeg"; }
    std::string message(int e) const override {
        char b[AV_ERROR_MAX_STRING_SIZE];
        return av_make_error_string(b, sizeof b, e);
    }
};
inline const Category category;
template <class T> using Result = std::expected<T, std::error_code>;
inline auto fail(int e) { return std::unexpected(std::error_code(e, category)); }
```

```cpp file=examples/ffmpeg/cpp/ffmpeg.hpp tag=decoder
class Decoder {
public:
    static Result<Decoder> open(const std::string &url, AVMediaType type = AVMEDIA_TYPE_VIDEO) {
        AVFormatContext *raw = nullptr;
        if (int r = avformat_open_input(&raw, url.c_str(), nullptr, nullptr); r < 0)
            return fail(r);
        Decoder d;
        d.in_.reset(raw);
        if (int r = avformat_find_stream_info(raw, nullptr); r < 0) return fail(r);
        const AVCodec *c = nullptr;
        d.index_ = av_find_best_stream(raw, type, -1, -1, &c, 0);
        if (d.index_ < 0) return fail(d.index_);
        d.dec_.reset(avcodec_alloc_context3(c));
        avcodec_parameters_to_context(d.dec_.get(), d.stream().codecpar);
        d.dec_->pkt_timebase = d.stream().time_base;
        d.dec_->thread_count = 0;
        if (int r = avcodec_open2(d.dec_.get(), c, nullptr); r < 0) return fail(r);
        return d;
    }

    // The frame is valid until the next iteration. Leaving the loop early is safe.
    std::generator<const AVFrame &> frames() {
        Packet pkt{av_packet_alloc()};
        Frame frame{av_frame_alloc()};
        for (bool end = false; !end;) {
            end = av_read_frame(in_.get(), pkt.get()) < 0;
            if (!end && pkt->stream_index != index_) { av_packet_unref(pkt.get()); continue; }
            avcodec_send_packet(dec_.get(), end ? nullptr : pkt.get());
            av_packet_unref(pkt.get());
            while (avcodec_receive_frame(dec_.get(), frame.get()) >= 0) {
                co_yield *frame;
                av_frame_unref(frame.get());
            }
        }
    }
    AVStream &stream() const { return *in_->streams[index_]; }
    double seconds(const AVFrame &f) const {
        return f.best_effort_timestamp * av_q2d(stream().time_base);
    }

private:
    Decoder() = default;
    Input in_;
    Codec dec_;
    int index_ = -1;
};
```

```cpp file=examples/ffmpeg/cpp/scenecut.cpp tag=main
int main(int argc, char **argv) {
    if (argc < 2) return std::println(stderr, "usage: {} FILE [THRESHOLD]", argv[0]), 2;
    const double limit = argc > 2 ? std::atof(argv[2]) : 25;
    constexpr int W = 160, H = 90;
    auto dec = ff::Decoder::open(argv[1]);
    if (!dec) return std::println(stderr, "{}: {}", argv[1], dec.error().message()), 1;

    ff::Scaler sws;
    std::vector<uint8_t> now(W * H), before;
    int n = 0, cuts = 0;
    for (const AVFrame &f : dec->frames()) {
        // sws_getCachedContext rebuilds the scaler only when the input changes
        sws.reset(sws_getCachedContext(sws.release(), f.width, f.height, AVPixelFormat(f.format),
                                       W, H, AV_PIX_FMT_GRAY8, SWS_AREA,
                                       nullptr, nullptr, nullptr));
        uint8_t *dst[]{now.data()};
        const int stride[]{W};
        sws_scale(sws.get(), f.data, f.linesize, 0, f.height, dst, stride);
        if (!before.empty()) {
            double diff = std::ranges::fold_left(
                std::views::zip_transform([](int a, int b) { return std::abs(a - b); },
                                          now, before),
                0.0, std::plus{}) / now.size();
            if (diff > limit)
                std::println("cut at {:.3f} s (difference {:.1f})",
                             dec->seconds(f), diff), ++cuts;
        }
        before = now;
        ++n;
    }
    std::println("{} frames, {} cuts", n, cuts);
}
```

### Python

```python file=examples/ffmpeg/python/scenecut.py tag=main
def cuts(url, limit=25.0):
    """Yield (time, difference) for each cut; the return value is the number of frames."""
    before, n = None, 0
    with av.open(url) as container:                 # closes demuxer and decoders
        stream = container.streams.video[0]
        stream.codec_context.thread_type = "AUTO"   # frame and slice threads
        for frame in container.decode(stream):      # demux, send, receive, and final flush
            now = frame.reformat(160, 90, "gray", interpolation="AREA").to_ndarray().astype(int)
            if before is not None and (diff := np.abs(now - before).mean()) > limit:
                yield frame.time, diff
            before, n = now, n + 1
    return n


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    try:
        found = 0
        it = cuts(sys.argv[1], *map(float, sys.argv[2:3]))
        while True:
            try:
                t, d = next(it)
            except StopIteration as end:
                print(f"{end.value} frames, {found} cuts")
                return
            found += 1
            print(f"cut at {t:.3f} s (difference {d:.1f})")
    except av.FFmpegError as e:                     # one class for each AVERROR value
        sys.exit(f"{type(e).__name__}: {e}")
```

`frame.to_ndarray()` copies the picture into NumPy. For large pictures, `format="gray"` or a decoding with `skip_frame="NONKEY"` reduces the work. The encoder side:

```python file=examples/ffmpeg/python/encode.py tag=encode
def main(path, seconds=3.0):
    with av.open(path, "w", options={"movflags": "+faststart"}) as out:
        v = out.add_stream("libx264", rate=FPS, options={"crf": "23", "preset": "fast"})
        enc = v.codec_context
        enc.width, enc.height, enc.pix_fmt = W, H, "yuv420p"
        a = out.add_stream("aac", rate=RATE, layout="stereo")

        x = np.linspace(0, 255, W, dtype=np.uint8)
        for i in range(int(seconds * FPS)):
            rgb = np.empty((H, W, 3), np.uint8)
            rgb[..., 0], rgb[..., 1] = np.roll(x, 4 * i), 255 - x
            rgb[..., 2] = 127
            frame = av.VideoFrame.from_ndarray(rgb, format="rgb24")
            frame.pts, frame.time_base = i, Fraction(1, FPS)
            out.mux(v.encode(frame))                # converts rgb24 to yuv420p when needed

        t = np.arange(int(seconds * RATE)) / RATE
        pcm = (0.2 * np.sin(2 * np.pi * np.outer([440, 880], t))).astype(np.float32)
        for pos in range(0, pcm.shape[1], 1024):
            frame = av.AudioFrame.from_ndarray(pcm[:, pos:pos + 1024].copy(), "fltp", "stereo")
            frame.sample_rate, frame.pts, frame.time_base = RATE, pos, Fraction(1, RATE)
            out.mux(a.encode(frame))
        out.mux(v.encode(None))                     # flush both encoders
        out.mux(a.encode(None))
```

> [!NOTE]
> The wheel of PyAV contains its own FFmpeg. It does not see the hardware support or the special codecs of your system build. To use them, install with `pip install av --no-binary av`.

### Go

```go file=examples/ffmpeg/go/main.go tag=decode
// decode calls fn for each decoded frame. The frame is reused: do not keep it.
func decode(url string, fn func(f *astiav.Frame, seconds float64) error) error {
	in := astiav.AllocFormatContext()
	defer in.Free()
	if err := in.OpenInput(url, nil, nil); err != nil {
		return fmt.Errorf("open %s: %w", url, err)
	}
	defer in.CloseInput()
	if err := in.FindStreamInfo(nil); err != nil {
		return err
	}
	st, codec, err := in.FindBestStream(astiav.MediaTypeVideo, -1, -1)
	if err != nil {
		return err
	}
	dec := astiav.AllocCodecContext(codec)
	defer dec.Free() // the garbage collector does not know the C objects
	if err := st.CodecParameters().ToCodecContext(dec); err != nil {
		return err
	}
	dec.SetThreadCount(0)
	if err := dec.Open(codec, nil); err != nil {
		return err
	}
	pkt, frame := astiav.AllocPacket(), astiav.AllocFrame()
	defer pkt.Free()
	defer frame.Free()
	for end := false; !end; {
		if err := in.ReadFrame(pkt); errors.Is(err, astiav.ErrEof) {
			end = true
		} else if err != nil {
			return err
		}
		if !end && pkt.StreamIndex() != st.Index() {
			pkt.Unref()
			continue
		}
		send := pkt
		if end {
			send = nil // drain
		}
		if err := dec.SendPacket(send); err != nil {
			return err
		}
		pkt.Unref()
		for {
			err := dec.ReceiveFrame(frame)
			if errors.Is(err, astiav.ErrEagain) || errors.Is(err, astiav.ErrEof) {
				break
			} else if err != nil {
				return err
			}
			if err := fn(frame, float64(frame.Pts())*st.TimeBase().Float64()); err != nil {
				return err
			}
			frame.Unref()
		}
	}
	return nil
}
```

Go does not release the C memory: write `defer x.Free()` after each allocation. A call through cgo costs about 50 to 100 ns, which is nothing per frame but much per pixel.

### Rust

```rust file=examples/ffmpeg/rust/src/main.rs tag=main
struct Detector {
    scaler: scaling::Context,
    before: Vec<u8>,
    limit: f64,
    time_base: f64,
    frames: u32,
    cuts: u32,
}

impl Detector {
    /// Take every frame that the decoder has ready.
    fn drain(&mut self, dec: &mut codec::decoder::Video) -> Result<(), ff::Error> {
        let (mut frame, mut gray) = (frame::Video::empty(), frame::Video::empty());
        while dec.receive_frame(&mut frame).is_ok() {
            self.scaler.run(&frame, &mut gray)?;
            let stride = gray.stride(0);
            let now: Vec<u8> = gray.data(0).chunks(stride).take(H as usize)
                .flat_map(|row| &row[..W as usize]).copied().collect();
            if !self.before.is_empty() {
                let sum: u64 =
                    now.iter().zip(&self.before).map(|(a, b)| a.abs_diff(*b) as u64).sum();
                let diff = sum as f64 / now.len() as f64;
                if diff > self.limit {
                    let t = frame.timestamp().unwrap_or(0) as f64 * self.time_base;
                    println!("cut at {t:.3} s (difference {diff:.1})");
                    self.cuts += 1;
                }
            }
            self.before = now;
            self.frames += 1;
        }
        Ok(())
    }
}

fn run(url: &str, limit: f64) -> Result<(), ff::Error> {
    ff::init()?;
    let mut input = format::input(url)?;
    let stream = input.streams().best(media::Type::Video).ok_or(ff::Error::StreamNotFound)?;
    let (index, tb) = (stream.index(), f64::from(stream.time_base()));
    let mut dec =
        codec::context::Context::from_parameters(stream.parameters())?.decoder().video()?;
    let scaler = scaling::Context::get(dec.format(), dec.width(), dec.height(),
        format::Pixel::GRAY8, W, H, scaling::Flags::AREA)?;
    let mut d = Detector { scaler, before: vec![], limit, time_base: tb, frames: 0, cuts: 0 };
    for (stream, packet) in input.packets() {
        if stream.index() == index {
            dec.send_packet(&packet)?;
            d.drain(&mut dec)?;
        }
    }
    dec.send_eof()?;
    d.drain(&mut dec)?;
    println!("{} frames, {} cuts", d.frames, d.cuts);
    Ok(())      // every context is freed by Drop, in reverse order
}
```

The major version of the crate must match FFmpeg: `ffmpeg-next` 7.1 for the libraries 7.1. The Rust types prevent the use of a frame after its release, which is the most frequent fault in C.

### Node.js

A pipe is the simplest solution. The second process gives isolation: a damaged file cannot stop the server.

```javascript file=examples/ffmpeg/nodejs/scenecut-pipe.mjs tag=pipe
const rate = execFileSync("ffprobe", ["-v", "error", "-select_streams", "v:0", "-show_entries",
  "stream=avg_frame_rate", "-of", "csv=p=0", url], { encoding: "utf8" }).trim();
const [num, den] = rate.split("/").map(Number);

// An argument list, never a shell string: the file name cannot be executed as code.
const ff = spawn("ffmpeg", ["-v", "error", "-nostdin", "-i", url, "-map", "0:v:0",
  "-vf", `scale=${W}:${H}:flags=area,format=gray`, "-f", "rawvideo", "pipe:1"],
  { stdio: ["ignore", "pipe", "inherit"] });
const done = new Promise((ok) => ff.on("close", ok));

let rest = Buffer.alloc(0), before = null, n = 0, cuts = 0;
for await (const chunk of ff.stdout) {          // back pressure: ffmpeg waits when we are slow
  rest = Buffer.concat([rest, chunk]);
  while (rest.length >= SIZE) {                 // the pipe does not keep the frame borders
    const now = Buffer.from(rest.subarray(0, SIZE));
    rest = rest.subarray(SIZE);
    if (before) {
      let sum = 0;
      for (let i = 0; i < SIZE; i++) sum += Math.abs(now[i] - before[i]);
      if (sum / SIZE > limit) {
        console.log(`cut at ${(n * den / num).toFixed(3)} s ` +
                    `(difference ${(sum / SIZE).toFixed(1)})`);
        cuts++;
      }
    }
    before = now;
    n++;
  }
}
const code = await done;
console.log(`${n} frames, ${cuts} cuts`);
process.exit(code ?? 1);
```

```javascript file=examples/ffmpeg/nodejs/scenecut-av.mjs tag=av
const input = await Demuxer.open(url);
const stream = input.video();
const decoder = await Decoder.create(stream);
const filter = FilterAPI.create("scale=160:90:flags=area,format=gray");
const { num, den } = stream.timeBase;

let before = null, n = 0, cuts = 0;
for await (const frame of filter.frames(decoder.frames(input.packets(stream.index)))) {
  if (!frame) continue;                         // end-of-stream mark
  const now = Buffer.from(frame.toBuffer());
  if (before) {
    let sum = 0;
    for (let i = 0; i < now.length; i++) sum += Math.abs(now[i] - before[i]);
    if (sum / now.length > limit) {
      const t = Number(frame.pts) * num / den;
      console.log(`cut at ${t.toFixed(3)} s (difference ${(sum / now.length).toFixed(1)})`);
      cuts++;
    }
  }
  before = now;
  n++;
  frame.free();                                 // do not wait for the garbage collector
}
filter.close();
decoder.close();
await input.close();                            // Node.js 24: "await using" does this for you
console.log(`${n} frames, ${cuts} cuts`);
```

## Library or process

| | Library | Process and pipe |
|---|---|---|
| Copy of frames | None | One write and one read |
| Failure of a decoder | Stops your program | Stops the child only |
| Access to time stamps and side data | Complete | Lost with `rawvideo`; use NUT or MKV in the pipe |
| License | Applies to your program | Separate program |
| Update of FFmpeg | New compilation | Replace the file |
| Limits (memory, CPU, seccomp) | For the complete program | Per child: `systemd-run`, cgroups |

For files that come from users, use a separate process with limits. [Chapter 20](../20-quality-security-deployment/README.md) gives a configuration.

## Find errors

| Symptom | Probable cause | Tool |
|---|---|---|
| The last frames are missing | No drain | Count the frames with `ffprobe -count_frames` |
| Diagonal or green picture | `width` used in place of `linesize` | Look at the padding |
| The drawing appears in other pictures | No `av_frame_make_writable` | |
| The file plays 512 times too fast | No conversion of the time base | `ffprobe -show_packets` |
| Memory grows | No `av_packet_unref`, or unlimited queue | `valgrind --leak-check=full`, `heaptrack` |
| Crash in another function | Write outside the buffer | `-fsanitize=address,undefined` |
| Works with one version only | Direct access to a removed field | Compile with `-Wdeprecated-declarations` |
| `Invalid argument` at opening | A field is missing | `av_log_set_level(AV_LOG_DEBUG)` |

The laboratory test runs all C programs under Valgrind: no error and no lost memory on the two versions. [Chapter 37](../37-application-debugging/README.md) shows these tools in detail.

## Summary

- A good program has one function for decoding, one for encoding, and drains both.
- Open the encoder after the first filtered frame.
- Use automatic release in C++, Rust, and Python; write it with care in C and Go.
- Prefer a separate process for unknown files, and a library when you need each frame.
