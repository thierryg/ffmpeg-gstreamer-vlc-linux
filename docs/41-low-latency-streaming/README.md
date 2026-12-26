# Low-Latency Streaming: Measure, Then Reduce

Latency is the time between an event in front of the camera and its display on the screen. It is a sum of many small waits, and most of them are **buffers that somebody configured for another purpose**. The method of this chapter has three steps: measure the complete chain, find the largest wait, remove it, and measure again.

In the laboratory, the same video with the same codec and the same protocol needed 2714 ms with the default options and 89 ms after four changes of options. No code changed.

> [!NOTE]
> The latency figures of encoders, protocols, and steps are medians of three runs. The HLS, LL-HLS, `gst_stages`, and audio figures come from one run, which later runs confirmed within about 10 %, except for queue levels. Everything ran on one computer that was shared with other work (16 hardware threads, load average of 20 to 35). They compare settings with each other. An idle machine gives lower values. Unless another size is given, the video has 1280×720 pixels at 30 frames/s, and one frame lasts 33.3 ms.

## How much is enough?

| Application | Glass-to-glass target | Usual technology |
|---|--:|---|
| Musicians who play together | < 25 ms (audio) | Uncompressed or Opus 2.5 ms, wired network |
| Remote control of a vehicle, drone, surgery | 50–150 ms | RTP, WebRTC, hardware encoder |
| Cloud gaming | 40–100 ms | WebRTC or own protocol over UDP |
| Conversation | < 200 ms good, < 400 ms acceptable | WebRTC |
| Surveillance with a pan and tilt camera | < 300 ms | RTSP, RTP |
| Contribution, remote production | 0.3–2 s | SRT, RIST |
| Bets, auctions, live chat | 0.5–3 s | WebRTC with SFU, LL-HLS |
| Sport on television and on the web | 3–10 s | LL-HLS, LL-DASH |
| Everything else | 10–30 s | HLS, DASH |

Low latency has a price: less compression, more servers, fewer retransmissions, more visible errors. Do not pay it when nobody needs it.

## The latency budget

```mermaid
---
title: Where a frame waits
---
flowchart LR
  C["Camera: exposure, readout"]:::hw --> Q1[Capture queue]:::kernel
  Q1 --> E["Encoder: look-ahead, B-frames, threads"]:::user
  E --> P["Packetizer, VBV"]:::user
  P --> N["Network: propagation, queues"]:::net
  N --> J["Jitter buffer, retransmission"]:::sec
  J --> D["Decoder: reordering, threads"]:::user
  D --> R["Renderer: clock, compositor"]:::kernel
  R --> S["Screen: scan, processing"]:::hw
```

| Stage | Default chain | Tuned chain | What decides it |
|---|--:|--:|---|
| Camera | 33–50 ms | 8–17 ms | Frame rate, exposure time, USB transfer |
| Capture queue | 33–130 ms | 0–33 ms | Number of buffers that wait |
| Color conversion, upload | 1–5 ms | 0–2 ms | Zero copy |
| Encoder | 500–2000 ms | 3–20 ms | Look-ahead, B-frames, frame threads |
| Sending of a large picture | 20–120 ms | 5–25 ms | VBV size, link rate |
| Network | RTT / 2 | RTT / 2 | Distance: 5 ms for each 1000 km of fiber |
| Jitter buffer | 200–2000 ms | 20–80 ms | Jitter, retransmission |
| Demultiplexer analysis | 0.5–5 s | 0 | Probing, only at the start, but often kept |
| Decoder | 30–500 ms | 2–10 ms | Threads, reordering |
| Renderer, compositor | 17–50 ms | 8–17 ms | Refresh rate, direct scanout |
| Screen | 5–80 ms | 5–10 ms | Game mode, refresh rate |

The encoder and decoder rows of this table are confirmed by the measurements below. The camera, renderer, and screen rows are typical values that were not measured here.

A delay at the start stays forever. If a player needs two seconds to analyze the stream and then plays at normal speed, it is two seconds late until somebody stops it.

## Measure

### Time stamps in the picture

The most useful tool of this chapter is a program that writes the current time **into the pixels** and reads it at the other end. It needs no support from the codec, the protocol, or the player, and measures everything between the two points. The time is drawn as large black and white blocks, which survive strong compression. A checksum rejects damaged pictures.

```c file=examples/low-latency/c/framestamp.c tag=pattern
static void stamp(uint8_t *y, int w, uint64_t us)
{
    uint64_t v = (us & ((1ull << 56) - 1)) << 8 | checksum(us & ((1ull << 56) - 1));
    for (int b = 0; b < 64; b++)
        for (int r = 0; r < B; r++)
            memset(y + (b / PER_ROW * B + r) * w + b % PER_ROW * B,
                   v >> (63 - b) & 1 ? 235 : 16, B);
}

static int unstamp(const uint8_t *y, int w, uint64_t *us)
{
    uint64_t v = 0;
    for (int b = 0; b < 64; b++) {
        int sum = 0;                         /* the center of the block: no ringing */
        for (int r = B / 4; r < 3 * B / 4; r++)
            for (int c = B / 4; c < 3 * B / 4; c++)
                sum += y[(b / PER_ROW * B + r) * w + b % PER_ROW * B + c];
        v = v << 1 | (sum > 126 * (B / 2) * (B / 2));
    }
    *us = v >> 8;
    return checksum(*us) == (v & 255);
}
```

The reader takes the clock first, then decodes the blocks:

```c file=examples/low-latency/c/framestamp.c tag=read
    int skip = argc > 4 ? atoi(argv[4]) : 0, n = 0, bad = 0, total = 0;
    FILE *csv = argc > 5 ? fopen(argv[5], "w") : NULL;
    double *lat = malloc(sizeof *lat * 1000000), sum = 0, dev = 0;
    while (n < 1000000 && fread(f, 1, size, stdin) == size) {
        uint64_t sent, t = now_us();
        if (total++ < skip) continue;
        if (!unstamp(f, w, &sent)) { bad++; continue; }
        lat[n] = (double)(int64_t)(t - sent) / 1000;
        if (n) dev += fabs(lat[n] - lat[n - 1]);         /* packet delay variation */
        if (csv) fprintf(csv, "%d,%.3f\n", total, lat[n]);
        sum += lat[n++];
    }
    if (!n) {
        fprintf(stderr, "no readable frame (%d frames, %d damaged)\n", total, bad);
        return 1;
    }
    qsort(lat, n, sizeof *lat, cmp);
    fprintf(stderr, "frames %d, damaged %d, latency ms: min %.1f p50 %.1f mean %.1f p95 %.1f "
            "p99 %.1f max %.1f, variation %.2f\n", n, bad, lat[0], lat[n / 2], sum / n,
            lat[(int)((n - 1) * .95)], lat[(int)((n - 1) * .99)], lat[n - 1],
            n > 1 ? dev / (n - 1) : 0);
```

```bash
./framestamp gen 1280 720 30 240 | ENCODER_AND_SENDER          # terminal 1
RECEIVER_TO_RAW_YUV420P | ./framestamp read 1280 720           # terminal 2
```

```text
frames 209, damaged 0, latency ms: min 28.3 p50 92.2 mean 93.8 p95 105.2 p99 128.4 max 134.3
```

On two machines, both clocks must agree better than the precision that you want: use PTP or chrony (below), or send the stream back to the first machine and divide by two.

**Measure the method first.** A chain without a codec must give almost zero:

| Chain without codec | p50 |
|---|--:|
| Generator → reader | 0.7 ms |
| + FFmpeg, `-c copy` | 2.0 ms |
| + FFmpeg, `rawvideo`, output `-threads 1` | 1.8 ms |
| + GStreamer, `fdsrc ! rawvideoparse ! fdsink` | 1.9 ms |
| + FFmpeg, `rawvideo`, default threads for the output | 35.4 ms |
| + FFmpeg, default threads for the input and the output | **68 ms** |

> [!IMPORTANT]
> The last two lines are a real discovery of this measurement. In FFmpeg, even the *raw video* encoder and decoder use **frame threads**, and each stage then keeps one more frame. Add `-threads 1` before `-i` and before the output when you pipe raw frames. Without the calibration, these 66 ms would have been blamed on the codec.

### Percentiles, not averages

| Figure | Meaning | Use |
|---|---|---|
| Minimum | Fixed delay of the chain | What the best tuning can reach |
| p50, median | The usual experience | Compare settings |
| p95, p99 | The bad moments | Size of the jitter buffer |
| Maximum | One event, often the start | Look at it, do not compare it |
| Variation between neighbors | Jitter | Smoothness |

The mean is misleading: in several runs of this chapter the median is 79 ms and the mean 140 ms, because the first frames waited during the connection.

### Glass to glass

The program does not see the camera and the screen. Three methods measure them:

| Method | Precision | Equipment | How |
|---|---|---|---|
| Clock on the screen | ± 1 frame of each side | A second camera or a phone | Film a running clock and the received picture together, subtract |
| High-speed camera | 1–4 ms | Phone at 240 frames/s | Film an LED and the screen, count the frames |
| Photodiode | < 0.1 ms | LED, photodiode, microcontroller or sound card | The LED lights in front of the camera; the diode on the screen sees it |

```mermaid
---
title: Photodiode measurement
---
sequenceDiagram
  participant M as Microcontroller
  participant L as LED
  participant C as Camera and chain
  participant S as Screen
  participant D as Photodiode
  loop 200 times, at random intervals
    M->>L: on, start of the timer
    L->>C: light
    C->>S: picture with the light
    S->>D: brightness changes
    D->>M: interrupt, stop of the timer
  end
  M->>M: p50, p95, p99
```

The random interval is necessary: otherwise you always hit the same moment of the frame period. Expect a uniform variation of one frame at the camera and one refresh at the screen. These methods were not run here, because the laboratory does not use the camera of the computer.

The simple clock, with one command: `ffplay -f lavfi "testsrc2=rate=60,drawtext=text='%{localtime\:%T.%N}':fontsize=90"`. The text shows the time at which the frame was *generated*, not displayed.

### Measurements inside the chain

| Source | What it gives | Command or function |
|---|---|---|
| RTCP | RTT, jitter, loss | GStreamer `rtpsession` property `stats` |
| SRT | RTT, retransmissions, too-late packets | `srt_bstats`; `srtsrc` property `stats` |
| TCP | RTT, unsent data | `ss -tin` |
| WebRTC | Everything, for each stage | `getStats()`, see [Chapter 42](../42-real-time-communication/README.md) |
| GStreamer | Declared latency of the pipeline | Latency query |
| GStreamer | Real time in each element | Pad probes (below), `latency` tracer |
| FFmpeg | Time of each step | `-benchmark_all`, `-debug_ts` |
| HLS, DASH | Distance to the live edge | `EXT-X-PROGRAM-DATE-TIME`, `ProducerReferenceTime` |

`ffprobe` can compare the wall clock of the producer and of the client for HLS with `EXT-X-PROGRAM-DATE-TIME`. In a player, `hls.latency` in hls.js and `player.getCurrentLiveLatency()` in dash.js give this value.

### Time in each element of GStreamer

The program puts two probes on every element with one input and one output, and measures the time that each frame spends inside.

```c file=examples/low-latency/c/gst_stages.c tag=probe
static GstPadProbeReturn on_in(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    Stage *s = data;
    gint64 pts = (gint64)GST_BUFFER_PTS(GST_PAD_PROBE_INFO_BUFFER(info));
    g_mutex_lock(&s->lock);
    if (!g_hash_table_contains(s->in, &pts))         /* first buffer of this picture */
        g_hash_table_insert(s->in, g_memdup2(&pts, sizeof pts),
                            GSIZE_TO_POINTER((gsize)g_get_monotonic_time()));
    g_mutex_unlock(&s->lock);
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(s->e), "current-level-buffers")) {
        guint level;
        g_object_get(s->e, "current-level-buffers", &level, NULL);
        s->max_level = MAX(s->max_level, level);
    }
    return GST_PAD_PROBE_OK;
}

static GstPadProbeReturn on_out(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    Stage *s = data;
    gint64 now = g_get_monotonic_time();
    gint64 pts = (gint64)GST_BUFFER_PTS(GST_PAD_PROBE_INFO_BUFFER(info));
    g_mutex_lock(&s->lock);
    gpointer t = g_hash_table_lookup(s->in, &pts);
    if (!t) {                  /* the element rewrites time stamps (x264enc): oldest frame */
        GHashTableIter it;
        gpointer k, v;
        g_hash_table_iter_init(&it, s->in);
        while (g_hash_table_iter_next(&it, &k, &v))
            if (!t || *(gint64 *)k < pts) { pts = *(gint64 *)k; t = v; }
    }
    if (t) {
        gdouble ms = (now - (gint64)GPOINTER_TO_SIZE(t)) / 1000.0;
        g_array_append_val(s->ms, ms);
        g_hash_table_remove(s->in, &pts);
    }
    g_mutex_unlock(&s->lock);
    return GST_PAD_PROBE_OK;
}
```

It also asks for the latency that the pipeline *declares*. A sink with `sync=true` waits for this time, even if the elements are faster:

```c file=examples/low-latency/c/gst_stages.c tag=query
    GstQuery *q = gst_query_new_latency();
    if (gst_element_query(p, q)) {
        gboolean live;
        GstClockTime min, max;
        gst_query_parse_latency(q, &live, &min, &max);
        g_print("declared latency: live=%d min=%.1f ms max=%s\n", live, min / 1e6,
                GST_CLOCK_TIME_IS_VALID(max) ? "limited" : "unlimited");
    }
    gst_query_unref(q);
```

The same pipeline before and after one property:

```text
$ gst_stages '... ! x264enc speed-preset=veryfast name=enc ! ...'
declared latency: live=1 min=1286.7 ms max=unlimited
element             frames   p50 ms   p95 ms   max ms  queue
enc                    150  1128.10  1175.39  1440.93
h264parse0             150     0.03     0.16     2.03
dec                    150    66.98   134.89   169.03
q                      150    17.34   298.89   301.23      8

$ gst_stages '... ! x264enc speed-preset=veryfast tune=zerolatency name=enc ! ...'
declared latency: live=1 min=53.3 ms max=unlimited
enc                    150     3.84     7.61   139.95
dec                    150     1.17     2.47     7.08
q                      150    14.68    16.28    17.94
```

- The encoder needed 1128 ms, but only a few milliseconds of CPU for each frame. It was **waiting**, not computing.
- The decoder also became faster, because the new stream has no reordering.
- The declared latency is still 53 ms. The encoder now needs 4 ms, and the sink waits for the rest.

> [!NOTE]
> GStreamer has a tracer that does the same: `GST_TRACERS="latency(flags=pipeline+element)" GST_DEBUG=GST_TRACER:7`. With the GStreamer 1.26.2 packages in our container, every pipeline with this tracer blocked at the first buffer, while the tracers `stats` and `rusage` worked. Set a time-out when you try it on your version.

### Synchronized clocks

| Method | Precision | Requirement |
|---|---|---|
| NTP (`chrony`) over the Internet | 1–10 ms | None |
| `chrony` on a LAN | 10–100 µs | A local server |
| PTP, software time stamps | 1–10 µs | `linuxptp` |
| PTP, hardware time stamps | < 100 ns | Network card with a PHC, compatible switches |

```bash
chronyc tracking                                   # offset of this machine
ethtool -T eth0                                    # hardware time stamps?
sudo ptp4l -i eth0 -m -s                           # follow the PTP master of the network
sudo phc2sys -s eth0 -c CLOCK_REALTIME -w -m       # network card clock to system clock
```

These commands need hardware and were not run in the laboratory.

## Reduce: the encoder

### Which options cost time?

| Option | Delay | Why |
|---|---|---|
| B-frames (`bf=3`) | 3 frames + reordering in the decoder | A B-frame needs a future picture |
| Look-ahead (`rc-lookahead=40`) | Up to 40 frames | Better distribution of the bits |
| `mbtree` | Needs the look-ahead | Same |
| Frame threads | 1 frame for each thread | Pictures are encoded in parallel |
| VBV buffer of 1 s | Large key frames need long to send | See below |
| Two passes | Complete file | Never in live |

`-tune zerolatency` in x264 sets `bframes=0`, `rc-lookahead=0`, `sync-lookahead=0`, no `mbtree`, and **slice** threads instead of frame threads.

### Measured

Encoder → MPEG-TS → pipe → decoder, no network, 4 Mbit/s:

| Encoder and options | p50 | p95 |
|---|--:|--:|
| No codec (limit of the method) | 1.7 ms | 3.9 ms |
| x264 `medium`, default | 2062 ms | 2346 ms |
| x264 `veryfast`, default | 1340 ms | 1367 ms |
| x264 `veryfast`, `-bf 0` | 1179 ms | 1201 ms |
| x264 `veryfast`, `-tune zerolatency` | **97 ms** | 140 ms |
| NVENC `p4`, `-bf 3 -rc-lookahead 20` | 1039 ms | 1046 ms |
| NVENC `p4`, default | 609 ms | 618 ms |
| NVENC `p2 -tune ull -zerolatency 1 -delay 0 -bf 0` | **74 ms** | 79 ms |
| VA-API (Intel), default | 206 ms | 213 ms |
| VA-API, `-bf 0 -async_depth 1` | **81 ms** | 88 ms |

```mermaid
---
title: Encoder settings, median latency in ms
---
xychart-beta
  x-axis ["x264 medium", "x264 veryfast", "x264 zerolat.", "NVENC default", "NVENC ull", "VA-API def.", "VA-API tuned"]
  y-axis "ms" 0 --> 2200
  bar [2062, 1340, 97, 609, 74, 206, 81]
```

- **Removing the B-frames alone gains almost nothing** (1340 → 1179 ms). The look-ahead and the 16 frame threads were the real cause. This is why you measure.
- **A hardware encoder is not a low-latency encoder.** NVENC with default options is six times slower than x264 with `zerolatency`: FFmpeg keeps frames in its queue (`-delay`).
- Below 100 ms, the encoder is no longer the problem. A part of the 74 ms is the demultiplexer, which waits for the start of the next picture.

| Encoder | Low-latency options in FFmpeg |
|---|---|
| `libx264` | `-preset veryfast -tune zerolatency` |
| `libx265` | `-tune zerolatency -x265-params bframes=0:rc-lookahead=0:frame-threads=1` |
| `h264_nvenc`, `hevc_nvenc` | `-preset p2 -tune ull -zerolatency 1 -delay 0 -bf 0 -rc cbr` |
| `h264_vaapi` | `-bf 0 -async_depth 1` |
| `h264_qsv` | `-async_depth 1 -bf 0 -look_ahead 0 -low_delay_brc 1` |
| `libsvtav1` | `-svtav1-params pred-struct=1:lookahead=0` |
| `libvpx`, `libvpx-vp9` | `-deadline realtime -cpu-used 8 -lag-in-frames 0` |

In GStreamer: `x264enc tune=zerolatency`, `nvh264enc preset=p2 tune=ultra-low-latency zerolatency=true`, `vah264enc b-frames=0 ref-frames=1`. Only the x264, NVENC H.264, and VA-API H.264 options were measured.

x265 with `zerolatency` could not encode this video in real time on the shared machine, and its delay increased without limit. **An encoder that is slower than real time has no latency figure.** Verify `speed=1x` first.

### Size of the pictures

A picture is complete only when its last byte arrives. A key frame is much larger than the others, and the link needs time for it. The VBV buffer limits this size.

```bash
python3 examples/low-latency/python/frame_sizes.py 6 a.mp4 b.mp4        # link of 6 Mbit/s
```

| x264, target of 4 Mbit/s | Real rate | Largest picture | Largest / mean | Time on 6 Mbit/s |
|---|--:|--:|--:|--:|
| No `maxrate` | 4.05 Mbit/s | 92 KB | 5.4 | 123 ms |
| `-maxrate 4M -bufsize 4M` (1 s) | 4.04 Mbit/s | 93 KB | 5.5 | 124 ms |
| `-bufsize 400k` (100 ms) | 3.64 Mbit/s | 39 KB | 2.6 | 52 ms |
| `-bufsize 400k`, `intra-refresh=1` | 3.57 Mbit/s | 18 KB | 1.2 | **24 ms** |
| `-bufsize 133k` (1 frame) | **1.19 Mbit/s** | 10 KB | 2.0 | 13 ms |

- **Intra refresh** replaces the key frame by a column of intra blocks that moves across the picture. All pictures have almost the same size. The disadvantages: no real key frame to start or cut, and several browsers and hardware decoders do not like it.
- A buffer of one frame is too small for x264 at this rate: it used only 30 % of the bit rate, and the quality fell.
- `slices` or sliced threads let the sender transmit the first part of the picture before the end is encoded. The gain exists only if every stage works on slices.

## Reduce: queues and buffers

Four rules explain almost everything:

1. A queue is empty or full. If the consumer is slower than the producer, it is full, and its size **is** the latency.
2. A queue is necessary only for jitter, and its size must be the jitter, not more.
3. In a live system, a queue must drop: old data has no value.
4. Drop **before** the encoder. After it, a missing packet damages the following pictures.

The experiment: a stage that needs 45 ms for each frame, when a frame arrives every 33 ms.

```bash
gst_stages 'videotestsrc is-live=true ! ... ! queue name=q ! identity sleep-time=45000 ! ...'
gst_stages '... ! queue name=q leaky=downstream max-size-buffers=1 max-size-bytes=0
                  max-size-time=0 ! identity sleep-time=45000 ! ...'
```

| Queue | Frames shown | Waiting time p50 | p95 | Highest level |
|---|--:|--:|--:|--:|
| Default | 150 of 150 | **398 ms** | 403 ms | 8 |
| `leaky=downstream`, 1 buffer | 111 of 150 | **17 ms** | 31 ms | 1 |

A quarter of the frames disappears, and the delay is divided by 23. The default queue accepts up to 200 buffers, 10 MB, or 1 second, whichever comes first. Here 8 pictures of 1.38 MB reached the limit of 10 MB. With compressed packets, it would have been one second.

```mermaid
---
title: Decide what to do with a queue
---
flowchart TB
  A{{"Is the queue often full?"}} -->|No| B{{"Is it always almost empty?"}}
  B -->|Yes| C["Good: reduce its limit"]:::good
  B -->|No| D["It absorbs jitter: limit = p99 of the jitter"]:::good
  A -->|Yes| E{{"Is the consumer slower on average?"}}
  E -->|Yes| F["Make it faster, or drop before the encoder"]:::bad
  E -->|No| G["Bursts: smooth the producer"]:::sec
```

### Jitter buffers

The jitter buffer is a deliberate delay, therefore it is easy to measure. RTP, GStreamer receiver, loopback:

| `rtpjitterbuffer latency` | p50 | p95 | Variation |
|---|--:|--:|--:|
| 20 ms | 47.5 ms | 51.0 ms | 1.9 ms |
| 200 ms (default) | 224 ms | 225 ms | 0.3 ms |

The larger buffer gives a very regular output. The chain without this buffer needs about 25 ms. Choose the p99 of the delay variation, and add one or two RTT if you use retransmissions.

## Reduce: receivers and players

The complete chain, x264 `veryfast` → MPEG-TS over UDP → FFmpeg, changed step by step:

| Step | Change | p50 | Gain |
|--:|---|--:|--:|
| 1 | Everything by default | 2714 ms | |
| 2 | `-tune zerolatency` | 1552 ms | 1162 ms |
| 3 | Reader: `-fflags nobuffer -probesize 100000 -analyzeduration 0`; sender: `-flush_packets 1 -muxdelay 0` | 613 ms | 939 ms |
| 4 | Decoder: `-flags low_delay -threads 1` | 200 ms | 413 ms |
| 5 | Raw output: `-threads 1` | **89 ms** | 111 ms |

```mermaid
---
title: The same stream, five configurations, median latency in ms
---
xychart-beta
  x-axis ["1 default", "2 zerolatency", "3 no probing", "4 decoder", "5 output"]
  y-axis "ms" 0 --> 2800
  bar [2714, 1552, 613, 200, 89]
```

Step 4 surprises many engineers. The FFmpeg H.264 decoder uses one frame thread for each processor: with 16 threads, up to 15 frames wait inside. One thread is enough to decode 1080p at 60 frames/s.

| Program | Option | Default | Low latency | Remark |
|---|---|---|---|---|
| FFmpeg, ffplay | `-analyzeduration` | 5 s | `0` | Give the format with `-f` |
| | `-probesize` | 5 MB | `32` to `100000` | Too small: missing audio or size |
| | `-fflags nobuffer` | Off | On | Does not keep the analyzed packets |
| | `-flags low_delay` | Off | On | No reordering delay |
| | `-threads` | All cores | `1`, or `-thread_type slice` | Largest gain in the decoder |
| | `-max_delay`, `-reorder_queue_size` | 0.7 s, 500 | `100000`, `0` | RTP and RTSP |
| ffplay | `-sync ext`, `-framedrop` | Audio clock | On | `-vf setpts=0` shows each frame at once |
| mpv | `--profile=low-latency` | | + `--untimed` | Good simple client |
| VLC | `--network-caching` | 1000 ms | 50–200 | Below: broken pictures |
| | `--clock-jitter=0` | 5000 ms | 0 | |
| GStreamer | `rtspsrc latency` | 2000 ms | 0–100 | |
| | `rtpjitterbuffer latency` | 200 ms | 20–80 | |
| | sink `sync` | `true` | `false` for tests | Loses the smoothness and the lip sync |
| | sink `max-lateness`, `qos` | | `qos=true` | Drops late frames |
| | `processing-deadline` | 20 ms | 0–5 ms | Added by video sinks |

```bash
ffplay -fflags nobuffer -flags low_delay -threads 1 -probesize 100000 -analyzeduration 0 \
       -framedrop -sync ext 'udp://@:5000'
mpv --profile=low-latency --untimed --no-cache srt://HOST:9000
cvlc --network-caching=100 --clock-jitter=0 --clock-synchro=0 srt://HOST:9000
```

## Reduce: the protocol

The same encoder and low-latency reader on loopback. SRT adds approximately the latency that you give:

| Protocol and setting | p50 | p95 |
|---|--:|--:|
| RTP, GStreamer, jitter buffer 20 ms | 48 ms | 51 ms |
| RTP, FFmpeg | 62 ms | 152 ms |
| MPEG-TS over UDP | 79 ms | 89 ms |
| MPEG-TS over TCP | 98 ms | 117 ms |
| SRT, latency 20 ms | 102 ms | 125 ms |
| SRT, latency 120 ms | 207 ms | 221 ms |
| SRT, latency 500 ms | 589 ms | 599 ms |
| LL-HLS, parts of 200 ms | 157 ms | 228 ms |
| MPEG-TS over UDP, default reader | 1234 ms | 3938 ms |
| HLS, segments of 2 s | 6584 ms | 6594 ms |

```mermaid
---
title: Protocols and settings on loopback, median latency in ms
---
xychart-beta
  x-axis ["RTP 20", "TS/UDP", "TS/TCP", "SRT 20", "LL-HLS", "SRT 120", "RTP 200", "SRT 500", "UDP default"]
  y-axis "ms" 0 --> 1300
  bar [48, 79, 98, 102, 157, 207, 224, 589, 1234]
```

RTP is faster than MPEG-TS, because its **marker bit** says "the picture is complete". A TS demultiplexer discovers the end of a picture when the next one begins, and this costs up to one frame. A sender can avoid this with an exact PES length or an access unit delimiter that the parser uses.

Loopback has no loss. [Chapter 39](../39-transport-protocols/README.md) shows the same protocols with an RTT of 40 ms and 5 % of loss: SRT stays at 180 ms, and TCP reaches 1660 ms.

| Setting | Rule |
|---|---|
| SRT latency | 3 to 4 × RTT, more with high loss |
| RTP jitter buffer | p99 of the jitter, + 1 RTT with NACK |
| TCP | `TCP_NODELAY`, `TCP_NOTSENT_LOWAT` = 16–128 KB, drop before the socket |
| Bit rate | At most 70–80 % of the measured capacity |
| LL-HLS part | 200–500 ms; `PART-HOLD-BACK` = 3 parts |

## Low-latency audio

Audio has two delays: the **frame**, which must be complete before its encoding, and the **algorithmic delay** of the codec (look-ahead, overlap of the windows). The program sends a chirp, decodes it, and finds its position with a cross-correlation:

```python file=examples/low-latency/python/audio_delay.py tag=delay
def delay_ms(ref, rec):
    """Position of the maximum of the cross-correlation, computed with an FFT."""
    n = 1 << (len(ref) + len(rec)).bit_length()
    c = np.fft.irfft(np.fft.rfft(rec, n) * np.conj(np.fft.rfft(ref, n)), n)
    k = int(np.argmax(np.abs(c)))
    return (k if k < n / 2 else k - n) / SR * 1000
```

| Codec | Codec delay | Frame | Minimum |
|---|--:|--:|--:|
| Opus, `lowdelay`, 2.5 ms | 2.5 ms | 2.5 ms | **5.0 ms** |
| Opus, `lowdelay`, 10 ms | 2.5 ms | 10 ms | 12.5 ms |
| Opus, `audio`, 20 ms | 6.5 ms | 20 ms | 26.5 ms |
| Opus, `audio`, 60 ms | 6.5 ms | 60 ms | 66.5 ms |
| AC-3 | 5.3 ms | 32 ms | 37.3 ms |
| AAC-LC | 21.3 ms | 21.3 ms | 42.7 ms |
| MP3 | 23.0 ms | 24 ms | 47.0 ms |

Short frames cost bandwidth: with frames of 2.5 ms, the headers of IP, UDP, and RTP (40 bytes, 400 times each second) need 128 kbit/s, more than the sound itself.

| Layer | Setting | Delay at 48 kHz |
|---|---|---|
| ALSA | `period_size=128`, 2–3 periods | 2.7 ms for each period |
| PipeWire | `PIPEWIRE_LATENCY=128/48000`, `clock.force-quantum` | 2.7 ms for each cycle |
| JACK | `-p 64 -n 2` | 1.3 ms for each period |
| GStreamer | `alsasrc buffer-time=20000 latency-time=5000` (µs) | 5 to 20 ms |
| FFmpeg | `-f alsa -fragment_size`, `-audio_buffer_size` by device | |
| USB interface | Internal buffers | 2–6 ms |
| Bluetooth | A2DP | 100–250 ms: exclude it |

**Round trip of a sound card**: connect the output to the input with a cable, play the chirp, record, and run `audio_delay.py REF.wav REC.wav`. `jack_iodelay` does it continuously. This needs a cable and a recording device, and was not run here.

Video must wait for the audio, or the opposite: a difference above 45 ms (sound early) or 125 ms (sound late) is visible, according to the detection limits of ITU-R BT.1359.

## Find the bottleneck

```mermaid
---
title: Method
---
flowchart TB
  M["Measure end to end: p50, p95"]:::good --> B["Measure each stage"]:::good
  B --> W{{"Largest stage: CPU busy or waiting?"}}
  W -->|Busy| C["perf: faster code, preset, GPU, smaller picture"]:::user
  W -->|Waiting for data| Q["Look at the stage before, buffers, options"]:::kernel
  W -->|Waiting for a CPU| S["Scheduling: priority, affinity, load"]:::sec
  W -->|Waiting for the network| N["RTT, loss, bit rate, send queue"]:::net
  C --> M
  Q --> M
  S --> M
  N --> M
```

| Question | Tool | Sign |
|---|---|---|
| Is the program computing? | `pidstat -t -p PID 1` | One thread at 100 % |
| Where? | `perf top -p PID`, `perf record -g` | Hot functions, `memcpy` |
| Is it waiting for a CPU? | `perf sched timehist`, `pidstat -w`, `/proc/PID/schedstat` | Large run-queue delay |
| What does it wait for? | `offcputime-bpfcc`, `strace -f -T` | Mutex, `poll`, `read` |
| Is the GPU full? | `nvidia-smi dmon -s u`, `intel_gpu_top` | `enc` or `Video` near 100 % |
| Is the send queue full? | `ss -tin`, `ss -uanm` | `notsent`, `Send-Q` |
| Is the memory bus full? | `perf stat -e cache-misses` | Many copies: [Chapter 28](../28-zero-copy-and-memory-management/README.md) |

### Experiment: competition for the processor

An encoder and a decoder of 640×360 share one CPU core with four programs in an endless loop:

| Situation | p50 | p95 |
|---|--:|--:|
| Chain alone | 84 ms | 88 ms |
| + 4 busy programs, the same priority | **2223 ms** | 2301 ms |
| + 4 busy programs with `nice 19` | 87 ms | 91 ms |

The scheduler gives each program a fair share, and one fifth of a core is not enough for the chain. The queue grows. One command, `renice`, solved it. In production:

| Tool | Effect | Caution |
|---|---|---|
| `nice -n -5`, `CPUWeight=` in systemd | Larger share | Simple and safe |
| `taskset`, `CPUAffinity=` | Fixed cores | Two threads on one core is worse |
| `chrt -f 20`, or RTKit | Real-time priority | Only for short tasks: capture, audio. A loop can block the machine |
| `isolcpus`, `nohz_full` | Cores without other tasks | Special systems |
| Governor `performance` | No frequency change | Power and heat |

### Symptom, cause, cure

| Symptom | Probable cause | Verification | Cure |
|---|---|---|---|
| Constant delay of 1–2 s | Look-ahead, frame threads | Time in the encoder | `zerolatency` |
| Constant delay of 0.5–5 s from the start | Analysis by the player | `-probesize` test | Reader options |
| Delay equals N × 33 ms | A queue of N frames | Queue level | Leaky queue |
| Delay increases slowly, for hours | Clock drift: the source is faster | Level of the audio buffer | Resampling, drop, playback at 1.01× |
| Delay increases quickly | A stage is slower than real time | `speed=`, `pidstat` | Preset, resolution, GPU |
| Delay increases after each network problem | TCP, or a player that never catches up | `ss -tin` | SRT, playback rate |
| Spikes at each key frame | Large pictures | `frame_sizes.py` | VBV, intra refresh |
| Spikes at random | Scheduling, power management | `perf sched` | Priority, governor |
| Good locally, bad on Wi-Fi | Jitter, retransmissions of the radio | `ping -i .02`: p99 | Jitter buffer, 5 or 6 GHz, cable |
| Picture is early, sound is late | Audio buffer | Stage times | Smaller period, `ts-offset` |

## A complete tuned chain

```bash
# Sender: camera to RTP
gst-launch-1.0 v4l2src device=/dev/video0 do-timestamp=true \
  ! video/x-raw,width=1280,height=720,framerate=60/1 \
  ! queue leaky=downstream max-size-buffers=1 ! videoconvert \
  ! x264enc tune=zerolatency speed-preset=superfast bitrate=4000 vbv-buf-capacity=100 \
      key-int-max=120 \
  ! h264parse ! rtph264pay config-interval=-1 aggregate-mode=zero-latency mtu=1200 \
  ! udpsink host=HOST port=5000 sync=false

# Receiver
gst-launch-1.0 udpsrc port=5000 buffer-size=2000000 \
    caps='application/x-rtp,media=video,encoding-name=H264,payload=96,clock-rate=90000' \
  ! rtpjitterbuffer latency=20 drop-on-latency=true ! rtph264depay \
  ! avdec_h264 max-threads=1 ! videoconvert \
  ! queue leaky=downstream max-size-buffers=1 ! autovideosink sync=false
```

The camera command was not run, because the laboratory does not open the camera. Camera checklist: 60 frames/s halves two waits; a fixed short exposure avoids the reduction of the frame rate in the dark; MJPEG over USB 2 adds a compression and a decoding; two or three capture buffers are enough.

`tests/latency-steps.sh`, `latency-encoders.gpu.sh`, `latency-protocols.sh`, `latency-gst.sh`, and `latency-netem.vm.sh` reproduce the tables of this chapter.

## Summary

- Latency is the sum of waits. Computation is a small part of it.
- Put a time stamp in the picture, calibrate the method, and compare p50 and p95.
- `zerolatency`, no probing, and one decoder thread removed 2.5 seconds without any code.
- A full queue is a delay of its own size. In live systems, limit it, and drop before the encoder.
- The jitter buffer and the SRT latency are choices: calculate them from the RTT, the jitter, and the loss.
- Check the scheduler: 87 ms and 2223 ms differed only by the priority of other programs.
