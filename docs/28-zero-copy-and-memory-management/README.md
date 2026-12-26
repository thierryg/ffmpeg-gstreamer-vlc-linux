# Zero-Copy and Memory Management

A hardware codec makes the processing almost free. What remains is the transport: each time a frame moves between two memories, bandwidth, energy, and milliseconds are lost. This chapter explains how Linux shares frames between a camera, a codec, a GPU, and a display, and how to find the copies that nobody asked for.

![Four ways to move a frame from the camera to the encoder](../img/copies.svg)

## Memory domains

| Domain | Allocated by | Accessed by | Name in FFmpeg | Name in GStreamer caps |
|---|---|---|---|---|
| System memory | `malloc`, `mmap` | CPU | `yuv420p`, `nv12` | (none), `memory:SystemMemory` |
| V4L2 buffers | Kernel driver | Device, CPU through `mmap` | `v4l2` input | (none): mapped automatically |
| DMA-BUF | A driver or a heap | Any device that can import it | `drm_prime` | `memory:DMABuf` |
| VA surface | VA-API driver | Codec, render engine | `vaapi` | `memory:VAMemory` |
| CUDA memory | NVIDIA driver | CUDA, NVDEC, NVENC | `cuda` | `memory:CUDAMemory` |
| OpenGL texture | GL driver | Shaders, display | `opengl` | `memory:GLMemory` |
| Vulkan image | Vulkan driver | Shaders, codec, display | `vulkan` | `memory:VulkanImage` |

A frame in a GPU domain is only a *handle*. `AVFrame.data[3]` is a surface number for VA-API; the bytes are somewhere else. Reading them with the CPU is a crash or a download, never a simple pointer access.

```mermaid
---
title: Memory of a machine with two GPUs
---
flowchart LR
  subgraph S[System RAM, 30 to 80 GB/s]
    A[Application pages, cached]:::user
    B[Integrated GPU surfaces, tiled]:::kernel
  end
  C[CPU caches]:::hw <--> A
  I[Integrated GPU and codec]:::good <--> B
  A <-->|copy, conversion of the tiling| B
  subgraph V[Video RAM, 50 to 1000 GB/s]
    D[CUDA and Vulkan memory]:::sec
  end
  N[Discrete GPU and codec]:::good <--> D
  A <-->|PCIe copy, 4 to 25 GB/s| D
```

## The cost of a copy

One pass over a frame of 3840×2160 NV12 moves 12.4 MB. At 60 frames per second, it is 746 MB/s, read **and** written: 1.5 GB/s on the memory bus. A chain with three copies and two conversions easily moves 7 GB/s for one stream.

| Copy | Typical speed | Why |
|---|---|---|
| Cached memory to cached memory | 10 to 20 GB/s per core | `memcpy` with AVX2 |
| Cached to write-combining (upload) | 5 to 15 GB/s | Writes are grouped |
| Write-combining to cached (naive download) | **0.1 to 0.5 GB/s** | Each read goes to the memory, without cache |
| The same with streaming loads (`MOVNTDQA`) | 3 to 8 GB/s | `av_image_copy_uc_from()` of FFmpeg |
| System to video RAM | 4 to 25 GB/s | PCIe 3.0 ×4 to 4.0 ×16 |
| Copy by the GPU copy engine | Near the bus limit, no CPU | Asynchronous |

The third line explains many mysteries: a program that maps a GPU surface and processes the pixels in place can be fifty times slower than one that first copies them correctly.

```mermaid
---
title: Memory traffic of ONE copy, NV12 at 60 frames per second (read + write)
---
xychart-beta
  x-axis ["720p", "1080p", "1440p", "2160p", "4320p"]
  y-axis "GB/s" 0 --> 7
  bar [0.1659, 0.3732, 0.6636, 1.493, 5.972]
```

## The building blocks of the kernel

```mermaid
---
title: Objects behind a shared frame
---
classDiagram
  class DmaBuf {
    +size
    +inode
    +name
    +reservation object
    +mmap()
    +DMA_BUF_IOCTL_SYNC
  }
  class Exporter {
    <<driver>>
    +attach()
    +map_dma_buf() scatter list
    +begin_cpu_access()
  }
  class Importer {
    <<driver>>
    +dma_buf_get(fd)
    +attachment
  }
  class FileDescriptor {
    +one per process and dup()
  }
  class Fence {
    +signaled
    +wait()
  }
  class GemHandle {
    +number, valid for one DRM file
  }
  FileDescriptor --> DmaBuf : refers to
  Exporter --> DmaBuf : creates
  Importer --> DmaBuf : attaches
  DmaBuf --> Fence : read and write fences
  GemHandle --> DmaBuf : PRIME export
```

| Term | Meaning |
|---|---|
| **GEM** | The buffer manager of DRM drivers. A *handle* is a number valid only for one open file |
| **DMA-BUF** | A kernel object that represents shared memory, seen by processes as a file descriptor |
| **DRM PRIME** | The conversion between GEM handles and DMA-BUF descriptors: `drmPrimeHandleToFD`, `drmPrimeFDToHandle` |
| **GBM** | A small library that allocates buffers for the GPU and the display: `gbm_bo_create_with_modifiers2`, `gbm_bo_get_fd` |
| **EGL interop** | `EGL_EXT_image_dma_buf_import` turns a DMA-BUF into a texture; `EGL_MESA_image_dma_buf_export` does the reverse |
| **IOMMU** | Translates the addresses used by devices. It allows a device to see scattered pages as contiguous, and it isolates devices |
| **CMA** | Reserved region for devices without IOMMU that need contiguous memory |
| **Modifier** | 64-bit number that describes the tiling and compression of a buffer. 0 = `LINEAR` |
| **Fence** | "This work is finished": signaled by the hardware |

A file descriptor can cross a process boundary: a Unix socket transmits it with `SCM_RIGHTS`. This is how PipeWire and Wayland share frames without a copy.

### Description of a frame

A descriptor alone is useless. The receiver must know:

| Item | Example | Wrong value gives |
|---|---|---|
| FourCC | `NV12` | Green or purple picture |
| Width, height | 1280×720 | Import error |
| Modifier | `0x100000000000002` (Intel Y tiling) | Picture in small mixed blocks |
| Number of objects | 1, or one per plane | Import error |
| Offset of each plane | 0, 942080 | Colors displaced |
| Stride (pitch) of each plane | 1280 | Slanted picture |
| Fence | Implicit or explicit | Tearing, half-drawn frames |

**Tiling** stores a block of pixels in consecutive bytes, so that a motion vector reads few memory pages. **Compression** (Intel CCS, AMD DCC, ARM AFBC) adds metadata planes. Both sides must understand the same modifier. This is why formats are negotiated as pairs *(FourCC, modifier)*: `NV12:0x0100000000000002` in GStreamer (`drm-format`), the table of `zwp_linux_dmabuf_v1` in Wayland.

## Exporting and importing with VA-API

The program `va_dmabuf.c` proves that a DMA-BUF is one memory with two names. It opens the GPU two times, like two processes.

```c file=examples/hardware-acceleration/zero-copy/va_dmabuf.c tag=export
    VASurfaceAttrib fmt = {.type = VASurfaceAttribPixelFormat,
            .flags = VA_SURFACE_ATTRIB_SETTABLE,
                           .value = {.type = VAGenericValueTypeInteger,
                                   .value.i = VA_FOURCC_NV12}};
    CHECK(vaCreateSurfaces(a, VA_RT_FORMAT_YUV420, W, H, &sa, 1, &fmt, 1));
    VADRMPRIMESurfaceDescriptor d;
    CHECK(vaExportSurfaceHandle(a, sa, VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2,
                                VA_EXPORT_SURFACE_READ_WRITE
                                        | VA_EXPORT_SURFACE_COMPOSED_LAYERS, &d));
    printf("exported %.4s %ux%u: %u object(s), %u layer(s)\n", (char *)&d.fourcc, d.width,
            d.height,
           d.num_objects, d.num_layers);
    for (unsigned i = 0; i < d.num_objects; i++)
        printf("  object %u: fd %d, %u bytes, modifier 0x%llx\n", i, d.objects[i].fd,
               d.objects[i].size, (unsigned long long)d.objects[i].drm_format_modifier);
    for (unsigned p = 0; p < d.layers[0].num_planes; p++)
        printf("  plane %u: object %u, offset %u, pitch %u\n", p, d.layers[0].object_index[p],
               d.layers[0].offset[p], d.layers[0].pitch[p]);
```

```c file=examples/hardware-acceleration/zero-copy/va_dmabuf.c tag=import
    VASurfaceAttrib in[] = {
        {.type = VASurfaceAttribMemoryType, .flags = VA_SURFACE_ATTRIB_SETTABLE,
         .value = {.type = VAGenericValueTypeInteger,
                   .value.i = VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2}},
        {.type = VASurfaceAttribExternalBufferDescriptor, .flags = VA_SURFACE_ATTRIB_SETTABLE,
         .value = {.type = VAGenericValueTypePointer, .value.p = &d}},
    };
    /* no copy: same pages */
    CHECK(vaCreateSurfaces(b, VA_RT_FORMAT_YUV420, W, H, &sb, 1, in, 2));
    put_value(b, sb, 77);
    int va = get_value(a, sa);
    put_value(a, sa, 200);
    int vb = get_value(b, sb);
    printf("written by B: 77, read by A: %d;  written by A: 200, read by B: %d\n", va, vb);
```

```text
exported NV12 1280x720: 1 object(s), 1 layer(s)
  object 0: fd 5, 1433600 bytes, modifier 0x100000000000002
  plane 0: object 0, offset 0, pitch 1280
  plane 1: object 0, offset 942080, pitch 1280
written by B: 77, read by A: 77;  written by A: 200, read by B: 200
mmap of the DMA-BUF: byte 4096 = 200
identity of the buffer: inode 24166
PASS: one memory, two displays
```

Two details matter. The offset of plane 1 is 942080 = 1280 × **736**, not 1280 × 720: the driver aligned the height to 32 rows. And the modifier is not zero: `mmap` works, but the bytes are in tiled order.

### CPU access and cache coherency

On a PC, device access is coherent with the CPU caches in most cases. On many ARM systems it is not: the CPU can read old data from its cache, or the device can miss data that is still in the cache. The kernel solves the problem if you announce the access:

```c file=examples/hardware-acceleration/zero-copy/udmabuf.c tag=sync
static void cpu_access(int fd, int begin, int write)
{
    struct dma_buf_sync s = {
        .flags = (begin ? DMA_BUF_SYNC_START : DMA_BUF_SYNC_END) |
                 (write ? DMA_BUF_SYNC_WRITE : DMA_BUF_SYNC_READ)};
    if (ioctl(fd, DMA_BUF_IOCTL_SYNC, &s))
        perror("DMA_BUF_IOCTL_SYNC");
}
```

Call it with `START` before the first access and with `END` after the last one. It also waits for the fences of the buffer. A program that forgets it works on the PC of the developer and shows random horizontal lines on the product.

### Allocating without a device

| Source | Typical use | Access rights |
|---|---|---|
| `/dev/dma_heap/system` | Buffers shared between a camera, a codec, and a display | Root by default; udev rule |
| `/dev/dma_heap/linux,cma` or `reserved` | The same for hardware without IOMMU | Root by default |
| `/dev/udmabuf` | Give the output of a **software** decoder to the compositor without copy | Group `kvm` or `udmabuf`, depending on the distribution |
| `gbm_bo_create` | GPU and scanout | Render node |
| `VIDIOC_EXPBUF` | Buffers of a V4L2 driver | Owner of the video node |

```c file=examples/hardware-acceleration/zero-copy/udmabuf.c tag=heap
static int from_heap(const char *heap)
{
    int dev = open(heap, O_RDWR);
    if (dev < 0) { perror(heap); return -1; }
    struct dma_heap_allocation_data a = {.len = SIZE, .fd_flags = O_RDWR | O_CLOEXEC};
    int r = ioctl(dev, DMA_HEAP_IOCTL_ALLOC, &a);
    if (r) perror("DMA_HEAP_IOCTL_ALLOC");
    close(dev);
    return r ? -1 : (int)a.fd;
}
```

```c file=examples/hardware-acceleration/zero-copy/udmabuf.c tag=udmabuf
static int from_memfd(unsigned char **ram)
{
    int mem = memfd_create("frame", MFD_ALLOW_SEALING), dev = open("/dev/udmabuf", O_RDWR);
    if (mem < 0 || dev < 0) { perror("/dev/udmabuf"); return -1; }
    ftruncate(mem, SIZE);
    fcntl(mem, F_ADD_SEALS, F_SEAL_SHRINK);                     /* required: the size is fixed */
    *ram = mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
    struct udmabuf_create c = {.memfd = mem, .flags = UDMABUF_FLAGS_CLOEXEC, .offset = 0,
            .size = SIZE};
    int fd = ioctl(dev, UDMABUF_CREATE, &c);
    if (fd < 0) perror("UDMABUF_CREATE");
    close(dev); close(mem);
    return fd;
}
```

```text
udmabuf: 3112960 bytes, written in the memfd, read in the DMA-BUF: 0x5a
dma_heap: 3112960 bytes. bufinfo:
  size      flags     mode      count     exp_name  ino       name
  03112960  00000002  00080007  00000002  system    00000010  demo-frame
```

Recent versions of GStreamer have an allocator based on `udmabuf`, so that the frames of a software AV1 decoder reach the screen without a copy.

## Camera to encoder without copy

### Path of a frame

```mermaid
---
title: Zero-copy path from the camera to the network
---
sequenceDiagram
  participant S as Sensor and ISP
  participant V as V4L2 capture
  participant G as GStreamer or program
  participant E as Hardware encoder
  participant N as Network
  G->>V: REQBUFS(MMAP, 4), EXPBUF: 4 descriptors
  G->>V: QBUF 0..3, STREAMON
  S->>V: DMA into buffer 0
  V-->>G: DQBUF: index 0 (no pixel is read)
  G->>E: import the descriptor of buffer 0 (cached after the first time)
  E->>E: reads the same memory by DMA
  E-->>G: packet of 40 kB
  G->>N: RTP packets
  E-->>G: buffer 0 is no longer used
  G->>V: QBUF 0: the camera can write again
```

The CPU touches only the compressed packet. The last step is the most important: the buffer returns to the camera **after** the encoder has finished. If it returns too early, the camera overwrites the picture that is being encoded.

### The program

```c file=examples/hardware-acceleration/zero-copy/cam2enc.c tag=setup
    struct v4l2_pix_format c = set_format(cam, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H,
            V4L2_PIX_FMT_NV12);
    set_format(enc, V4L2_BUF_TYPE_VIDEO_CAPTURE, W, H, V4L2_PIX_FMT_FWHT);  /* encoded side */
    struct v4l2_pix_format e = set_format(enc, V4L2_BUF_TYPE_VIDEO_OUTPUT, W, H,
            V4L2_PIX_FMT_NV12);
    if (c.pixelformat != e.pixelformat || c.bytesperline != e.bytesperline
            || c.height != e.height) {
        fprintf(stderr, "the layouts differ: zero-copy is impossible\n");
        return 1;
    }
    struct queue cq = make_queue(cam, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, NBUF);
    struct queue rq = make_queue(enc, V4L2_BUF_TYPE_VIDEO_OUTPUT,
                                 zero ? V4L2_MEMORY_DMABUF : V4L2_MEMORY_MMAP, NBUF);
    struct queue bq = make_queue(enc, V4L2_BUF_TYPE_VIDEO_CAPTURE, V4L2_MEMORY_MMAP, NBUF);
    for (int i = 0; zero && i < cq.n; i++) {
        struct v4l2_exportbuffer x = {.type = cq.type, .index = i, .flags = O_RDWR | O_CLOEXEC};
        X(cam, VIDIOC_EXPBUF, &x);                     /* buffer i becomes a file descriptor */
        cq.dmabuf[i] = x.fd;
    }
```

```c file=examples/hardware-acceleration/zero-copy/cam2enc.c tag=loop
    while (done < frames) {
        struct pollfd p[2] = {{cam, POLLIN, 0}, {enc, POLLIN | POLLOUT, 0}};
        if (poll(p, 2, 2000) <= 0) { fprintf(stderr, "timeout\n"); return 1; }
        if (p[0].revents & POLLIN && sent < frames) {
            struct v4l2_buffer b = {.type = cq.type, .memory = cq.memory};
            X(cam, VIDIOC_DQBUF, &b);  /* the camera gives a frame */
            struct v4l2_buffer o = {.type = rq.type, .memory = rq.memory, .index = b.index,
                                    .bytesused = b.bytesused, .length = c.sizeimage,
                                    .timestamp = b.timestamp};
            if (zero) {
                o.m.fd = cq.dmabuf[b.index];                           /* the same memory */
            } else {
                double t0 = cpu_ms();
                memcpy(rq.map[b.index], cq.map[b.index], b.bytesused);
                copying += cpu_ms() - t0;
                X(cam, VIDIOC_QBUF, &b);  /* already copied: give back */
            }
            X(enc, VIDIOC_QBUF, &o);
            sent++;
        }
        if (p[1].revents & POLLOUT) {
            struct v4l2_buffer o = {.type = rq.type, .memory = rq.memory};
            if (ioctl(enc, VIDIOC_DQBUF, &o) == 0 && zero) {  /* the encoder has finished */
                struct v4l2_buffer b = {.type = cq.type, .memory = cq.memory, .index = o.index};
                X(cam, VIDIOC_QBUF, &b);  /* only now: back to the camera */
            }
        }
        if (p[1].revents & POLLIN) {
            struct v4l2_buffer b = {.type = bq.type, .memory = bq.memory};
            X(enc, VIDIOC_DQBUF, &b);
            if (b.flags & V4L2_BUF_FLAG_ERROR) { fprintf(stderr, "encoding error\n"); return 1; }
            bytes += b.bytesused; done++;
            if (out) fwrite(bq.map[b.index], 1, b.bytesused, out);
            X(enc, VIDIOC_QBUF, &b);
        }
    }
```

Result in the virtual machine, with the virtual camera `vivid` and the virtual encoder `vicodec`, 1280×720:

```text
copy: 90 frames 1280x720, 717480 bytes encoded, CPU spent on copies: 0.225 ms per frame
zero-copy: 90 frames 1280x720, 717480 bytes encoded, CPU spent on copies: 0.000 ms per frame
PASS: both streams are identical
```

0.225 ms for 1.38 MB is 6.1 GB/s. This seems small, but the same copy in 4K at 60 frames per second takes 12 % of a core, for each copy.

### With GStreamer

```bash
# V4L2 exports, the VA-API encoder imports.
# io-mode: 2 = mmap, 4 = dmabuf (export), 5 = dmabuf-import
gst-launch-1.0 -v v4l2src device=/dev/video0 io-mode=dmabuf \
    ! 'video/x-raw(memory:DMABuf),format=DMA_DRM,drm-format=NV12,width=1920,height=1080' \
    ! vapostproc ! 'video/x-raw(memory:VAMemory),format=NV12' ! vah264enc ! h264parse ! fakesink
```

This line needs a camera that produces NV12 or YUYV and a driver that exports buffers acceptable for the GPU. `uvcvideo` buffers are allocated with `vmalloc` and are rarely importable by a GPU: the pipeline fails with `not-negotiated`, or uses a copy. MIPI cameras behind an ISP are the best case. This pipeline was not run: the laboratory never opens a real camera. [Chapter 26](../26-gstreamer-hardware-acceleration/README.md) details the elements.

### With FFmpeg

| Chain | Command |
|---|---|
| Decode → encode in the GPU | `ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -c:v h264_vaapi out.mp4` |
| With scaling | add `-vf scale_vaapi=1280:720` |
| NVIDIA | `ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v hevc_nvenc out.mp4` |
| Screen → encoder | `ffmpeg -device /dev/dri/card1 -f kmsgrab -i - -vf hwmap=derive_device=vaapi,scale_vaapi=format=nv12 -c:v h264_vaapi out.mp4` (needs `CAP_SYS_ADMIN`) |
| VA-API surface seen by OpenCL | `-vf hwmap=derive_device=opencl,FILTER,hwmap=derive_device=vaapi:reverse=1` |

Without `-hwaccel_output_format`, FFmpeg downloads each decoded frame into system memory. This is the most common hidden copy of all. `hwmap` maps (no copy when the devices can share); `hwupload` and `hwdownload` always copy. [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) explains the API: `av_hwframe_map` and `av_hwframe_transfer_data`.

## Synchronization

Sharing memory creates a race: the display must not read a frame that the GPU is still drawing.

```mermaid
---
title: Implicit and explicit synchronization
---
flowchart TB
  subgraph IM[Implicit: the fence travels inside the DMA-BUF]
    A1[GPU job writes]:::sec -->|the driver adds a fence| B1[DMA-BUF reservation object]:::kernel
    B1 -->|the importer waits by itself| C1[Display or codec reads]:::good
  end
  subgraph EX[Explicit: the application carries the fence]
    A2[GPU job writes]:::sec --> F2[Sync file or timeline point]:::kernel
    F2 -->|given with the buffer| C2[Display or codec reads]:::good
  end
```

| | Implicit | Explicit |
|---|---|---|
| Where the fence is | In the buffer, invisible | A `sync_file` descriptor, or a point of a DRM `syncobj` timeline |
| Used by | OpenGL on Mesa, V4L2 with DRM, VA-API | Vulkan, NVIDIA, Android, recent Wayland (`linux-drm-syncobj-v1`) |
| Advantage | Nothing to do | No false dependency, clear errors |
| Risk | Waits that nobody understands; not supported by all drivers | A forgotten fence gives flicker |
| Bridge | `DMA_BUF_IOCTL_EXPORT_SYNC_FILE` | `DMA_BUF_IOCTL_IMPORT_SYNC_FILE` |

V4L2 has no fences: `DQBUF` returns the buffer when the hardware has finished. If a V4L2 device receives a buffer that a GPU is still writing, the application must wait before `QBUF`, for example with `poll()` on the DMA-BUF descriptor (`POLLIN`: the writers have finished; `POLLOUT`: readers too).

## Buffer pools and ownership

Allocating a 4K frame costs several milliseconds: pages, clearing, IOMMU mapping. All frameworks recycle buffers in a pool.

```mermaid
---
title: Life of a pooled buffer
---
stateDiagram-v2
  [*] --> Free: allocate N buffers
  Free --> Writing: acquire, given to the producer
  Writing --> Filled: decoder or camera finished
  Filled --> Reading: consumers take a reference
  Reading --> Reading: another reference
  Reading --> Free: last reference released
  Free --> [*]: stop
```

| | FFmpeg | GStreamer | V4L2 | PipeWire |
|---|---|---|---|---|
| Frame object | `AVFrame` | `GstBuffer` | `v4l2_buffer` index | `pw_buffer` |
| Reference counting | `AVBufferRef`, `av_frame_ref` | `gst_buffer_ref` | None: queued or dequeued | None: dequeue, queue |
| Pool | `AVHWFramesContext`, `AVBufferPool` | `GstBufferPool` | `REQBUFS` count | Negotiated `SPA_PARAM_Buffers` |
| Pool empty | `ENOMEM`, or a blocked decoder | The producer waits | The camera drops frames | Frame skipped |
| Size control | `extra_hw_frames` | `min-buffers`, `ALLOCATION` query | `count` | `min`, `max` |

**Buffer starvation** looks like a bug of the driver but is a counting problem. A decoder with 4 reference frames, a queue of 5 frames, and an encoder with a look-ahead of 20 frames need more than 29 surfaces. If the pool has 20, everything stops without a message. In FFmpeg: `-extra_hw_frames 32`.

Two rules of ownership: whoever receives a descriptor closes it, and closing the descriptor does not free the memory while an importer holds it. A leak of descriptors ends with `Too many open files` after a few minutes:

```bash
ls -l /proc/$(pidof app)/fd | grep -c dmabuf         # must be stable
grep -H . /proc/$(pidof app)/fdinfo/* 2>/dev/null | grep exp_name | sort | uniq -c
```

## Why zero-copy fails

| Obstacle | Example | What helps |
|---|---|---|
| Two GPUs | Decoded on NVIDIA, displayed by Intel | Decode on the GPU that displays |
| Unsupported modifier | The encoder accepts only linear, the GPU produces tiled | Force `LINEAR`, or a GPU copy (blit) |
| Different format | The camera gives YUYV, the encoder wants NV12 | A conversion in hardware: `vapostproc`, ISP |
| Alignment | Stride 1366, the importer wants a multiple of 64 | Allocate with the most demanding device, then import elsewhere |
| Non-contiguous memory | Device without IOMMU | Allocate in CMA |
| `vmalloc` memory | USB cameras | One copy into a pool: accept it |
| CPU processing | Subtitles, OpenCV, a logo | GPU version, or copy a small preview only |
| Process isolation | Sandbox without descriptor passing | PipeWire, or a shared memory |
| Encrypted content | Secure memory | None: by design |

> [!NOTE]
> "Zero-copy" always means *zero CPU copy of the pixels*. The engines read and write the memory in any case: a decoder writes the frame, the encoder reads it. A blit by the GPU is one copy, but it costs no CPU time and little energy. It is often the best compromise.

| Method | CPU passes | Memory traffic per frame | Latency added | Complexity | Choose it when |
|---|--:|---|---|---|---|
| Copy with the CPU | 1 to 3 | 2 to 6 frame sizes | 1 to 10 ms in 4K | None | Low resolution, CPU filters |
| DMA-BUF sharing | 0 | 1 write + 1 read | None | Formats, modifiers, fences | Camera, codec, display on one machine |
| GPU processing, same device | 0 | 2 per filter | 0.1 to 1 ms | Shaders | Scaling, composition, AI |
| Full zero-copy | 0 | 1 write + 1 read | None | High: every element must agree | 4K, many streams, battery |

## Finding hidden copies

Six methods, from the simplest to the most precise.

1. **Read the negotiated format.** In GStreamer, `gst-launch-1.0 -v` prints the caps. A link without `(memory:...)` after a hardware element is a download.
2. **Look for names of transfers.** `ffmpeg -v verbose` shows inserted filters (`auto_scale`, `hwdownload`). In GStreamer, `videoconvert`, `glupload`, `gldownload`, `cudadownload` in the graph are suspects.
3. **Compare the CPU time** with the expected value. A zero-copy transcode uses 1 to 3 ms of CPU per frame, independent of the resolution. If the CPU time grows with the resolution, pixels are read.
4. **Look at the profile.** Copies have recognizable names:

```bash
perf record -g -p "$(pidof ffmpeg)" -- sleep 5 && perf report --stdio --no-children | head -40
# suspects: __memmove_avx_unaligned_erms, copy_user_*, ff_*_to_*, av_image_copy*
```

5. **Look at the engines.** In `intel_gpu_top`, activity of `Blitter` or `Render` in a chain that should use only `Video` is a copy or a conversion.
6. **Count the shared buffers** of the system:

```bash
sudo cat /sys/kernel/debug/dma_buf/bufinfo | head -30      # exporter, size, attached devices
ls -i /proc/*/fd 2>/dev/null | sort | uniq -c | sort -n | tail -5   # same inode = same buffer
sudo trace-cmd record -e dma_fence -e v4l2 -e vb2 sleep 5; trace-cmd report | head
```

```text
size            flags           mode            count           exp_name                ino
01384448        00000002        00080007        00000002        videobuf2_vmalloc       00000008
```

`exp_name` tells who allocated the memory: here `videobuf2_vmalloc`, the virtual camera. During `cam2enc CAMERA ENCODER zero`, four such buffers exist; during `cam2enc CAMERA ENCODER copy`, none.

```mermaid
---
title: Search for a hidden copy
---
flowchart TB
  A[CPU time per frame grows with the resolution?]:::kernel -->|no| OK[No CPU copy]:::good
  A -->|yes| B["perf: memcpy or conversion functions?"]:::kernel
  B -->|"memcpy"| C[Look for a download or an upload in the graph]:::sec
  B -->|conversion| D[Two elements disagree on the format]:::sec
  C --> E[Add the output format option or the memory caps]:::user
  D --> F[Ask the producer for the format of the consumer]:::user
  E --> G[Measure again]:::good
  F --> G
```

### An example of measurement

The same transcode was run on the integrated GPU with and without `-hwaccel_output_format`:

```mermaid
---
title: CPU time per transcoded 1080p frame
---
xychart-beta
  x-axis ["VA-API copies", "VA-API zero-copy", "NVIDIA copies", "NVIDIA zero-copy"]
  y-axis "milliseconds" 0 --> 11
  bar [8.74, 1.59, 2.28, 0.86]
```

On the integrated GPU, the throughput went from 168 to 280 frames per second and the CPU time from 8.7 to 1.6 ms per frame. The hardware did the same work: only the two copies disappeared.

[Chapter 32](../32-performance-benchmarking/README.md) describes the method. [LAB-HW-15](../../labs/LAB-HW-15/README.md) proves the sharing, [LAB-HW-16](../../labs/LAB-HW-16/README.md) builds the camera chain.

## Checklist for a zero-copy chain

- Decide which device allocates. In general: the most demanding one (display, then encoder, then camera).
- Negotiate FourCC **and** modifier. Accept linear as a fallback.
- Transmit stride, offsets, and the number of objects. Never recompute them.
- Import each buffer one time, and keep the result as long as the pool lives.
- Return a buffer to the producer only after the last consumer has finished.
- Bracket each CPU access with `DMA_BUF_IOCTL_SYNC`.
- Size the pools: references + queues + look-ahead + 2.
- Keep a path with a copy, and write in the log which path is active.

## Summary

- A frame belongs to a memory domain. Moving it to another domain is a copy, unless both devices can share a DMA-BUF.
- DMA-BUF is a file descriptor plus a description: format, modifier, planes, strides, fence.
- Reading GPU memory with the CPU is the slowest operation of a chain.
- Hidden copies appear in the caps, in the CPU time per frame, and in the engines that work without reason.
- When zero-copy is impossible, one copy by the GPU is a good answer.
