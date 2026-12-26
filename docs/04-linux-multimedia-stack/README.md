# The Linux Multimedia Stack

The frameworks do not talk to the hardware. They talk to kernel interfaces, directly or through a service. When something fails, knowing the layer is half of the diagnosis.

## The layers

```mermaid
---
title: Linux multimedia stack, from application to hardware
---
flowchart TB
  APP[Application, FFmpeg, GStreamer, VLC]:::user
  subgraph US[User-space services and libraries]
    PW[PipeWire and WirePlumber]:::user
    AL[alsa-lib]:::user
    LC[libcamera]:::user
    LV[libva, NVENC, libvpl]:::user
    ME[Mesa: OpenGL, Vulkan]:::user
    WL[Wayland compositor or X server]:::user
  end
  subgraph KS[Kernel subsystems]
    KA[ALSA: PCM, control]:::kernel
    KV[V4L2: capture, M2M codecs]:::kernel
    KM[Media Controller]:::kernel
    KD[DRM: render nodes, KMS]:::kernel
    DB[DMA-BUF: shared buffers]:::good
  end
  subgraph HW[Hardware]
    HA[Audio codec, USB audio]:::hw
    HC[Camera, ISP, capture card]:::hw
    HG[GPU: 3D, codec engines]:::hw
    HD[Display engine]:::hw
  end
  APP --> PW
  APP --> AL
  APP --> LC
  APP --> LV
  APP --> ME
  APP --> WL
  PW --> KA
  PW --> KV
  AL --> KA
  LC --> KM
  LC --> KV
  LV --> KD
  ME --> KD
  WL --> KD
  KA --> HA
  KV --> HC
  KM --> HC
  KD --> HG
  KD --> HD
  KV --- DB
  DB --- KD
```

| Domain | Kernel interface | Device nodes | Library | Command-line tools |
|---|---|---|---|---|
| Sound | ALSA | `/dev/snd/pcmC*`, `controlC*` | alsa-lib, libpipewire | `aplay`, `arecord`, `amixer`, `pw-top`, `wpctl` |
| Simple cameras | V4L2 | `/dev/video*` | direct ioctl, libv4l | `v4l2-ctl` |
| Complex cameras | Media Controller + V4L2 subdevices | `/dev/media*`, `/dev/v4l-subdev*` | libcamera | `media-ctl`, `cam` |
| SoC codecs | V4L2 M2M, stateful or stateless | `/dev/video*`, `/dev/media*` | direct ioctl | `v4l2-ctl` |
| GPU work and codecs | DRM render nodes | `/dev/dri/renderD*`, `/dev/nvidia*` | libva, libvpl, CUDA, Vulkan | `vainfo`, `nvidia-smi`, `vulkaninfo` |
| Display | DRM/KMS | `/dev/dri/card*` | libdrm, a compositor | `drm_info`, `modetest`, `wayland-info` |
| Buffer sharing | DMA-BUF | file descriptors only; `/dev/dma_heap/*`, `/dev/udmabuf` | all of the above | `/sys/kernel/debug/dma_buf/bufinfo` |

## Audio path

```mermaid
---
title: From an application to the sound card with PipeWire
---
sequenceDiagram
  participant A as Application
  participant P as PipeWire daemon
  participant W as WirePlumber
  participant K as ALSA kernel
  participant H as Sound card
  A->>P: create a stream node, 48 kHz stereo
  P->>W: registry event: new node
  W->>P: link the ports to the default sink
  P->>K: snd_pcm_open(hw:0), hw_params, sw_params
  loop each quantum, for example 1024 frames
    P->>A: process(): fill this buffer
    A-->>P: samples
    P->>P: mix, volume, resample
    P->>K: mmap write, commit
    K->>H: DMA
  end
```

Four ways exist to play sound from an application. All of them finish in ALSA.

| API used by the application | Implementation on a current desktop | Latency |
|---|---|---|
| PipeWire native (`pw_stream`) | PipeWire | Low to medium, negotiated |
| PulseAudio (`libpulse`) | `pipewire-pulse`, or the old daemon | Medium |
| JACK (`libjack`) | `pw-jack`, or `jackd` | Low, fixed |
| ALSA (`default`) | The `pipewire` or `pulse` plug-in of alsa-lib | Medium |
| ALSA (`hw:0,0`) | Direct access, exclusive | Lowest |

## Video capture path

A USB webcam is a complete camera: the kernel shows one `/dev/video*` node that produces finished images. A MIPI camera of a laptop or an embedded board is only a sensor: the kernel shows a **graph** of components, and software must configure all of them and run the image algorithms. libcamera does this work.

```mermaid
---
title: Two kinds of cameras
---
flowchart LR
  subgraph U[USB Video Class camera]
    U1[Sensor + ISP + encoder in the camera]:::hw --> U2[uvcvideo]:::kernel --> U3["/dev/video0: YUYV, MJPEG"]:::good
  end
  subgraph M[MIPI CSI-2 camera]
    M1[Raw sensor]:::hw --> M2[CSI-2 receiver]:::kernel --> M3[ISP]:::kernel --> M4[several /dev/video nodes]:::kernel --> M5[libcamera: exposure, white balance]:::user --> M6[Finished image]:::good
  end
```

On a Wayland desktop, screens and, more and more, cameras are not opened directly. The application asks the **XDG desktop portal**, the user accepts, and the application receives a PipeWire node.

```mermaid
---
title: Screen capture under Wayland
---
sequenceDiagram
  participant A as Application
  participant P as xdg-desktop-portal
  participant U as User
  participant C as Compositor
  participant W as PipeWire
  A->>P: ScreenCast.CreateSession, SelectSources, Start
  P->>U: which screen or window?
  U-->>P: screen 1
  P->>C: start the capture
  C->>W: publish a video node
  P-->>A: node id, file descriptor of PipeWire
  A->>W: pw_stream_connect(node)
  loop each new image
    C->>W: DMA-BUF or shared memory
    W->>A: process()
  end
```

FFmpeg has no portal client: `x11grab` works only with X11, and `kmsgrab` needs `CAP_SYS_ADMIN`. GStreamer uses `pipewiresrc fd=... path=...` after the portal dialog.

## Hardware codec path

```mermaid
---
title: Ways to reach a codec engine
---
flowchart TB
  F[FFmpeg, GStreamer, VLC]:::user
  F --> VA[libva]:::user
  F --> NV[NVENC and NVDEC libraries]:::user
  F --> QS[libvpl]:::user
  F --> VK[Vulkan Video]:::user
  F --> V4[V4L2 M2M, direct]:::user
  VA --> D1[Media driver: iHD, i965, radeonsi]:::user
  QS --> D1
  VK --> D2[Mesa ANV, RADV, or NVIDIA]:::user
  D1 --> K1[i915, xe, amdgpu]:::kernel
  D2 --> K1
  D2 --> K2
  NV --> K2[nvidia]:::kernel
  V4 --> K3[SoC driver: hantro, rkvdec, venus]:::kernel
  K1 --> H1[Intel, AMD codec engine]:::hw
  K2 --> H2[NVIDIA codec engine]:::hw
  K3 --> H3[SoC codec engine]:::hw
```

The user-space driver is the part that people forget. A kernel driver that works and an application built with VA-API are not enough: without the package of the media driver (`intel-media-va-driver`, `mesa-va-drivers`), nothing is accelerated. [Chapter 24](../24-hardware-acceleration-discovery/README.md) builds the complete checklist.

## Display path

| Route | Used by | Copies |
|---|---|---|
| Shared memory to the compositor | Software decoders, simple applications | 1 to 2 |
| OpenGL or Vulkan texture | `glimagesink`, `mpv`, VLC `gl` | 1 upload, or 0 with DMA-BUF import |
| DMA-BUF to the compositor (`linux-dmabuf`) | `waylandsink`, `dmabuf-wayland` of mpv | 0 |
| DRM/KMS plane, without compositor | `kmssink`, kiosks, set-top boxes | 0 |

The compositor can place a DMA-BUF directly on a hardware plane (*direct scanout*). The GPU then has no work, which is important for the battery life.

## The kernel sources

| Directory | Content |
|---|---|
| `sound/` | ALSA core, HDA, USB audio, ASoC for embedded systems |
| `drivers/media/` | V4L2 core, `usb/uvc`, `i2c` sensors, `platform` SoC, `test-drivers` |
| `drivers/gpu/drm/` | GPU and display drivers |
| `drivers/dma-buf/` | Buffer sharing and fences |
| `Documentation/userspace-api/media/`, `Documentation/sound/` | Reference documentation of the interfaces |

## A short history

```mermaid
---
title: Milestones of Linux multimedia
---
timeline
  1998 : ALSA project starts
  1999 : Video4Linux2 is designed; GStreamer project starts
  2000 : FFmpeg is published by Fabrice Bellard
  2001 : VLC is released under the GPL; GStreamer 0.1
  2002 : V4L2 and ALSA enter kernel 2.5
  2004 : PulseAudio; x264
  2007 : VA-API is published by Intel
  2008 : uvcvideo enters kernel 2.6.26
  2011 : Media Controller (2.6.39); LibVLC moves to the LGPL
  2012 : DMA-BUF (3.3); GStreamer 1.0
  2015 : FFmpeg 2.6 adds NVENC; first work on PipeWire (as Pinos)
  2018 : libcamera is announced; AV1 1.0
  2021 : PipeWire replaces PulseAudio in Fedora 34; stateless codecs become stable in V4L2
  2023 : PipeWire 1.0; Vulkan Video in FFmpeg 6.1
  2025 : FFmpeg 8.0: Whisper, Vulkan compute codecs
  2026 : GStreamer 1.28; FFmpeg 9
```

## Find what is running on this machine

```bash
pactl info | grep 'Server Name'            # PipeWire or PulseAudio
echo "$XDG_SESSION_TYPE"                    # wayland or x11
ls -l /dev/snd /dev/video* /dev/dri 2>&1   # device nodes
for d in /sys/class/drm/renderD*/device/driver; do readlink -f "$d"; done   # GPU drivers
ffmpeg -hide_banner -hwaccels               # what FFmpeg was built with, not what works
gst-inspect-1.0 | tail -1                   # number of plug-ins and features
```

## Summary

- Audio ends in ALSA, capture in V4L2 or libcamera, codecs and display in DRM.
- Between them, a service decides the routing: WirePlumber for sound, the compositor and the portal for images.
- DMA-BUF is the common currency that makes zero-copy chains possible.
- For a hardware codec, check four layers: kernel driver, user-space driver, library, framework.
