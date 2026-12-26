# Hardware Acceleration Discovery

"Does this machine have hardware acceleration?" is not one question. It is a chain of questions about the silicon, the kernel driver, the user-space driver, the library, and the application. This chapter shows how to answer each of them, for the CPU and for the GPUs, from the shell and from C.

> [!IMPORTANT]
> A GPU that announces a codec is not enough. Check the profile, the level, the bit depth, the resolution, the driver, and the buffer formats. Then run a test. And always keep a software fallback: a driver update, a remote session, or a busy engine can remove the hardware path at any time.

## Kinds of acceleration

```mermaid
---
title: Where a video operation can run
---
flowchart LR
  OP[Decode, scale, encode a frame]:::user
  OP --> C1[CPU, scalar code]:::kernel
  OP --> C2["CPU, SIMD: AVX2, NEON"]:::kernel
  OP --> G1[GPU compute: CUDA, OpenCL, Vulkan]:::sec
  OP --> G2[GPU rendering: OpenGL, Vulkan]:::sec
  OP --> F1[Fixed-function codec engine]:::good
  OP --> F2[Fixed-function scaler, ISP, 2D engine]:::good
```

| Unit | Flexibility | Energy per frame | Typical work | API |
|---|---|---|---|---|
| CPU, scalar | Total | Highest | Headers, control, rare codecs | C |
| CPU, SIMD | Total, by hand | 3 to 10 times lower than scalar | dav1d, x264, swscale | Intrinsics, assembly |
| GPU compute | High, needs parallel work | Medium | Filters, neural networks, FFV1 in FFmpeg | CUDA, OpenCL, Vulkan |
| GPU rendering | Medium | Medium | Color conversion, composition, display | OpenGL ES, Vulkan |
| Codec engine (ASIC) | None: a list of codecs and profiles | Lowest | Decode and encode | VA-API, NVDEC, NVENC, V4L2 M2M |
| Image processing engine | Parameters only | Lowest | Scaling, denoise, deinterlace, ISP | VA-API VideoProc, V4L2, libcamera |
| Audio DSP | Firmware | Lowest | Echo cancellation, mixing, wake word | ALSA topology (SOF) |

A codec engine is a separate circuit. It works while the 3D part sleeps. This has two consequences. "GPU usage 0 %" in a monitor does not mean that no hardware decoding takes place. And a fast gaming GPU does not decode video faster than a small one of the same generation, if both contain the same engine.

| | Integrated GPU | Discrete GPU | SoC accelerator |
|---|---|---|---|
| Memory | Shared with the CPU: cheap exchange | Its own; each transfer crosses PCIe | Shared; often needs contiguous memory (CMA) |
| Kernel interface | DRM render node | DRM render node or vendor node | V4L2, sometimes vendor nodes |
| Example | Intel Iris Xe, AMD APU | NVIDIA RTX, AMD RX, Intel Arc | Hantro, rkvdec, VideoCore |

### The levels of evidence

```mermaid
---
title: Five levels between the silicon and a proof
---
flowchart TB
  A[1. Theory: the vendor documents the feature for this chip]:::hw --> B[2. Driver: kernel module, firmware, user-space driver announce it]:::kernel
  B --> C[3. Library: compiled with the API]:::user
  C --> D[4. Application: offers an option or an element]:::user
  D --> E[5. Tested: a stream was processed and the pictures are right]:::good
  A -.->|no driver for Linux| X[Not usable]:::bad
  B -.->|package missing| X
  C -.->|build option missing| X
  D -.->|profile, level, size refused| X
```

[Chapter 34](../34-hardware-compatibility/README.md) turns this figure into a program that fills a matrix.

## CPU features

### Instruction sets

| Family | Extensions | Vector width | Remark |
|---|---|--:|---|
| x86 | MMX | 64 bits | 1997; only of historical interest |
| x86 | SSE, SSE2, SSE3, SSSE3, SSE4.1, SSE4.2 | 128 bits | SSE2 is guaranteed on x86-64; SSSE3 adds the byte shuffle that codecs need |
| x86 | AVX, AVX2, FMA | 256 bits | AVX2 brings the integer operations; level x86-64-v3 |
| x86 | AVX-512 (F, BW, DQ, VL, VNNI...) | 512 bits | Servers, AMD Zen 4 and later; absent from most Intel laptops |
| ARM | NEON (ASIMD) | 128 bits | Guaranteed on 64-bit ARM |
| ARM | dotprod, i8mm | 128 bits | Large gain for motion estimation |
| ARM | SVE, SVE2 | 128 to 2048 bits | The program does not know the width when it is compiled |
| RISC-V | V | Implementation defined | FFmpeg contains RVV code |

```bash
lscpu | grep -E 'Model name|Flags'                      # decoded by util-linux
grep -m1 -oE 'avx[^ ]*|sse4_2|ssse3' /proc/cpuinfo      # kernel names; "pni" means SSE3
cpuid -1 | grep -iE 'avx2|avx512f|vnni'                 # raw CPUID leaves, x86 only
/lib64/ld-linux-x86-64.so.2 --help | grep supported     # x86-64-v2, v3, v4 levels
gcc -march=native -Q --help=target | grep -E 'march|mavx2'         # what GCC would use
clang -march=native -E -v - < /dev/null 2>&1 | grep -o 'target-feature +[a-z0-9.]*' | head
```

`/proc/cpuinfo` shows only what the kernel accepts to use. A flag can be missing because the firmware disabled it, or because a virtual machine presents a generic CPU model. In QEMU, `-cpu host` transmits the real features.

### Detection inside a program

A program distributed as a package must run on all CPUs. It therefore contains several versions of a function and selects one at run time.

```c file=examples/gpu-detection/cpu_features.c tag=clones
/* One source, several machine versions: the loader picks one at startup (IFUNC). */
#if defined(__x86_64__)
__attribute__((target_clones("default", "sse4.1", "avx2", "arch=x86-64-v4")))
#endif
void blend(uint8_t *restrict d, const uint8_t *a, const uint8_t *b, int alpha, int n)
{
    for (int i = 0; i < n; i++)
        d[i] = (a[i] * alpha + b[i] * (256 - alpha) + 128) >> 8;
}

__attribute__((optimize("no-tree-vectorize"), noinline))
void blend_scalar(uint8_t *restrict d, const uint8_t *a, const uint8_t *b, int alpha, int n)
{
    for (int i = 0; i < n; i++)
        d[i] = (a[i] * alpha + b[i] * (256 - alpha) + 128) >> 8;
}
```

```c file=examples/gpu-detection/cpu_features.c tag=detect
#if defined(__x86_64__)
#define F(x) if (__builtin_cpu_supports(x)) printf(" %s", x)
    __builtin_cpu_init();
    F("mmx"); F("sse"); F("sse2"); F("sse3"); F("ssse3"); F("sse4.1"); F("sse4.2");
    F("avx"); F("avx2"); F("avx512f"); F("avx512bw"); F("avx512vnni");
#elif defined(__aarch64__)
    unsigned long h = getauxval(AT_HWCAP), h2 = getauxval(AT_HWCAP2);
    printf("%s%s%s%s", h & HWCAP_ASIMD ? " neon" : "", h & HWCAP_ASIMDDP ? " dotprod" : "",
           h & HWCAP_SVE ? " sve" : "", h2 & HWCAP2_SVE2 ? " sve2" : "");
#endif
```

Result on the laboratory machine (Intel Core i7-1360P, no AVX-512):

```text
 mmx sse sse2 sse3 ssse3 sse4.1 sse4.2 avx avx2
blend of a 1920x1080 plane: scalar 2.07 ms, dispatched 0.41 ms, x5.0, identical: yes
```

To know why a loop is slow, ask the compiler:

```bash
gcc -O3 -mavx2 -fopt-info-vec-all blend.c 2>&1 | grep -E 'optimized|missed' | head
clang -O3 -mavx2 -Rpass=loop-vectorize -Rpass-missed=loop-vectorize blend.c
```

### How FFmpeg uses the CPU

FFmpeg contains assembly code for each hot function (inverse transform, motion compensation, deblocking). `av_get_cpu_flags()` detects the CPU once, and each codec fills a table of function pointers with the best version.

```mermaid
---
title: Selection of the assembly functions in FFmpeg
---
sequenceDiagram
  participant A as avcodec_open2()
  participant D as H264DSPContext
  participant C as libavutil/cpu
  A->>D: ff_h264dsp_init(ctx, bit depth)
  D->>D: fill the pointers with C functions
  D->>C: av_get_cpu_flags()
  C-->>D: SSE2, SSSE3, AVX2
  D->>D: replace pointers: SSE2, then SSSE3, then AVX2
  A->>D: ctx.idct_add(...) for each block
```

```bash
ffmpeg -v debug -f lavfi -i nullsrc -t 0 -f null - 2>&1 | grep -i 'cpu flags\|using cpu' 
ffmpeg -cpuflags 0 -benchmark -i in.mp4 -f null -            # plain C: measure the gain of SIMD
ffmpeg -cpuflags +sse2 -benchmark -i in.mp4 -f null -        # limit to one level
x264 --help | grep -i asm; x265 --version     # external encoders detect the CPU themselves
```

> [!NOTE]
> We tried to publish the gain of each level for a complete H.264 and HEVC decode. The figures contradicted each other (AVX2 slower than SSE2), because the laptop was heavily loaded and mixes fast and slow cores. They are not printed. On a quiet machine, pin the process with `taskset -c 0`, and count `instructions:u` with `perf stat` in addition to the time.

## Enumerating the GPUs

### Generic tools

| Tool | Shows | Does not show |
|---|---|---|
| `lspci -nnk` | PCI identity, kernel driver bound, candidate modules | User-space drivers, codecs |
| `lshw -C display` | The same, with resources and resolution | Codecs |
| `ls -l /dev/dri/by-path` | Which node belongs to which PCI slot | Platform GPUs without PCI |
| `eglinfo -B` | EGL and OpenGL per platform; works without a display (surfaceless) | Codecs |
| `glxinfo -B` | OpenGL through X11 or Xwayland, video memory | Needs an X display |
| `vulkaninfo --summary` | Vulkan devices, driver name and version | Video codecs: use the program below |
| `clinfo -l` | OpenCL platforms and devices | Codecs |
| `vainfo` | VA-API profiles and entry points | NVIDIA (without a translation driver) |
| `vdpauinfo` | VDPAU decoders; needs X11 | Encoders: VDPAU has none |
| `nvidia-smi` | NVIDIA driver, memory, usage, processes | Codec profiles |
| `rocminfo`, `amd-smi`, `rocm-smi` | AMD compute agents; usage and clocks | Codec profiles |
| `sycl-ls`, `xpu-smi` | Intel oneAPI devices; Intel data center GPU state | Codec profiles |
| `vpl-inspect` | Intel VPL codecs, sizes, formats, memory types | Other vendors |

```text
$ lspci -nnk | grep -A3 -E 'VGA|3D|Display'
00:02.0 VGA compatible controller [0300]: Intel Raptor Lake-P [Iris Xe Graphics] [8086:a7a0]
	Kernel driver in use: i915
02:00.0 3D controller [0302]: NVIDIA GA107GLM [RTX A500 Laptop GPU] [10de:25bb]
	Kernel driver in use: nvidia
```

This is a hybrid laptop. The class **VGA** drives the screens; the class **3D controller** has no output. Two GPUs mean two render nodes, two VA-API answers, and one frequent error: the wrong node.

```bash
for r in /sys/class/drm/renderD*; do           # node, driver, PCI identity, without any tool
    printf '%s %s %s:%s\n' "/dev/dri/${r##*/}" "$(basename "$(readlink -f "$r/device/driver")")" \
           "$(cat "$r/device/vendor")" "$(cat "$r/device/device")"
done
```

```text
/dev/dri/renderD128 i915 0x8086:0xa7a0
/dev/dri/renderD129 nvidia 0x10de:0x25bb
```

> [!WARNING]
> The numbers `128` and `129` follow the order in which the drivers were loaded. They can change after a kernel update. In a service, use `/dev/dri/by-path/pci-0000:00:02.0-render`.

### GPU families

| GPU | Kernel driver | OpenGL, Vulkan | Codec API | Firmware |
|---|---|---|---|---|
| Intel integrated, Arc | `i915`, `xe` | Mesa iris, ANV | VA-API (iHD), VPL | `i915/*_guc*`, `*_huc*` |
| AMD | `amdgpu` | Mesa radeonsi, RADV | VA-API (radeonsi), Vulkan Video, AMF | `amdgpu/*_vcn*` |
| NVIDIA, vendor driver | `nvidia`, `nvidia_drm`, `nvidia_uvm` | NVIDIA | NVDEC, NVENC, Vulkan Video | `nvidia/*/gsp_*.bin` |
| NVIDIA, Nouveau | `nouveau` | Mesa NVK, nvc0 | None in practice on recent GPUs | `nvidia/*` |
| ARM Mali | `panfrost`, `panthor`, `lima` | Mesa | None: the codec is a separate V4L2 device | — |
| Qualcomm Adreno | `msm` | Mesa freedreno, Turnip | V4L2 (`venus`, `iris`) | `qcom/*` |
| Broadcom VideoCore | `v3d`, `vc4` | Mesa v3d | V4L2 (`bcm2835-codec`, `rpi-hevc-dec`) | In the boot files |
| Virtual machine | `virtio_gpu` | Mesa virgl, Venus | Experimental | — |

On an SoC, the GPU and the video codec are different blocks with different drivers. A Mali GPU never decodes video.

### Engines

```bash
ls /sys/class/drm/card1/engine                         # Intel only
cat /sys/class/drm/card1/engine/vcs0/capabilities
```

```text
bcs0  rcs0  vcs0  vcs1  vecs0
hevc sfc
```

| Name | Intel | NVIDIA equivalent | AMD equivalent |
|---|---|---|---|
| Render, compute | `rcs`, `ccs` | SM (`sm`) | GFX, compute |
| Copy | `bcs` | CE | SDMA |
| Video codec | `vcs0`, `vcs1` | NVDEC (`dec`), NVENC (`enc`) | VCN (`dec`, `enc`) |
| Video enhancement | `vecs` | — (CUDA) | — (shaders) |
| JPEG, optical flow | in `vcs` | NVJPG (`jpg`), OFA (`ofa`) | JPEG |

Two `vcs` engines decode two streams at the same time. They do not accelerate one stream, except for special cases such as large HEVC and AV1 pictures with tiles.

## Comparison of the codec APIs

| | VA-API | NVDEC, NVENC | Intel VPL (Quick Sync) | Vulkan Video | V4L2 M2M |
|---|---|---|---|---|---|
| Origin | Intel, 2007 | NVIDIA | Intel; follows Media SDK | Khronos, 2021–2024 | Linux kernel |
| Vendors | Intel, AMD, others | NVIDIA | Intel | All, if the driver has it | SoC |
| Level of the API | Low: slices and tables | Medium: complete pictures | High: bitstream in, frames out | Very low | High (stateful), low (stateless) |
| Parses the bitstream? | No, the application | NVDEC parser available | Yes | No | Stateful: yes |
| Rate control | Driver | Driver, very complete | Library, very complete | Driver or application | Firmware |
| Memory sharing | DMA-BUF | CUDA, Vulkan; DMA-BUF limited | VA surfaces, DMA-BUF | `VkImage`, DMA-BUF | DMA-BUF |
| Device | Render node | `/dev/nvidia*` | Render node | Render node, `/dev/nvidia*` | `/dev/video*` |
| License of the driver | Free, Intel has a non-free encoder variant | Proprietary | Free | Depends | GPL |
| FFmpeg | `vaapi` | `cuda`, `*_nvenc` | `qsv` | `vulkan` | `*_v4l2m2m`, `v4l2request` patches |
| GStreamer | `va` plug-in | `nvcodec` | `qsv` | `vulkan` | `video4linux2`, `v4l2codecs` |
| Choose it for | Portable desktop software | Best features on NVIDIA | Many streams on Intel | One code for several vendors | Embedded boards |

**VDPAU** (NVIDIA, 2008) is an older decode-only API bound to X11. New code should not use it. **OpenMAX IL** (Khronos, 2005) was the codec API of Android and of the first Raspberry Pi. It is abandoned: the kernel offers V4L2, and FFmpeg 8 marked its OpenMAX encoders as deprecated.

## VA-API

### Structure

```mermaid
---
title: VA-API components
---
flowchart LR
  A[Application or framework]:::user --> L[libva.so]:::user
  A --> LD[libva-drm, libva-wayland, libva-x11]:::user
  L -->|dlopen| D1[iHD_drv_video.so]:::kernel
  L -->|dlopen| D2[radeonsi_drv_video.so]:::kernel
  L -->|dlopen| D3[nvidia_drv_video.so, decode only]:::sec
  D1 --> K1["/dev/dri/renderD128, i915 or xe"]:::hw
  D2 --> K2["/dev/dri/renderD*, amdgpu"]:::hw
  D3 --> K3[NVDEC]:::hw
```

`libva` is only a dispatcher. It asks the kernel for the driver name of the node, then loads `<name>_drv_video.so`.

| Driver file | Hardware | Debian package | Fedora package |
|---|---|---|---|
| `iHD_drv_video.so` | Intel Broadwell (2014) and later | `intel-media-va-driver`, `-non-free` | `libva-intel-media-driver` |
| `i965_drv_video.so` | Intel up to about 2019 | `i965-va-driver` | `libva-intel-driver` |
| `radeonsi_drv_video.so` | AMD | `mesa-va-drivers` | `mesa-va-drivers-freeworld` for H.264 and HEVC |
| `nvidia_drv_video.so` | NVIDIA, through NVDEC, decode only | `nvidia-vaapi-driver` | `libva-nvidia-driver` |

> [!NOTE]
> Distributions remove patented codecs. The free Intel package of Debian has no low-power encoder for some codecs, and the Mesa of Fedora has no H.264 or HEVC. `vainfo` then shows a shorter list with the same hardware.

| Variable | Effect |
|---|---|
| `LIBVA_DRIVER_NAME=iHD` | Forces a driver. The first test when `vaInitialize` fails |
| `LIBVA_DRIVERS_PATH=/dir` | Other directory; useful in containers |
| `LIBVA_MESSAGING_LEVEL=0` | Silences the information lines |
| `LIBVA_TRACE=/tmp/va` | Writes every call and every parameter in files |

### Reading vainfo

```bash
vainfo --display drm --device /dev/dri/renderD128       # without X11 or Wayland
vainfo -a --display drm --device /dev/dri/renderD128    # with all attributes
```

```text
vainfo: Driver version: Intel iHD driver for Intel(R) Gen Graphics - 25.2.3 ()
      VAProfileH264High               :	VAEntrypointVLD
      VAProfileH264High               :	VAEntrypointEncSlice
      VAProfileH264High               :	VAEntrypointEncSliceLP
      VAProfileHEVCMain10             :	VAEntrypointVLD
      VAProfileHEVCMain10             :	VAEntrypointEncSlice
      VAProfileVP8Version0_3          :	VAEntrypointVLD
      VAProfileAV1Profile0            :	VAEntrypointVLD
      VAProfileNone                   :	VAEntrypointVideoProc
...
```

| Entry point | Meaning |
|---|---|
| `VLD` | Full decoding, from the variable-length codes. This is "hardware decoding" |
| `EncSlice` | Encoding; part of the work runs on the shaders of the render engine |
| `EncSliceLP` | Low-power encoding, entirely on the fixed-function engine. Intel needs the HuC firmware for its rate control |
| `EncPicture` | Encoding of complete pictures: JPEG |
| `VideoProc` | Scaling, color conversion, deinterlacing, denoise, tone mapping |
| `FEI`, `Stats` | Access to motion vectors and statistics, Intel only |
| `IDCT`, `MoComp` | Partial decoding on very old hardware |

In this example, VP8 and AV1 have only `VLD`: this GPU decodes them but does not encode them. FFmpeg still lists `vp8_vaapi` and `av1_vaapi`.

### The API: discover

```c file=examples/gpu-detection/va_enum.c tag=enum
    int fd = open(node, O_RDWR | O_CLOEXEC);  /* a render node: no display server needed */
    if (fd < 0) { perror(node); return 1; }
    VADisplay dpy = vaGetDisplayDRM(fd);
    vaSetInfoCallback(dpy, NULL, NULL);               /* silence the "libva info" lines */
    int major, minor;
    CHECK(vaInitialize(dpy, &major, &minor));
    printf("%s: VA-API %d.%d, %s\n", node, major, minor, vaQueryVendorString(dpy));

    int np = vaMaxNumProfiles(dpy), ne;
    VAProfile *prof = malloc(np * sizeof *prof);
    VAEntrypoint *ep = malloc(vaMaxNumEntrypoints(dpy) * sizeof *ep);
    CHECK(vaQueryConfigProfiles(dpy, prof, &np));
    for (int i = 0; i < np; i++) {
        CHECK(vaQueryConfigEntrypoints(dpy, prof[i], ep, &ne));
        printf("%s\n", vaProfileStr(prof[i]) + strlen("VAProfile"));
        for (int j = 0; j < ne; j++) {
            VAConfigAttrib a[] = {
                {.type = VAConfigAttribRTFormat},
                {.type = VAConfigAttribMaxPictureWidth}, {.type = VAConfigAttribMaxPictureHeight},
                {.type = VAConfigAttribRateControl}, {.type = VAConfigAttribEncMaxRefFrames},
            };
            CHECK(vaGetConfigAttributes(dpy, prof[i], ep[j], a, 5));
            printf("  %-11s", vaEntrypointStr(ep[j]) + strlen("VAEntrypoint"));
            if (a[1].value != VA_ATTRIB_NOT_SUPPORTED)
                printf(" max %ux%u", a[1].value, a[2].value);
            print_bits(a[0].value, rt_names);
            if (a[3].value != VA_ATTRIB_NOT_SUPPORTED) {
                printf(" | rate control:");
                print_bits(a[3].value, rc_names);
            }
            if (a[4].value != VA_ATTRIB_NOT_SUPPORTED)
                printf(" | refs L0=%u L1=%u", a[4].value & 0xffff, a[4].value >> 16);
            printf("\n");
            if (formats)
                surface_formats(dpy, prof[i], ep[j]);
        }
    }
```

The surface formats belong to a *configuration*, that is, to a pair of profile and entry point:

```c file=examples/gpu-detection/va_enum.c tag=formats
/* The pixel formats of the surfaces depend on the configuration: create it, then ask. */
static void surface_formats(VADisplay dpy, VAProfile p, VAEntrypoint e)
{
    VAConfigID cfg;
    unsigned n = 0;
    if (vaCreateConfig(dpy, p, e, NULL, 0, &cfg) != VA_STATUS_SUCCESS)
        return;                                       /* needs attributes, for example Stats */
    vaQuerySurfaceAttributes(dpy, cfg, NULL, &n);
    VASurfaceAttrib *a = calloc(n + 1, sizeof *a);
    if (vaQuerySurfaceAttributes(dpy, cfg, a, &n) != VA_STATUS_SUCCESS)
        n = 0;                                        /* optional: not implemented for all */
    printf("      surfaces:");
    for (unsigned i = 0; i < n; i++) {
        unsigned v = a[i].value.value.i;
        if (a[i].type == VASurfaceAttribPixelFormat)
            printf(" %.4s", (char *)&v);
        else if (a[i].type == VASurfaceAttribMemoryType)
            printf(" [memory types 0x%x%s]", v,
                   v & VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2 ? ": DRM PRIME 2" : "");
    }
    printf("\n");
    free(a);
    CHECK(vaDestroyConfig(dpy, cfg));
}
```

```text
$ ./va_enum
H264High
  VLD         max 8192x8192 420 422 RGB32
  EncSlice    max 4096x4096 420 | rate control: CQP CBR VBR ICQ QVBR AVBR VCM | refs L0=8 L1=2
HEVCMain10
  VLD         max 16384x16384 420 420/10
  EncSliceLP  max 16384x12288 420 420/10 422 422/10 444 444/10 RGB32 | rate control: CQP CBR ...
AV1Profile0
  VLD         max 16384x16384 420 420/10
```

The driver answers per profile. "H.264: yes" hides three facts of this output: no 10-bit profile, 4096×4096 at most for the encoder but 8192×8192 for the decoder, and only two backward references.

| Rate control | Meaning | Use |
|---|---|---|
| CQP | Fixed quantizer | Tests, constant quality |
| CBR | Constant bitrate | Broadcast, conference |
| VBR | Variable bitrate with a maximum | Files, streaming |
| ICQ | Constant quality, similar to CRF | Files |
| QVBR | Constant quality with a maximum bitrate | Streaming; often the best choice |
| AVBR, VCM | Relaxed average; video conference | Rare |

### The API: process a picture

Every VA-API operation has the same life, for a decoder, an encoder, or a filter.

```mermaid
---
title: Life of a VA-API operation
---
sequenceDiagram
  participant A as Application
  participant V as libva and driver
  participant K as Kernel
  participant H as Video engine
  A->>V: vaInitialize()
  A->>V: vaCreateConfig(profile, entry point)
  A->>V: vaCreateSurfaces(n), vaCreateContext(config, surfaces)
  loop each picture
    A->>V: vaCreateBuffer(picture parameters), vaCreateBuffer(slices)
    A->>V: vaBeginPicture(target surface)
    A->>V: vaRenderPicture(buffers)
    A->>V: vaEndPicture()
    V->>K: submit a batch
    K->>H: run
    A->>V: vaSyncSurface(target)
    H-->>K: fence signaled
    V-->>A: the surface is ready
    A->>V: vaMapBuffer() or vaExportSurfaceHandle()
  end
  A->>V: vaDestroyContext, vaDestroySurfaces, vaDestroyConfig, vaTerminate
```

| Function | Role | Error to expect |
|---|---|---|
| `vaInitialize` | Loads the driver | `unknown libva error`: driver file missing |
| `vaTerminate` | Frees the display; call it before closing the descriptor | — |
| `vaQueryConfigProfiles` | List of codecs and profiles | — |
| `vaQueryConfigEntrypoints` | List of operations for a profile | `VA_STATUS_ERROR_UNSUPPORTED_PROFILE` |
| `vaGetConfigAttributes` | Sizes, formats, rate control | Value `VA_ATTRIB_NOT_SUPPORTED` |
| `vaCreateConfig` | Selects profile, entry point, attributes | `UNSUPPORTED_ENTRYPOINT` |
| `vaCreateSurfaces` | Allocates pictures, or imports DMA-BUFs | `RESOLUTION_NOT_SUPPORTED` |
| `vaCreateContext` | Binds a configuration, a size, and the target surfaces | `ALLOCATION_FAILED`: memory exhausted |
| `vaCreateBuffer` | Parameters, slices, coded output | `INVALID_CONTEXT` |
| `vaBeginPicture` | Selects the target surface | — |
| `vaRenderPicture` | Gives the parameter buffers | `INVALID_BUFFER` |
| `vaEndPicture` | Submits the work and returns at once | `DECODING_ERROR`, `HW_BUSY` |
| `vaSyncSurface` | Waits for the end | `OPERATION_FAILED`: GPU reset, corrupted stream |
| `vaDeriveImage`, `vaGetImage` | Direct view or linear copy of a surface | `OPERATION_FAILED`: tiled, use `vaGetImage` |
| `vaMapBuffer`, `vaUnmapBuffer` | CPU access to a buffer or an image | — |
| `vaExportSurfaceHandle` | DMA-BUF descriptors ([Chapter 28](../28-zero-copy-and-memory-management/README.md)) | `UNIMPLEMENTED` on old drivers |
| `vaDestroyContext`, `vaDestroySurfaces` | Release, in this order | — |

The program below scales a picture on the video engine. It uses no framework, and it checks the pixels of the result.

```c file=examples/hardware-acceleration/vaapi/va_scale.c tag=process
    VAConfigID cfg;
    VAContextID ctx;
    VASurfaceID src, dst;
    VAConfigAttrib rt = {.type = VAConfigAttribRTFormat, .value = VA_RT_FORMAT_YUV420};
    CHECK(vaCreateConfig(dpy, VAProfileNone, VAEntrypointVideoProc, &rt, 1, &cfg));
    CHECK(vaCreateSurfaces(dpy, VA_RT_FORMAT_YUV420, SW, SH, &src, 1, NULL, 0));
    CHECK(vaCreateSurfaces(dpy, VA_RT_FORMAT_YUV420, DW, DH, &dst, 1, NULL, 0));
    CHECK(vaCreateContext(dpy, cfg, DW, DH, VA_PROGRESSIVE, &dst, 1, &ctx));
    fill(dpy, src);

    VAProcPipelineParameterBuffer pp = {.surface = src, .filter_flags = VA_FILTER_SCALING_HQ};
    VABufferID buf;
    double t0 = now();
    CHECK(vaCreateBuffer(dpy, ctx, VAProcPipelineParameterBufferType, sizeof pp, 1, &pp, &buf));
    CHECK(vaBeginPicture(dpy, ctx, dst));             /* which surface receives the result */
    CHECK(vaRenderPicture(dpy, ctx, &buf, 1));        /* parameters; for a decoder: slices too */
    CHECK(vaEndPicture(dpy, ctx));                    /* submits the job to the kernel, returns */
    double t1 = now();
    CHECK(vaSyncSurface(dpy, dst));                   /* waits for the hardware */
    double t2 = now();
    CHECK(vaDestroyBuffer(dpy, buf));
```

```c file=examples/hardware-acceleration/vaapi/va_scale.c tag=map
/* CPU access: an image describes the layout (pitches, offsets), a buffer holds the data. */
static void fill(VADisplay dpy, VASurfaceID s)
{
    VAImage img;
    unsigned char *p;
    CHECK(vaDeriveImage(dpy, s, &img));               /* direct view; may fail: then vaPutImage */
    CHECK(vaMapBuffer(dpy, img.buf, (void **)&p));
    for (int y = 0; y < SH; y++)
        for (int x = 0; x < SW; x++)
            p[img.offsets[0] + y * img.pitches[0] + x] = ramp(x, SW);
    for (int y = 0; y < SH / 2; y++)
        for (int x = 0; x < SW; x++)
            p[img.offsets[1] + y * img.pitches[1] + x] = x & 1 ? 160 : 100;
    CHECK(vaUnmapBuffer(dpy, img.buf));
    CHECK(vaDestroyImage(dpy, img.image_id));
}
```

```text
$ ./va_scale
1920x1080 -> 640x360: submit 2.21 ms, wait 0.43 ms, largest luma error 4
```

`vaEndPicture` returns before the work is finished. A program that measures the time without `vaSyncSurface` measures nothing.

- **Decoder**: the application parses the stream, keeps the list of reference pictures, and fills `VAPictureParameterBufferH264`, `VAIQMatrixBufferH264`, and one `VASliceParameterBufferH264` with one `VASliceDataBufferType` per slice. This is about 1500 lines for H.264. Use libavcodec or the GStreamer codec parsers unless you write a framework.
- **Encoder**: the application fills the sequence, picture, and slice parameters, gives a coded buffer (`VAEncCodedBufferType`), and reads a list of `VACodedBufferSegment` after the synchronization. It also writes the headers, if the driver asks for *packed headers*.

## NVIDIA

### Components

| Component | File | Role |
|---|---|---|
| Kernel modules | `nvidia`, `nvidia_modeset`, `nvidia_drm`, `nvidia_uvm` | Hardware, display, DRM node, unified memory for CUDA |
| CUDA driver | `libcuda.so.1` | Contexts, memory, kernels |
| NVDEC | `libnvcuvid.so.1` | Decoding |
| NVENC | `libnvidia-encode.so.1` | Encoding |
| Management | `libnvidia-ml.so.1` | `nvidia-smi` |
| Video Codec SDK | Headers and samples | Needed only to compile; the free `nv-codec-headers` replace it in FFmpeg |

```mermaid
---
title: Three independent parts of an NVIDIA GPU
---
flowchart LR
  P[Packets]:::net --> D[NVDEC engine]:::good --> M[Video memory: NV12, P010]:::kernel
  M --> C[CUDA cores: filters, AI]:::sec --> M
  M --> E[NVENC engine]:::good --> O[Packets]:::net
  M -.->|cuvidMapVideoFrame, then a PCIe copy| H[System memory]:::bad
```

CUDA compute, NVDEC, and NVENC are different circuits with separate load counters. CUDA is the common language for memory and contexts, which is why FFmpeg calls the decoder `cuda` and why `libcuda` must load even for a simple transcode. **Nouveau**, the free driver, does not expose NVENC, and its decoder support stops at old generations.

### nvidia-smi

```bash
nvidia-smi                                   # summary: driver, memory, processes
nvidia-smi -L                                # list of GPUs, with their UUID
nvidia-smi -q -d ENCODER_STATS,UTILIZATION   # detailed sections; -q alone prints everything
nvidia-smi dmon -s ucpm                      # one line per second: load, clocks, power, memory
nvidia-smi pmon -s um                        # the same per process: sm, mem, enc, dec
nvidia-smi --query-gpu=name,driver_version,utilization.encoder,utilization.decoder,power.draw \
           --format=csv -l 1                 # for scripts
```

```text
$ nvidia-smi dmon -c 1
# gpu    pwr  gtemp  mtemp     sm    mem    enc    dec    jpg    ofa   mclk   pclk
# Idx      W      C      C      %      %      %      %      %      %    MHz    MHz
    0      3     54      -      0      0      0      0      0      0    405    210
```

### Capabilities from the API

`nvidia-smi` does not list the codecs. Two functions do. NVDEC answers for each combination of codec, chroma format, and depth:

```c file=examples/gpu-detection/nvcaps.c tag=dec
        for (size_t c = 0; c < sizeof dec / sizeof *dec; c++)
            for (int depth = 8; depth <= 12; depth += 2)
                for (int chroma = 1; chroma <= 3; chroma++) {      /* 4:2:0, 4:2:2, 4:4:4 */
                    CUVIDDECODECAPS k = {.eCodecType = dec[c].id, .eChromaFormat = chroma,
                                         .nBitDepthMinus8 = depth - 8};
                    if (cv->cuvidGetDecoderCaps(&k) == CUDA_SUCCESS && k.bIsSupported)
                        printf("  decode %-6s %2d-bit 4:%s  %ux%u to %ux%u, %d engine(s)\n",
                               dec[c].name, depth,
                                       chroma == 1 ? "2:0" : chroma == 2 ? "2:2" : "4:4",
                               k.nMinWidth, k.nMinHeight, k.nMaxWidth, k.nMaxHeight,
                                       k.nNumNVDECs);
                }
```

NVENC needs an open session:

```c file=examples/gpu-detection/nvcaps.c tag=enc
static int cap(NV_ENCODE_API_FUNCTION_LIST *f, void *enc, GUID codec, NV_ENC_CAPS what)
{
    NV_ENC_CAPS_PARAM p = {.version = NV_ENC_CAPS_PARAM_VER, .capsToQuery = what};
    int v = 0;
    f->nvEncGetEncodeCaps(enc, codec, &p, &v);
    return v;
}

static int encoders(CUcontext ctx)
{
    NvencFunctions *nv = NULL;
    uint32_t max = 0, n = 0;
    if (nvenc_load_functions(&nv, NULL)) { puts("NVENC: library not found"); return 1; }
    nv->NvEncodeAPIGetMaxSupportedVersion(&max);
    printf("NVENC: driver supports API %u.%u, this program was built for %d.%d\n",
           max >> 4, max & 15, NVENCAPI_MAJOR_VERSION, NVENCAPI_MINOR_VERSION);
    if (max < (NVENCAPI_MAJOR_VERSION << 4 | NVENCAPI_MINOR_VERSION)) {
        puts("  the driver is too old for these headers");
        return 1;
    }
    NV_ENCODE_API_FUNCTION_LIST f = {.version = NV_ENCODE_API_FUNCTION_LIST_VER};
    nv->NvEncodeAPICreateInstance(&f);
    NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS o = {
        .version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER, .device = ctx,
        .deviceType = NV_ENC_DEVICE_TYPE_CUDA, .apiVersion = NVENCAPI_VERSION};
    void *enc = NULL;
    NVENCSTATUS s = f.nvEncOpenEncodeSessionEx(&o, &enc);
    if (s) { printf("  cannot open a session: %d\n", s); return 1; }
    f.nvEncGetEncodeGUIDCount(enc, &n);
    GUID *g = calloc(n, sizeof *g);
    f.nvEncGetEncodeGUIDs(enc, g, n, &n);
    for (uint32_t i = 0; i < n; i++) {
#define CAP(x) cap(&f, enc, g[i], NV_ENC_CAPS_##x)
        printf("  encode %-5s max %dx%d, B-frames %d, 10-bit %d, 4:4:4 %d, lossless %d, "
               "look-ahead %d\n",
               same(g[i], NV_ENC_CODEC_H264_GUID) ? "H.264" :
               same(g[i], NV_ENC_CODEC_HEVC_GUID) ? "HEVC" :
               same(g[i], NV_ENC_CODEC_AV1_GUID) ? "AV1" : "?",
               CAP(WIDTH_MAX), CAP(HEIGHT_MAX), CAP(NUM_MAX_BFRAMES), CAP(SUPPORT_10BIT_ENCODE),
               CAP(SUPPORT_YUV444_ENCODE), CAP(SUPPORT_LOSSLESS_ENCODE), CAP(SUPPORT_LOOKAHEAD));
    }
    free(g);
    f.nvEncDestroyEncoder(enc);
    nvenc_free_functions(&nv);
    return 0;
}
```

```text
GPU 0: NVIDIA RTX A500 Laptop GPU
  decode H.264   8-bit 4:2:0  48x16 to 4096x4096, 1 engine(s)
  decode HEVC   10-bit 4:2:0  144x144 to 8192x8192, 1 engine(s)
  decode HEVC   12-bit 4:4:4  144x144 to 8192x8192, 1 engine(s)
  decode AV1    10-bit 4:2:0  128x128 to 8192x8192, 1 engine(s)
  ...
NVENC: driver supports API 13.0, this program was built for 13.0
  encode H.264 max 4096x4096, B-frames 4, 10-bit 0, 4:4:4 1, lossless 1, look-ahead 1
  encode HEVC  max 8192x8192, B-frames 5, 10-bit 1, 4:4:4 1, lossless 1, look-ahead 1
```

This GPU decodes AV1 and does not encode it. Pictures smaller than 144×144 are refused for HEVC: a thumbnail can fail on hardware that decodes 8K.

> [!WARNING]
> **The API version.** The program fixes the NVENC version when it is compiled; the driver has a maximum. In the laboratory, FFmpeg 9.1 built with the newest headers (SDK 13.1) refused the driver 580: `Driver does not support the required nvenc API version. Required: 13.1 Found: 13.0`. Building with the branch `sdk/13.0` of `nv-codec-headers` solved it. The FFmpeg 7.1 of Debian worked at once. Newer headers do not give more features on an old driver: they only stop working.

| Limit | Value | Where to see it |
|---|---|---|
| Encoding sessions on GeForce | A fixed number for the system, raised several times by the driver (3, 5, then 8 in 2024) | `NV_ENC_ERR_OUT_OF_MEMORY` or `OpenEncodeSessionEx failed` |
| Encoding sessions on professional cards | Not limited, except by the memory | Vendor support matrix |
| Decoding sessions | Limited by memory and engine load | — |
| B-frames, 10 bits, 4:2:2 | By generation | `nvEncGetEncodeCaps` |

### Containers

The driver has a part in the kernel and a part in user space. **Both must have the same version**, so the image must not contain the libraries: the NVIDIA Container Toolkit injects them from the host.

```bash
docker run --rm --gpus all -e NVIDIA_DRIVER_CAPABILITIES=compute,video,utility IMAGE nvidia-smi
```

The capability `video` provides `libnvcuvid` and `libnvidia-encode`. The default value is `compute,utility`: `nvidia-smi` works and FFmpeg answers `Cannot load libnvidia-encode.so.1`. For Intel and AMD, `--device /dev/dri/renderD128 --group-add $(stat -c %g /dev/dri/renderD128)` is enough, but the image must contain the VA-API driver.

### Profilers and frameworks

- **Nsight Systems** (`nsys profile --trace=cuda,video ./app`) draws a timeline of CPU threads, CUDA calls, NVDEC, and NVENC. **Nsight Compute** (`ncu`) analyses one CUDA kernel. Both are free, proprietary, and not tested here.
- **DeepStream** is a set of GStreamer plug-ins for video analytics: `nvv4l2decoder`, `nvstreammux`, `nvinfer`, `nvtracker`, `nvdsosd`. Frames stay in `memory:NVMM` from the decoder to the encoder. It requires given versions of the driver, CUDA, and Ubuntu. Not tested here.

## Intel

| Name | What it is |
|---|---|
| Quick Sync Video (QSV) | The marketing name of the codec engines |
| Media Driver (`iHD`) | The VA-API driver, for Broadwell and later |
| Media SDK (`libmfx`) | The old high-level library, archived; still the runtime up to the 11th generation |
| oneVPL, now Intel VPL (`libvpl`) | The dispatcher that replaces it, API 2.x |
| `libmfx-gen` | The runtime for the 11th generation (Xe) and later |

`libvpl` contains no codec. It searches a runtime, and that runtime calls VA-API. If `vainfo` fails, QSV fails too.

```bash
vpl-inspect                          # everything, very long
vpl-inspect -b                       # short form
intel_gpu_top -L                     # list the devices
intel_gpu_top -d drm:/dev/dri/card1  # engine load; needs CAP_PERFMON or root
sudo intel_gpu_frequency -g          # current, minimum, maximum frequency
```

```c file=examples/gpu-detection/vpl_caps.c tag=vpl
int main(void)
{
    mfxLoader ld = MFXLoad();
    int found = 0;
    for (mfxU32 i = 0; ; i++) {
        mfxImplDescription *d;
        mfxStatus s = MFXEnumImplementations(ld, i, MFX_IMPLCAPS_IMPLDESCSTRUCTURE, (mfxHDL *)&d);
        if (s == MFX_ERR_NOT_FOUND)
            break;
        if (s != MFX_ERR_NONE)
            continue;
        found++;
        printf("%s: API %d.%d, %s, vendor 0x%x, device %s\n", d->ImplName, d->ApiVersion.Major,
               d->ApiVersion.Minor, d->Impl == MFX_IMPL_TYPE_HARDWARE ? "hardware" : "software",
               d->VendorID, d->Dev.DeviceID);
        for (int k = 0; k < d->Dec.NumCodecs; k++)
            printf("  decode %.4s: %d profile(s)\n", (char *)&d->Dec.Codecs[k].CodecID,
                   d->Dec.Codecs[k].NumProfiles);
        for (int k = 0; k < d->Enc.NumCodecs; k++)
            printf("  encode %.4s: %d profile(s), bidirectional prediction %s\n",
                   (char *)&d->Enc.Codecs[k].CodecID, d->Enc.Codecs[k].NumProfiles,
                   d->Enc.Codecs[k].BiDirectionalPrediction ? "yes" : "no");
        MFXDispReleaseImplDescription(ld, d);
    }
    MFXUnload(ld);
    if (!found)
        fprintf(stderr, "no VPL implementation: install the runtime (libmfx-gen or libmfx)\n");
    return !found;
}
```

```text
mfx-gen: API 2.14, hardware, vendor 0x8086, device a7a0/0
  decode AV1 : 3 profile(s)
  decode HEVC: 5 profile(s)
  decode VVC : 0 profile(s)
  encode AVC : 6 profile(s), bidirectional prediction yes
  encode HEVC: 5 profile(s), bidirectional prediction yes
```

`VVC: 0 profile(s)` is typical: the runtime knows the codec, the hardware does not. A test for the name of the codec only would give a wrong answer.

The low-power encoders need the **HuC** firmware. Check it:

```bash
journalctl -k | grep -iE 'guc|huc'                          # "HuC: authenticated"
sudo cat /sys/kernel/debug/dri/0/gt0/uc/huc_info            # status of the firmware
```

| Generation | HEVC | VP9 | AV1 |
|---|---|---|---|
| Skylake (6th) | 8 bits decode, encode | Hybrid decode | — |
| Kaby Lake (7th) | 10 bits decode, encode | 10 bits decode, 8 bits encode | — |
| Tiger Lake to Raptor Lake (11th–13th) | 4:2:2, 4:4:4, 12 bits | Decode, encode | Decode |
| Arc, Meteor Lake, and later | The same | The same | Decode, encode |

## AMD

AMD uses free drivers from end to end: `amdgpu` in the kernel, Mesa in user space. The codec block is **VCN** (Video Core Next), which replaced UVD (decode) and VCE (encode).

```bash
vainfo --display drm --device /dev/dri/renderD128      # driver radeonsi, from mesa-va-drivers
RADV_PERFTEST=video_decode,video_encode vulkaninfo | grep VK_KHR_video    # older Mesa
sudo cat /sys/kernel/debug/dri/0/amdgpu_firmware_info | grep -i vcn
amdgpu_top --json -n 1; radeontop -d - -l 1            # engine load
rocminfo | grep -E 'Name|gfx'; amd-smi monitor         # only for compute (ROCm)
```

| VCN | GPUs | Adds |
|---|---|---|
| 1, 2 | Raven, Navi 1x | HEVC 10 bits, VP9 decode |
| 3 | Navi 2x (RX 6000) | AV1 decode |
| 4 | Navi 3x (RX 7000), Phoenix | AV1 encode |
| 5 | Navi 4x (RX 9000) | B-frames for AV1, better H.264 |

- H.264 B-frames in the encoder depend on the VCN generation. FFmpeg reports `Driver does not support B-frames` and continues without them.
- OpenCL comes from Mesa (`rusticl`) or from ROCm. Vulkan comes from RADV.
- **AMF** is the vendor API of AMD. On Linux it needs its own runtime package; VA-API is the usual way.

No AMD GPU was available in the laboratory. This section was not tested.

## Vulkan Video

A Vulkan device publishes *queue families*. A family with the bit `VIDEO_DECODE` or `VIDEO_ENCODE` is a codec engine.

```c file=examples/gpu-detection/vk_video.c tag=queues
        vkGetPhysicalDeviceQueueFamilyProperties2(dev[i], &nq, NULL);
        VkQueueFamilyVideoPropertiesKHR *vp = calloc(nq, sizeof *vp);
        VkQueueFamilyProperties2 *q = calloc(nq, sizeof *q);
        for (uint32_t k = 0; k < nq; k++) {
            vp[k].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_VIDEO_PROPERTIES_KHR;
            q[k].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2;
            q[k].pNext = &vp[k];
        }
        vkGetPhysicalDeviceQueueFamilyProperties2(dev[i], &nq, q);
        for (uint32_t k = 0; k < nq; k++) {
            printf("  queue family %u, %u queue(s):", k, q[k].queueFamilyProperties.queueCount);
            for (size_t b = 0; b < sizeof qn / sizeof *qn; b++)
                if (q[k].queueFamilyProperties.queueFlags & qn[b].bit)
                    printf(" %s", qn[b].name);
            for (size_t b = 0; b < sizeof cn / sizeof *cn; b++)
                if (vp[k].videoCodecOperations & cn[b].bit)
                    printf(", %s", cn[b].name);
            printf("\n");
        }
```

```text
NVIDIA RTX A500 Laptop GPU
  extension VK_KHR_video_decode_av1
  extension VK_KHR_video_encode_h264
  ...
  queue family 0, 16 queue(s): graphics compute transfer
  queue family 3, 1 queue(s): transfer VIDEO DECODE, decode H.264, decode HEVC, decode AV1
  queue family 4, 1 queue(s): transfer VIDEO ENCODE, encode H.264, encode HEVC

Intel(R) Iris(R) Xe Graphics (RPL-P)
  extension VK_EXT_external_memory_dma_buf
  queue family 0, 1 queue(s): graphics compute transfer
```

The same Intel engine that works perfectly with VA-API is invisible to Vulkan with this version of Mesa (25.0). The hardware is not the limit: the driver is. The program must then ask `vkGetPhysicalDeviceVideoCapabilitiesKHR` with a complete profile (codec, chroma, depth) before it creates a session.

> [!TIP]
> In a container without X11 libraries, the NVIDIA Vulkan driver did not start with `libGLX_nvidia.so.0`. A manifest that names `libEGL_nvidia.so.0`, selected with `VK_ICD_FILENAMES`, worked. The script `tests/accel-gpu.gpu.sh` creates it.

## ARM and embedded SoCs

### Stateful and stateless codecs

```mermaid
---
title: Two models of V4L2 codecs
---
flowchart TB
  subgraph SF[Stateful: firmware inside the codec]
    A1[Bitstream]:::net --> B1[Queue OUTPUT]:::kernel --> F1[Firmware: parsing, references, rate control]:::hw --> C1[Queue CAPTURE: frames]:::good
  end
  subgraph SL[Stateless: the CPU does the bookkeeping]
    A2[Bitstream]:::net --> P2[Parser in user space: libavcodec, GStreamer]:::user --> R2[Media request: slice + controls]:::kernel --> H2[Codec engine]:::hw --> C2[Queue CAPTURE: frames]:::good
  end
```

| | Stateful | Stateless |
|---|---|---|
| Examples | Qualcomm `venus`, Samsung `s5p-mfc`, Raspberry Pi `bcm2835-codec` | Rockchip and Allwinner: `hantro`, `rkvdec`, `cedrus`; MediaTek `mtk-vcodec` |
| Nodes | `/dev/videoN` | `/dev/videoN` + `/dev/mediaN` for the requests |
| Formats | `H264`, `HEVC`, `VP90` | `S264`, `S265`, `VP9F`, `AV1F` |
| FFmpeg | `h264_v4l2m2m` | `v4l2request` (patches maintained outside FFmpeg) |
| GStreamer | `v4l2h264dec` | `v4l2slh264dec` (`v4l2codecs` plug-in) |
| Robustness | Depends on the firmware | Depends on the user-space parser |

```bash
v4l2-ctl --list-devices                               # names such as "rkvdec", "hantro-vpu"
v4l2-ctl -d /dev/video10 --list-formats-out-ext       # what the codec accepts
v4l2-ctl -d /dev/video10 --list-formats-ext           # what it produces
v4l2-ctl -d /dev/video10 --list-ctrls-menus           # profiles, levels, bitrate
```

A device with `Video Memory-to-Memory` in its capabilities is a codec, a scaler, or an ISP. Its side `OUTPUT` receives **from** the application, its side `CAPTURE` gives **to** the application.

### A V4L2 encoder in C

The kernel contains a virtual codec, `vicodec`, with the simple FWHT format. The program below was run with it in the virtual machine. On a board, replace the format by `H264`.

```c file=examples/hardware-acceleration/v4l2m2m/m2m_encode.c tag=config
    /* Names are seen from the application: OUTPUT = what we send, CAPTURE = what we receive. */
    set_format(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H, v4l2_fourcc(cc[0], cc[1], cc[2], cc[3]));
    struct v4l2_pix_format raw = set_format(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT, W, H,
            V4L2_PIX_FMT_NV12);
    struct v4l2_control gop = {.id = V4L2_CID_MPEG_VIDEO_GOP_SIZE, .value = 10};
    ioctl(fd, VIDIOC_S_CTRL, &gop);                              /* optional control */
    struct queue in = make_queue(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT, V4L2_MEMORY_MMAP, 4);
    struct queue enc = make_queue(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, 4);
    for (int i = 0; i < enc.n; i++) {
        struct v4l2_buffer b = {.type = enc.type, .memory = enc.memory, .index = i};
        X(fd, VIDIOC_QBUF, &b);
    }
    stream(fd, in.type, 1);
    stream(fd, enc.type, 1);
```

```c file=examples/hardware-acceleration/v4l2m2m/m2m_encode.c tag=run
    while (!last) {
        struct pollfd p = {fd, POLLIN | (sent < frames ? POLLOUT : 0), 0};
        if (sent >= in.n && poll(&p, 1, 2000) <= 0) { fprintf(stderr, "timeout\n"); return 1; }
        if (sent < frames && (sent < in.n || p.revents & POLLOUT)) {
            struct v4l2_buffer b = {.type = in.type, .memory = in.memory, .index = sent};
            if (sent >= in.n)
                X(fd, VIDIOC_DQBUF, &b);                         /* a free raw buffer */
            draw(in.map[b.index], raw, sent);
            b.bytesused = raw.sizeimage;
            b.timestamp.tv_usec = sent * 33333 % 1000000;        /* copied to the packet */
            b.timestamp.tv_sec = sent * 33333 / 1000000;
            X(fd, VIDIOC_QBUF, &b);
            if (++sent == frames) {
                struct v4l2_encoder_cmd stop = {.cmd = V4L2_ENC_CMD_STOP};
                X(fd, VIDIOC_ENCODER_CMD, &stop);  /* drain: finish, then flag LAST */
            }
        }
        if (p.revents & POLLIN) {
            struct v4l2_buffer b = {.type = enc.type, .memory = enc.memory};
            X(fd, VIDIOC_DQBUF, &b);
            fwrite(enc.map[b.index], 1, b.bytesused, out);
            bytes += b.bytesused;
            got += b.bytesused > 0;
            last = !!(b.flags & V4L2_BUF_FLAG_LAST);
            if (!last)
                X(fd, VIDIOC_QBUF, &b);
        }
    }
```

```text
vicodec: 30 frames in, 30 packets out, 1858732 bytes (raw: 13824000)
```

Three rules make the difference between a demonstration and a program that never blocks: queue the capture buffers before the stream starts, use `poll` for both directions, and finish with `V4L2_ENC_CMD_STOP`, then read until the flag `LAST`.

### Boards and their fragmentation

| Platform | Kernel path | Vendor API | Remark |
|---|---|---|---|
| Raspberry Pi 4 | `bcm2835-codec` (H.264), `rpi-hevc-dec` | MMAL, OpenMAX: abandoned | H.264 encode up to 1080p30 |
| Raspberry Pi 5 | HEVC decode only | — | No hardware encoder, no H.264 decoder: the CPU does it |
| Rockchip RK33xx, RK35xx | `hantro`, `rkvdec`, `rkvenc` | MPP (`librockchip_mpp`), RGA for 2D | The vendor kernel has more features than the mainline kernel |
| NVIDIA Jetson | Tegra drivers | Multimedia API, `nvv4l2*` elements | Looks like V4L2, but is not compatible with it |
| Qualcomm | `venus`, `iris` | Vendor GStreamer plug-ins | Firmware signed for each device |
| NXP i.MX8 | `hantro`, `amphion-vpu` | — | Good mainline support |
| Allwinner | `cedrus` | CedarX: closed | Decode only |
| TI AM6x | `wave5` | — | H.264 and HEVC |

The Device Tree declares the codec. If its node is missing or has `status = "disabled"`, the driver never probes:

```bash
find /proc/device-tree -name '*codec*' -o -name '*vpu*' -o -name '*vdec*' | head
tr -d '\0' < /proc/device-tree/soc/video-codec@fdea0400/status      # "okay" or "disabled"
```

| Fragmentation | Consequence |
|---|---|
| Vendor kernel or mainline kernel | Different node names, controls, and bugs |
| Contiguous memory (CMA) too small | `REQBUFS` fails with `ENOMEM` for 4K: raise `cma=` on the kernel command line |
| Vendor pixel formats (tiled, compressed AFBC) | Only the display or the GPU can read them; the CPU needs a conversion |
| Firmware not redistributable | The driver loads, the first `STREAMON` fails |
| Several APIs for one chip | The application must be tested for each board and each image |

None of these boards was available in the laboratory. The V4L2 code was tested with `vicodec` only.

## A complete check in ten commands

```bash
lspci -nnk | grep -A3 -E 'VGA|3D|Display'          # 1  hardware and kernel driver
ls -l /dev/dri/by-path; id                         # 2  node, group
journalctl -k | grep -iE 'firmware|huc|vcn|gsp'    # 3  firmware
vainfo --display drm --device /dev/dri/renderD128  # 4  VA-API: profile AND entry point
nvidia-smi dmon -c 1                               # 5  NVIDIA: the driver answers
ffmpeg -hide_banner -hwaccels                      # 6  library: compiled support
ffmpeg -hide_banner -h encoder=h264_vaapi          # 7  options of the encoder
gst-inspect-1.0 va                                 # 8  elements created for this GPU
ffmpeg -v verbose -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -f null -  # 9 test
python3 tools/capability-detector/capdetect.py     # 10 all of this, as a matrix
```

GStreamer creates the elements of its `va` plug-in only for profiles that the driver announces. `gst-inspect-1.0 va` is therefore level 2 **and** level 4. The lists of FFmpeg are fixed when it is compiled: they are level 3 only.

## Common failures

| Message | Cause | Action |
|---|---|---|
| `vaInitialize failed with error code -1` | No driver file for this GPU | Install the driver package; check `LIBVA_DRIVER_NAME` |
| `Permission denied` on `/dev/dri/renderD128` | Not in the group `render` | `sudo usermod -aG render USER`, new session |
| `No usable encoding entrypoint found for profile` | The GPU does not encode this codec | Other codec, or software |
| `No usable encoding profile found` | Depth or chroma not supported (H.264 10 bits) | `format=nv12` |
| `Cannot load libcuda.so.1` | Driver absent, or container without `--gpus` | See "Containers" |
| `Driver does not support the required nvenc API version` | FFmpeg newer than the driver | Update the driver, or rebuild with older headers |
| `Device does not support the VK_KHR_video_decode_queue extension` | Vulkan driver without video | VA-API, or a newer Mesa |
| `Provided device doesn't support required NVENC features` | Codec, depth, or option absent on this generation | Read `nvcaps` |

## Summary

- The codec engine is a separate circuit. Neither the GPU model nor "GPU usage" tells what it does.
- Ask the driver for profile, entry point, depth, and size: `vainfo -a`, `nvcaps`, `vk_video`, `v4l2-ctl`.
- The lists of FFmpeg show what was compiled. The elements of the `va` plug-in show what the driver announced.
- VA-API covers Intel and AMD, NVENC and NVDEC cover NVIDIA, V4L2 covers SoCs, and Vulkan Video may one day cover all.
- Only a test that compares the pictures closes the question. Keep a software fallback.

Laboratories: [LAB-HW-07](../../labs/LAB-HW-07/README.md) (GPUs), [LAB-HW-08](../../labs/LAB-HW-08/README.md) (VA-API), [LAB-HW-09](../../labs/LAB-HW-09/README.md) (NVIDIA), [LAB-HW-10](../../labs/LAB-HW-10/README.md) (Quick Sync).
