# Quality, Security, and Deployment

A chain that works on the desk of its author is not finished. This chapter measures the quality of an encode, chooses its parameters from data, isolates the decoders from hostile files, and installs the result in production.

## Measure the quality

### The three metrics

```mermaid
---
title: Full-reference quality measurement
---
flowchart LR
  R[Reference, lossless]:::hw --> E[Encoder under test]:::user --> D[Decoder]:::user --> A[Align size, format, time]:::good
  R --> A
  A --> P[PSNR]:::sec
  A --> S[SSIM]:::sec
  A --> V[VMAF]:::sec
  P --> C[Compare at the same bitrate]:::good
  S --> C
  V --> C
```

```bash
# The first input is the distorted file, the second is the reference
ffmpeg -i encoded.mkv -i reference.mkv -lavfi "[0:v][1:v]psnr" -f null -
ffmpeg -i encoded.mkv -i reference.mkv -lavfi "[0:v][1:v]ssim=stats_file=ssim.log" -f null -
ffmpeg -i encoded.mkv -i reference.mkv -lavfi "[0:v]scale=1920:1080[d];[1:v]scale=1920:1080[r];\
[d][r]libvmaf=n_threads=4:log_fmt=json:log_path=vmaf.json" -f null -
```

VMAF needs a build with `libvmaf`; the packages of Debian do not have it. If the library was compiled without its built-in models, give the file: `libvmaf=model=path=/path/vmaf_v0.6.1.json`.

> [!CAUTION]
> Alignment is everything. In our test, the same encode received a VMAF of 96.4, and **53.8** when the reference was shifted by one single frame. A surprising score is an alignment error until proved otherwise.

### Results of a real test

Source: four seconds of a synthetic 1280×720 pattern at 30 frames/s, with light noise. Tool: `tests/quality.sh`.

| Encoder and preset | CRF | Bitrate, kbit/s | Encoding time, s | PSNR, dB | SSIM | VMAF |
|---|--:|--:|--:|--:|--:|--:|
| x264 ultrafast | 23 | 6380 | 0.8 | 43.7 | 0.969 | 98.5 |
| x264 medium | 18 | 5686 | 2.7 | 43.8 | 0.969 | 98.7 |
| x264 medium | 23 | 3202 | 1.8 | 41.7 | 0.966 | 96.9 |
| x264 veryslow | 23 | 2712 | 5.0 | 41.5 | 0.966 | 96.8 |
| x264 medium | 28 | 1533 | 2.2 | 38.4 | 0.957 | 92.9 |
| x264 medium | 33 | 826 | 1.5 | 35.8 | 0.947 | 85.6 |
| x265 medium | 23 | 3173 | 4.2 | 41.9 | 0.967 | 96.7 |
| x265 medium | 28 | 1659 | 3.6 | 38.9 | 0.960 | 93.4 |
| SVT-AV1 preset 6 | 30 | 3190 | 2.9 | 43.0 | 0.969 | 98.2 |
| SVT-AV1 preset 6 | 38 | 1810 | 2.8 | 40.5 | 0.965 | 96.4 |

```mermaid
---
title: VMAF and bitrate of x264 medium, CRF 33, 28, 23, 18
---
xychart-beta
  title "VMAF"
  x-axis ["826", "1533", "3202", "5686"]
  y-axis "VMAF" 80 --> 100
  line [85.6, 92.9, 96.9, 98.7]
```

What to read in the table:

- CRF values of different encoders are **not comparable**. x265 at 23 is not "the same quality" as x264 at 23 on another content.
- At about 96.5 VMAF, SVT-AV1 needs 1810 kbit/s and x264 needs 3202: 43 % less.
- `veryslow` saves 15 % of the bitrate and multiplies the time by 2.8. `ultrafast` doubles the bitrate.
- Above CRF 18, more bits bring almost nothing visible.
- x265 brings no gain on this source. A synthetic pattern of 720p is not a film: always test **your** content.

The times were measured on a shared machine and are indicative.

### A method to choose the parameters

1. Select 5 to 10 extracts of 10 seconds that represent the content: dark, fast, grainy, screen text.
2. Encode them with four CRF values and measure the average VMAF and the worst 1 % of the frames.
3. Draw the curve and choose the point where it becomes flat for the target device.
4. Look at the result. A metric does not see everything: banding, blinking, loss of grain.
5. Fix a maximum bitrate (`-maxrate`, `-bufsize`) for the difficult scenes.

`ab-av1` automates steps 2 and 3. To compare two encoders, compute the **BD-rate**: the average difference of bitrate at equal quality over the four points.

### Rate control modes

| Mode | FFmpeg, x264 | NVENC | VA-API | Use |
|---|---|---|---|---|
| Constant quality | `-crf 21` | `-rc vbr -cq 23 -b:v 0` | `-rc_mode ICQ -global_quality 23` | Files |
| Constant quantizer | `-qp 23` | `-rc constqp -qp 23` | `-rc_mode CQP -qp 23` | Tests only |
| Capped quality | `-crf 21 -maxrate 5M -bufsize 10M` | `-cq 23 -maxrate 5M -bufsize 10M` | `-rc_mode QVBR -b:v 4M -maxrate 5M` | Streaming on demand |
| Two passes | `-b:v 4M -pass 1`, then `-pass 2` | `-multipass fullres` (one run) | — | A fixed file size |
| Constant bitrate | `-b:v 4M -minrate 4M -maxrate 4M -bufsize 4M -nal-hrd cbr` | `-rc cbr -b:v 4M` | `-rc_mode CBR -b:v 4M` | Broadcast, fixed networks |

### Audio quality

```bash
ffmpeg -i in.wav -af ebur128=peak=true -f null -           # integrated loudness, range, true peak
# Two-pass loudness normalization: measure, then apply the measured values
ffmpeg -i in.wav -af loudnorm=I=-16:TP=-1.5:LRA=11:print_format=json -f null -
```

In one pass, `loudnorm` is a dynamic processor: it changes the level during the file. Give it the measured values (`measured_I`, `measured_TP`, `measured_LRA`, `measured_thresh`, `offset`) with `linear=true` to apply a simple gain.

## Automatic checks of the content

| Defect | FFmpeg filter | GStreamer |
|---|---|---|
| Black picture | `blackdetect=d=0.5` | `videoanalyse` (plug-ins bad) |
| Frozen picture | `freezedetect=n=-60dB:d=2` | compare hashes with a probe |
| Silence | `silencedetect=n=-50dB:d=2` | `level`, `removesilence` |
| Black borders | `cropdetect` | `aspectratiocrop` corrects |
| Interlacing | `idet` | `fieldanalysis` |
| Out-of-range values | `signalstats` | `videocodectestsink` for checksums |
| Wrong duration, corrupted packets | `ffmpeg -v error -xerror -i in -f null -` | bus errors of a `fakesink` pipeline |

```bash
# A gate for a production line: the exit code is 1 if one packet cannot be decoded
ffmpeg -nostdin -v error -xerror -i out.mp4 -map 0 -f null - || echo "rejected" >&2
```

## Security

### Why media files are dangerous

A media file is a program for a parser. Demultiplexers and decoders are large, written in C, and optimized in assembly; they read data chosen by an attacker. Hundreds of vulnerabilities have been corrected in the three projects.

```mermaid
---
title: Attack surface of a media application
---
flowchart LR
  F[File or stream of an unknown person]:::bad --> P[Protocol: redirects, local files]:::bad
  P --> D[Demultiplexer: sizes, offsets]:::bad --> C[Decoder: C and assembly]:::bad --> R[Renderer, GPU driver]:::kernel
  F --> S[Subtitles: fonts, scripts, HTML]:::bad
  F --> L[Playlist: refers to other URLs]:::bad
```

| Risk | Example | Protection |
|---|---|---|
| Memory corruption in a decoder | A crafted file | Isolation, updates, a short list of codecs |
| Reading of local files | An HLS playlist that names `file:///etc/passwd` | `-protocol_whitelist`, `-allowed_extensions` |
| Requests to the internal network (SSRF) | A URL sent by a user | Block private addresses, a network namespace |
| Command injection | A file name in a shell string | Argument lists, never `shell=True` |
| Option injection | A file named `-i` or `concat:...` | Prefix with `file:` or `./` |
| Exhaustion | A picture of 65,000 × 65,000 pixels, a stream without end | `-max_pixels`, `-t`, `-fs`, cgroup limits |
| Leak of metadata | GPS position, author | `-map_metadata -1` |

### Run a decoder in a sandbox

```bash
# bubblewrap: no network, read-only system, one writable directory
bwrap --unshare-all --die-with-parent --new-session --ro-bind /usr /usr --symlink usr/lib /lib \
      --symlink usr/lib64 /lib64 --proc /proc --dev /dev --tmpfs /tmp \
      --ro-bind "$PWD/in" /in --bind "$PWD/out" /out \
      ffmpeg -nostdin -protocol_whitelist file,pipe -max_pixels 33177600 -i /in/user.mp4 /out/o.mp4
```

```ini
# /etc/systemd/system/transcode@.service: the same idea as a service
[Service]
Type=oneshot
DynamicUser=yes
StateDirectory=transcode
ExecStart=ffmpeg -nostdin -v error -protocol_whitelist file,pipe -t 7200 \
    -i ${STATE_DIRECTORY}/in/%i ${STATE_DIRECTORY}/out/%i.mp4
PrivateNetwork=yes
ProtectSystem=strict
ProtectHome=yes
PrivateDevices=yes
NoNewPrivileges=yes
SystemCallFilter=@system-service
MemoryMax=4G
CPUQuota=400%
RuntimeMaxSec=3600
```

`PrivateDevices=yes` hides the GPU. For hardware encoding, replace it with `DevicePolicy=closed` and `DeviceAllow=/dev/dri/renderD128 rw`. A render node gives access to the GPU driver, a large kernel interface: do not give it to a process that parses unknown files if you can split the work.

### Call a tool from a program

```python
import subprocess
# A list, not a string: no shell sees the name of the file. "file:" stops protocol tricks.
subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-protocol_whitelist", "file,pipe",
                "-i", f"file:{user_path}", "-t", "600", "file:out.mp4"],
               check=True, timeout=900)
```

- Verify a file with `ffprobe` first: format, codecs, duration, size of the pictures. Refuse what is not on your list.
- Build a small FFmpeg for a service: `--disable-everything --enable-demuxer=mov,matroska --enable-decoder=h264,aac ...`. Code that is absent has no vulnerability.
- In GStreamer, remove plug-ins, or set `GST_PLUGIN_FEATURE_RANK=element:NONE`; do not use `decodebin` on untrusted data without isolation.
- Subscribe to the security announcements of the three projects and of your distribution.

## Licenses and patents

Two different subjects: the license of the **code**, and the patents on the **format**.

| Component | License | Consequence |
|---|---|---|
| FFmpeg, default build | LGPL 2.1+ | Can be linked by a proprietary program, with the conditions of the LGPL |
| FFmpeg `--enable-gpl` (x264, x265, some filters) | GPL 2+ | A program that links it becomes subject to the GPL |
| FFmpeg `--enable-nonfree` (fdk-aac with GPL parts) | Not redistributable | Private use only |
| GStreamer core and plug-ins base, good | LGPL 2.1+ | As FFmpeg |
| GStreamer plug-ins ugly, some bad | LGPL, but the libraries are GPL or patented | Check each plug-in: `gst-inspect-1.0 x264enc` shows the license |
| LibVLC | LGPL 2.1+ | Some modules are GPL |
| x264, x265 | GPL 2+, or a commercial license | |
| SVT-AV1, libaom, dav1d, libvpx, libopus | BSD | Free use |

Patent pools exist for HEVC and VVC, and the patents of H.264 expire progressively. AV1, VP9, and Opus were designed to be free of royalties. This paragraph is information, not legal advice: ask a lawyer before you ship a product.

```bash
ffmpeg -L | head -3                                         # license of this build
ffmpeg -hide_banner -buildconf | grep -E 'gpl|nonfree'
```

## Deployment

### Containers

```dockerfile
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg \
 && rm -rf /var/lib/apt/lists/* && useradd -r media
USER media
ENTRYPOINT ["ffmpeg", "-nostdin", "-hide_banner"]
```

| Need | Docker option |
|---|---|
| VA-API, Quick Sync, Vulkan on Intel and AMD | `--device /dev/dri/renderD128 --group-add $(stat -c %g /dev/dri/renderD128)` + the driver in the image |
| NVIDIA | `--gpus all -e NVIDIA_DRIVER_CAPABILITIES=video,compute,utility` + NVIDIA Container Toolkit on the host |
| Camera | `--device /dev/video0 --group-add video` |
| ALSA | `--device /dev/snd --group-add audio` |
| PipeWire | `-v $XDG_RUNTIME_DIR/pipewire-0:/tmp/pipewire-0 -e XDG_RUNTIME_DIR=/tmp`, same user ID |
| Shared memory of GStreamer (`shmsink`) | `--shm-size=512m` |

> [!IMPORTANT]
> The user-space driver is in the image, the kernel driver is on the host. An image built with recent NVIDIA headers failed on our host: `Driver does not support the required nvenc API version. Required: 13.1 Found: 13.0`. Build with the oldest SDK version that offers the functions you need.

### Capacity planning

```mermaid
---
title: Life of a job in a transcoding service
---
stateDiagram-v2
  [*] --> Received
  Received --> Probed: ffprobe, limits
  Probed --> Rejected: not on the list
  Probed --> Queued
  Queued --> Running: a worker is free
  Running --> Verified: exit code 0
  Running --> Queued: worker lost, retry
  Running --> Failed: error, timeout
  Verified --> Published: full decode, duration
  Verified --> Failed: check refused
  Published --> [*]
  Rejected --> [*]
  Failed --> [*]
```

- A software encoder uses many cores. Start with one 1080p job for 8 threads and measure; ten jobs with 16 threads each are slower than two.
- Make the jobs idempotent: write to a temporary name, verify, then rename.
- Follow the progress with `-progress pipe:1`; a job without progress for 60 seconds is blocked.
- Record the version of the tool with each output. A new version of an encoder changes the bitrate.
- Split long files by GOP to encode in parallel, and join with the `concat` demultiplexer.

### Continuous integration

Test media chains as code: generate the sources (`testsrc2`, `videotestsrc`), never store large files, compare decoded hashes for lossless paths, and compare metrics with a tolerance for lossy ones. `gst-validate-1.0` runs scenarios on pipelines; `GST_CHECK` and the FATE suite of FFmpeg show how the projects test themselves.

## Summary

- Compare encoders at equal quality, on your own content, with aligned frames.
- A preset exchanges time for bitrate; CRF values have no meaning from one encoder to another.
- Treat each media file as hostile: whitelist, limits, sandbox, updates.
- License and patent questions are part of the design, not of the release week.
