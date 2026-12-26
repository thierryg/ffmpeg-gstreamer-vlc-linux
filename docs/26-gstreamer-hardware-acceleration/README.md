# GStreamer Hardware Acceleration

In GStreamer, the hardware is used by elements like the others. The difference is in the caps: they say **where** the pictures are. If you read the memory features of the caps, you know if a chain is efficient. [Chapter 24](../24-hardware-acceleration-discovery/README.md) finds the devices and the drivers; this one builds the pipelines.

All the tests ran on a laptop with an Intel Iris Xe (Raptor Lake-P, driver iHD 25.2.3) and an NVIDIA RTX A500 (driver 580), with GStreamer 1.26.2.

## The families of plug-ins

| | `va` | `vaapi` (old) | `nvcodec` | `qsv` | `v4l2` | `vulkan` |
|---|---|---|---|---|---|---|
| Hardware | Intel, AMD (Mesa) | Intel, AMD | NVIDIA | Intel | ARM SoCs, some USB and PCI devices | All, with a recent driver |
| Interface | libva | libva | NVDEC, NVENC, CUDA | oneVPL, on libva | Kernel, `/dev/video*` | Vulkan Video |
| Elements | `vah264dec`, `vah264enc`, `vapostproc`, `vacompositor` | `vaapih264dec`, `vaapisink` | `nvh264dec`, `nvh264enc`, `cudaupload` | `qsvh264dec`, `qsvh264enc` | `v4l2h264dec`, `v4l2slh264dec`, `v4l2convert` | `vulkanh264dec`, `vulkanupload` |
| Memory | VAMemory, DMA-BUF | VASurface | CUDAMemory, GLMemory | VAMemory for encoders | DMA-BUF, mmap | VulkanImage |
| Rank of the decoders in 1.26 | 257 | Lower than `va` | 257 | 64 | 257 when present | Not in our build |
| Rank of the encoders | **0** | 0 | 257 | **0** | 257 | No encoder in 1.26 |
| State | Maintained, recommended | Removed in 1.28; absent in the laboratory | Maintained | Maintained | Maintained | Growing |
| Tested here | Yes | No | Yes | Yes | Capture only | Conversion only |

> [!NOTE]
> The names changed with the API. An article that speaks about `vaapih264enc`, `nvh264sldec`, or `omxh264enc` is old. For Intel, use `va` first; `qsv` is useful for functions that libva does not show, and it uses the same circuits. On NVIDIA Jetson boards, the elements `nvv4l2h264enc` and `nvarguscamerasrc` come from NVIDIA, not from the GStreamer project.

```mermaid
---
title: From an element to the circuit
---
flowchart TB
  subgraph G[GStreamer elements]
    VA["va: vah264enc"]:::user
    QS["qsv: qsvh264enc"]:::user
    NV["nvcodec: nvh264enc"]:::user
    V4["v4l2: v4l2h264enc"]:::user
  end
  VA --> LV[libva]:::user --> DRI["iHD, i965, or radeonsi driver"]:::user
  QS --> VPL[libvpl and the GPU runtime]:::user --> LV
  NV --> CU[libnvidia-encode, libcuda]:::user
  V4 --> VD["/dev/video11"]:::kernel
  DRI --> RN["/dev/dri/renderD128: i915, xe, amdgpu"]:::kernel
  CU --> NK["/dev/nvidia0: nvidia"]:::kernel
  RN --> H1[Media engine of the GPU]:::hw
  NK --> H2[NVENC and NVDEC engines]:::hw
  VD --> H3[Codec block of the SoC]:::hw
```

## Discover what really works

There are four levels of proof, and only the last one is a proof.

| Level | Command | What it says |
|---|---|---|
| 1 | `gst-inspect-1.0 va` | The plug-in is installed and the driver was opened |
| 2 | `gst-inspect-1.0 --types=Codec/Hardware` | The driver declares these codecs |
| 3 | `gst-inspect-1.0 vah265enc` | Declared formats, profiles, sizes, memories |
| 4 | A real run with your size and your format | It works |

```bash
gst-inspect-1.0 --types=Decoder/Hardware
gst-inspect-1.0 --types=Encoder/Hardware
gst-inspect-1.0 vah264enc | grep -A20 'SINK template'
gst-inspect-1.0 vah264enc | grep -A3 device-path          # which GPU
gst-inspect-1.0 -b                                        # plug-ins that could not be loaded
```

The `va` and `nvcodec` plug-ins create their elements when the registry is built, from what the driver answers. The same command gives a different list on each machine. After a change of driver, delete the registry.

With several GPUs, the first has the simple name, and the others have the device in their name, for example `varenderD129h264enc` and `nvh264device1enc`. The names and the properties `device-path` and `cuda-device-id` are the way to select a GPU. `nvautogpuh264enc` chooses one itself.

### A program that proves

`gst-hwprobe.py` reads the templates of all the hardware codecs, then runs each one on a real stream.

```python file=examples/hardware-acceleration/gst-hwprobe.py tag=describe
def describe(factory):
    """Codec, memory types and size limits, read from the pad templates of the driver."""
    enc = "Encoder" in factory.get_metadata("klass")
    coded = template(factory, Gst.PadDirection.SRC if enc else Gst.PadDirection.SINK)
    raw = template(factory, Gst.PadDirection.SINK if enc else Gst.PadDirection.SRC)
    info = {"element": factory.get_name(), "rank": factory.get_rank(),
            "role": "encode" if enc else "decode", "codec": "?",
            "profiles": [], "memory": [], "max_width": None}
    text = coded.to_string() if coded else ""   # the same in all versions of the binding
    if text:
        name = re.match(r"[\w/-]+", text)[0]
        info["codec"] = CODEC.get(name, name)
        if name == "video/mpeg":
            info["codec"] = "mpeg" + re.search(r"mpegversion=\(int\)(?:\{ )?(\d)", text)[1]
        m = re.search(r"profile=\(string\)(\{[^}]*\}|[\w-]+)", text)
        info["profiles"] = re.findall(r"[a-z][\w.:-]*", m[1].replace("(string)", "")) if m else []
        m = re.search(r"width=\(int\)\[ (\d+), (\d+) \]", text)
        info["max_width"] = int(m[2]) if m else None
    for i in range(raw.get_size() if raw else 0):
        f = raw.get_features(i).to_string().replace("memory:", "")
        if f not in info["memory"]:
            info["memory"].append(f)
    return info
```

```python file=examples/hardware-acceleration/gst-hwprobe.py tag=test
def run(description, timeout=15):
    """Run a pipeline to its end. Returns (frames, caps of the sink, error text)."""
    try:
        p = Gst.parse_launch(description)
    except Exception as e:      # GLib.Error: an element does not exist
        return 0, None, str(e)
    n = [0]
    pad = p.get_by_name("out").get_static_pad("sink")
    pad.add_probe(Gst.PadProbeType.BUFFER, lambda *_: (n.__setitem__(0, n[0] + 1),
                                                       Gst.PadProbeReturn.OK)[1])
    p.set_state(Gst.State.PLAYING)
    m = p.get_bus().timed_pop_filtered(timeout * Gst.SECOND,
                                       Gst.MessageType.EOS | Gst.MessageType.ERROR)
    caps = pad.get_current_caps()
    err = None
    if m is None:
        err = "timeout"
    elif m.type == Gst.MessageType.ERROR:
        err = m.parse_error()[0].message
    p.set_state(Gst.State.NULL)
    return n[0], caps, err


def test(info):
    e, codec, n = info["element"], info["codec"], 30
    size = "width=1280,height=720"
    src = f"videotestsrc num-buffers={n} ! video/x-raw,{size},framerate=30/1"
    parse = PARSE.get(codec)
    parse = f" ! {parse}" if parse else ""
    if info["role"] == "encode":    # hardware encoder, software decoder: real output
        desc = f"{src} ! videoconvert ! {e}{parse} ! {SW_DEC.get(codec, 'x')} ! fakesink name=out"
    else:
        sample = f"{TMP}/{codec}.mkv"
        if codec in SW_ENC and not os.path.exists(sample):      # one software encode per codec
            run(f"{src},format=I420 ! {SW_ENC[codec]}{parse} ! matroskamux ! filesink name=out"
                f" location={sample}")
        desc = f"filesrc location={sample} ! matroskademux{parse} ! {e} ! fakesink name=out"
    frames, caps, err = run(desc)
    if (err or frames < n * 0.8) and info["role"] == "encode":    # again, with the format imposed
        frames, caps, err2 = run(desc.replace(size, size + ",format=NV12"))
        info["note"] = "only with format=NV12" if not err2 and frames >= n * 0.8 else ""
        err = err2
    info["works"] = frames >= n * 0.8 and not err
    info["output"] = caps.to_string()[:60] if caps else None
    info["error"] = err
    return info
```

```text
$ python3 gst-hwprobe.py
element             role    codec   rank     max works  memory / error
nvav1dec            decode  av1      257    8192 yes    CUDAMemory, GLMemory, SystemMemory
vaav1dec            decode  av1      257   16384 yes    VAMemory, DMABuf, SystemMemory
vah264dec           decode  h264     257    8192 yes    VAMemory, DMABuf, SystemMemory
qsvh264dec          decode  h264      64    8192 yes    SystemMemory
qsvjpegdec          decode  jpeg     128   16384 NO     Internal data stream error.
nvh264enc           encode  h264     257    4096 yes    CUDAMemory, GLMemory, SystemMemory
vah264enc           encode  h264       0    4096 yes    VAMemory, DMABuf, SystemMemory
vah264lpenc         encode  h264       0    4096 yes    VAMemory, DMABuf, SystemMemory
vah265enc           encode  h265       0   16384 yes    VAMemory, DMABuf, SystemMemory
qsvh265enc          encode  h265       0   16384 yes    VAMemory, SystemMemory
vajpegenc           encode  jpeg       0   16384 yes    only with format=NV12
vavp9lpenc          encode  vp9        0    8192 yes    only with format=NV12
33 hardware codecs listed, 32 work
```

Three results justify the test. `qsvjpegdec` is declared but gives an error with our file. Two encoders fail when the format is negotiated freely, and work with `NV12`. And neither GPU has an AV1 **encoder**: `gst-inspect-1.0` shows no such element, although both decode AV1.

## Memory types in the caps

```mermaid
---
title: Memory types and the elements that connect them
---
flowchart LR
  SYS[System memory]:::kernel
  VAM["memory:VAMemory"]:::hw
  DMA["memory:DMABuf"]:::good
  CUD["memory:CUDAMemory"]:::hw
  GLM["memory:GLMemory"]:::hw
  VKM["memory:VulkanImage"]:::hw
  SYS <-->|vapostproc: copy| VAM
  VAM <-->|vapostproc: no copy| DMA
  SYS <-->|cudaupload, cudadownload: copy| CUD
  CUD <-->|"cudaupload, gldownload: GPU copy"| GLM
  SYS <-->|glupload, gldownload: copy| GLM
  DMA -->|glupload: no copy| GLM
  SYS <-->|vulkanupload, vulkandownload: copy| VKM
```

| Feature | Produced by | Consumed by | Formats |
|---|---|---|---|
| None (system) | All the software elements; all the hardware decoders also offer it | Everything | All |
| `memory:VAMemory` | `va*dec`, `vapostproc`, `vacompositor` | `va*enc`, `qsv*enc`, `vapostproc` | NV12, P010, and others |
| `memory:DMABuf` | `v4l2src io-mode=dmabuf`, `va*dec`, `vapostproc`, `pipewiresrc`, `libcamerasrc` | `glupload`, `waylandsink`, `va*enc`, `vapostproc` | `DMA_DRM` with a modifier |
| `memory:CUDAMemory` | `nv*dec`, `cudaupload` | `nv*enc`, `cudadownload`, `cudaconvertscale` | NV12, P010, RGBA |
| `memory:GLMemory` | `glupload`, all `gl*` | `glimagesink`, `nv*enc`, `gtk4paintablesink` | RGBA inside, others at the borders |

The danger is the first line: a hardware decoder accepts to download its pictures when the next element wants system memory. **The pipeline works, and it is slow.** Two methods prevent this:

- Write the feature in a caps filter: `"video/x-raw(memory:VAMemory)"`. If the chain is broken, the pipeline fails, instead of copying in silence.
- Read the caps with `-v`, or with the DOT graph.

```text
$ gst-launch-1.0 -v filesrc location=in.mp4 ! qtdemux ! h264parse ! vah264dec ! vapostproc \
      ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc ! fakesink
GstVaH264Dec:vah264dec0.GstPad:src: caps = video/x-raw(memory:VAMemory), format=NV12, ...1920x1080
GstVaPostProc:vapostproc0.GstPad:src: caps = video/x-raw(memory:VAMemory), width=1280, height=720
GstVaH264Enc:vah264enc0.GstPad:sink: caps = video/x-raw(memory:VAMemory), width=1280, height=720
```

DMA-BUF caps since version 1.24 have the form `video/x-raw(memory:DMABuf),format=DMA_DRM,drm-format=NV12:0x0100000000000002`. The number is the **modifier**: the tiling of the picture. Two elements can exchange a buffer only if both know the same one. [Chapter 28](../28-zero-copy-and-memory-management/README.md) explains the modifiers.

## Measures

The test transcodes 600 frames of 1080p. The CPU time counts all the cores: 33 ms per frame is one complete core at 30 frames per second.

| Pipeline | Frames per second | CPU per frame |
|---|---|---|
| Software: `avdec_h264`, `videoscale`, `x264enc` veryfast, 720p | 202 | 13.0 ms |
| VA-API, everything in VAMemory, 720p | **651** | **0.9 ms** |
| VA-API, but scaling in system memory | 223 | 3.7 ms |
| NVIDIA H.264 to H.265 in CUDAMemory, 1080p | 170 | 1.9 ms |
| NVIDIA, through system memory | 144 | 4.3 ms |
| Quick Sync H.264 to H.265, 1080p | 165 | 7.2 ms |
| VA-API, H.264 to H.265 with DMA-BUF caps, 1080p | 137 | 1.9 ms |
| VA-API, two outputs, 720p and 360p | 375 | 3.0 ms |
| Decoding only, software | 713 | 2.9 ms |
| Decoding only, VA-API | 1,128 | 0.3 ms |
| Decoding only, NVIDIA | 230 | 1.6 ms |

```mermaid
---
title: CPU time per frame, 1080p to 720p, in milliseconds
---
xychart-beta
  x-axis ["Software", "VA with CPU scaling", "VA in GPU memory"]
  y-axis "ms per frame" 0 --> 14
  bar [13.0, 3.7, 0.9]
```

- One `videoscale` in the middle divides the speed by three and multiplies the CPU time by four.
- The NVIDIA numbers include about two seconds of start: the GPU sleeps, and CUDA initializes. For short jobs, this delay is more important than the speed of the circuit.
- Software decoding is very fast on this processor. Hardware decoding is useful for the CPU load and the battery, not always for the speed.
- The machine was shared during the tests: the GPU is shared also. Two other runs gave 530 and 211 frames per second for the second line, but its CPU time stayed between 0.9 and 1.5 ms. The CPU time per frame is the reliable column.

## Pipelines

All of these are in [`tests/gst-hw.gpu.sh`](../../tests/gst-hw.gpu.sh).

### Encode

```bash
# Intel or AMD
... ! vapostproc ! "video/x-raw(memory:VAMemory),format=NV12" \
    ! vah264enc rate-control=cbr bitrate=4000 key-int-max=60 b-frames=0 ! h264parse ! ...
# Intel, low-power circuit
... ! vapostproc ! vah264lpenc rate-control=cbr bitrate=4000 ! h264parse ! ...
# NVIDIA
... ! videoconvert ! nvh264enc rc-mode=cbr bitrate=4000 gop-size=60 zerolatency=true \
    ! h264parse ! ...
# Quick Sync, 10 bits
... ! video/x-raw,format=P010_10LE ! qsvh265enc bitrate=4000 ! h265parse ! ...
# V4L2 encoder of an ARM board: the bit rate is a control, in bit/s
... ! v4l2convert ! v4l2h264enc extra-controls="controls,video_bitrate=4000000" \
    ! "video/x-h264,level=(string)4" ! h264parse ! ...
```

| Setting | `x264enc` | `va*enc` | `nv*enc` | `qsv*enc` |
|---|---|---|---|---|
| Bit rate, kbit/s | `bitrate` | `bitrate` | `bitrate` | `bitrate` |
| Mode | `pass=cbr`, `qual` | `rate-control=cbr`, `vbr`, `cqp`, by driver | `rc-mode=cbr`, `vbr`, `constqp` | `rate-control=cbr`, `vbr`, `icq` |
| Key frame distance | `key-int-max` | `key-int-max` | `gop-size` | `gop-size` |
| B-frames | `bframes` | `b-frames` | `bframes` | `b-frames` |
| Speed and quality | `speed-preset` | `target-usage` 1 to 7 | `preset=p1` to `p7` | `target-usage` |
| Low latency | `tune=zerolatency` | `b-frames=0 ref-frames=1` | `zerolatency=true tune=ultra-low-latency` | `low-latency=true` |

The names are not uniform, and the properties of `va` depend on the driver: an option that the GPU does not support is not in the list. Always check with `gst-inspect-1.0`. The profile and the level are chosen by a caps filter **after** the encoder: `video/x-h264,profile=main`.

### Decode and show

```bash
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! vah264dec ! waylandsink
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! vah264dec \
    ! glupload ! glcolorconvert ! glimagesink
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! nvh264dec \
    ! "video/x-raw(memory:GLMemory)" ! glimagesink
gst-launch-1.0 playbin3 uri=file:///tmp/in.mp4        # chooses the hardware by rank
```

With `waylandsink`, a DMA-BUF of the decoder can go to a hardware plane of the display: no copy and no 3D. The laboratory has no screen: these sinks were not tested. The OpenGL chain was tested without a window, with `GST_GL_PLATFORM=egl GST_GL_WINDOW=surfaceless`.

### Scale, convert, filter

| Work | VA-API | NVIDIA | OpenGL |
|---|---|---|---|
| Size and pixel format | `vapostproc` | `cudaconvertscale` (*) | `glcolorscale`, `glcolorconvert` |
| Rotation | `vapostproc video-direction=90r` | `cudaconvertscale` (*) | `glvideoflip` |
| Deinterlacing | `vadeinterlace` | In the decoder | `gldeinterlace` |
| HDR to SDR | `vapostproc hdr-tone-mapping=true` | By your CUDA code | `glshader` |
| Composition | `vacompositor` | `cudacompositor` (*) | `glvideomixer` |
| Your own effect | No | CUDA element | `glshader fragment="..."` |

(*) The GStreamer packages of Debian 13 are built without the CUDA compiler: `cudaconvertscale`, `cudaconvert`, and `cudacompositor` do not exist there. OpenGL replaces them, because `nvh264dec` and `nvh264enc` accept GLMemory:

```bash
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! nvh264dec \
    ! "video/x-raw(memory:GLMemory)" ! glcolorconvert ! glcolorscale \
    ! "video/x-raw(memory:GLMemory),width=1280,height=720" ! nvh264enc ! h264parse \
    ! mp4mux ! filesink location=out.mp4
```

This works only if the OpenGL context is on the NVIDIA GPU. In our container, OpenGL uses the Intel GPU through Mesa, and the pipeline failed: CUDA can only share textures of its own card. The way that always works is the system memory: `nvh264dec ! video/x-raw ! videoconvertscale ! ... ! nvh264enc`.

```bash
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! vah264dec ! tee name=t \
    t. ! queue ! vapostproc ! "video/x-raw(memory:VAMemory),width=1280,height=720" \
       ! vah264enc bitrate=3000 ! h264parse ! mp4mux ! filesink location=720.mp4 \
    t. ! queue ! vapostproc ! "video/x-raw(memory:VAMemory),width=640,height=360" \
       ! vah264enc bitrate=800 ! h264parse ! mp4mux ! filesink location=360.mp4
```

This is an adaptive ladder: one decoder, and two scalers and encoders, without a picture in system memory. For HLS or DASH, align the key frames: [chapter 40](../40-adaptive-streaming/README.md).

> [!WARNING]
> `vacompositor` needs the frame rate in the caps that follow it: `...,width=1280,height=720,framerate=30/1`. Without it, all the output buffers had the same time stamp, and `mp4mux` stopped with "Could not multiplex stream".

### Camera to encoder without copy

```mermaid
---
title: Three paths from the camera to the encoder
---
flowchart LR
  C["Camera, uvcvideo or ISP"]:::hw
  C -->|io-mode=mmap| M[System memory]:::bad -->|copy to the GPU| E1[vah264enc]:::hw
  C -->|io-mode=dmabuf| D["DMA-BUF of the driver"]:::good -->|import| P[vapostproc]:::hw -->|VAMemory| E2[vah264enc]:::hw
  C -->|MJPEG| J[vajpegdec]:::hw -->|VAMemory| E3[vah264enc]:::hw
```

```bash
gst-launch-1.0 -e v4l2src device=/dev/video0 io-mode=dmabuf \
    ! video/x-raw,format=YUY2,width=1280,height=720,framerate=30/1 \
    ! vapostproc ! "video/x-raw(memory:VAMemory),format=NV12" \
    ! vah264enc rate-control=cbr bitrate=4000 ! h264parse ! mp4mux ! filesink location=cam.mp4
```

| `io-mode` of `v4l2src` | Mechanism | Result with the virtual camera `vivid` |
|---|---|---|
| `rw` | `read()`: one copy by the kernel | Works |
| `mmap` | Buffers of the driver, mapped | Works |
| `userptr` | Memory of the application | Refused in our test |
| `dmabuf` | Buffers of the driver, exported | Works |
| `dmabuf-import` | Buffers of the next element, imported by the driver | Not tested |

The capture was tested in the virtual machine, the encoding on the real GPU, but not the two together: the virtual machine has no GPU, and we did not open the camera of the computer. On a real machine, three obstacles are frequent: a stride that the GPU refuses (it wants multiples of 64 or 128 bytes), a format that `vapostproc` does not import, and a camera that gives only MJPEG at high resolution. For the last case, decode with `vajpegdec` or `nvjpegdec`. For a laptop camera with an ISP, replace `v4l2src` with `libcamerasrc` or `pipewiresrc`.

### RTSP transcoding with a fallback

The program `gst-rtsp-transcode.py` is a relay: it reads a camera, changes the size and the bit rate, and serves the result. Three equivalent chains exist, and the program takes the first that **runs**:

```python file=examples/hardware-acceleration/gst-rtsp-transcode.py tag=chains
CHAINS = [      # (elements that must exist, decoder to payloader)
    (("vah264dec", "vah264enc"),
     "vah264dec ! vapostproc ! video/x-raw(memory:VAMemory),width=640,height=360"
     " ! vah264enc rate-control=cbr bitrate=800 key-int-max=50 b-frames=0"),
    (("nvh264dec", "nvh264enc"),
     "nvh264dec ! videoconvertscale ! video/x-raw,width=640,height=360"
     " ! nvh264enc rc-mode=cbr bitrate=800 gop-size=50 bframes=0 zerolatency=true"),
    (("avdec_h264", "x264enc"),
     "avdec_h264 ! videoconvertscale ! video/x-raw,width=640,height=360"
     " ! x264enc tune=zerolatency speed-preset=veryfast bitrate=800 key-int-max=50"),
]


def works(chain):
    """A real run of the chain, on a synthetic stream: the registry alone is not a proof."""
    p = Gst.parse_launch("videotestsrc num-buffers=10"
                         " ! video/x-raw,format=I420,width=1280,height=720"
                         f" ! x264enc speed-preset=ultrafast ! h264parse ! {chain} ! fakesink")
    p.set_state(Gst.State.PLAYING)
    m = p.get_bus().timed_pop_filtered(5 * Gst.SECOND,
                                       Gst.MessageType.EOS | Gst.MessageType.ERROR)
    p.set_state(Gst.State.NULL)
    return m is not None and m.type == Gst.MessageType.EOS
```

```text
chain: ('vah264dec', 'vah264enc')
rtsp://localhost:8702/low
stream|codec_name=h264|width=640|height=360
```

### Camera to WebRTC

```bash
... v4l2src ! video/x-raw,width=1280,height=720,framerate=30/1 ! vapostproc \
    ! "video/x-raw(memory:VAMemory),format=NV12" \
    ! vah264enc rate-control=cbr bitrate=2000 b-frames=0 key-int-max=120 \
    ! video/x-h264,profile=constrained-baseline ! h264parse \
    ! rtph264pay config-interval=-1 aggregate-mode=zero-latency \
    ! application/x-rtp,media=video,encoding-name=H264,payload=96 ! webrtcbin. 
```

Use `constrained-baseline`, that all browsers accept, no B-frames, and change `bitrate` during the call when the network statistics change: it is `changeable in PLAYING state` for most of the hardware encoders. The signaling is in [chapter 11](../11-gstreamer-applications/README.md).

### Several cameras

- One pipeline per camera, or one bin per camera: an error must stay local.
- Encoding engines are shared. NVIDIA consumer cards limit the number of simultaneous sessions; with VA-API, the limit is the speed.
- For a mosaic, compose in the GPU: `vacompositor`, `glvideomixer`, or `cudacompositor` when it exists. The laboratory encoded four 720p sources in one mosaic with `vacompositor`.
- Two cameras captured at the same time, and composed in software, are tested in [`tests/gst-v4l2.vm.sh`](../../tests/gst-v4l2.vm.sh).

## Choose at run time, with a fallback

An application cannot suppose the hardware. The registry gives candidates, and only a run gives the truth.

```mermaid
---
title: Selection of an encoder
---
flowchart TB
  A[List of candidates, best first]:::user --> B{"Factory exists?"}:::net
  B -->|no| N[Next candidate]:::kernel
  B -->|yes| C{"A run of 5 frames with the real size?"}:::net
  C -->|error or time-out| N
  C -->|ok| D[Use it, save the choice]:::good
  N --> B
  N -->|list empty| X[x264enc, always present]:::bad
  D --> E{"Error during the work?"}:::net
  E -->|yes| N
```

```c file=examples/hardware-acceleration/gst-hwprobe-c.c tag=list
static const Candidate list[] = {       /* same intent, different property names */
    { "vah264lpenc",  "vapostproc ! vah264lpenc bitrate=4000 rate-control=cbr key-int-max=60" },
    { "vah264enc",    "vapostproc ! vah264enc bitrate=4000 rate-control=cbr key-int-max=60" },
    { "nvh264enc",    "videoconvert ! nvh264enc bitrate=4000 rc-mode=cbr gop-size=60" },
    { "qsvh264enc",   "videoconvert ! qsvh264enc bitrate=4000 rate-control=cbr gop-size=60" },
    { "v4l2h264enc",  "videoconvert ! v4l2h264enc extra-controls=\"c,video_bitrate=4000000\"" },
    { "x264enc",      "videoconvert ! video/x-raw,format=I420 ! x264enc bitrate=4000"
                      " speed-preset=veryfast key-int-max=60" },
};
```

```c file=examples/hardware-acceleration/gst-hwprobe-c.c tag=try
static gboolean run(const char *desc, GstClockTime limit, gchar **why)
{
    GError *err = NULL;
    GstElement *p = gst_parse_launch(desc, &err);
    if (err) {                              /* for example: no element "v4l2h264enc" */
        *why = g_strdup(err->message);
        g_clear_error(&err);
        gst_clear_object(&p);
        return FALSE;
    }
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, limit, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    gboolean ok = m && GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS;
    if (!ok && m) {
        gst_message_parse_error(m, &err, NULL);
        *why = g_strdup(err->message);
        g_clear_error(&err);
    } else if (!ok) {
        *why = g_strdup("timeout");
    }
    gst_clear_message(&m);
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return ok;
}
```

```text
vah264lpenc  works
90 frames in 0.56 s with vah264lpenc

--- the same program, with the drivers disabled
vah264lpenc  no element "vapostproc"
nvh264enc    no element "nvh264enc"
v4l2h264enc  no element "v4l2h264enc"
x264enc      works
90 frames in 1.91 s with x264enc
```

### Ranks for automatic elements

| Goal | Method |
|---|---|
| `decodebin3` must not use the hardware | `GST_PLUGIN_FEATURE_RANK=vah264dec:NONE,nvh264dec:NONE` |
| The Intel GPU before NVIDIA | `GST_PLUGIN_FEATURE_RANK=nvh264dec:128` |
| `encodebin2` must use VA-API | `GST_PLUGIN_FEATURE_RANK=vah264enc:MAX` |
| The same in the program | `gst_plugin_feature_set_rank(GST_PLUGIN_FEATURE(f), GST_RANK_PRIMARY + 10)` |
| Force software in one bin | `force-sw-decoders=true` on `uridecodebin` and `decodebin`. For `playbin3`, add `0x1000` to `flags`. `decodebin3` and `uridecodebin3` do not have this property in 1.26 |

On the test machine, `va` and `nvcodec` have the same rank, 257. `decodebin3` chose `nvh264dec` and woke the NVIDIA card, although the Intel circuit was faster and more economical. On a computer with two GPUs, set the ranks yourself.

If a hardware decoder refuses a stream (4:2:2, High 10, too large), `decodebin3` tries the next decoder in the list. It does so at the start only: an error in the middle of the stream arrives on the bus, and your program must start the pipeline again without this element.

## Colors: a silent error

The comparison in [LAB-HW-12](../../labs/LAB-HW-12/README.md) gave first a PSNR of 23.9 dB for **all** the outputs, including software. The pictures had different colors. The cause was not the GPU: the source did not declare its colorimetry. For a picture of this size, GStreamer supposes BT.709 and writes it in the output; FFmpeg supposed BT.601. With a source that declares BT.709, the results were 42.7 dB for VA-API and 40.0 dB for x264.

- Declare the colorimetry in the caps: `video/x-raw,...,colorimetry=bt709`.
- Compare the colors of a test pattern after each new hardware chain: the matrix (601 or 709) and the range (limited or full) are the two usual errors.

## Observe the work of the GPU

| Tool | Shows |
|---|---|
| `intel_gpu_top` | Video engine, render, blitter |
| `nvidia-smi dmon -s u` | `enc` and `dec` columns |
| `nvtop`, `radeontop` | Several brands |
| `GST_DEBUG=va*:5` | Profiles, surfaces, parameters |
| `GST_DEBUG=nvenc*:5,cuda*:5` | The same for NVIDIA |
| `GST_DEBUG=v4l2*:5` | Formats, buffers, ioctl errors |
| `LIBVA_TRACE=/tmp/va` | All the libva calls: [chapter 30](../30-logging-and-tracing/README.md) |
| `GST_DEBUG=GST_PERFORMANCE:5` | Reports slow paths, for example a buffer copy |

`GST_PERFORMANCE` is a little known category: elements write there when they must copy.

## Common failures

| Symptom | Probable cause | Action |
|---|---|---|
| `no element "vah264enc"`, plug-in installed | Driver missing, or no permission on `/dev/dri/renderD*` | `vainfo`, group `render`, delete the registry |
| Only decoders, no encoders | The free Intel driver, or a kernel without the HuC firmware | Package `intel-media-va-driver-non-free`, `dmesg` |
| `not-negotiated` after a decoder | Memory feature refused by the next element | Add `vapostproc`, `cudadownload`, or `gldownload` |
| Works, CPU load is high | A download to the system memory | `-v`, search the `video/x-raw` without a feature |
| `Failed to allocate required memory` | Size or alignment refused by the driver; pool too small | Another `io-mode`, size multiple of 16 |
| The pipeline stops after N frames | An element or your program keeps the surfaces of the pool | Release the samples, reduce the queues |
| NVENC: `OpenEncodeSessionEx failed` | Too many sessions, or a driver too old for the library | Close sessions, update |
| Good in a terminal, not in a service | The user of the service is not in the group `render` | `SupplementaryGroups=render` |
| Works in the host, not in a container | Device or driver library not in the container | `--device /dev/dri/renderD128`, NVIDIA toolkit |

In the virtual machine, the encoder of the kernel's virtual codec, `vicodec`, appears as `v4l2fwhtenc`, but it stopped with `Failed to allocate required memory`. An element that is listed is not always an element that works.

> [!NOTE]
> Not tested with success: OpenGL on the NVIDIA GPU. Not tested: AMD GPUs, ARM boards and their V4L2 codecs, Vulkan Video, real cameras, and screens. The commands for them come from the documentation.

## Summary

- `va` for Intel and AMD, `nvcodec` for NVIDIA, `v4l2` for boards. The old `vaapi` plug-in is removed.
- The registry shows what the driver declares. Only a run with your format proves it.
- The caps show the memory: write `memory:VAMemory` in a caps filter to forbid a silent copy.
- One software element in the middle of a hardware chain divided the speed by three.
- VA-API and Quick Sync encoders have the rank 0: name them, or change their rank.
- Try a list of chains, best first, and finish with `x264enc`.
- Declare the colorimetry, and compare the colors.
