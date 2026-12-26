# Performance Benchmarking

"The GPU version is faster" is not a result. Faster in frames per second, in CPU time, in watts, or in latency? With which quality, and compared with which preset? This chapter gives the tools, a method, a benchmark program, and the figures measured in the laboratory with their limits.

## What to measure

| Metric | Unit | Question it answers | Trap |
|---|---|---|---|
| Throughput | frames/s | How many files per hour? | Includes the start of the process |
| Speed | × real time | How many live streams? | Depends on the resolution and rate |
| CPU time | ms per frame | What remains for the other programs? | Wall time is not CPU time |
| Engine load | % | Where is the bottleneck? | "GPU %" ignores the codec engines |
| Latency | ms | Is a conversation possible? | High throughput can hide 60 frames of delay |
| Jitter | ms, percentile | Will the picture stutter? | The average hides it: read P99 and the maximum |
| Dropped frames | count | Is the chain fast enough? | Some elements drop without a message |
| Memory | MiB, system and video | How many streams fit? | Pools grow with look-ahead |
| Memory bandwidth | GB/s | Why does a second stream slow the first? | Invisible in `top` |
| Power | W, J per frame | Battery, fanless device | The whole package is measured |
| Bitrate and quality | Mbit/s, VMAF, PSNR | Is the comparison fair? | A fast encoder with poor quality is not faster |

```mermaid
---
title: Where the time goes, and what observes it
---
flowchart LR
  C[Capture]:::hw --> D[Decode]:::good --> P[Processing]:::user --> E[Encode]:::good --> O[Display or network]:::net
  C -.- c["sequence, timestamp of V4L2"]:::sec
  D -.- d["engine load, fdinfo"]:::sec
  P -.- p["perf, per-thread CPU"]:::sec
  E -.- e["queue depth, bitrate, VMAF"]:::sec
  O -.- o["dropped frames, pacing"]:::sec
```

## CPU tools

| Tool | Shows | Typical command |
|---|---|---|
| `top -H`, `htop` | Threads now | `top -H -p $(pidof ffmpeg)` |
| `pidstat` | CPU, memory, I/O, switches of a process over time | `pidstat -u -r -d -w -t -p PID 1` |
| `mpstat` | Load of each CPU: one thread at 100 % is a bottleneck | `mpstat -P ALL 1` |
| `sar` | History of the system | `sar -u -r -n DEV 1 60` |
| `vmstat` | Run queue, swap, context switches | `vmstat 1` |
| `perf stat` | Counters: instructions, cache misses, switches | `perf stat -d COMMAND` |
| `perf record`, `perf top` | Functions that use the time | `perf record -g -p PID -- sleep 10` |
| `perf sched` | Scheduling delays | `perf sched record COMMAND; perf sched latency` |
| `turbostat` | Frequency, C-states, temperature, watts (x86, root) | `turbostat --quiet --interval 1` |
| `/usr/bin/time -v` | CPU time, maximum memory, page faults | `/usr/bin/time -v COMMAND` |

```bash
top -b -n1 -H -p "$(pidof ffmpeg)" | sed -n 7,16p
# FFmpeg names its threads: av:h264:df1 (decoder), vf#0:0 (filters), enc0:0:h264
ps -L -o tid,psr,pcpu,comm -p "$(pidof ffmpeg)"        # psr = the CPU that runs the thread
```

A real `perf sched latency`, from the virtual machine:

```text
  Task                  |   Runtime ms  |  Count   | Avg delay ms    | Max delay ms    |
  vf#0:0:(5)            |     22.233 ms |      142 | avg:   0.485 ms | max:   8.276 ms |
  av:h264:df1:420       |    117.237 ms |       99 | avg:   0.532 ms | max:   8.142 ms |
  ffmpeg:417            |    826.265 ms |     9726 | avg:   0.028 ms | max:   6.970 ms |
```

A delay of 8 ms between "the thread can run" and "the thread runs" is half of a frame at 60 Hz. The decoder is not slow: it waits for a CPU.

> [!NOTE]
> Modern Intel processors mix fast and slow cores. The same function can take twice the time after a migration. For a microbenchmark, pin the process: `taskset -c 0 COMMAND`.

## GPU tools

| Tool | GPUs | Engines | Per process | Root needed | Script output |
|---|---|---|---|---|---|
| `intel_gpu_top` | Intel | Render, blitter, video, video enhance, frequency, watts | Yes, recent kernels | `CAP_PERFMON` | `-J` JSON, `-c` CSV |
| `nvidia-smi dmon`, `pmon` | NVIDIA | sm, mem, enc, dec, jpg, ofa | `pmon` | No | Columns, `--query-gpu` CSV |
| `radeontop` | AMD | Graphics pipe, shaders, video memory; **not** the codec | No | Sometimes | `-d FILE` |
| `amdgpu_top` | AMD | Graphics, compute, VCN, temperature, watts | Yes | No | `--json` |
| `nvtop` | All | Graphics, encode, decode | Yes | No | `-s` snapshot in JSON |
| `rocm-smi`, `amd-smi` | AMD compute | Load, clocks, watts | Yes | No | JSON |
| `xpu-smi` | Intel data center | Load, telemetry | Yes | Partly | JSON |
| `/proc/PID/fdinfo` | Intel, AMD, most DRM drivers | All | Yes | No, for your processes | Text |

### Compute, render, decode, encode

A single percentage is misleading. An idle "GPU 5 %" can hide an encoder at 100 %.

| Observation | Meaning |
|---|---|
| Decode 100 %, others low | The codec engine is the limit. More CPU does not help |
| Render or `sm` high in a simple transcode | A filter, a conversion, or a high-quality preset runs on the shaders |
| Copy or blitter active | Transfers: look for a missing zero-copy path |
| Everything low, and low throughput | Synchronous code: one frame at a time. Increase the queue depth |
| Clocks low | The GPU did not leave its power-saving state: the load is too small, or the limit is thermal |

### Engine time from fdinfo

The kernel counts the busy nanoseconds of each engine for each client. This is the most precise source for a program:

```python file=tools/benchmark-suite/bench.py tag=fdinfo
def drm_busy(pid):
    """Busy nanoseconds of each GPU engine for a process (fdinfo, kernel 5.19+)."""
    clients = {}
    try:
        for f in os.listdir(f"/proc/{pid}/fdinfo"):
            t = Path(f"/proc/{pid}/fdinfo/{f}").read_text()
            if "drm-client-id" not in t:
                continue
            cid = re.search(r"drm-client-id:\s*(\d+)", t)[1]  # two descriptors, same client
            clients[cid] = {k: int(v) for k, v in
                            re.findall(r"drm-engine-([\w-]+):\s*(\d+) ns", t)}
    except OSError:
        pass                                                           # the process has finished
    total = {}
    for c in clients.values():
        for k, v in c.items():
            total[k] = total.get(k, 0) + v
    return total
```

[LAB-HW-14](../../labs/LAB-HW-14/README.md) uses it to display a table during a command:

```text
--- VA-API transcode
    s CPU cores    MiB  engines
  1.5      0.36    134  render 43 %, video 72 %
  2.0      0.34    134  render 43 %, video 67 %
--- NVIDIA transcode
  2.1      0.22    341  sm 9 %, dec 50 %, enc 100 %, 22.12 W
```

In the second case the encoder is the bottleneck, at 9 % of "GPU utilization".

For the profile of a CUDA filter, use **Nsight Systems**; for the counters of one kernel, **Nsight Compute**. For Vulkan and OpenGL, use RenderDoc or `apitrace`. [Chapter 30](../30-logging-and-tracing/README.md) covers tracing.

## Benchmark method

```mermaid
---
title: From a question to a figure
---
flowchart TB
  Q["Question: which encoder for 8 live streams?"]:::user --> F[Fix: content, resolution, bitrate, GOP, versions]:::kernel
  F --> V[Verify that each path does what its name says]:::sec
  V --> W[Warm up, then repeat 3 to 10 times]:::kernel
  W --> M[Median and spread]:::kernel
  M --> S{Spread below 10 %?}
  S -->|no| R[Quiet machine, longer run, count CPU time]:::bad --> W
  S -->|yes| K[Compare the quality of the outputs]:::good --> A[Answer with its conditions]:::good
```

1. **Use your content.** `testsrc2` is easy to encode and unrealistic. Film grain, sport, and screen content give different orders.
2. **Verify the path.** FFmpeg can fall back to software in silence. Look at the engine load, not at the option.
3. **Remove the disk.** Read from the page cache, and write to `-f null -` or to `/dev/shm`.
4. **Make the run long.** The start of a process with a GPU costs 100 to 500 ms.
5. **Repeat and give the median.** Print the spread. One run is an anecdote.
6. **Compare at the same quality**, or at the same bitrate with the quality beside.
7. **Note everything**: versions, driver, kernel, power supply, temperature, governor.

```bash
ffmpeg -hide_banner -benchmark -i in.mkv -f null -               # utime, stime, rtime, maxrss
ffmpeg -hide_banner -benchmark_all -i in.mkv -f null - 2>&1 | head      # time of each decode call
ffmpeg -re -stats_period 1 -i in.mkv -c:v libx264 -f null -  # real time: "speed=", "drop="
GST_DEBUG=GST_TRACER:7 GST_TRACERS="latency(flags=element);stats;rusage" \
    gst-launch-1.0 ... 2> trace.log
gst-launch-1.0 videotestsrc num-buffers=1000 ! x264enc \
    ! fpsdisplaysink video-sink=fakesink text-overlay=false -v
```

### What a hardware test must prove

| Point | How to verify |
|---|---|
| Device | `-v verbose` prints the driver and the GPU; NVIDIA: `nvidia-smi pmon` |
| Initialization | No `Failed to initialise`; the exit status is not enough |
| Frame format, memory domain | `-loglevel debug`: `pix_fmt: vaapi`; GStreamer: caps with `(memory:VAMemory)` |
| Negotiated software format | `sw_format` NV12 or P010 |
| Transfers | No `hwdownload` or `auto_scale` in the graph |
| CPU and engine | `loadwatch.py`, `intel_gpu_top` |
| Validity of the output | Compare with the software decoder; PSNR or VMAF for an encoder |

The last point is not theoretical. With FFmpeg 7.1 on this NVIDIA GPU, the Vulkan decoder ended with status 0 and **wrong pictures** in a part of the runs: 19 of 30 for H.264, 1 of 8 for HEVC. NVDEC and FFmpeg 9.1 made no error.

A benchmark that reads only the exit status would have published a good speed for wrong pictures. [Chapter 34](../34-hardware-compatibility/README.md) gives the details.

## The benchmark suite

`tools/benchmark-suite/bench.py` applies this method. Each scenario is one FFmpeg command.

```bash
python3 tools/benchmark-suite/bench.py --list
LAB_TIMEOUT=2400 tests/run.sh tests/accel-bench.gpu.sh
```

Conditions: Intel Core i7-1360P (12 cores, 16 threads), Iris Xe, RTX A500 Laptop limited to 30 W; Debian 13, FFmpeg 7.1.6-0+deb13u1; 1080p60, fractal zoom with noise, H.264 at 12 Mbit/s and HEVC at 8 Mbit/s; median of three runs. **The machine was shared with other work** (load average between 14 and 29 for 16 threads). The absolute figures are therefore pessimistic, above all for the software rows. The spread is given for each row, and several rows exceed the limit of 10 % that this chapter recommends: compare orders of magnitude, not percentages. The CPU time per frame is the most reliable column.

### Decoding

| Scenario | Frames/s | CPU ms/frame | CPU cores | GPU engines | Spread |
|---|--:|--:|--:|---|--:|
| h264 CPU, all threads | 399 | 11.0 | 4.4 | — | 26 % |
| h264 CPU, 1 thread | 95 | 10.1 | 0.9 | — | 17 % |
| h264 VA-API, stays on GPU | 565 | 0.8 | 0.5 | video 77 % | 28 % |
| h264 VA-API, copied back | 146 | 6.0 | 0.9 | video 37 % | 30 % |
| h264 QSV, stays on GPU | 599 | 0.6 | 0.4 | video 76 % | 12 % |
| h264 NVDEC, stays on GPU | 472 | 0.8 | 0.4 | enc 0 %, dec 61 %, 18 W | 8 % |
| h264 NVDEC, copied back | 318 | 1.3 | 0.4 | enc 0 %, dec 45 %, 17 W | 10 % |
| hevc CPU, all threads | 115 | 13.5 | 1.6 | — | 40 % |
| hevc VA-API, stays on GPU | 1124 | 0.6 | 0.6 | video 76 % | 12 % |
| hevc NVDEC, stays on GPU | 739 | 0.6 | 0.5 | enc 0 %, dec 43 %, 19 W | 21 % |

```mermaid
---
title: CPU time per decoded 1080p frame, H.264
---
xychart-beta
  x-axis ["CPU all threads", "CPU 1 thread", "VA-API", "VA-API copied", "NVDEC", "NVDEC copied"]
  y-axis "milliseconds" 0 --> 13
  bar [10.98, 10.09, 0.79, 6.01, 0.76, 1.33]
```

- The CPU with all its threads approaches the hardware in frames per second, but it uses 4.4 cores. For one stream in a player, both are far above real time: the difference is the energy and what remains for the other programs.
- Copying the frames back divides the throughput of the Intel path by 3.9 and multiplies its CPU time by 7.6. The engine then works at a small part of its capacity.
- HEVC is faster than H.264 on both engines. The two streams are not equal: the HEVC file has a lower bitrate (8 against 12 Mbit/s).

### Encoding

| Scenario | Frames/s | CPU ms/frame | CPU cores | GPU engines | Spread |
|---|--:|--:|--:|---|--:|
| x264 veryfast | 51 | 68.7 | 3.5 | — | 10 % |
| x264 medium | 18 | 174.0 | 2.9 | — | 23 % |
| h264_vaapi | 178 | 5.7 | 1.0 | render 34 %, video 33 % | 32 % |
| h264_qsv medium | 184 | 7.1 | 1.3 | render 35 %, video 31 % | 22 % |
| h264_nvenc p4 | 199 | 3.3 | 0.7 | enc 31 %, dec 0 %, 19 W | 15 % |
| x265 fast | 5 | 302.2 | 1.4 | — | 21 % |
| hevc_vaapi | 99 | 6.6 | 0.7 | render 76 %, video 11 % | 7 % |
| hevc_nvenc p4 | 185 | 3.5 | 0.6 | enc 53 %, dec 0 %, 18 W | 2 % |
| SVT-AV1 preset 8 | 19 | 281.3 | 5.3 | — | 30 % |

```mermaid
---
title: CPU time per encoded 1080p frame
---
xychart-beta
  x-axis ["x264 veryfast", "x264 medium", "h264_vaapi", "h264_nvenc", "x265 fast", "hevc_vaapi", "hevc_nvenc", "SVT-AV1 p8"]
  y-axis "milliseconds" 0 --> 348
  bar [68.65, 174, 5.69, 3.27, 302.2, 6.58, 3.46, 281.3]
```

The raw input comes from the CPU memory in all cases, so the hardware encoders also pay for reading the file, the conversion to NV12, and the upload. The engines are not full. The fractal with noise is much more difficult than a film, which penalizes the software encoders: x265 falls to 5 frames per second. Measure with your content.

### Scaling

| Scenario | Frames/s | CPU ms/frame | CPU cores | GPU engines | Spread |
|---|--:|--:|--:|---|--:|
| scale 720p CPU bicubic | 469 | 7.7 | 3.5 | — | 26 % |
| scale 720p VA-API, with transfers | 176 | 5.7 | 1.0 | render 3 % | 16 % |
| scale 720p VA-API, inside GPU chain | 689 | 0.9 | 0.6 | render 11 %, video 87 % | 11 % |
| scale 720p CUDA, inside GPU chain | 518 | 0.6 | 0.3 | enc 0 %, dec 59 %, 22 W | 74 % |

The second row is the classic error. The GPU scales the picture, but the frame travels to the GPU and back: 176 frames per second, against 469 for the CPU alone. The scaler itself is almost idle. The same filter inside a GPU chain, **with the decoding included**, gives 689. Do not use the GPU for one isolated filter; use it for the complete chain.

### Transcoding: copies or zero-copy

| Scenario | Frames/s | CPU ms/frame | CPU cores | GPU engines | Spread |
|---|--:|--:|--:|---|--:|
| CPU only | 78 | 64.7 | 5.1 | — | 6 % |
| VA-API, frames copied twice | 168 | 8.7 | 1.5 | render 27 %, video 48 % | 2 % |
| VA-API, zero-copy | 280 | 1.6 | 0.5 | render 46 %, video 81 % | 0 % |
| NVIDIA, frames copied twice | 289 | 2.3 | 0.7 | enc 73 %, dec 46 %, 21 W | 10 % |
| NVIDIA, zero-copy | 308 | 0.9 | 0.3 | enc 74 %, dec 42 %, 22 W | 2 % |

```mermaid
---
title: Transcoding 1080p H.264 to H.264, throughput
---
xychart-beta
  x-axis ["CPU", "VA-API copies", "VA-API zero-copy", "NVIDIA copies", "NVIDIA zero-copy"]
  y-axis "frames per second" 0 --> 355
  bar [78.27, 167.9, 280.3, 289.2, 308]
```

On the integrated GPU, zero-copy gives 67 % more frames with 5.5 times less CPU time. On the discrete GPU, the throughput changes only by 6 %, because the encoder is the limit in both cases; the CPU time is still divided by 2.7.

### Several streams

| Chain | Streams | Total frames/s | Per stream | CPU cores | GPU engines | Spread |
|---|--:|--:|--:|--:|---|--:|
| VA-API, zero-copy | 1 | 246 | 246 | 0.5 | render 42 %, video 76 % | 8 % |
| VA-API, zero-copy | 2 | 436 | 218 | 0.8 | render 76 %, video 136 % | 17 % |
| VA-API, zero-copy | 4 | 424 | 106 | 0.9 | render 74 %, video 133 % | 12 % |
| VA-API, zero-copy | 8 | 439 | 55 | 0.9 | render 81 %, video 142 % | 14 % |
| NVIDIA, zero-copy | 1 | 294 | 294 | 0.3 | enc 47 %, 291 MiB | 2 % |
| NVIDIA, zero-copy | 2 | 300 | 150 | 0.4 | enc 74 %, 565 MiB | 11 % |
| NVIDIA, zero-copy | 4 | 309 | 77 | 0.5 | enc 79 %, 1245 MiB | 0 % |
| NVIDIA, zero-copy | 8 | 318 | 40 | 0.6 | enc 87 %, 2353 MiB | 2 % |
| CPU only | 1 | 122 | 122 | 7.7 | — | 13 % |
| CPU only | 2 | 144 | 72 | 10.5 | — | 6 % |
| CPU only | 4 | 176 | 44 | 12.6 | — | 4 % |
| CPU only | 8 | 158 | 20 | 11.6 | — | 19 % |

```mermaid
---
title: Total throughput with several streams, VA-API (first line) and NVIDIA (second line)
---
xychart-beta
  x-axis "streams" ["1", "2", "4", "8"]
  y-axis "frames per second" 0 --> 505
  line [246, 436, 424, 439]
  line [294, 300, 309, 318]
```

One stream does not fill the Intel GPU: it has two codec engines (their loads are added in the table, up to 200 %), and each process waits for its own frames. The total grows until the engines are full, then the streams share it. The NVIDIA GPU has one encoder engine, which one stream already keeps busy: LAB-HW-14 shows 100 % after the start. The percentages of this table are lower because they include the start of the processes. Each session costs about 290 MiB of video memory: this GPU of 4 GiB would refuse a longer list for this reason, not for the speed. With eight streams, the Intel chain gives 55 frames per second to each: enough for eight live streams at 25 or 30 Hz, but not at 60 Hz.

## Quality of hardware encoders

Speed without quality has no meaning. All encoders below received the same 240 frames and the same target of 3 Mbit/s for 1080p60.

| Encoder | Mbit/s | VMAF | PSNR Y (dB) |
|---|--:|--:|--:|
| x264 veryfast | 2.33 | 82.8 | 45.6 |
| x264 medium | 2.52 | 85.8 | 46.1 |
| h264_vaapi (Intel) | 2.65 | 84.3 | 45.7 |
| h264_nvenc p4 | 3.50 | 86.3 | 46.5 |
| x265 fast | 2.83 | 90.2 | 47.4 |
| hevc_vaapi (Intel) | 2.96 | 90.9 | 47.3 |
| hevc_nvenc p4 | 2.96 | 89.6 | 47.3 |
| SVT-AV1 preset 8 | 2.17 | 90.7 | 47.6 |

```mermaid
---
title: VMAF at a target of 3 Mbit/s
---
xychart-beta
  x-axis ["x264 veryfast", "x264 medium", "h264_vaapi", "h264_nvenc p4", "x265 fast", "hevc_vaapi", "hevc_nvenc p4", "SVT-AV1 preset 8"]
  y-axis "VMAF" 0 --> 105
  bar [82.8, 85.8, 84.3, 86.3, 90.2, 90.9, 89.6, 90.7]
```

Read the bitrate with the score: the encoders did not use the same part of the target. NVENC H.264 used 3.5 Mbit/s and x264 only 2.3 to 2.5, so its advantage in this table is not a proof of better quality. A fair comparison needs several bitrates and a BD-rate calculation. The result that remains: on this picture, the hardware encoders are in the same range as the fast software presets, and HEVC or AV1 gains more than the choice of an H.264 encoder. The picture is synthetic (`tests/accel-quality.gpu.sh`; use `INPUT=` for your own video).

> [!WARNING]
> The first version of this test gave a VMAF of 3 for all encoders. Two causes: a picture that no encoder could compress at this bitrate, and Matroska times rounded to 1 ms, which made libvmaf compare different frames. The option `-r 60` before both inputs corrects the second one. Suspect a score that is the same for everybody.

| | Software (x264, x265, SVT-AV1) | Hardware |
|---|---|---|
| Quality at a given bitrate | Best with slow presets | Similar to `veryfast` to `medium`, by generation |
| Speed | Falls with each preset | Constant, independent of the content |
| CPU | Everything it can take | Almost zero |
| Features | Complete | Fixed: B-frames, 10 bits, and 4:2:2 by generation |
| Reproducible | Same version = same stream | Changes with the driver and the GPU |
| Use | Files watched many times, archives | Live, conference, recording, many streams |

## Video latency

```mermaid
---
title: Budget of an interactive video chain at 60 Hz
---
xychart-beta
  x-axis ["Exposure", "Capture", "Encode", "Network", "Jitter buffer", "Decode", "Display"]
  y-axis "milliseconds" 0 --> 50
  bar [8, 17, 8, 10, 40, 5, 25]
```

These are typical values, not measurements. The queues and the display cost more than the codecs.

| Stage | How to measure | How to reduce |
|---|---|---|
| Capture | V4L2 timestamp (`v4l2_buffer.timestamp`) against `CLOCK_MONOTONIC` at `DQBUF` | Fewer buffers, higher frame rate |
| Decode | Time between `send_packet` and `receive_frame` | Slice threads, `-flags low_delay`, no B-frames |
| Processing | GStreamer `latency` tracer | GPU, no conversion |
| Encode | The same with `send_frame` | No look-ahead, no B-frames, `-tune zerolatency` |
| Display | `wp_presentation` feedback, DRM page-flip events | Direct scanout, smaller queue |
| End to end | A clock filmed by the camera, or a flash and a photodiode | Remove the queues first |

- **Queue depth.** Each frame that waits adds one period. Five frames at 30 Hz are 167 ms. In GStreamer, read `current-level-buffers` of each `queue`.
- **Pacing.** Measure the interval between two displayed frames. The average can be 16.7 ms with a sequence 8, 25, 8, 25 that the eye sees.
- **Dropped frames.** V4L2 gives a `sequence` number: a hole is a loss in the driver. GStreamer sends QoS messages. FFmpeg prints `drop=`.
- **Buffer starvation.** All the buffers are in a queue, and the producer has none. The rate falls suddenly to a stable lower value.

[Chapter 41](../41-low-latency-streaming/README.md) measures the complete chain over a network and reduces it step by step.

## Audio latency

The delay of an audio stage is a number of samples divided by the rate: `period × number of periods / rate`.

| Buffer | 48 kHz | Use |
|---|--:|---|
| 64 × 2 | 2.7 ms | Music, needs a tuned system |
| 256 × 2 | 10.7 ms | Conference |
| 1024 × 2 | 42.7 ms | Desktop |
| 8192 × 2 | 341 ms | Player on battery |

| Measurement | Tool | Remark |
|---|---|---|
| Delay of the driver | `snd_pcm_delay()`, `/proc/asound/card0/pcm0p/sub0/status` | Does not include the converter |
| Round trip | `jack_iodelay` with a cable from output to input | Precise to a fraction of a sample |
| Round trip, ALSA only | `alsabat --roundtriplatency` | Needs a cable or a loop |
| Quality of the loop | `alsabat -P hw:0,0 -C hw:0,0` | Sends a tone and checks its frequency |
| Load of the graph | `pw-top`: columns `WAIT`, `BUSY`, `ERR` | `ERR` counts the XRUNs |
| Quantum | `pw-metadata -n settings` | `clock.force-quantum` for a test |
| Load of JACK | `jack_cpu_load`, `jack_bufsize` | Works with PipeWire (`pw-jack`) |

`alsabat` was run on the virtual loop card (`snd-aloop`). The tone returned at 996.83 Hz for 997 Hz sent: `PASS`. The round-trip mode and `jack_iodelay` need a physical loop and were not run.

- **XRUN**: an *underrun* in playback (the application is late), an *overrun* in capture (it reads too late). Count them: `snd_pcm_status_get_state`, `ERR` in `pw-top`, or `echo 1 > /proc/asound/card0/pcm0p/sub0/xrun_debug`.
- **Drift**: two devices never have the same clock. 50 ppm is 180 ms per hour. Without resampling, the queue grows or empties. Measure the fill level over ten minutes: a slope is drift, a step is an XRUN.
- **Audio and video**: compare `pts - clock` for both streams. More than 45 ms of advance or 125 ms of delay for the audio is visible (ITU-R BT.1359).

## Scheduling latency

An audio thread with a period of 1.3 ms fails if the kernel wakes it 2 ms too late. These tools measure the kernel, not the application.

| Tool | Measures | Package |
|---|---|---|
| `cyclictest` | Delay of a periodic thread | `rt-tests` |
| `oslat` | Time stolen from a thread that never sleeps | `rt-tests` |
| `rtla timerlat` | The same split between interrupt and thread, with the culprit | `rtla` |
| `rtla osnoise` | Noise: interrupts, softirqs, other threads | `rtla` |
| `stress-ng` | Creates the load during the measurement | `stress-ng` |
| `hwlatdetect` | Firmware interruptions (SMI) | `rt-tests` |

```bash
cyclictest -q -m -p 80 -i 1000 -t 1 -D 10          # priority 80, period 1 ms, 10 seconds
stress-ng --cpu 4 --io 1 --vm 1 --vm-bytes 128M -t 60 &
rtla timerlat top -q -d 5s; rtla timerlat hist -d 5s; rtla osnoise top -q -d 5s
```

Results in the virtual machine of the laboratory (4 virtual CPUs, `PREEMPT_DYNAMIC`):

| Load | Policy | Minimum | Average | Maximum |
|---|---|--:|--:|--:|
| Idle | FIFO 80 | 7 µs | 161 µs | 5 923 µs |
| Idle | Normal | 27 µs | 215 µs | 6 718 µs |
| `stress-ng` | FIFO 80 | 4 µs | 244 µs | 15 864 µs |
| `stress-ng` | Normal | 13 µs | 247 µs | 18 065 µs |

Do not take these maxima for the quality of Linux. The host was busy, and it stops the virtual CPUs without asking: the real-time priority of the guest means nothing for the host. A physical machine shows a maximum below 100 µs with a real-time kernel and below 1 ms with a normal one, in general. The table proves another point: **never tune real-time audio inside an ordinary virtual machine**. `oslat` confirms it with a maximum of 4 912 µs.

`rtla` was installed but could not measure: the Debian kernel 6.12 has no `timerlat` and `osnoise` tracers (`Tracer timerlat not found!`). Check `/sys/kernel/tracing/available_tracers` before you plan to use it.

## Benchmark procedures

| Procedure | Command or tool | Read |
|---|---|---|
| Software decode | `bench.py --group decode` | frames/s with 1 thread and with all |
| Hardware decode | The same | Engine load: must not be zero |
| Encode | `bench.py --group encode` | frames/s **and** VMAF |
| CPU or GPU filter | `bench.py --group filter` | Transfers included or not |
| Zero-copy or copy | `bench.py --group transcode` | CPU ms per frame |
| Concurrent streams | `bench.py --group streams --streams 1 2 4 8` | Total rate; stop when the rate per stream is below real time |
| Several cameras | `v4l2-ctl --stream-mmap --stream-count=300` on each node at once | Holes in the sequence, USB bandwidth |
| High-resolution capture | `v4l2-ctl --stream-mmap` without a file | Real rate against announced rate |
| Real-time streaming | `ffmpeg -re`, 10 minutes | `speed=1.0x`, `drop=0`, stable memory |
| Power | `turbostat`, `nvidia-smi --query-gpu=power.draw`, `intel_gpu_top` | Joules per frame = watts / (frames/s) |
| Memory bandwidth | `perf stat -a -e uncore_imc_free_running/data_read/` (Intel, root) | GB/s with and without the program |

The number of real-time streams is `total frames/s / frame rate`, with a margin of 30 %. For live work, test the sum of the peaks and not the average: eight streams that start together send eight key frames together.

## Summary

- Choose the metric before the tool. For a server: CPU time per frame and streams per machine. For a conversation: latency and P99.
- The codec engines have their own counters. Read them in `intel_gpu_top`, `nvidia-smi dmon`, or fdinfo.
- Repeat, take the median, give the spread, and describe the machine.
- Verify the pictures. A process that ends with status 0 can produce wrong frames.
- Copies can cost more than the hardware saves. Measure the complete chain.
- Compare encoders at the same quality.

Laboratories: [LAB-HW-14](../../labs/LAB-HW-14/README.md) measures the CPU and the GPU engines. LAB-HW-13 compares hardware and software encoders.
