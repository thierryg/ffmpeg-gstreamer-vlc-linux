# Introduction

This encyclopedia teaches how to capture, process, encode, transport, and play audio and video on Linux. It covers three frameworks in depth, **FFmpeg**, **GStreamer**, and **VLC**, at three levels: the command line, the API, and complete programs in C, C++23, Go, Rust, Python 3, and Node.js. It then goes below the frameworks: how Linux finds the hardware, how to prove that a codec engine is really used, how to trace and measure the whole chain, and how to repair it.

## The three frameworks in one page

```mermaid
---
title: Where the three frameworks sit
---
flowchart TB
  subgraph A[Applications]
    P[Players and editors]:::user
    S[Streaming servers]:::user
    C[Conferencing, robotics, broadcast]:::user
  end
  subgraph F[Frameworks]
    V[LibVLC: a complete player]:::user
    G[GStreamer: a graph of elements]:::user
    L[FFmpeg: codecs, formats, filters]:::user
  end
  subgraph M[Media services and driver APIs]
    PW[PipeWire, libcamera, alsa-lib]:::user
    HW[VA-API, NVENC, Vulkan Video]:::user
  end
  subgraph K[Kernel]
    KA[ALSA]:::kernel
    KV[V4L2 and Media Controller]:::kernel
    KD[DRM/KMS]:::kernel
  end
  H[Sound cards, cameras, GPUs, displays]:::hw
  P --> V
  P --> L
  S --> G
  S --> L
  C --> G
  V --> L
  G --> L
  V --> HW
  G --> PW
  G --> HW
  L --> HW
  PW --> KA
  PW --> KV
  HW --> KD
  HW --> KV
  KA --> H
  KV --> H
  KD --> H
```

| | FFmpeg | GStreamer | VLC and LibVLC |
|---|---|---|---|
| First release | 2000 | 2001 | 2001 (VideoLAN project: 1996) |
| Nature | Tools and seven libraries | Pipeline framework with plug-ins | Player and an embeddable player engine |
| Unit of work | A function call on a packet or a frame | An element connected to others by pads | A media given to a media player |
| Who runs the threads and the clock? | Your program, or the `ffmpeg` tool | The framework | The framework |
| Best at | Transcoding, analysis, batch work, exact control | Live and dynamic pipelines, embedded devices, network media | Playing anything, with a small amount of code |
| Weak at | Live graphs that change during execution | Short scripts for one file | Access to each frame, exact processing |
| Main language, license | C, LGPL 2.1+ (GPL parts optional) | C and Rust, LGPL 2.1+ | C, LGPL 2.1+ (engine), GPL 2+ (application) |
| Command line | `ffmpeg`, `ffprobe`, `ffplay` | `gst-launch-1.0`, `gst-inspect-1.0`, `gst-discoverer-1.0` | `vlc`, `cvlc` |

They are not exclusive. VLC and GStreamer both use the FFmpeg codecs; a GStreamer application can send its output to `ffmpeg` through a pipe; all three can use the same VA-API driver. [Chapter 18](../18-interoperability/README.md) shows how to combine them.

## Which one to choose

```mermaid
---
title: First choice of framework
---
flowchart TB
  Q0{{What do you build?}}
  Q0 -->|Convert, cut, analyze files| FC[ffmpeg command]:::good
  Q0 -->|Play media in my application| Q1{{Do you process the frames?}}
  Q0 -->|Live chain: camera, network, several outputs| G1[GStreamer]:::good
  Q0 -->|Read or write media inside my program| LA[libav* libraries]:::good
  Q1 -->|No| V1[LibVLC]:::good
  Q1 -->|Yes| G2[GStreamer with appsink, or libav*]:::good
```

## A first contact in five minutes

Each command below works without a camera, a microphone, or a file. Install the tools first.

| Distribution | Command |
|---|---|
| Debian, Ubuntu | `sudo apt install ffmpeg vlc gstreamer1.0-tools gstreamer1.0-plugins-{base,good,bad,ugly} gstreamer1.0-libav v4l-utils alsa-utils` |
| Fedora | `sudo dnf install ffmpeg-free vlc gstreamer1-plugins-{base,good,bad-free,ugly-free} gstreamer1-plugin-libav v4l-utils alsa-utils` (full codecs: RPM Fusion) |
| Arch | `sudo pacman -S ffmpeg vlc gst-plugins-{base,good,bad,ugly} gst-libav v4l-utils alsa-utils` |

```bash
# FFmpeg: generate 5 seconds of test pattern and tone, encode, then describe the result
ffmpeg -f lavfi -i testsrc2=size=1280x720:rate=30 -f lavfi -i sine=frequency=440 -t 5 \
       -c:v libx264 -pix_fmt yuv420p -c:a aac demo.mp4
ffprobe -hide_banner demo.mp4

# GStreamer: the same idea as a graph; -e sends end-of-stream on Ctrl+C so that the file is valid
gst-launch-1.0 -e videotestsrc num-buffers=150 ! video/x-raw,width=1280,height=720,framerate=30/1 \
    ! x264enc ! h264parse ! mp4mux ! filesink location=demo-gst.mp4

# VLC without its graphical interface: play, then leave
cvlc --play-and-exit demo.mp4
```

## Organization

| Part | Chapters | Question answered |
|---|---|---|
| Foundations | 1–4 | What is a frame, a codec, a clock? Which Linux component does what? |
| FFmpeg, GStreamer, VLC | 5–15 | How do I use, embed, and extend each framework? |
| Integration | 16–20 | Which binding for my language? How do I stream? How do I combine tools and stay safe? |
| Hardware discovery and acceleration | 21–28 | What does this machine really support, and is it used? |
| Observability and operations | 29–38 | What is happening, why is it slow, and how do I repair it? |
| Streaming in depth | 39–42 | Which protocol, how do HLS and DASH work, how do I reach a low latency? |
| Practice | 43–44 | 31 laboratories and a training program |

## Conventions

- Commands that start with `sudo` need root. All others run as a normal user. Being a member of the `video`, `render`, or `audio` group is a different thing; [Chapter 21](../21-linux-hardware-discovery/README.md) explains device permissions.
- `$` is not printed before commands. Output is shown separately, shortened with `...`, and private values are replaced: `SERIAL`, `HOST`.
- Listings that carry a file name are files of the repository. They were compiled and run.
- Every statement about hardware follows a rule used in the whole book:

> [!IMPORTANT]
> **Listed is not working.** "The GPU can do it", "the driver exposes it", "the library was built with it", "the application offers it", and "I ran it and checked the result" are five different facts. Only the last one is a proof.

## The laboratory

The repository contains the laboratory that produced the results of this book.

```mermaid
---
title: Three execution levels of the laboratory
---
flowchart LR
  R[tests/run.sh]:::user --> C[Container: tools, compilers]:::good
  R --> G[Container with the GPUs of the host]:::good
  R --> V[Virtual machine inside the container]:::good
  C --> C1[Commands, programs, protocols]:::user
  G --> G1[VA-API, Quick Sync, NVENC, Vulkan]:::hw
  V --> V1[Virtual cameras and sound cards, ftrace, eBPF]:::kernel
```

```bash
docker build -t multimedia-lab docker       # one time
tests/run.sh tests/ffmpeg-cli.sh            # a test in the plain container
tests/run.sh tests/vaapi.gpu.sh             # with the GPUs
tests/run.sh tests/v4l2.vm.sh               # as root in a disposable virtual machine
tests/run.sh -c 'ffmpeg -version | head -1' # one command
```

No test loads a module in the kernel of your machine, records your microphone, or opens your camera. Test drivers of the kernel (`vivid`, `vimc`, `vicodec`, `snd-aloop`) replace the devices.

## Versions used

| Component | Tested version | Remark |
|---|---|---|
| Kernel (virtual machine) | 6.12 | Debian 13 |
| FFmpeg | 7.1 and 9.1 | 9.1 is compiled in `/opt/ffmpeg9`, as `ffmpeg9` |
| GStreamer | 1.26 | 1.28 is the current stable branch |
| VLC | 3.0 | VLC 4 is still in development; differences are noted |
| PipeWire | 1.4 | |

Options and functions change between major versions. When this book and `ffmpeg -h encoder=NAME` or `gst-inspect-1.0 ELEMENT` disagree, the installed tool is right.
