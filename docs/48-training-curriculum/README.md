# Training Curriculum

This program turns the encyclopedia into a course. It exists in two forms: ten days with an instructor, or twelve weeks of self-study with about six hours per week.

## Audience and prerequisites

| Profile | Must know before | Start at |
|---|---|---|
| System engineer | Shell, packages, services | Day 1 |
| C or C++ developer | Pointers, threads, build tools | Day 1, faster |
| Go, Rust, Python, Node.js developer | The language | Day 1, then the examples of the language |
| Embedded engineer | Kernel basics, cross-compilation | Day 1, then days 6 to 8 |
| Broadcast or video engineer | Media formats | Day 2 |

One computer with Linux, Docker, and 30 GB of free disk is enough. No camera, microphone, or GPU is mandatory: the laboratory simulates the devices. A GPU makes days 7 and 8 more interesting.

## Learning path

```mermaid
---
title: Dependencies between the modules
---
flowchart LR
  A[Foundations 1-4]:::good --> B[FFmpeg 5-8]:::user
  A --> C[GStreamer 9-12]:::user
  A --> D[VLC 13-15]:::user
  B --> E[Integration 16-20]:::user
  C --> E
  D --> E
  A --> F[Discovery 21-23]:::hw
  F --> G[Acceleration 24-28]:::hw
  B --> G
  C --> G
  G --> H[Observability 29-32]:::sec
  E --> H
  H --> I[Operations 33-38]:::sec
  E --> J[Streaming 39-42]:::net
  H --> J
```

## Program of ten days

| Day | Chapters | Practice | The participant is able to |
|---|---|---|---|
| 1 | 1–4, appendix A | Inspect 5 unknown files; predict the size of raw video | Explain pixel format, stride, PTS, DTS, GOP, container |
| 2 | 5, 6 | Transcode, cut, map, filter; LAB-DBG-03 | Write an `ffmpeg` command without copying it |
| 3 | 7, 8 | Build the C programs, add a filter; LAB-DBG-10 | Demultiplex, decode, encode, and release everything |
| 4 | 9, 10 | Pipelines with `tee` and `queue`; LAB-DBG-01, LAB-DBG-02 | Read a negotiation failure |
| 5 | 11, 12 | Dynamic application, a small plug-in; LAB-DBG-09 | Build a live application that recovers |
| 6 | 13–16, 18 | LibVLC player; the same task in a second language | Choose a framework and a binding |
| 7 | 21–24 | LAB-HW-01 to LAB-HW-10 | Give an exact inventory of a machine |
| 8 | 25–28, 32, 34 | LAB-HW-11 to LAB-HW-16 | Prove that a chain is accelerated and without copy |
| 9 | 17, 39–42 | HLS origin, SRT with loss, latency measurement | Design a stream for a given latency |
| 10 | 29–31, 33, 35–38 | LAB-DBG-04 to LAB-DBG-08, LAB-DBG-11 to LAB-DBG-15; the final project | Diagnose with evidence |

## Program of twelve weeks

| Week | Chapters | Deliverable |
|---|---|---|
| 1 | 1–3 | A one-page analysis of a file with `ffprobe` and `mediainfo` |
| 2 | 4, 5 | A conversion script with error handling |
| 3 | 6, 20 | A quality curve of your own content |
| 4 | 7, 8 | A C or C++ program that extracts one picture per second |
| 5 | 9, 10 | A pipeline with two outputs and its DOT graph, explained |
| 6 | 11, 12 | An application that survives the loss of its source |
| 7 | 13–16, 18, 19 | A player with LibVLC in your language |
| 8 | 21–23, 33 | An inventory report of your machine |
| 9 | 24–28, 34 | The capability matrix of your GPU, tested |
| 10 | 17, 39–42 | A stream with a measured latency, before and after optimization |
| 11 | 29–32, 35–37 | A trace that explains one performance problem |
| 12 | 38 and the final project | The final project |

## Exercises and solutions

Try each exercise before you read the answer.

| # | Question | Answer |
|---|---|---|
| 1 | A 1366×768 picture in NV12 has a stride of 1408. Where does the chroma plane start? | At 1408 × 768 = 1,081,344, if the API gives no other offset or aligned height |
| 2 | A file has a time base of 1/90000 and a PTS of 450000. Time? | 5 seconds |
| 3 | How much data per second for 1080p60 P010? | 1920 × 1080 × 3 × 60 = 373 MB/s |
| 4 | The picture is good in VLC and pink in your program. First suspicion? | Order of the chroma planes (I420/YV12) or a wrong stride |
| 5 | `ffmpeg -ss 10 -i in.mp4 -c copy` starts at 8.4 s. Why? | Copy can start only at a key frame |
| 6 | `gst-launch-1.0 filesrc ! decodebin ! autovideosink` with sound blocks or fails. Why? | The audio pad is not linked; add an audio branch |
| 7 | A pipeline with `tee` freezes after one second. Why? | A `queue` is missing in each branch |
| 8 | `vainfo` lists HEVC decoding, but FFmpeg uses the CPU. Three causes? | `-hwaccel vaapi` is absent; the profile (4:2:2, 12 bits) is not supported; no access to the render node |
| 9 | `nvidia-smi` shows GPU-Util 0 % during a decode. Is the decoding in software? | Not necessarily: look at the *Dec* column of `nvidia-smi dmon`, a separate engine |
| 10 | The latency of an SRT stream is 1.2 s with `latency=200`. Where is the rest? | GOP and B-frames of the encoder, multiplexer, player buffer |
| 11 | A USB microphone is in `lsusb`, not in `arecord -l`. Next command? | `journalctl -k` for `snd-usb-audio`, then `lsusb -t` for the driver |
| 12 | A camera gives 5 frames/s in YUYV 1080p. Why? | Bandwidth of USB 2: choose MJPEG or a smaller size |

## Final project

Build a small surveillance and conference gateway:

1. Two sources: one test pattern and one virtual or real camera, with sound.
2. One recording that stays readable after `kill -9`.
3. One low-latency output (SRT or WebRTC) and one HLS output.
4. Hardware encoding when it works, software encoding when it does not.
5. Automatic recovery when a source disappears and returns.
6. A `/status` page: frames per second, drops, latency, encoder in use.
7. A diagnostic report generated by one command.

```mermaid
---
title: Reference architecture of the final project
---
flowchart LR
  S1[Camera]:::hw --> IN[Input with reconnection]:::user
  S2[Test source]:::hw --> IN
  IN --> T[tee]:::good
  T --> R[Encoder, fragmented recording]:::user --> F[Files]:::hw
  T --> E[Hardware encoder, fallback software]:::user
  E --> L[SRT or WebRTC]:::net
  E --> H[HLS segments]:::net
  IN --> M[Statistics]:::sec
  E --> M
  M --> P[Status page and report]:::sec
```

| Criterion | Points |
|---|--:|
| It works during one hour without a memory increase | 20 |
| Recovery after loss of each source and of the network | 20 |
| Proof of hardware acceleration, and of the fallback | 15 |
| Measured latency, with the method | 15 |
| Quality of the diagnosis: logs, graph, report | 15 |
| Code: errors, release of resources, tests | 15 |

A participant passes with 70 points and no zero.

## Summary

- Practice first: each day contains at least half of its time in the laboratory.
- The final project uses all parts of the book; its evaluation asks for proofs, not for claims.
