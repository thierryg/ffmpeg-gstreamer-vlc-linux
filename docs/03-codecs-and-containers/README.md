# Codecs and Containers

A **codec** compresses a stream. A **container** stores or transports several streams with their time stamps. `.mp4` says nothing about the codec inside; `H.264` says nothing about the file.

```mermaid
---
title: From raw data to a file or a network
---
flowchart LR
  V[Raw frames]:::hw --> VE[Video encoder]:::user --> VP[Video packets]:::kernel --> M[Multiplexer]:::good
  A[Raw samples]:::hw --> AE[Audio encoder]:::user --> AP[Audio packets]:::kernel --> M
  S[Subtitles, metadata]:::hw --> M
  M --> F[File or network stream]:::net
  F --> D[Demultiplexer]:::good
  D --> DV[Video decoder]:::user
  D --> DA[Audio decoder]:::user
```

Copying the packets into another container is **remuxing**: fast and without loss. Decoding and encoding again is **transcoding**: slow, and each generation loses quality with lossy codecs. Always ask first whether remuxing is enough.

## How a video codec works

```mermaid
---
title: Hybrid video encoder
---
flowchart TB
  I[Input picture, split in blocks]:::hw --> R[Residual = block - prediction]:::user
  R --> T[Transform and quantization]:::user
  T --> E[Entropy coding: CAVLC, CABAC]:::user --> B[Bitstream]:::net
  T --> IT[Inverse quantization and transform]:::kernel
  IT --> LF[Loop filters: deblocking, SAO, CDEF]:::kernel --> DP[Decoded picture buffer]:::kernel
  DP --> ME[Motion estimation and compensation]:::user --> R
  DP --> IP[Intra prediction]:::user --> R
  RC[Rate control]:::sec --> T
```

- **Prediction** finds similar content in the same picture (intra) or in other pictures (inter).
- **Quantization** is the only step that loses information. The quantizer parameter (QP) controls it.
- **Rate control** chooses the QP: constant quality (CRF, CQ), constant bitrate (CBR), capped variable bitrate (VBR), or two passes.
- The encoder contains a decoder. Both must produce identical references; otherwise the errors accumulate until the next key frame.

This structure explains hardware codecs: motion estimation and entropy coding are fixed circuits, and rate control is often software in the driver or the firmware.

## Video codecs

| Codec | Year | FFmpeg encoders (software) | GStreamer encoder | Hardware | Typical use |
|---|---|---|---|---|---|
| MPEG-2 | 1995 | `mpeg2video` | `mpeg2enc`, `avenc_mpeg2video` | Decode, old GPUs | DVD, broadcast |
| H.264 / AVC | 2003 | `libx264`, `libopenh264` | `x264enc`, `openh264enc` | Everywhere | Universal compatibility |
| VP8 | 2008 | `libvpx` | `vp8enc` | Some | WebRTC |
| H.265 / HEVC | 2013 | `libx265` | `x265enc` | Very common | 4K, HDR, cameras |
| VP9 | 2013 | `libvpx-vp9` | `vp9enc` | Decode common | Web video |
| AV1 | 2018 | `libsvtav1`, `libaom-av1`, `librav1e` | `svtav1enc`, `av1enc`, `rav1enc` | Decode since 2020, encode since 2022 | Web, low bitrate |
| H.266 / VVC | 2020 | `libvvenc` | — | Rare | Broadcast tests |
| MJPEG | — | `mjpeg` | `jpegenc` | Cameras, SoC | USB cameras, editing |
| ProRes | 2007 | `prores_ks` | `avenc_prores_ks` | Apple; Vulkan in FFmpeg | Editing |
| DNxHR | 2014 | `dnxhd` | `avenc_dnxhd` | — | Editing |
| FFV1 | 2003 | `ffv1` | `avenc_ffv1` | Vulkan in FFmpeg | Lossless archive |

Relative efficiency, for the same visual quality with good software encoders, is approximately: H.264 100 % of the bitrate, HEVC and VP9 60–70 %, AV1 50–60 %, VVC 40–50 %. The gain depends on the content, the resolution, and above all on the encoder preset.

### Profiles, levels, and tiers

A **profile** is a set of tools; a **level** is a limit of size, rate, and bitrate. A decoder announces the profiles and levels that it accepts. This is the most frequent reason for "the file plays on my PC and not on the TV".

| H.264 profile | Adds | Remark |
|---|---|---|
| Constrained Baseline | — | WebRTC, old phones |
| Main | B-frames, CABAC | |
| High | 8×8 transform | Standard choice |
| High 10 | 10 bits | Almost no hardware decoder |
| High 4:4:4 Predictive | 4:4:4, lossless | Software only in most cases |

| Level (H.264) | Maximum example | Level (HEVC) | Maximum example |
|---|---|---|---|
| 3.1 | 1280×720 at 30 | 4.0 | 1920×1080 at 30 |
| 4.0 | 1920×1080 at 30 | 4.1 | 1920×1080 at 60 |
| 4.2 | 1920×1080 at 60 | 5.0 | 3840×2160 at 30 |
| 5.1 | 3840×2160 at 30 | 5.1 | 3840×2160 at 60 |

> [!WARNING]
> x264 chooses the profile from the pixel format. If the source is RGB or 4:4:4 (screen capture, `testsrc`), the output is High 4:4:4 and most players and all common hardware decoders refuse it. Add `-pix_fmt yuv420p`, or `video/x-raw,format=I420` in GStreamer.

### Bitstream formats

H.264 and HEVC exist in two packagings of the same data:

| | Annex B, "byte-stream" | Length-prefixed, "avc" / "hvc1" |
|---|---|---|
| Separator | Start code `00 00 00 01` | Size before each unit |
| Parameter sets (SPS, PPS) | Repeated in the stream | Once, in `extradata` / `codec_data` |
| Used by | MPEG-TS, raw files, hardware encoders, V4L2 | MP4, Matroska, FLV |
| FFmpeg conversion | `-bsf:v h264_mp4toannexb` (automatic in most cases) | done by the MP4 multiplexer |
| GStreamer conversion | `h264parse` | `h264parse` |

This is the reason for the rule "always put `h264parse` between an encoder and a multiplexer".

## Audio codecs

| Codec | FFmpeg encoder | GStreamer encoder | Sample rates | Bitrate, stereo | Latency | Use |
|---|---|---|---|---|---|---|
| AAC-LC | `aac`, `libfdk_aac` | `avenc_aac`, `fdkaacenc` | 8–96 kHz | 128–256 kbit/s | 21 ms block + priming | MP4, HLS, broadcast |
| Opus | `libopus` | `opusenc` | 48 kHz | 64–160 kbit/s | 2.5–60 ms | WebRTC, streaming |
| MP3 | `libmp3lame` | `lamemp3enc` | 8–48 kHz | 128–320 kbit/s | High | Compatibility |
| Vorbis | `libvorbis` | `vorbisenc` | 8–192 kHz | 96–320 kbit/s | Medium | WebM, games |
| AC-3, E-AC-3 | `ac3`, `eac3` | `avenc_ac3`, `avenc_eac3` | 48 kHz | 192–640 kbit/s | 32 ms block | TV, cinema |
| FLAC | `flac` | `flacenc` | up to 655 kHz | about 60 % of PCM | Low | Lossless |
| PCM | `pcm_s16le` and others | raw caps, `wavenc` | any | 1536 kbit/s | None | Production |
| G.711 | `pcm_alaw`, `pcm_mulaw` | `alawenc`, `mulawenc` | 8 kHz | 64 kbit/s mono | Very low | Telephony |

Encoders add **priming samples** at the start (1024 for the FFmpeg AAC encoder, 312 for Opus at 48 kHz). A container that records them (edit list in MP4, `CodecDelay` in Matroska) lets the player remove them. If they are lost, the audio is late by about 21 ms.

## Containers

| Container | Extension | Strong points | Weak points | Multiplexers (FFmpeg / GStreamer) |
|---|---|---|---|---|
| MP4 / ISO BMFF | `.mp4 .m4a .mov` | Universal, precise index | Unreadable if the writing stops before the end | `mp4`, `mov` / `mp4mux`, `qtmux` |
| Fragmented MP4 / CMAF | `.mp4 .m4s` | Streaming, survives a crash | Less compatible with old players | `-movflags +frag_keyframe+empty_moov` / `mp4mux fragment-duration=1000` |
| Matroska / WebM | `.mkv .webm` | Any codec, chapters, robust | Refused by some TVs and editors | `matroska`, `webm` / `matroskamux`, `webmmux` |
| MPEG-TS | `.ts .m2ts` | Joining and cutting anywhere, broadcast, HLS | 2–10 % overhead | `mpegts` / `mpegtsmux` |
| FLV | `.flv` | RTMP | Old codecs (extended by Enhanced RTMP) | `flv` / `flvmux` |
| Ogg | `.ogg .opus` | Open, streamable | Rare for video | `ogg` / `oggmux` |
| MXF | `.mxf` | Television production, timecode | Complex | `mxf` / `mxfmux` |
| WAV, RF64 | `.wav` | Simple PCM | 4 GB limit without RF64 | `wav -rf64 auto` / `wavenc` |
| Raw YUV, Y4M | `.yuv .y4m` | Exchange between tools | Enormous; `.yuv` has no header | `rawvideo`, `yuv4mpegpipe` / `y4menc` |

### Compatibility

Y = usual and standard, (Y) = possible but with limited support, – = no.

| Codec | MP4 | MKV | WebM | MPEG-TS | FLV |
|---|:-:|:-:|:-:|:-:|:-:|
| H.264 | Y | Y | – | Y | Y |
| HEVC | Y (tag `hvc1` for Apple) | Y | – | Y | (Y) |
| VP9 | (Y) | Y | Y | – | (Y) |
| AV1 | Y | Y | Y | (Y) | (Y) |
| AAC | Y | Y | – | Y | Y |
| Opus | (Y) | Y | Y | (Y) | (Y) |
| AC-3 | Y | Y | – | Y | – |
| FLAC | (Y) | Y | – | – | – |
| PCM | MOV; (Y) in MP4 | Y | – | (Y) | (Y) |

### The structure of an MP4 file

```mermaid
---
title: Main boxes of an MP4 file
---
flowchart LR
  F[file]:::hw --> FT[ftyp: brands]:::user
  F --> MO[moov: the index]:::kernel
  F --> MD[mdat: the packets]:::net
  MO --> MV[mvhd: duration, time scale]:::kernel
  MO --> TR[trak: one per stream]:::kernel
  TR --> ED[edts: offset, trimming]:::kernel
  TR --> ST[stbl: tables]:::kernel
  ST --> S1[stsd: codec, extradata]:::good
  ST --> S2[stts, ctts: durations, PTS - DTS]:::good
  ST --> S3[stss: key frames]:::good
  ST --> S4[stsz, stco: sizes and positions]:::good
```

By default `moov` is written at the end, because its content is known only then. Two consequences: an interrupted recording has no index and is lost, and a web player must read the end of the file first. `-movflags +faststart` (FFmpeg) or `mp4mux faststart=true` moves the index to the start; fragmented MP4 or Matroska solves the crash problem.

## A choice that is right in most cases

| Need | Video | Audio | Container |
|---|---|---|---|
| File for everybody | H.264 High, yuv420p, CRF 20–23 | AAC 160 kbit/s | MP4 with faststart |
| Smallest file for modern players | AV1 (SVT-AV1 preset 4–6), 10 bits | Opus 128 kbit/s | MP4 or WebM |
| Recording that must survive a crash | H.264 or HEVC, GOP 1–2 s | AAC, Opus, or PCM | MKV or fragmented MP4 |
| Live, large audience | H.264 + HEVC or AV1, several bitrates | AAC | CMAF, for HLS and DASH |
| Conversation under 200 ms | H.264 Constrained Baseline, VP8, or AV1, no B-frames | Opus, 20 ms | RTP, WebRTC |
| Editing | ProRes 422 or DNxHR, all intra | PCM 24 bits | MOV or MXF |
| Archive | FFV1 level 3 with checksums | FLAC or PCM | MKV |

## Summary

- Look at what a file contains with `ffprobe`; do not trust the extension.
- Remux when only the container must change.
- Profile, level, and pixel format decide the compatibility, more than the codec name.
- H.264 packets have two packagings; parsers and bitstream filters convert them.
