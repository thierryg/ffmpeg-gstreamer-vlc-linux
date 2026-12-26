# Hardware Acceleration in VLC

VLC decides by itself whether it uses the GPU, and it says so only in its log. A user who enables "hardware decoding" in the preferences often still decodes with the CPU. This chapter explains the decision, the options, and the ways to prove the result.

[Chapter 24](../24-hardware-acceleration-discovery/README.md) describes the interfaces (VA-API, VDPAU, NVDEC) and the discovery of the devices. The measurements were made with `tests/vlc-hw.gpu.sh`, VLC 3.0.24, and an Intel integrated GPU with the driver iHD 25.2.3.

> [!NOTE]
> **Scope of the tests.** The laboratory container has a render node but no screen. Decoding with `vaapi_drm`, transcoding, and NVENC were run. Presentation through OpenGL on a real display, Wayland, VDPAU, and embedded DRM outputs were **not** tested; they are described from the source code and the module list.

## Architecture

In VLC 3, hardware decoding is a function of the `avcodec` module. FFmpeg parses the stream, and an auxiliary module ("hw decoder") supplies the GPU surfaces.

```mermaid
---
title: Hardware decoding in VLC 3
---
flowchart LR
  B[Compressed frames]:::hw --> AV["avcodec: FFmpeg hwaccel"]:::user
  AV --> HW["hw decoder module: vaapi, vaapi_drm, vdpau_avcodec"]:::kernel
  HW --> S["GPU surface, chroma VAOP or VAO0"]:::good
  S --> GL["gl output + glconv_vaapi: no copy"]:::good
  S --> CP["SW chroma filter: copy to I420"]:::bad
  CP --> F["CPU filters, x11, encoder x264"]:::user
```

| `--avcodec-hw` | Interface | Needs | Zero copy with |
|---|---|---|---|
| `any` (default) | Tries the modules that match the video output | A window with a GPU output | `gl`, `gles2` |
| `vaapi` | VA-API with an X11 or Wayland display | X11 or Wayland | `gl` + `glconv_vaapi_x11`, `glconv_vaapi_wl` |
| `vaapi_drm` | VA-API on the render node | `/dev/dri/renderD*` | `gl` + `glconv_vaapi_drm` |
| `vdpau_avcodec` | VDPAU | X11 and a VDPAU driver | `vdpau_display`, `gl` + `glconv_vdpau` |
| `none` | CPU | — | — |

There is no NVDEC module in VLC 3. On an NVIDIA GPU, VLC uses VDPAU on X11, or the community driver `nvidia-vaapi-driver` for VA-API. VLC 4 adds an `nvdec` decoder.

## How VLC decides

```mermaid
---
title: From the option to the decoder
---
sequenceDiagram
  participant D as avcodec
  participant V as Video output
  participant H as hw decoder module
  D->>D: the codec and profile have a hwaccel for this GPU API?
  D->>V: create a window for the opaque chroma
  V-->>D: window: X11, Wayland, or none
  D->>H: Open(window)
  alt accepted
    H-->>D: surfaces
    Note over D,H: log: Using ... for hardware decoding
  else refused
    H-->>D: error
    D->>D: next pixel format, finally the CPU
    Note over D,H: no error for the user
  end
```

The consequence of this sequence is important: **the decision depends on the video output**, not only on the GPU.

| Command | Decoder used in our test | Reason |
|---|---|---|
| `--avcodec-hw=any --vout=vdummy` | CPU | No window |
| `--avcodec-hw=any --vout=xcb_x11` in Xvfb | CPU | The virtual X server has no GPU |
| `--avcodec-hw=vaapi_drm --vout=yuv` | GPU | The render node needs no window |
| `--avcodec-hw=vaapi_drm --sout ...` | GPU | Same |

> [!TIP]
> On a server, or in a container, `any` silently selects the CPU. Write `--avcodec-hw=vaapi_drm` explicitly.

### Choose the GPU

VLC 3 has no option for the DRM device: it uses the first render node that works. On a machine with two GPUs:

- In a container, expose only one device: `docker run --device /dev/dri/renderD128`.
- With VA-API, `LIBVA_DRIVER_NAME=iHD` forces the driver, thus indirectly the GPU.
- For the display with PRIME, `DRI_PRIME=1` selects the second GPU for OpenGL. The decoder must be on the same GPU, otherwise each frame is copied.

## Prove that the GPU works

Three independent proofs exist. Use at least two.

### The log of VLC

```bash
cvlc -vv --no-color --avcodec-hw=vaapi_drm --vout=yuv --yuv-file=/dev/null \
     in.mp4 vlc://quit 2>&1 |
  grep -E 'for hardware decoding|hw decoder module|vout display module|SW chroma|glconv'
```

| Line | Conclusion |
|---|---|
| `Using Intel iHD driver ... for hardware decoding` | The GPU decodes |
| `using hw decoder module "vaapi_drm"` | Same; name of the module |
| `no hw decoder modules matched` | CPU |
| `Using SW chroma filter for 1280x720 VAOP -> I420` | The GPU decodes, but **each frame is copied** to the CPU |
| `using glconv module "glconv_vaapi_drm"` | Zero-copy presentation |
| `using vout display module "xcb_x11"` | Presentation without GPU |

### The kernel and the GPU tools

```bash
sudo intel_gpu_top                                   # Intel: the "Video" engine must be busy
nvidia-smi dmon -s u                                 # NVIDIA: column dec
grep -H drm-engine /proc/$(pgrep -n vlc)/fdinfo/* 2>/dev/null       # all drivers, no root
```

`drm-engine-video` increases when this process uses the video engine. It proves that the work belongs to VLC and not to the browser.

### The CPU time

1080p at 60 frames/s, 5 seconds, user and system time of the process. The machine was shared with other work, therefore a range is given.

| File | Decoder | Output | CPU time |
|---|---|---|--:|
| H.264, 8 bits | CPU | `yuv` | 2.4–2.8 s |
| H.264, 8 bits | `vaapi_drm` | `yuv`, with copy | 1.1–1.3 s |
| HEVC, 10 bits | CPU | `yuv` | 3.6–4.9 s |
| HEVC, 10 bits | `vaapi_drm` | `yuv`, with copy | 2.8–4.5 s |

```mermaid
---
title: CPU time to decode 5 s of 1080p60, first run
---
xychart-beta
  x-axis ["H.264 CPU", "H.264 VA-API", "HEVC10 CPU", "HEVC10 VA-API"]
  y-axis "CPU seconds" 0 --> 6
  bar [2.80, 1.25, 4.85, 4.51]
```

The gain is small for HEVC 10 bits, because the output needs system memory: copying from the GPU and converting 10 bits to 8 bits cost as much as the decoding. Hardware decoding is efficient only when the **whole path** remains in the GPU.

## Video outputs

| `--vout` | Display | GPU surfaces | Use |
|---|---|---|---|
| `gl` (OpenGL) | X11, Wayland (`egl_wl`) | Yes, through `glconv_*` | Default choice |
| `gles2` | Same, embedded GPUs | Yes | Arm boards |
| `vdpau_display` | X11 | VDPAU | Old NVIDIA and AMD systems |
| `xcb_xv` | X11 | No | Scaling by the display hardware |
| `xcb_x11`, `wl_shm` | X11, Wayland | No | Fallback, remote sessions |
| `mmal_vout`, DRM outputs | No desktop | Raspberry Pi packages only | Kiosk |
| `vdummy`, `yuv`, `vmem` | None | No | Tests, LibVLC callbacks |

VLC 3 has no general DRM/KMS output in the Debian package. For a screen without a compositor, use GStreamer `kmssink`, `mpv --gpu-context=drm`, or a minimal compositor such as `cage` with VLC inside.

> [!WARNING]
> `--vout=gl` on a machine without a GPU works, with the software renderer llvmpipe. It used 17 to 18 s of CPU for 5 s of video in our test, 6 times more than the simple `yuv` output. Check `glxinfo -B` or `eglinfo -B`: the renderer must not be `llvmpipe`.

Filters also decide the path. A CPU filter (`--video-filter=adjust`, subtitles burnt in a transcode, or the module of [Chapter 15](../15-vlc-programming/README.md)) forces the copy. The VA-API filters of VLC (`deinterlace` with VPP, `adjust`, `sharpen`) keep the surfaces in the GPU when they are available.

## Audio outputs and devices

The same principle applies to the sound: enumerate, select, verify.

| Task | Command line | LibVLC |
|---|---|---|
| List of the outputs | `vlc --list` | `libvlc_audio_output_list_get()` |
| Choose the output | `--aout=alsa` | `libvlc_audio_output_set()` |
| List of the devices | `aplay -L`, `pactl list short sinks` | `libvlc_audio_output_device_list_get()`, `_device_enum()` |
| Choose the device | `--alsa-audio-device=hw:CARD=PCH,DEV=0` | `libvlc_audio_output_device_set()` |
| Pass-through (AC-3, DTS) | `--spdif` | `:spdif` |
| Verify | `/proc/asound/card*/pcm*p/sub0/hw_params` | Event `MediaPlayerAudioDevice` |

[Chapter 14](../14-libvlc-api/README.md#audio) contains the program that lists the devices.

## Transcode with the GPU

```bash
# VA-API decoding, CPU encoding
cvlc --avcodec-hw=vaapi_drm in.mp4 --sout "#transcode{vcodec=h264,venc=x264{preset=ultrafast},\
vb=4000,scale=0.5}:std{access=file,mux=mp4,dst=out.mp4}" vlc://quit

# CPU decoding, NVENC encoding through the avcodec module
cvlc in.mp4 --sout "#transcode{vcodec=h264,venc=avcodec{codec=h264_nvenc},vb=4000}\
:std{access=file,mux=mp4,dst=out.mp4}" vlc://quit
```

Both were run. NVENC produced 297 of 300 frames at 1920×1080. `venc=avcodec{codec=...}` gives access to any FFmpeg encoder that accepts frames in **system memory**. The VA-API encoders do not, and cannot be used in this way. For a full-GPU transcode, use `ffmpeg` ([Chapter 25](../25-ffmpeg-hardware-acceleration/README.md)) or GStreamer.

## LibVLC

### Enable and select

```c
libvlc_media_add_option(media, ":avcodec-hw=vaapi_drm");     /* works */
/* const char *args[] = { "--avcodec-hw=vaapi_drm" };           ignored by the media player */
```

> [!IMPORTANT]
> In LibVLC 3, the media player object has its own `avcodec-hw` variable, which hides the option given to `libvlc_new()`. The log showed `looking for hw decoder module matching "any"` although the instance had `--avcodec-hw=vaapi_drm`. Use a **media option**, before `play()`.

### Diagnose at run time

LibVLC 3 has no function that answers "is the hardware decoder active?". The log is the only source:

```c file=examples/vlc/c/vlc_log.c tag=callback
struct filter { const char *module; int level; int hw; char decoder[256]; };

static void log_cb(void *data, int level, const libvlc_log_t *ctx, const char *fmt, va_list ap)
{
    struct filter *f = data;
    const char *module, *file; unsigned line;
    char msg[1024], esc[2048], *e = esc;
    struct timespec ts;

    libvlc_log_get_context(ctx, &module, &file, &line);
    vsnprintf(msg, sizeof msg, fmt, ap);
    /* Evidence of hardware decoding, for the application itself */
    if (module && !strncmp(module, "avcodec", 7) && strstr(msg, "for hardware decoding")) {
        f->hw = 1;
        snprintf(f->decoder, sizeof f->decoder, "%.255s", msg);
    }
    if (level < f->level || (f->module && (!module || !strstr(module, f->module))))
        return;
    for (const char *p = msg; *p && e < esc + sizeof esc - 7; p++) {
        if (*p == '"' || *p == '\\') { *e++ = '\\'; *e++ = *p; }
        else if ((unsigned char)*p < 32) e += sprintf(e, "\\u%04x", (unsigned char)*p);
        else *e++ = *p;
    }
    *e = 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);        /* same clock as dmesg and journald */
    flockfile(stdout);                          /* the callback runs in many threads */
    printf("{\"mono\":%ld.%06ld,\"level\":%d,\"module\":\"%s\",\"msg\":\"%s\"}\n",
           (long)ts.tv_sec, ts.tv_nsec / 1000, level, module ? module : "", esc);
    funlockfile(stdout);
}
```

```c file=examples/vlc/c/vlc_log.c tag=hw
    /* LibVLC 3: the media player hides the instance option --avcodec-hw. Use a media option. */
    libvlc_media_add_option(m, hw);             /* ":avcodec-hw=vaapi_drm" */
```

```text
hardware decoding: yes, Using Intel iHD driver for Intel(R) Gen Graphics - 25.2.3 () for
hardware decoding
```

A robust player combines this callback with events and statistics:

```mermaid
---
title: A player that falls back by itself
---
stateDiagram-v2
  [*] --> TryGPU : media option avcodec-hw=any
  TryGPU --> GPU : log says hardware decoding
  TryGPU --> CPU : no such line after the first picture
  GPU --> Retry : EncounteredError, or many lost pictures
  Retry --> CPU : stop(), option avcodec-hw=none, play()
  CPU --> [*]
  GPU --> [*]
```

Record the result in the telemetry of the application: driver, codec, profile, and decision. A driver update can change it on thousands of machines.

| Information | Source |
|---|---|
| Decoder in use | Log callback |
| Lost and late pictures | `libvlc_media_get_stats()`: `i_lost_pictures` |
| Codec and size | `libvlc_media_tracks_get()` |
| Changes of the audio device | Events `MediaPlayerAudioDevice`, `MediaPlayerAudioVolume` |
| Reason of an error | Log callback; `libvlc_errmsg()` is often empty |

With the video callbacks (`libvlc_video_set_callbacks()`), hardware decoding always includes a copy to system memory. Only LibVLC 4 can draw directly in the GPU context of the application.

## Problems and solutions

| Symptom | Check | Solution |
|---|---|---|
| CPU use is the same with and without the option | Log: `hw decoder` | Explicit module; driver package (`intel-media-va-driver`, `mesa-va-drivers`) |
| `vainfo` works, VLC uses the CPU | Codec profile: `ffprobe -show_streams` | H.264 High 10 and 4:2:2 have no decoder in most GPUs |
| Works in the terminal, not in a service | `id`: group `render` | `SupplementaryGroups=render` |
| Green or corrupted picture | `--avcodec-hw=none` corrects it? | Update the driver; report with the file |
| Black window on Wayland | `QT_QPA_PLATFORM` | `xcb` for VLC 3 |
| High CPU although the GPU decodes | `SW chroma filter`, `llvmpipe` | `--vout=gl` with a real GPU, no CPU filter |
| Flatpak or Snap version does not see the GPU | `flatpak info --show-permissions` | Permission `--device=dri`, matching GL extension |

## Summary

- `any` depends on the window; `vaapi_drm` needs only the render node.
- Failure is silent. Prove the use of the GPU with the log, the engine counters, and the CPU time.
- "SW chroma filter" means a hidden copy, which can cancel the gain.
- LibVLC 3: use the media option, and detect the decoder in the log callback.
- For GPU transcoding, prefer FFmpeg or GStreamer.
