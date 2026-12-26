# Media Fundamentals

Frameworks differ, but the objects that they move do not: pixels, samples, time stamps, and compressed packets. Most bugs called "FFmpeg bugs" or "GStreamer bugs" are errors about one of these four objects.

## Video frames

### Pixels, planes, and strides

A camera or a decoder rarely produces RGB. It produces **YCbCr**: one luma sample (Y) for the brightness and two chroma samples (Cb, Cr) for the color. The eye resolves color less finely than brightness, so chroma is stored with a lower resolution.

![Chroma subsampling: where the chroma samples are](../img/chroma-subsampling.svg)

A pixel format defines the subsampling, the bit depth, the number of memory planes, and the order of the bytes. The three frameworks and the kernel give different names to the same format:

| Layout | FFmpeg `pix_fmt` | GStreamer `format` | V4L2 / DRM code | Bits per pixel | Typical source |
|---|---|---|---|---|---|
| 4:2:0, 3 planes | `yuv420p` | `I420` | `YU12` | 12 | Software codecs |
| 4:2:0, Y + CbCr | `nv12` | `NV12` | `NV12` | 12 | Hardware codecs, ISP |
| 4:2:0, 10 bits in 16 | `p010le` | `P010_10LE` | `P010` | 24 | HDR, 10-bit hardware codecs |
| 4:2:0, 10 bits, 3 planes | `yuv420p10le` | `I420_10LE` | — | 24 | x265, SVT-AV1, dav1d |
| 4:2:2 packed | `yuyv422` | `YUY2` | `YUYV` | 16 | USB cameras |
| 4:2:2 packed | `uyvy422` | `UYVY` | `UYVY` | 16 | SDI and HDMI capture cards |
| 4:4:4, 3 planes | `yuv444p` | `Y444` | `YU24` | 24 | Screen content |
| RGB, 32 bits | `bgra` | `BGRA` | `AR24` | 32 | Desktop, GPU |
| Raw Bayer | `bayer_rggb8` | `video/x-bayer,format=rggb` | `RGGB` | 8 | Camera sensor |

> [!NOTE]
> DRM codes name the bits of a little-endian integer, FFmpeg and GStreamer name the order of the bytes. This is why the bytes B, G, R, A are `bgra` in FFmpeg and `ARGB8888` (`AR24`) in DRM.

A row of the image can be longer in memory than its visible part, because hardware needs alignment. The distance between two rows is the **stride**.

![A frame in memory: NV12 with padding](../img/frame-memory.svg)

A program that ignores the stride works with 1920 pixels and shows a slanted image with 1366 pixels. Three rules avoid the problem: read the stride from the API (`AVFrame.linesize`, `GstVideoMeta.stride`, `bytesperline`), copy row by row, and never assume that plane 1 starts at `width × height`.

### Size of raw video

`bytes per second = width × height × bits per pixel ÷ 8 × frames per second`

| Format | One frame | 30 frames/s | 60 frames/s | Possible bus |
|---|--:|--:|--:|---|
| 1280×720 YUYV | 1.8 MB | 55 MB/s | 111 MB/s | USB 3 (USB 2 moves about 40 MB/s) |
| 1920×1080 YUYV | 4.1 MB | 124 MB/s | 249 MB/s | USB 3 |
| 1920×1080 NV12 | 3.1 MB | 93 MB/s | 187 MB/s | USB 3 |
| 3840×2160 NV12 | 12.4 MB | 373 MB/s | 746 MB/s | USB 3.2 Gen 2, PCIe |
| 3840×2160 P010 | 24.9 MB | 746 MB/s | 1.49 GB/s | PCIe |

This table explains why a USB 2 webcam offers 1080p30 only in MJPEG or H.264, and why one useless copy of a 4K stream is measurable ([Chapter 28](../28-zero-copy-and-memory-management/README.md)).

### Color

Four parameters turn YCbCr values into light. If one is missing or wrong, the picture is still visible but its colors are wrong.

| Parameter | FFmpeg option | Common values | Symptom when wrong |
|---|---|---|---|
| Matrix | `-colorspace` | `bt470bg`/`smpte170m` (SD), `bt709` (HD), `bt2020nc` (UHD) | Reds and greens slightly shifted |
| Primaries | `-color_primaries` | `bt709`, `bt2020`, `smpte432` (Display P3) | Too dull or too saturated |
| Transfer | `-color_trc` | `bt709`, `iec61966-2-1` (sRGB), `smpte2084` (PQ), `arib-std-b67` (HLG) | HDR looks gray and flat |
| Range | `-color_range` | `tv` (16–235), `pc` (0–255) | Gray blacks, or crushed shadows |

GStreamer groups the four in one caps field, `colorimetry`: `bt709`, `bt2020`, or explicit numbers `range:matrix:transfer:primaries`.

> [!WARNING]
> Setting `-colorspace` on an FFmpeg *output* only writes a label. It does not convert pixels. The `scale`, `zscale`, or `libplacebo` filters convert them ([Chapter 6](../06-ffmpeg-filters/README.md)).

### Interlacing

Broadcast formats such as 1080i50 carry two fields of 540 lines, taken at different times. On a progressive screen, moving objects show a comb effect. Detect with `ffmpeg -vf idet`, remove with `bwdif`, `yadif`, `vapostproc`, or `deinterlace`. Deinterlace **before** scaling: scaling mixes the two fields.

### Frame rate

Frame rates are fractions, not decimal numbers. NTSC-derived rates are exact ratios: 24000/1001, 30000/1001, 60000/1001. Writing 29.97 creates one frame of drift every nine hours; writing 30 creates one every 33 seconds. Webcams, screens, and phones often produce a **variable frame rate** (VFR): only the time stamps are correct.

## Audio samples

Sound is measured at a fixed **sample rate** with a **sample format**. Audio is simpler than video, but it is less tolerant: a missing frame is hardly seen, a missing block of 10 ms is heard as a click.

| Quantity | Usual values | Notes |
|---|---|---|
| Sample rate | 8000, 16000, 44100, 48000, 96000 Hz | Video and Opus use 48000 |
| Sample format | s16, s24 (in 3 or 4 bytes), s32, float | Processing uses 32-bit float |
| Channels | 1, 2, 6 (5.1), 8 (7.1) | The order of the channels matters |
| Block size | 960 (Opus, 20 ms), 1024 (AAC), 1152 (MP3) | A codec works on complete blocks |

| Meaning | FFmpeg | GStreamer | ALSA |
|---|---|---|---|
| 16 bits, interleaved | `s16` | `S16LE` | `S16_LE` |
| 24 bits in 3 bytes | codec `pcm_s24le` (frames use `s32`) | `S24LE` | `S24_3LE` |
| 24 bits in 4 bytes | — | `S24_32LE` | `S24_LE` |
| 32-bit float, interleaved | `flt` | `F32LE`, `layout=interleaved` | `FLOAT_LE` |
| 32-bit float, one plane per channel | `fltp` | `F32LE`, `layout=non-interleaved` | — |

> [!TIP]
> `S24LE` in GStreamer and `S24_LE` in ALSA are **different** formats. This single character is the cause of much loud noise.

The number of samples in one block divided by the sample rate is its duration: 1024 samples at 48 kHz last 21.33 ms. Loudness is measured in LUFS (EBU R 128): −23 LUFS for European broadcast, around −14 LUFS for music streaming, with a true peak of −1 dBTP or lower.

## Time

### Time stamps and time bases

A time stamp is an integer. Its unit is the **time base**. 90,000 in a time base of 1/90000 is one second.

| Place | Unit | Remark |
|---|---|---|
| FFmpeg stream | `AVStream.time_base`, chosen by the container | MP4: often 1/15360; MPEG-TS: 1/90000; Matroska: 1/1000 |
| FFmpeg global | `AV_TIME_BASE`, microseconds | Seek and duration |
| GStreamer | Nanoseconds, always | `GST_SECOND` = 10⁹ |
| LibVLC 3 | Milliseconds (API), microseconds (internal) | LibVLC 4: microseconds |
| RTP | Clock of the media: 90 kHz video, 48 kHz Opus | Random initial offset |
| V4L2 | `struct timeval`, monotonic clock | Start or end of the exposure, see the buffer flags |

```c
/* Convert without overflow or rounding drift: always with a rational function */
int64_t ms = av_rescale_q(pkt->pts, st->time_base, (AVRational){1, 1000});
guint64 t  = gst_util_uint64_scale(frame_index, GST_SECOND * fps_d, fps_n);
```

### Presentation and decoding order

A codec can predict a picture from a **future** picture. The future picture must then be decoded first. Each packet therefore has two time stamps: **DTS**, when to decode, and **PTS**, when to show.

![Presentation order and decoding order of a group of pictures](../img/gop.svg)

- Without B-frames, PTS = DTS and the encoder adds no reordering delay. Low-latency encoders disable them.
- DTS must increase in a file. "Non-monotonous DTS" means that streams were joined or captured with a broken clock.
- You can start decoding only at a random access point: seeking and joining a live stream depend on the **GOP** length. Two seconds is a common value for streaming.

### Clocks and synchronization

Two crystals never have the same frequency. A sound card with an error of 50 ppm drifts by 180 ms per hour against the system clock. One clock must be the master, and all other streams must follow.

```mermaid
---
title: Synchronization with the audio clock as master
---
sequenceDiagram
  participant D as Demultiplexer
  participant A as Audio output
  participant K as Clock
  participant V as Video output
  D->>A: audio, PTS 10.000 s
  D->>V: frame, PTS 10.033 s
  A->>K: 48000 samples were played
  V->>K: what time is it?
  K-->>V: 10.020 s
  V->>V: early by 13 ms: wait
  D->>V: frame, PTS 10.066 s
  V->>K: what time is it?
  K-->>V: 10.120 s
  V->>V: late by 54 ms: drop
```

| Framework | Default master clock | Correction of the other streams |
|---|---|---|
| `ffplay` | Audio (`-sync` with `audio`, `video`, or `ext`) | Repeat or drop video |
| GStreamer | A clock provided by an element, usually the audio sink; otherwise the system clock | `sync`, `max-lateness`, QoS events, `slave-method` of audio elements |
| VLC | The input clock (PCR), then audio resampling | `--clock-jitter`, `--audio-resampler`, frame drop |
| `ffmpeg` | None: it converts as fast as possible (`-re` reads at natural speed) | `-fps_mode`, `aresample=async=1` |

Humans notice audio ahead of video by about 45 ms, and audio late by about 125 ms (ITU-R BT.1359). Aim for less than ±20 ms in a production chain.

### Latency

![Glass-to-glass latency of a video call](../img/latency.svg)

Each queue adds latency and protects against jitter. A pipeline cannot be both immune to 200 ms of network jitter and faster than 200 ms. [Chapter 32](../32-performance-benchmarking/README.md) measures each part.

## Quality

| Metric | Range | Good value | Meaning |
|---|---|---|---|
| PSNR | dB, higher is better | > 40 dB | Mathematical error; weak link with vision |
| SSIM | 0–1 | > 0.95 | Structure of the picture |
| VMAF | 0–100 | > 93 | Trained on human scores; needs `libvmaf` |

A metric compares two pictures **of the same size, aligned in time**. An offset of one frame gives a very bad score to a perfect encode. [Chapter 20](../20-quality-security-deployment/README.md) gives the procedures.

## Summary

- Know the pixel format, the stride, and the color parameters before you touch a frame.
- Convert time with rational functions, never with floating point.
- PTS is for display, DTS for decoding; a GOP is the unit of random access.
- One clock is the master. Everything else follows, and queues pay for it with latency.
