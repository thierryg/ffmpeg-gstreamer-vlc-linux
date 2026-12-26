# Hardware Acceleration in FFmpeg

A video processor decodes and encodes with little energy and almost no CPU. FFmpeg uses it only if every step asks for it correctly; if not, it continues in software without an error. This chapter shows the complete workflows for each interface and, above all, how to **prove** that the hardware does the work. [Chapter 24](../24-hardware-acceleration-discovery/README.md) finds the devices; [Chapter 28](../28-zero-copy-and-memory-management/README.md) explains the memory.

Tested here: an Intel Iris Xe (driver iHD 25.2) and an NVIDIA RTX A500 Laptop (driver 580), with FFmpeg 7.1 and 9.1. **Not tested**, for lack of hardware: AMD GPUs, ARM boards, Rockchip, Raspberry Pi, Jetson, AMF, and D3D12. The commands for them come from the documentation.

## Three different questions

```mermaid
---
title: Compiled, available, usable
---
flowchart TB
  A{{"Compiled in? ffmpeg -hwaccels, -encoders"}} -->|No| A1[Other build of FFmpeg]:::bad
  A -->|Yes| B{{"Device opens? -init_hw_device"}}
  B -->|No| B1[Driver, permission, container]:::bad
  B -->|Yes| C{{"Codec, profile, size supported by this chip?"}}
  C -->|No| C1[Silent software decoding, or error of the encoder]:::bad
  C -->|Yes| D[The hardware works: verify it]:::good
```

| Question | Command | Answer in the laboratory |
|---|---|---|
| Compiled? | `ffmpeg9 -hwaccels` | cuda, vaapi, qsv, drm, vulkan |
| Opens? | `ffmpeg -v verbose -init_hw_device vaapi=va:/dev/dri/renderD128 -f lavfi -i nullsrc -t 0.1 -f null -` | `Initialised VAAPI connection: version 1.22` |
| Supported by the chip? | `vainfo`, `nvidia-smi`, a real encode | Next example |

`ffmpeg -encoders` shows `av1_nvenc` in the two builds. The GPU of the laboratory has no AV1 encoder:

```text
[av1_nvenc] No capable devices found
```

> [!IMPORTANT]
> A name in the lists `-encoders` or `-hwaccels` proves only that the code was compiled. Only a test with a real stream proves the rest.

## The interfaces

| Interface | Hardware | Decode | Filter | Encode | Frames |
|---|---|---|---|---|---|
| VA-API | Intel, AMD (Mesa) | `-hwaccel vaapi` | `scale_vaapi`, `deinterlace_vaapi`, `overlay_vaapi`, `tonemap_vaapi`… | `h264_vaapi`, `hevc_vaapi`, `av1_vaapi`, `vp9_vaapi` | `vaapi` |
| NVDEC, NVENC | NVIDIA | `-hwaccel cuda` | `scale_cuda`, `overlay_cuda`, `yadif_cuda`, `bwdif_cuda` | `h264_nvenc`, `hevc_nvenc`, `av1_nvenc` | `cuda` |
| Quick Sync (oneVPL) | Intel | `-hwaccel qsv`, `h264_qsv` | `scale_qsv`, `vpp_qsv`, `overlay_qsv` | `h264_qsv`, `hevc_qsv`, `av1_qsv` | `qsv` |
| Vulkan Video | All, recent drivers | `-hwaccel vulkan` | `scale_vulkan`, `libplacebo`, `bwdif_vulkan`… | `h264_vulkan`, `hevc_vulkan`, `av1_vulkan`; `ffv1_vulkan` by compute | `vulkan` |
| V4L2 M2M | ARM boards | `h264_v4l2m2m` | None | `h264_v4l2m2m` | `drm_prime` or system |
| DRM | ARM (stateless codecs) | `-hwaccel drm` | None | None | `drm_prime` |
| Rockchip MPP | RK35xx | `h264_rkmpp` | Outside FFmpeg | Encoders since 8.1 | `drm_prime` |
| AMF | AMD, proprietary | Recent versions | `scale_amf` | `h264_amf` | `amf` |
| VDPAU | Old NVIDIA | `-hwaccel vdpau` | None | None | `vdpau` |

| Criterion | VA-API | Quick Sync | NVENC | Vulkan |
|---|---|---|---|---|
| Installation | In the distribution | Runtime oneVPL in addition | Proprietary driver | Recent Mesa or NVIDIA driver |
| Rate control | CQP, CBR, VBR, ICQ, QVBR according to the driver | The same + look-ahead | Complete: CQ, VBR, look-ahead, adaptive quantization | Basic |
| Same code on several vendors | Intel and AMD | Intel | NVIDIA | Yes |
| Good for | Servers and desktops with free drivers | Best quality on Intel | NVIDIA machines, AI | New portable programs |

### Three levels of use

| Options before `-i` | Decode | Frames given to the filters |
|---|---|---|
| `-hwaccel vaapi` | GPU | System memory: copied |
| `-hwaccel vaapi -hwaccel_output_format vaapi` | GPU | GPU: only `*_vaapi` filters accept them |
| `-c:v h264_qsv`, `-c:v h264_cuvid` | GPU, dedicated decoder | According to the options |
| `-hwaccel auto` | First method that works | System memory |

## Complete workflows

Each command was executed by `tests/ffmpeg-hw.gpu.sh`.

### VA-API

```bash
D=/dev/dri/renderD128
# Decode only
ffmpeg -hwaccel vaapi -hwaccel_device $D -hwaccel_output_format vaapi -i in.mp4 -f null -
# Encode frames of the CPU: convert to NV12, then send to the GPU
ffmpeg -vaapi_device $D -i in.mp4 -vf format=nv12,hwupload -c:v h264_vaapi -qp 24 out.mp4
# Complete transcoding without a copy
ffmpeg -hwaccel vaapi -hwaccel_device $D -hwaccel_output_format vaapi -i in.mp4 \
       -vf scale_vaapi=1280:720:format=nv12 -c:v hevc_vaapi -rc_mode VBR -b:v 3M -maxrate 4M \
       out.mp4
# A software filter in the middle: download, process, and upload if necessary
ffmpeg -hwaccel vaapi -hwaccel_device $D -hwaccel_output_format vaapi -i in.mp4 \
       -vf "hwdownload,format=nv12,drawbox=c=red" -c:v libx264 out.mp4
```

`-low_power 1` selects the fixed-function encoder of Intel (entry point `VAEntrypointEncSliceLP`). Some generations have only this one, and need the HuC firmware for CBR and VBR.

### NVIDIA

```bash
ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 \
       -vf scale_cuda=1280:720 -c:v hevc_nvenc -preset p5 -cq 28 -b:v 0 out.mp4
# One decode, two sizes, two encodes
ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -filter_complex \
       "[0:v]split=2[a][b];[a]scale_cuda=1280:720[x];[b]scale_cuda=640:360[y]" \
       -map "[x]" -c:v h264_nvenc -b:v 3M hi.mp4 -map "[y]" -c:v h264_nvenc -b:v 800k lo.mp4
# Low latency
ffmpeg -i in.mp4 -c:v h264_nvenc -preset p3 -tune ull -rc cbr -b:v 6M -bufsize 200k \
       -bf 0 -zerolatency 1 out.mp4
```

| Option of NVENC | Values |
|---|---|
| `-preset` | `p1` (fast) … `p7` (quality). The old names `hq`, `llhq` were removed in FFmpeg 9 |
| `-tune` | `hq`, `uhq` (HEVC, AV1), `ll`, `ull`, `lossless` |
| `-rc` with `-cq` | `vbr -cq 24 -b:v 0`: constant quality |
| `-multipass` | `disabled`, `qres`, `fullres` |
| `-spatial-aq 1 -temporal-aq 1 -rc-lookahead 32` | Better quality |
| `-gpu N` | Choice of the GPU |

> [!WARNING]
> NVENC compiled with new headers refuses an older driver. With the headers 13.1 and the driver 580, our first build answered: `Driver does not support the required nvenc API version. Required: 13.1 Found: 13.0. The minimum required Nvidia driver for nvenc is 610.00 or newer`. The solution was to compile with the headers 13.0. In a container, the driver is that of the host: choose the older headers.

GeForce cards limit the number of simultaneous encoding sessions; the limit depends on the driver. The error is `OpenEncodeSessionEx failed: out of memory (10)`.

### Quick Sync

```bash
ffmpeg -init_hw_device qsv=q,child_device=/dev/dri/renderD128 \
       -hwaccel qsv -hwaccel_output_format qsv -c:v h264_qsv -i in.mp4 \
       -vf scale_qsv=1280:720 -c:v hevc_qsv -global_quality 25 -look_ahead 1 out.mp4
```

With two GPUs, always give `child_device`. Without it, the library can open the wrong card.

### Vulkan

```bash
# Upload, filter with a shader, download
ffmpeg9 -init_hw_device vulkan=vk:0 -filter_hw_device vk -i in.mp4 \
        -vf format=nv12,hwupload,scale_vulkan=1280:720,hwdownload,format=nv12 -c:v libx264 out.mp4
# Share one GPU between VA-API and Vulkan
ffmpeg9 -init_hw_device vaapi=va:/dev/dri/renderD128 -init_hw_device vulkan=vk@va …
```

Vulkan filters worked on the Intel GPU. Vulkan **decoding** did not, with Mesa of Debian 13:

```text
Device does not support the VK_KHR_video_decode_queue extension!
Failed setup for format vulkan: hwaccel initialisation returned error.
```

The command had an exit status of 0, because FFmpeg continued in software. This is the best example of why the verification below is necessary.

### V4L2 memory-to-memory and ARM boards

```bash
ffmpeg -c:v h264_v4l2m2m -i in.mp4 -f null -                              # Raspberry Pi 4
ffmpeg -i in.mp4 -c:v h264_v4l2m2m -b:v 4M -num_capture_buffers 32 out.mp4
ffmpeg -hwaccel drm -hwaccel_output_format drm_prime -i in.mp4 -f null -  # stateless decoders
```

These three commands are not tested. The virtual driver `vicodec` of the kernel has a real M2M interface, but its only format is FWHT, which FFmpeg does not support. In our virtual machine, `h264_v4l2m2m` searches all video devices and stops with `Could not find a valid device`, whereas `v4l2-ctl` encodes the same pictures to FWHT (`tests/ffmpeg-v4l2m2m.vm.sh`). Stateless decoding (Rockchip `hantro`, `rkvdec`, Raspberry Pi 5 HEVC) needs patches for V4L2 Request that are not in the official FFmpeg; use the packages of the board, or GStreamer ([Chapter 26](../26-gstreamer-hardware-acceleration/README.md)).

## The cost of the copies

We transcoded 300 frames from 1920×1080 to H.264 1280×720. The machine had other work at the same time: compare the order of magnitude.

| Chain | Frames/s | CPU time, s |
|---|--:|--:|
| CPU: decode, scale, `libx264 -preset veryfast` | 70 | 11.5 |
| CPU decode and scale, VA-API encode | 172 | 5.6 |
| VA-API with download, CPU scaling, and upload | 145 | 3.6 |
| VA-API, all on the GPU | 453 | 0.3 |
| Quick Sync, all on the GPU | 409 | 0.4 |
| CPU decode and scale, NVENC encode | 213 | 5.2 |
| NVIDIA, all on the GPU | 460 | 0.2 |

```mermaid
---
title: With copies and without copies
---
flowchart LR
  subgraph BAD["Two copies per frame"]
    A1[Decode GPU]:::hw --> A2[hwdownload]:::bad --> A3[scale CPU]:::user --> A4[hwupload]:::bad --> A5[Encode GPU]:::hw
  end
  subgraph GOOD["No copy"]
    B1[Decode GPU]:::hw --> B2[scale_vaapi]:::hw --> B3[Encode GPU]:::hw
  end
```

Only the encoder on the GPU divides the CPU time by two. The complete chain on the GPU divides it by more than 30. If one filter exists only for the CPU, look for an equivalent first:

| CPU filter | On the GPU |
|---|---|
| `scale` | `scale_vaapi`, `scale_cuda`, `scale_qsv`, `scale_vulkan` |
| `yadif`, `bwdif` | `deinterlace_vaapi`, `yadif_cuda`, `bwdif_cuda`, `vpp_qsv=deinterlace=2` |
| `overlay` | `overlay_vaapi`, `overlay_cuda`, `overlay_qsv`, `overlay_vulkan` |
| `transpose` | `transpose_vaapi`, `transpose_vulkan`, `transpose_cuda` (9.0) |
| `hqdn3d`, `nlmeans` | `denoise_vaapi`, `nlmeans_vulkan` |
| `tonemap` | `tonemap_vaapi`, `libplacebo`, `tonemap_opencl` |
| `drawtext`, `subtitles` | None: draw on a small picture on the CPU, upload it, and use `overlay_*` |

## Hardware or software encoder

Six seconds at 1280×720, 4 Mbit/s requested. The CPU time of the hardware encoders comes mostly from reading the lossless source. The machine was busy: compare the CPU times and the VMAF values, not the frames per second.

| Encoder | kbit/s | VMAF | Frames/s | CPU time, s |
|---|--:|--:|--:|--:|
| libx264 veryfast | 4689 | 89.5 | 19 | 14.0 |
| libx264 medium | 4735 | 91.9 | 17 | 25.6 |
| h264_vaapi (Intel) | 4402 | 91.0 | 51 | 8.9 |
| h264_qsv (Intel) | 4138 | 90.7 | 54 | 10.1 |
| h264_nvenc p5 hq | 4952 | 92.0 | 43 | 8.3 |
| libx265 medium | 5194 | 93.9 | 8 | 38.6 |
| hevc_vaapi (Intel) | 4203 | 84.9 | 55 | 9.6 |
| hevc_nvenc p5 hq | 4975 | 91.6 | 48 | 8.8 |
| libsvtav1 preset 8 | 5462 | 94.1 | 15 | 30.9 |

The bitrates are not equal, because the clip is short: read the VMAF together with the first column. In this test, NVENC H.264 reaches the quality of `libx264 medium` with a third of the CPU time. The HEVC encoder of the Intel GPU is clearly below `libx265` with these default options, although its file is smaller too. One synthetic clip is not a judgement of a chip; it shows the method.

| Choose hardware for | Choose software for |
|---|---|
| Live, conversation, screen recording | Files that are encoded once and watched many times |
| Many simultaneous channels | Lowest bitrate for a given quality |
| Laptops and embedded: energy | 4:2:2, 4:4:4, film grain, special options |
| Cameras in 4K at 60 frames/s | Same result on all machines |

[LAB-HW-13](../../labs/LAB-HW-13/README.md) repeats this comparison with your own source.

## The hardware device API

```mermaid
---
title: Objects of the hardware API
---
classDiagram
  class AVBufferRef {
    data
    reference count
  }
  class AVHWDeviceContext {
    AVHWDeviceType type
    void* hwctx
    free()
  }
  class AVHWFramesContext {
    AVBufferRef* device_ref
    AVPixelFormat format
    AVPixelFormat sw_format
    int width, height
    int initial_pool_size
  }
  class AVFrame {
    format = AV_PIX_FMT_VAAPI
    AVBufferRef* hw_frames_ctx
    data[3] = surface
  }
  class AVCodecContext {
    AVBufferRef* hw_device_ctx
    AVBufferRef* hw_frames_ctx
    get_format()
  }
  AVBufferRef *-- AVHWDeviceContext : contains
  AVHWFramesContext --> AVHWDeviceContext : device_ref
  AVFrame --> AVHWFramesContext : hw_frames_ctx
  AVCodecContext --> AVHWDeviceContext : hw_device_ctx
```

| Function | Purpose |
|---|---|
| `av_hwdevice_iterate_types`, `av_hwdevice_get_type_name`, `av_hwdevice_find_type_by_name` | Types compiled in |
| `av_hwdevice_ctx_create` | Open a device by name |
| `av_hwdevice_ctx_create_derived` | Second interface on the same GPU: VA-API → QSV, VA-API → Vulkan |
| `av_hwdevice_ctx_alloc`, `av_hwdevice_ctx_init` | Use a device that your program opened already |
| `avcodec_get_hw_config` | What a decoder or encoder accepts |
| `av_hwframe_ctx_alloc`, `av_hwframe_ctx_init` | Create a pool of surfaces |
| `av_hwframe_get_buffer` | Take a surface from the pool |
| `av_hwframe_transfer_data` | Copy between GPU and system memory, both directions |
| `av_hwframe_transfer_get_formats` | System formats possible for this copy |
| `av_hwframe_map` | See the surface in another form, without a copy if possible |
| `av_hwframe_ctx_create_derived` | The same pool seen by another interface |
| `av_hwdevice_get_hwframe_constraints` | Formats and sizes accepted |

| Pixel format | `data[]` contains | Structure of `hwctx` (device) |
|---|---|---|
| `AV_PIX_FMT_VAAPI` | `data[3]` = `VASurfaceID` | `AVVAAPIDeviceContext`: `VADisplay` |
| `AV_PIX_FMT_CUDA` | `data[0..2]` = `CUdeviceptr`, with `linesize` | `AVCUDADeviceContext`: `CUcontext`, `CUstream` |
| `AV_PIX_FMT_QSV` | `data[3]` = `mfxFrameSurface1*` | `AVQSVDeviceContext`: `mfxSession` |
| `AV_PIX_FMT_VULKAN` | `data[0]` = `AVVkFrame*` | `AVVulkanDeviceContext` |
| `AV_PIX_FMT_DRM_PRIME` | `data[0]` = `AVDRMFrameDescriptor*` with DMA-BUF descriptors | `AVDRMDeviceContext`: `fd` |

`AVHWFramesContext.sw_format` (NV12, P010) is the real layout of the pixels inside the opaque surface.

### Decode in hardware

```c file=examples/ffmpeg/c/hw_decode.c tag=device
    enum AVHWDeviceType type = av_hwdevice_find_type_by_name(argv[1]);
    if (type == AV_HWDEVICE_TYPE_NONE) {
        fprintf(stderr, "types in this build:");
        while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE)
            fprintf(stderr, " %s", av_hwdevice_get_type_name(type));
        return fputc('\n', stderr), 1;
    }
    AVFormatContext *fmt = NULL;
    const AVCodec *codec = NULL;
    CHECK(avformat_open_input(&fmt, argv[2], NULL, NULL));
    CHECK(avformat_find_stream_info(fmt, NULL));
    int si = CHECK(av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0));

    /* Ask the decoder which pixel format represents a surface of this device. */
    enum AVPixelFormat hwfmt = AV_PIX_FMT_NONE;
    const AVCodecHWConfig *cfg;
    for (int i = 0; (cfg = avcodec_get_hw_config(codec, i)); i++)
        if (cfg->device_type == type && cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
            hwfmt = cfg->pix_fmt;
    if (hwfmt == AV_PIX_FMT_NONE)
        return fprintf(stderr, "%s has no %s support in this build\n", codec->name, argv[1]), 1;

    AVBufferRef *device = NULL;
    CHECK(av_hwdevice_ctx_create(&device, type, dev, NULL, 0));   /* opens the real device */
    AVCodecContext *dec = NEED(avcodec_alloc_context3(codec));
    CHECK(avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar));
    dec->hw_device_ctx = NEED(av_buffer_ref(device));             /* the decoder owns this one */
    dec->opaque = &hwfmt;
    dec->get_format = pick;
    CHECK(avcodec_open2(dec, codec, NULL));
```

The decoder calls `get_format` when it knows the profile and the size of the stream. This is the moment of truth:

```mermaid
---
title: Negotiation between the decoder and the program
---
sequenceDiagram
  participant A as Program
  participant D as Decoder h264
  participant H as VA-API driver
  A->>D: avcodec_open2 with hw_device_ctx
  A->>D: first packet
  D->>A: get_format: vaapi, vulkan, cuda, yuv420p
  A-->>D: vaapi
  D->>H: create the configuration: profile, size
  alt supported
    H-->>D: context and pool of surfaces
    D-->>A: frame with format vaapi and hw_frames_ctx
  else refused, for example H.264 High 10
    H-->>D: error
    D->>A: get_format again, without vaapi
    A-->>D: yuv420p10le
    D-->>A: software frame, no error
  end
```

```c file=examples/ffmpeg/c/hw_decode.c tag=getformat
/* Called by the decoder, best format first, when the stream parameters are known. */
static enum AVPixelFormat pick(AVCodecContext *c, const enum AVPixelFormat *list)
{
    enum AVPixelFormat want = *(enum AVPixelFormat *)c->opaque;
    for (const enum AVPixelFormat *p = list; *p != AV_PIX_FMT_NONE; p++)
        if (*p == want)
            return want;
    fprintf(stderr, "the hardware refuses this stream (%s, profile %d): software decoding\n",
            avcodec_get_name(c->codec_id), c->profile);
    return avcodec_default_get_format(c, list);
}
```

```c file=examples/ffmpeg/c/hw_decode.c tag=proof
        while ((r = avcodec_receive_frame(dec, f)) >= 0) {
            if (f->format == hwfmt && f->hw_frames_ctx) {    /* the only proof of acceleration */
                const AVHWFramesContext *fc = (void *)f->hw_frames_ctx->data;
                if (!hw++) {
                    printf("first frame: %s surface, content %s, pool %dx%d\n",
                           av_get_pix_fmt_name(f->format), av_get_pix_fmt_name(fc->sw_format),
                           fc->width, fc->height);
                    CHECK(av_hwframe_transfer_data(sw, f, 0));      /* copy to system memory */
                    printf("downloaded: %s, %dx%d, linesize %d\n",
                           av_get_pix_fmt_name(sw->format), sw->width, sw->height,
                           sw->linesize[0]);
                    av_frame_unref(sw);
                }
            }
            n++;
            av_frame_unref(f);
        }
```

```text
$ hw_decode vaapi:/dev/dri/renderD128 in.mp4
first frame: vaapi surface, content nv12, pool 1920x1088
downloaded: nv12, 1920x1080, linesize 1920
300 frames, 300 in hardware, 842 fps, 0.12 s of CPU

$ hw_decode cuda in.mp4
300 frames, 300 in hardware, 475 fps, 0.12 s of CPU

$ hw_decode vaapi:/dev/dri/renderD128 high10.mp4
the hardware refuses this stream (h264, profile 110): software decoding
90 frames, 0 in hardware, 202 fps, 0.44 s of CPU
```

### Transcode on the GPU

The three components must share the surfaces. The filter graph receives the frames context of the decoder, and the encoder receives that of the filter graph:

```c file=examples/hardware-acceleration/ffmpeg-vaapi-transcode.c tag=graph
/* The surfaces and their pool are known only after the first frame is decoded. */
static void open_graph(const AVFrame *f, int w, int h)
{
    char scale[96];
    graph = NEED(avfilter_graph_alloc());
    src = NEED(avfilter_graph_alloc_filter(graph, avfilter_get_by_name("buffer"), "in"));
    AVBufferSrcParameters *p = NEED(av_buffersrc_parameters_alloc());
    p->format = f->format, p->width = f->width, p->height = f->height;
    p->time_base = ist->time_base;
    p->frame_rate = ist->avg_frame_rate;
    p->color_space = f->colorspace, p->color_range = f->color_range;
    p->hw_frames_ctx = f->hw_frames_ctx;                     /* the graph works on this pool */
    CHECK(av_buffersrc_parameters_set(src, p));
    av_free(p);
    CHECK(avfilter_init_str(src, NULL));
    CHECK(avfilter_graph_create_filter(&sink, avfilter_get_by_name("buffersink"), "out", NULL,
                                       NULL, graph));
    snprintf(scale, sizeof scale, "scale_vaapi=w=%d:h=%d:format=nv12", w, h);
    AVFilterInOut *o = avfilter_inout_alloc(), *i = avfilter_inout_alloc();
    *o = (AVFilterInOut){av_strdup("in"), src, 0, NULL};
    *i = (AVFilterInOut){av_strdup("out"), sink, 0, NULL};
    CHECK(avfilter_graph_parse_ptr(graph, scale, &i, &o, NULL));
    CHECK(avfilter_graph_config(graph, NULL));
    avfilter_inout_free(&i), avfilter_inout_free(&o);
}

static void open_encoder(void)
{
    const AVCodec *c = NEED(avcodec_find_encoder_by_name("hevc_vaapi"));
    enc = NEED(avcodec_alloc_context3(c));
    enc->width = av_buffersink_get_w(sink), enc->height = av_buffersink_get_h(sink);
    enc->time_base = av_buffersink_get_time_base(sink);
    enc->framerate = ist->avg_frame_rate;
    enc->pix_fmt = AV_PIX_FMT_VAAPI;
    enc->hw_frames_ctx = av_buffer_ref(av_buffersink_get_hw_frames_ctx(sink));  /* shared pool */
    enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    av_opt_set_int(enc->priv_data, "qp", 25, 0);
    CHECK(avcodec_open2(enc, c, NULL));
    ost = NEED(avformat_new_stream(out, NULL));
    ost->time_base = enc->time_base;
    CHECK(avcodec_parameters_from_context(ost->codecpar, enc));
    CHECK(avformat_write_header(out, NULL));
}
```

```text
300 frames: decode, scale to 1280x720, encode on the GPU
codec_name=hevc|width=1280|height=720|nb_read_frames=300
```

### Rules of ownership and synchronization

- `hw_device_ctx` and `hw_frames_ctx` are references. Give `av_buffer_ref(x)` to each object, and release your own.
- A pool has a **limited** number of surfaces with VA-API and QSV. A program that keeps many frames blocks the decoder. Increase `extra_hw_frames` of the decoder, or copy the frames.
- `av_hwframe_transfer_data()` waits until the GPU has finished the surface. `av_hwframe_map()` with `AV_HWFRAME_MAP_READ` does the same for VA-API.
- CUDA operations are asynchronous in the `CUstream` of the device context. Use the same stream, or synchronize, before you read the memory with your own kernel.
- With Vulkan, each `AVVkFrame` has a timeline semaphore: wait for its value, then increase it. Lock the frame with `lock_frame()`.
- Mapped system memory is often not cached: read it one time in sequence, never at random.

## Verify: the ten points

| | Point | How to see it |
|---|---|---|
| 1 | Device | `-v verbose`: `VAAPI driver: Intel iHD driver…`, `Loaded Nvenc version 13.0` |
| 2 | Initialization | Exit status, `Initialised VAAPI connection` |
| 3 | Hardware format | `Reinit context to 1920x1088, pix_fmt: vaapi` |
| 4 | Memory domain | `Using input frames context (format vaapi) with h264_vaapi encoder` |
| 5 | Negotiated format | `Input surface format is nv12`; `-print_graphs` |
| 6 | Hardware processing | Names of the filters and encoders in the stream mapping |
| 7 | Transfers | No `hwdownload`, `hwupload`, or `auto_scale` in the graph |
| 8 | CPU | `-benchmark`: user + system time ÷ real time |
| 9 | GPU engines | `nvidia-smi dmon -s u`, `intel_gpu_top`, `amdgpu_top`, `/proc/PID/fdinfo` |
| 10 | Output | Number of frames, decode with `-f null -`, VMAF |

[LAB-HW-11](../../labs/LAB-HW-11/README.md) checks these points automatically. The result on the NVIDIA GPU:

```text
== NVIDIA
  OK   1. device selected:   Loaded Nvenc version 13.0
  OK   3. hardware format:   pix_fmt: cuda
  OK   4. memory domain:     no hwdownload, no hwupload
  OK   6. encoder:           (h264 (native) -> h264 (h264_nvenc))
  OK   9. GPU engines:       encoder 85%, decoder 100%
  OK   10. output:           1200 frames, 0 decoding errors
```

> [!TIP]
> To refuse the silent fallback in a service, select only hardware filters after the decoder and set `-hwaccel_output_format`. If the decoder falls back to software, the graph fails with `Impossible to convert between the formats`, and the service knows it.

## Errors

| Message | Cause | Action |
|---|---|---|
| `No VA display found for device` | Permission, or no driver for this card | Group `render`; `LIBVA_DRIVER_NAME`; `vainfo --display drm --device …` |
| `Codec h264 profile 110 not supported for hardware decode` | 10-bit H.264: almost no GPU decodes it | Software decoding |
| `Impossible to convert between the formats supported by the filter` | CPU filter after GPU frames, or the opposite | `hwdownload,format=nv12`, or the GPU filter |
| `A hardware device reference is required to upload frames` | `hwupload` without a device | `-filter_hw_device`, `-vaapi_device` |
| `No capable devices found` | The chip does not have this encoder | Other codec |
| `Cannot load libcuda.so.1` | Container without the NVIDIA runtime | `--gpus all`, capability `video` |
| `Failed to create VPL session` | No oneVPL runtime | `libmfx-gen1.2`, or the Media SDK for old chips |
| `No usable encoding entrypoint found` | Only the low-power encoder exists | `-low_power 1` |

In a container, give the devices and the group: `docker run --device /dev/dri --group-add $(stat -c %g /dev/dri/renderD128)`, and `--gpus all -e NVIDIA_DRIVER_CAPABILITIES=all` for NVIDIA.

## Summary

- Compiled, available, and usable are three different facts.
- `-hwaccel` alone copies each frame to system memory; add `-hwaccel_output_format`.
- In the API, `frame->format` and `frame->hw_frames_ctx` are the proof of acceleration.
- FFmpeg falls back to software without an error: verify the ten points.
- The gain comes from the complete chain on the GPU, not from the encoder alone.
