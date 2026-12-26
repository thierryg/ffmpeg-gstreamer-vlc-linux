# Video Device Enumeration

A USB webcam is one node that gives pictures. A laptop or phone camera is a graph of ten kernel objects that must be configured together. A screen, a video decoder, and an HDMI capture card are also "video devices". This chapter lists all of them, shows the right interface for each, and gives four C and C++ programs to enumerate them.

## Which subsystem owns the device

| Device | Kernel interface | Node | Enumerate with | Use with |
|---|---|---|---|---|
| USB webcam (UVC) | V4L2 | `/dev/videoN` | `v4l2-ctl`, ioctls | Direct V4L2, or PipeWire |
| Camera with an ISP (Raspberry Pi, IPU6, phones) | V4L2, Media Controller, subdevices | `/dev/mediaN`, `/dev/v4l-subdevN`, `/dev/videoN` | `media-ctl`, `cam -l` | libcamera |
| HDMI or SDI capture card | V4L2, or a vendor SDK | `/dev/videoN` | `v4l2-ctl`, `--query-dv-timings` | V4L2; DeckLink needs its own driver |
| Hardware codec of an SoC | V4L2 memory-to-memory | `/dev/videoN` | `v4l2-ctl` | FFmpeg `*_v4l2m2m`, GStreamer `v4l2*` |
| Codec of a PC GPU | DRM render node | `/dev/dri/renderDN` | `vainfo`, `drm_enum` | VA-API, Vulkan |
| NVIDIA codec | Proprietary | `/dev/nvidia*` | `nvidia-smi` | NVDEC, NVENC |
| Screen, HDMI, DisplayPort | DRM/KMS connector | `/dev/dri/cardN` | `modetest`, `/sys/class/drm` | Compositor, `kmssink` |
| Remote camera | None: network | — | ONVIF, mDNS, NDI | RTSP, NDI |
| Virtual camera | V4L2 (`v4l2loopback`, `vivid`) or a PipeWire node | `/dev/videoN` or none | Same as a real one | — |
| Metadata, VBI, radio | V4L2 | `/dev/videoN`, `/dev/vbiN` | `v4l2-ctl -D` | Special programs |

```mermaid
---
title: Which interface for which video device
---
flowchart TB
  D[Video device]:::user --> Q{What does it do?}:::user
  Q -->|captures| C{Is there an ISP or several subdevices?}:::user
  Q -->|encodes or decodes| M{On which chip?}:::user
  Q -->|displays| K[DRM/KMS connector]:::kernel
  C -->|no: USB, HDMI capture| V["V4L2: /dev/video0"]:::good
  C -->|yes: CSI-2 sensor| L[libcamera over Media Controller]:::good
  M -->|SoC| M2M[V4L2 memory-to-memory]:::good
  M -->|GPU| R["DRM render node: /dev/dri/renderD128"]:::good
  V --> P[PipeWire publishes both to the desktop]:::sec
  L --> P
```

| Identity of a video device | Where | Stable |
|---|---|---|
| `/dev/videoN`, `/dev/mediaN` | Kernel, order of arrival | No |
| `/dev/v4l/by-id/...-video-index0` | udev, maker and serial number | Yes, if the serial number is unique |
| `/dev/v4l/by-path/...` | udev, physical port | Yes, for one port |
| `bus_info` of `VIDIOC_QUERYCAP` | Driver | Like the path |
| libcamera id | libcamera: ACPI or Device Tree path, or USB path with the IDs | Yes |
| PipeWire `node.name` | WirePlumber | Yes |

## V4L2 nodes

### From the shell

```console
$ v4l2-ctl --list-devices
vicodec (platform:vicodec):
        /dev/video2
        /dev/video3
        /dev/video4
        /dev/media1
vivid (platform:vivid-000):
        /dev/video0
        /dev/video1
        /dev/media0
```

One driver, several nodes: this is the normal case. Only one of them gives the pictures that you want. A UVC webcam has a second node for the metadata of the frames, and its number follows the first.

| Command | Answer |
|---|---|
| `v4l2-ctl --list-devices` | Nodes grouped by device |
| `v4l2-ctl -d N -D` | Driver, card, bus, capabilities |
| `v4l2-ctl -d N --all` | Everything: capabilities, input, format, controls |
| `v4l2-ctl -d N --list-formats-ext` | Capture formats, sizes, and intervals |
| `v4l2-ctl -d N --list-formats-out` | Formats accepted by an output or a codec |
| `v4l2-ctl -d N --list-framesizes=YUYV` | Sizes of one format |
| `v4l2-ctl -d N --list-frameintervals=width=1280,height=720,pixelformat=MJPG` | Intervals of one size |
| `v4l2-ctl -d N --list-ctrls`, `--list-ctrls-menus` | Controls, with the texts of the menus |
| `v4l2-ctl -d N --get-fmt-video`, `--get-parm` | Current format and frame rate |
| `v4l2-ctl -d N --get-dv-timings`, `--query-dv-timings` | HDMI: configured timings, and timings of the signal |
| `v4l2-ctl -d N --stream-mmap --stream-count=100` | Captures with buffers of the driver; prints the rate |
| `--stream-user`, `--stream-dmabuf --export-device M` | The same with user pointers, or with DMA-BUF from another device |
| `v4l2-compliance -d N` | Tests the driver against the specification |
| `v4l2-sysfs-path` | Groups video, sound, and other nodes of the same hardware |
| `v4l2-dbg -d N --log-status` | Internal state, printed in the kernel log |
| `v4l2loopback-ctl` | Creates and configures `v4l2loopback` devices |

The first group of commands opens the node but does not start the camera. The commands with `--stream` start it: the light turns on.

> [!TIP]
> Read `--list-formats-ext` before you write a pipeline. The size, the format, **and** the rate must exist together. `1920x1080` in YUYV at 30 fps does not exist on a USB 2 webcam; it exists in MJPG or H264.

Extract for a USB 2 webcam with an internal H.264 encoder, from the test laptop:

| Format | Largest size | Comment |
|---|---|---|
| `YUYV` | 2304×1536 | Raw: from 720p on, the rate falls because of the bus |
| `MJPG` | 1920×1080 at 30 fps | About 30 Mbit/s or more; the CPU must decode JPEG |
| `H264` | 1920×1080 at 30 fps | Already compressed: can be recorded without encoding |

### From C

`VIDIOC_QUERYCAP` tells the role of a node. The field `device_caps` describes the node; the field `capabilities` describes the whole driver. Confusing the two gives a program that tries to capture from a metadata node.

```c file=examples/video-enumeration/v4l2_enum.c tag=device
static int list_device(const char *path, int controls)
{
    struct v4l2_capability c = { 0 };
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC); /* opening does not start the camera */
    if (fd < 0) {
        printf("%s: %s\n", path, strerror(errno));
        return 0;
    }
    if (xioctl(fd, VIDIOC_QUERYCAP, &c) < 0) {
        printf("%s: not a V4L2 device\n", path);
        close(fd);
        return 0;
    }
    /* capabilities describes the whole driver; device_caps describes this node */
    unsigned caps = c.capabilities & V4L2_CAP_DEVICE_CAPS ? c.device_caps : c.capabilities;
    printf("%s: \"%s\" driver=%s bus=%s role=%s streaming=%s\n", path, c.card, c.driver,
           c.bus_info, role(caps), caps & V4L2_CAP_STREAMING ? "yes" : "no");
    static const struct { unsigned cap; enum v4l2_buf_type type; } t[] = {
        { V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_M2M, V4L2_BUF_TYPE_VIDEO_CAPTURE },
        { V4L2_CAP_VIDEO_CAPTURE_MPLANE | V4L2_CAP_VIDEO_M2M_MPLANE,
          V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE },
        { V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_VIDEO_M2M, V4L2_BUF_TYPE_VIDEO_OUTPUT },
        { V4L2_CAP_VIDEO_OUTPUT_MPLANE | V4L2_CAP_VIDEO_M2M_MPLANE,
          V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE } };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++)
        if (caps & t[i].cap)
            list_formats(fd, t[i].type);
    struct v4l2_input in = { 0 };
    for (; caps & V4L2_CAP_VIDEO_CAPTURE && xioctl(fd, VIDIOC_ENUMINPUT, &in) == 0; in.index++)
        printf("  input %u: %s%s\n", in.index, in.name,
               in.status & V4L2_IN_ST_NO_SIGNAL ? " (no signal)" : "");
    if (controls)
        list_controls(fd);
    close(fd);
    return 1;
}
```

```c file=examples/video-enumeration/v4l2_enum.c tag=role
static const char *role(unsigned caps)
{
    if (caps & (V4L2_CAP_VIDEO_M2M | V4L2_CAP_VIDEO_M2M_MPLANE)) return "memory-to-memory";
    if (caps & (V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE)) return "capture";
    if (caps & (V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_VIDEO_OUTPUT_MPLANE)) return "output";
    if (caps & V4L2_CAP_META_CAPTURE) return "metadata";
    return "other";
}
```

Formats, sizes, and intervals are three nested loops. Each of them increases `index` until the driver answers `EINVAL`. A webcam gives discrete values. A driver with a scaler gives a range.

```c file=examples/video-enumeration/v4l2_enum.c tag=formats
static void list_intervals(int fd, unsigned fourcc, unsigned w, unsigned h)
{
    struct v4l2_frmivalenum iv = { .pixel_format = fourcc, .width = w, .height = h };
    printf("  fps:");
    for (; xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &iv) == 0; iv.index++) {
        if (iv.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
            printf(" %g", (double)iv.discrete.denominator / iv.discrete.numerator);
        } else { /* stepwise or continuous: one entry */
            printf(" %g to %g", (double)iv.stepwise.max.denominator / iv.stepwise.max.numerator,
                   (double)iv.stepwise.min.denominator / iv.stepwise.min.numerator);
            break;
        }
    }
    printf("\n");
}

static void list_formats(int fd, enum v4l2_buf_type type)
{
    struct v4l2_fmtdesc f = { .type = type };
    for (; xioctl(fd, VIDIOC_ENUM_FMT, &f) == 0; f.index++) {
        printf("  %s '%.4s' %s%s%s\n", V4L2_TYPE_IS_OUTPUT(type) ? "accepts" : "produces",
               (char *)&f.pixelformat, f.description,
               f.flags & V4L2_FMT_FLAG_COMPRESSED ? " [compressed]" : "",
               f.flags & V4L2_FMT_FLAG_EMULATED ? " [converted by libv4l]" : "");
        struct v4l2_frmsizeenum s = { .pixel_format = f.pixelformat };
        for (; xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &s) == 0; s.index++) {
            if (s.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                printf("    %4ux%-4u", s.discrete.width, s.discrete.height);
                list_intervals(fd, f.pixelformat, s.discrete.width, s.discrete.height);
            } else {
                printf("    %ux%u to %ux%u, step %u/%u\n", s.stepwise.min_width,
                       s.stepwise.min_height, s.stepwise.max_width, s.stepwise.max_height,
                       s.stepwise.step_width, s.stepwise.step_height);
                break;
            }
        }
    }
}
```

```console
$ ./v4l2_enum
/dev/video0: "vivid" driver=vivid bus=platform:vivid-000 role=capture streaming=yes
  produces 'YUYV' YUYV 4:2:2
     320x180   fps: 1 2 4 5 10 12.5 15 25 30 40 50 60 120
     640x480   fps: 1 2 4 5 10 12.5 15 25 30 40 50 60 120
     1920x1080 fps: 1 2 4 5 10 12.5 15 25 30
  input 0: Webcam 000-0
/dev/video1: "vivid" driver=vivid bus=platform:vivid-000 role=output streaming=yes
/dev/video2: "vicodec" driver=vicodec bus=platform:vicodec role=memory-to-memory streaming=yes
```

### Controls

Controls have an identifier, a type, a range, and flags. The flag `V4L2_CTRL_FLAG_NEXT_CTRL` asks for "the next control after this id", so the program does not need to know the vendor controls.

```c file=examples/video-enumeration/v4l2_enum.c tag=controls
static void list_controls(int fd)
{
    struct v4l2_query_ext_ctrl q = { .id = V4L2_CTRL_FLAG_NEXT_CTRL };
    for (; xioctl(fd, VIDIOC_QUERY_EXT_CTRL, &q) == 0; q.id |= V4L2_CTRL_FLAG_NEXT_CTRL) {
        if (q.type == V4L2_CTRL_TYPE_CTRL_CLASS) {
            printf("  [%s]\n", q.name);
            continue;
        }
        if (q.flags & V4L2_CTRL_FLAG_DISABLED || q.type > V4L2_CTRL_TYPE_INTEGER_MENU)
            continue;
        printf("    0x%08x %-32s min=%lld max=%lld step=%llu default=%lld%s%s\n", q.id, q.name,
               q.minimum, q.maximum, q.step, q.default_value,
               q.flags & V4L2_CTRL_FLAG_READ_ONLY ? " read-only" : "",
               q.flags & V4L2_CTRL_FLAG_INACTIVE ? " inactive" : "");
        if (q.type != V4L2_CTRL_TYPE_MENU)
            continue;
        for (long long i = q.minimum; i <= q.maximum; i++) {
            struct v4l2_querymenu m = { .id = q.id, .index = i };
            if (xioctl(fd, VIDIOC_QUERYMENU, &m) == 0)       /* menus may have holes */
                printf("      %lld: %s\n", i, m.name);
        }
    }
}
```

| Flag | Meaning |
|---|---|
| `inactive` | Has no effect now: for example the manual exposure while automatic exposure is on |
| `grabbed` | Locked during the streaming |
| `read-only`, `volatile` | A measurement, such as the current gain |
| `write-only` | An action, such as a button |

```bash
v4l2-ctl -d 0 --list-ctrls-menus
v4l2-ctl -d 0 -c auto_exposure=1,exposure_time_absolute=200      # units of 100 µs: 20 ms
v4l2-ctl -d 0 --wait-for-event ctrl=exposure_time_absolute       # who changes it?
```

A camera at 15 fps in a dark room is rarely broken: the automatic exposure takes 66 ms per picture. Look for `exposure_dynamic_framerate` and disable it.

### Busy, or not?

Several programs can open the same node, read its formats, and change its controls. Only one can own the buffers. This is why the enumeration succeeds and the capture fails:

```console
$ v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=1        # a second program streams
        VIDIOC_REQBUFS returned -1 (Device or resource busy)
```

```mermaid
---
title: From an open node to the first frame, and the possible errors
---
stateDiagram-v2
  [*] --> Opened : open
  Opened --> Known : QUERYCAP, ENUM_FMT
  Known --> Configured : S_FMT, S_PARM
  Configured --> Allocated : REQBUFS
  Configured --> Busy : EBUSY, another owner
  Busy --> Configured : retry later
  Allocated --> Streaming : QBUF, STREAMON
  Allocated --> NoBandwidth : ENOSPC, USB schedule full
  Streaming --> Allocated : STREAMOFF
  Streaming --> Gone : ENODEV, unplugged
  Gone --> [*] : close
```

| Error | Where | Meaning |
|---|---|---|
| `EACCES` | `open` | No group and no ACL |
| `ENOTTY` | any ioctl | The node does not support this ioctl |
| `EINVAL` | `ENUM_*` | End of the list. In `S_FMT`: wrong buffer type |
| `EBUSY` | `S_FMT`, `REQBUFS` | Another program streams |
| `ENOSPC` | `STREAMON` | Not enough USB bandwidth |
| `EPIPE` | `STREAMON` | The formats along the media graph do not agree |
| `ENOLINK` | `STREAMON` | A necessary link of the graph is disabled |
| `ENODEV` | `DQBUF` | The device was unplugged |

LAB-HW-04 enumerates a virtual camera and a virtual codec, and it reproduces the `EBUSY` case.

## Media Controller

### The graph

A camera pipeline in an SoC contains several hardware blocks. The Media Controller describes them as a graph.

| Object | Meaning | In `media-ctl -p` |
|---|---|---|
| Entity | A hardware block, or a DMA engine | `entity 1: Sensor A` |
| Pad | An input or an output of an entity | `pad0: Source` |
| Data link | A connection between two pads: enabled, disabled, or immutable | `-> "Debayer A":0 [ENABLED,IMMUTABLE]` |
| Interface | The node that controls an entity | `device node name /dev/v4l-subdev0` |
| Interface link | Connects an interface to its entity | (by the API only) |
| Route | A stream inside an entity that multiplexes several | `routes:` (kernel 6.3 and later, when enabled) |

The virtual driver `vimc` gives the same structure without hardware:

```mermaid
---
title: Topology of vimc, read by media_graph
---
flowchart LR
  SA["Sensor A, v4l-subdev0"]:::hw ==> DA["Debayer A, v4l-subdev2"]:::kernel
  SA ==> RA["Raw Capture 0, video0"]:::user
  SB["Sensor B, v4l-subdev1"]:::hw ==> DB["Debayer B, v4l-subdev3"]:::kernel
  SB ==> RB["Raw Capture 1, video1"]:::user
  DA -->|enabled| SC["Scaler, v4l-subdev5"]:::kernel
  DB -.->|disabled| SC
  IN["RGB/YUV Input, v4l-subdev4"]:::hw -.->|disabled| SC
  SC ==> CAP["RGB/YUV Capture, video2"]:::good
```

A thick line is an immutable link. A dashed line is disabled: only one source can feed the scaler.

| Command | Use |
|---|---|
| `media-ctl -d /dev/media0 -p` | Print the topology, with the formats of the pads |
| `media-ctl -d /dev/media0 --print-dot > g.dot`, then `dot -Tsvg -O g.dot` | Draw it with Graphviz |
| `media-ctl -d /dev/media0 --device-info` | Driver, model, bus (newer versions of `v4l-utils`) |
| `media-ctl -d /dev/media0 -e "Sensor A"` | Node of an entity |
| `media-ctl -d /dev/media0 -l '"Debayer B":1 -> "Scaler":0 [1]'` | Enable a link |
| `media-ctl -d /dev/media0 -V '"Sensor A":0 [fmt:SBGGR8_1X8/640x480]'` | Set the format of a pad |
| `media-ctl -d /dev/media0 -r` | Reset all the links |

A video node of an ISP must not be used like a webcam. If nobody has set the formats of all the pads, `STREAMON` fails with `EPIPE`. LAB-HW-05 shows a subtle case: the scaled output is correctly configured, but the start fails because the *raw* capture, connected to the same sensor by an immutable link, still has another format.

```console
$ v4l2-ctl -d /dev/video2 --stream-mmap --stream-count=1
        VIDIOC_STREAMON returned -1 (Broken pipe)
$ v4l2-ctl -d /dev/video0 -v width=640,height=480,pixelformat=BA81      # the raw branch
$ v4l2-ctl -d /dev/video2 --stream-mmap --stream-count=5
<<<<<
```

### From C

One ioctl returns the whole graph in four arrays. It is called twice: once for the counts, once for the data.

```c file=examples/video-enumeration/media_graph.c tag=topology
static int get_topology(int fd, struct media_v2_topology *t)
{
    /* First call: the counts only. Second call: the arrays. Repeat if the graph changed. */
    for (;;) {
        memset(t, 0, sizeof *t);
        if (ioctl(fd, MEDIA_IOC_G_TOPOLOGY, t) < 0)
            return -1;
        __u64 version = t->topology_version;
        t->ptr_entities = PTR(calloc(t->num_entities, sizeof(struct media_v2_entity)));
        t->ptr_interfaces = PTR(calloc(t->num_interfaces, sizeof(struct media_v2_interface)));
        t->ptr_pads = PTR(calloc(t->num_pads, sizeof(struct media_v2_pad)));
        t->ptr_links = PTR(calloc(t->num_links, sizeof(struct media_v2_link)));
        if (ioctl(fd, MEDIA_IOC_G_TOPOLOGY, t) == 0 && t->topology_version == version)
            return 0;
        if (errno != ENOSPC && errno != 0)
            return -1;
    }
}
```

An interface contains a major and a minor number. sysfs turns them into a name:

```c file=examples/video-enumeration/media_graph.c tag=print
static void device_node(const struct media_v2_interface *i, char *out, size_t n)
{
    char link[64], target[256];
    snprintf(link, sizeof link, "/sys/dev/char/%u:%u", i->devnode.major, i->devnode.minor);
    ssize_t r = readlink(link, target, sizeof target - 1);
    target[r > 0 ? r : 0] = 0;
    char *base = strrchr(target, '/');
    snprintf(out, n, "/dev/%s", base ? base + 1 : "?");
}

static void print_topology(const struct media_v2_topology *t, int dot)
{
    const struct media_v2_entity *e = (void *)(unsigned long)t->ptr_entities;
    const struct media_v2_interface *in = (void *)(unsigned long)t->ptr_interfaces;
    const struct media_v2_pad *p = (void *)(unsigned long)t->ptr_pads;
    const struct media_v2_link *l = (void *)(unsigned long)t->ptr_links;

    if (dot)
        printf("digraph media {\n rankdir=LR; node "
               "[shape=box,style=filled,fillcolor=\"#e3eefb\"];\n");
    for (unsigned i = 0; i < t->num_entities; i++) {
        char node[80] = "";
        for (unsigned k = 0; k < t->num_links; k++)          /* interface link: node <-> entity */
            for (unsigned j = 0; j < t->num_interfaces; j++)
                if (l[k].source_id == in[j].id && l[k].sink_id == e[i].id)
                    device_node(&in[j], node, sizeof node);
        printf(dot ? " e%u [label=\"%s\\n%s\\n%s\"];\n" : "entity %-3u %-24s %-26s %s\n", e[i].id,
               e[i].name, function_name(e[i].function), node);
    }
    for (unsigned k = 0; k < t->num_links; k++) {
        const struct media_v2_pad *a = NULL, *b = NULL;
        for (unsigned j = 0; j < t->num_pads; j++) {
            if (p[j].id == l[k].source_id) a = &p[j];
            if (p[j].id == l[k].sink_id) b = &p[j];
        }
        if (!a || !b)
            continue;                                        /* an interface link: already used */
        int on = !!(l[k].flags & MEDIA_LNK_FL_ENABLED),
            fixed = !!(l[k].flags & MEDIA_LNK_FL_IMMUTABLE);
        if (dot)
            printf(" e%u -> e%u [label=\"%u:%u\",style=%s];\n", a->entity_id, b->entity_id,
                   a->index, b->index, on ? fixed ? "bold" : "solid" : "dashed");
        else
            printf("link   %u:%u -> %u:%u%s%s\n", a->entity_id, a->index, b->entity_id, b->index,
                   on ? " enabled" : " disabled", fixed ? " immutable" : "");
    }
    if (dot)
        printf("}\n");
}
```

```console
$ ./media_graph /dev/media0
/dev/media0: driver=vimc model="VIMC MDEV" bus=platform:vimc, 11 entities, 21 links
entity 1   Sensor A                 camera sensor              /dev/v4l-subdev0
entity 5   Debayer A                pixel encoding converter   /dev/v4l-subdev2
entity 21  Scaler                   scaler                     /dev/v4l-subdev5
entity 24  RGB/YUV Capture          video node                 /dev/video2
link   1:0 -> 5:0 enabled immutable
link   5:1 -> 21:0 enabled
link   8:1 -> 21:0 disabled
link   21:1 -> 24:0 enabled immutable
```

The 21 links are 8 data links, 11 interface links, and 2 ancillary links that connect each lens to its sensor.

## libcamera

### Why a library

Someone must select the links, propagate the formats, compute the exposure and the white balance, and load the parameters of the ISP for each frame. libcamera does it. A **pipeline handler** knows one platform; an **IPA** module contains its image algorithms; the application sees only cameras.

| V4L2 application | libcamera application |
|---|---|
| Opens a node | Asks the `CameraManager` for a camera |
| Sets one format | Proposes a configuration with one or more streams; `validate()` corrects it |
| Sets controls at any time | Attaches controls to a **request**: they apply to a known frame |
| Queues buffers | Queues requests, each with one buffer per stream |
| Gets a frame | Gets a completed request with the metadata of the frame |

```mermaid
---
title: Objects of the libcamera API
---
classDiagram
  class CameraManager {
    start, cameras, cameraAdded
  }
  class Camera {
    acquire, configure, start, queueRequest
  }
  class CameraConfiguration {
    validate
  }
  class StreamConfiguration {
    pixelFormat, size, bufferCount
  }
  class Request {
    controls, metadata, status
  }
  class FrameBuffer {
    planes with DMA-BUF descriptors
  }
  class FrameBufferAllocator {
    allocate
  }
  CameraManager --> Camera : lists
  Camera --> CameraConfiguration : generates
  CameraConfiguration --> StreamConfiguration : one per stream
  Camera --> Request : creates
  Request --> FrameBuffer : one per stream
  FrameBufferAllocator --> FrameBuffer : owns
```

| Command | Use |
|---|---|
| `cam -l` | List of the cameras |
| `cam -c1 -I` | Formats and sizes for each role |
| `cam -c1 --list-controls`, `--list-properties` | Controls and properties |
| `cam -c1 -C30 -s role=viewfinder,width=640,height=480` | Capture 30 frames, print the rate |
| `cam -m` | Monitor insertions and removals |
| `qcam` | Preview in a window |
| `lc-compliance -c CAMERA` | Test of the pipeline handler |
| `rpicam-hello --list-cameras` | Raspberry Pi OS (before 2023: `libcamera-hello`) |

`rpicam-hello`, `rpicam-still`, `rpicam-vid`, and `rpicam-raw` are applications of Raspberry Pi. They are not in the libcamera project and not in the test image.

### Enumeration in C++

```cpp file=examples/video-enumeration/cam_enum.cpp tag=list
static void describe(const std::shared_ptr<Camera> &cam, unsigned index)
{
    const ControlList &props = cam->properties();
    std::println("{}: {}", index, cam->id());
    std::println("   model: {}", props.get(properties::Model).value_or("unknown"));
    for (const auto &[id, value] : props)
        if (auto it = properties::properties.find(id); it != properties::properties.end())
            std::println("   property {} = {}", it->second->name(), value.toString());
    for (const auto &[id, info] : cam->controls())
        std::println("   control {} {}", id->name(), info.toString());

    // A role is an intention; the pipeline handler answers with a configuration that it supports
    for (StreamRole role : { StreamRole::Viewfinder, StreamRole::VideoRecording,
                             StreamRole::StillCapture, StreamRole::Raw }) {
        std::unique_ptr<CameraConfiguration> cfg = cam->generateConfiguration({ role });
        if (!cfg || cfg->empty()) {
            std::println("   role {}: not supported", static_cast<int>(role));
            continue;
        }
        const StreamConfiguration &s = cfg->at(0);
        std::println("   role {}: default {}", static_cast<int>(role), s.toString());
        for (const PixelFormat &f : s.formats().pixelformats()) {
            const SizeRange r = s.formats().range(f);
            std::println("      {} {} to {}, {} discrete sizes", f.toString(), r.min.toString(),
                         r.max.toString(), s.formats().sizes(f).size());
        }
    }
}
```

```console
$ ./cam_enum
libcamera v0.4.0: 1 cameras
0: platform/vimc.0 Sensor B
   model: Sensor B
   property PixelArraySize = 4096x2160
   property Rotation = 0
   control Brightness [-1.000000..1.000000]
   control Contrast [0.000000..2.000000]
   role 3: default 1920x1080-BGR888
      RGB888 16x16 to 4096x2160, 48 discrete sizes
```

`properties` are constant facts: position on the case, rotation, size of the sensor. `controls` can change with each request. A `StreamRole` (viewfinder, video recording, still capture, raw) is an intention, and the pipeline handler proposes the best default configuration for it.

### Acquire, validate, capture

```mermaid
---
title: Life of a capture with libcamera
---
sequenceDiagram
  participant A as Application
  participant C as Camera
  participant H as Pipeline handler
  A->>C: acquire: exclusive use
  A->>C: generateConfiguration with a role
  A->>C: validate
  C-->>A: Valid, Adjusted, or Invalid
  A->>C: configure
  C->>H: links, formats of all the pads
  A->>C: allocate buffers, create requests
  A->>C: start, queueRequest
  loop each frame
    H-->>A: requestCompleted: buffer, metadata, sequence
    A->>C: reuse and queueRequest
  end
  A->>C: stop: pending requests are cancelled
  A->>C: free the buffers, release
```

```cpp file=examples/video-enumeration/cam_enum.cpp tag=capture
class Capture {
public:
    explicit Capture(std::shared_ptr<Camera> c) : cam_(std::move(c)) {}
    ~Capture()
    {
        cam_->stop();
        cam_->requestCompleted.disconnect(this);
        requests_.clear();
        allocator_.reset();                       // buffers before the camera
        cam_->release();
    }
    int run(unsigned frames)
    {
        if (cam_->acquire()) // exclusive use; EBUSY if another process has it
            return std::println("camera is in use"), 1;
        auto cfg = cam_->generateConfiguration({ StreamRole::Viewfinder });
        StreamConfiguration &sc = cfg->at(0);
        sc.size = { 640, 480 };
        sc.bufferCount = 4;
        switch (cfg->validate()) {                // never configure an unvalidated configuration
        case CameraConfiguration::Valid: break;
        case CameraConfiguration::Adjusted: std::println("adjusted to {}", sc.toString()); break;
        case CameraConfiguration::Invalid: return std::println("invalid configuration"), 1;
        }
        if (cam_->configure(cfg.get()))
            return std::println("configure failed"), 1;
        std::println("capture {} stride {} size {}", sc.toString(), sc.stride, sc.frameSize);

        allocator_ = std::make_unique<FrameBufferAllocator>(cam_);
        if (allocator_->allocate(sc.stream()) < 0)
            return std::println("allocation failed"), 1;
        for (const auto &buffer : allocator_->buffers(sc.stream())) {
            std::println("   buffer: {} planes, dmabuf fd {}", buffer->planes().size(),
                         buffer->planes()[0].fd.get());
            auto req = cam_->createRequest();
            req->addBuffer(sc.stream(), buffer.get());
            requests_.push_back(std::move(req));
        }
        cam_->requestCompleted.connect(this, &Capture::completed);
        wanted_ = frames;
        if (cam_->start())
            return std::println("start failed"), 1;
        for (auto &r : requests_)
            cam_->queueRequest(r.get());
        std::unique_lock lock(m_);
        bool ok = cv_.wait_for(lock, std::chrono::seconds(10), [&] { return done_ >= wanted_; });
        if (done_ > 1)
            std::println("{} frames, {:.1f} fps, {} sequence gaps", done_,
                         (done_ - 1) * 1e9 / static_cast<double>(last_ - first_), gaps_);
        return ok ? 0 : 1;
    }

private:
    void completed(Request *req)                  // runs in the thread of the CameraManager
    {
        if (req->status() == Request::RequestCancelled)
            return;                               // happens during stop()
        const FrameMetadata &md = req->buffers().begin()->second->metadata();
        std::lock_guard lock(m_);
        if (done_ == 0)
            first_ = md.timestamp;
        else if (md.sequence != seq_ + 1)
            gaps_++;
        seq_ = md.sequence;
        last_ = md.timestamp;
        if (++done_ < wanted_) {
            req->reuse(Request::ReuseBuffers);    // give the same buffer back to the camera
            cam_->queueRequest(req);
        }
        cv_.notify_one();
    }

    std::shared_ptr<Camera> cam_;
    std::unique_ptr<FrameBufferAllocator> allocator_;
    std::vector<std::unique_ptr<Request>> requests_;
    std::mutex m_;
    std::condition_variable cv_;
    unsigned wanted_ = 0, done_ = 0, gaps_ = 0, seq_ = 0;
    uint64_t first_ = 0, last_ = 0;
};
```

```console
$ ./cam_enum 0 30
capture 640x480-BGR888 stride 1920 size 921600
   buffer: 1 planes, dmabuf fd 17
30 frames, 5.0 fps, 0 sequence gaps
```

The buffers are DMA-BUF descriptors, so an encoder or a GPU can use them without a copy. The low rate comes from `vimc`, which computes each pixel in software on a busy machine; it says nothing about libcamera.

Three points deserve attention:

- `Adjusted` is not an error. The program must read the configuration again, and not use the size that it asked for.
- The callback runs in the thread of the `CameraManager`. Copy what you need, queue the request again, and leave.
- **All** `shared_ptr<Camera>` must be gone before `CameraManager::stop()`. A signal connected with an object that inherits from `libcamera::Object` is delivered as a queued message, and this message keeps a reference. In a thread without an event loop it is never delivered, and the program crashes at the end. Our first version did. `ConnectionTypeDirect` solves the problem:

```cpp file=examples/video-enumeration/cam_enum.cpp tag=main
int main(int argc, char **argv)
{
    CameraManager cm;                             // one instance per process
    // Direct: called in the libcamera thread. The default for a libcamera::Object receiver
    // is a queued message; without an event loop in this thread it would never run, and it would
    // keep the camera alive.
    cm.cameraAdded.connect(
        &cm, [](std::shared_ptr<Camera> c) { std::println("added {}", c->id()); },
        ConnectionTypeDirect);
    cm.cameraRemoved.connect(
        &cm, [](std::shared_ptr<Camera> c) { std::println("removed {}", c->id()); },
        ConnectionTypeDirect);
    if (int err = cm.start(); err)
        return std::println("CameraManager: error {}", err), 1;
    int rc = cm.cameras().empty() ? 1 : 0;
    std::println("libcamera {}: {} cameras", cm.version(), cm.cameras().size());
    unsigned i = 0;
    for (const auto &cam : cm.cameras())
        describe(cam, i++);
    if (argc > 2 && std::strtoul(argv[1], nullptr, 10) < i) {
        Capture cap(cm.cameras()[std::strtoul(argv[1], nullptr, 10)]);
        rc = cap.run(std::strtoul(argv[2], nullptr, 10));
    }
    cm.stop();                                    // all Camera references must be gone
    return rc;
}
```

| `LIBCAMERA_LOG_LEVELS` | Effect |
|---|---|
| `*:DEBUG` | Everything |
| `Camera:DEBUG,V4L2:DEBUG` | Selected categories |
| `*:ERROR` | Silent list |

## DRM and displays

### Nodes and connectors

| Node | Rights | Use |
|---|---|---|
| `/dev/dri/card0` | One **DRM master** at a time (the compositor); others can read | Modes, planes, screens |
| `/dev/dri/renderD128` | Any member of the group `render` | 3D, computing, video codecs |

The numbers of `card` and `renderD` do not match by rule. On the test laptop, `card0` is the NVIDIA GPU, and `renderD128` is the Intel one. A program that opens `renderD128` "because it is the first GPU" depends on the order in which the drivers were loaded. libdrm gives the pairs:

```c file=examples/video-enumeration/drm_enum.c tag=devices
int main(void)
{
    drmDevicePtr dev[16];
    int n = drmGetDevices2(0, dev, 16);
    for (int i = 0; i < n; i++) {
        drmDevicePtr d = dev[i];
        printf("device %d:", i);
        if (d->bustype == DRM_BUS_PCI)
            printf(" pci %04x:%02x:%02x.%x [%04x:%04x]", d->businfo.pci->domain,
                   d->businfo.pci->bus, d->businfo.pci->dev, d->businfo.pci->func,
                   d->deviceinfo.pci->vendor_id, d->deviceinfo.pci->device_id);
        else
            printf(" bus type %d", d->bustype);
        for (int t = 0; t < DRM_NODE_MAX; t++) {
            if (!(d->available_nodes & 1 << t))
                continue;
            printf(" %s", d->nodes[t]);
        }
        printf("\n");
        const char *node = d->available_nodes & 1 << DRM_NODE_RENDER ? d->nodes[DRM_NODE_RENDER]
                                                                    : d->nodes[DRM_NODE_PRIMARY];
        int fd = open(node, O_RDWR | O_CLOEXEC);
        drmVersionPtr v = fd >= 0 ? drmGetVersion(fd) : NULL;
        uint64_t prime = 0;
        if (v)
            printf("    driver %s %d.%d.%d (%s), DMA-BUF: %s\n", v->name, v->version_major,
                   v->version_minor, v->version_patchlevel, v->desc,
                   drmGetCap(fd, DRM_CAP_PRIME, &prime) ? "unknown" : prime & 3 ? "yes" : "no");
        else
            printf("    %s: %s\n", node, strerror(errno));
        drmFreeVersion(v);
        if (fd >= 0) close(fd);
        if (d->available_nodes & 1 << DRM_NODE_PRIMARY)
            list_kms(d->nodes[DRM_NODE_PRIMARY]);
    }
    drmFreeDevices(dev, n > 0 ? n : 0);
    return n > 0 ? 0 : 1;
}
```

A **connector** is a plug: HDMI, DisplayPort, the internal eDP panel. sysfs shows its state without any program:

```bash
grep . /sys/class/drm/card*-*/status              # connected, disconnected
head -3 /sys/class/drm/card0-HDMI-A-1/modes       # sizes accepted by the screen
edid-decode < /sys/class/drm/card0-HDMI-A-1/edid  # all that the screen says
```

```c file=examples/video-enumeration/drm_enum.c tag=connectors
static void list_kms(const char *path)
{
    int fd = open(path, O_RDWR | O_CLOEXEC);
    drmModeRes *r = fd >= 0 ? drmModeGetResources(fd) : NULL;
    if (!r) {
        printf("    %s: no display engine or no access (%s)\n", path, strerror(errno));
        if (fd >= 0) close(fd);
        return;
    }
    printf("    %d CRTCs, %d connectors, framebuffer up to %ux%u\n", r->count_crtcs,
           r->count_connectors, r->max_width, r->max_height);
    for (int i = 0; i < r->count_connectors; i++) {
        /* ...Current(): cached state. drmModeGetConnector() probes the cable: 100 ms */
        drmModeConnector *c = drmModeGetConnectorCurrent(fd, r->connectors[i]);
        if (!c)
            continue;
        printf("    %s-%u: %s, %ux%u mm, %d modes",
               drmModeGetConnectorTypeName(c->connector_type), c->connector_type_id,
               c->connection == DRM_MODE_CONNECTED      ? "connected"
               : c->connection == DRM_MODE_DISCONNECTED ? "disconnected"
                                                        : "unknown",
               c->mmWidth, c->mmHeight, c->count_modes);
        for (int m = 0; m < c->count_modes; m++)
            if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED)
                printf(", preferred %s@%u", c->modes[m].name, c->modes[m].vrefresh);
        printf("\n");
        edid_audio(fd, c);
        drmModeFreeConnector(c);
    }
    drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
    drmModePlaneRes *pr = drmModeGetPlaneResources(fd);
    for (unsigned i = 0; pr && i < pr->count_planes; i++) {
        drmModePlane *p = drmModeGetPlane(fd, pr->planes[i]);
        int nv12 = 0;
        for (unsigned f = 0; p && f < p->count_formats; f++)
            nv12 |= !memcmp(&p->formats[f], "NV12", 4);
        if (p)
            printf("    plane %u: %u formats%s\n", p->plane_id, p->count_formats,
                   nv12 ? ", NV12: direct video display possible" : "");
        drmModeFreePlane(p);
    }
    drmModeFreePlaneResources(pr);
    drmModeFreeResources(r);
    close(fd);
}
```

```console
$ ./drm_enum
device 0: pci 0000:00:0a.0 [1af4:1050] /dev/dri/card0 /dev/dri/renderD128
    driver virtio_gpu 0.1.0 (virtio GPU), DMA-BUF: yes
    1 CRTCs, 1 connectors, framebuffer up to 8192x8192
    Virtual-1: connected, 320x200 mm, 26 modes, preferred 1280x800@75
    plane 32: 1 formats
    plane 33: 1 formats
```

A plane that accepts `NV12` can show a decoded picture directly, without the 3D engine. The virtual GPU of the test has none.

### Display audio

HDMI and DisplayPort carry sound. The screen announces its audio formats in the EDID, the graphics driver gives them to the audio driver (ELD), and ALSA shows the output as a PCM device of the HDA card.

```c file=examples/video-enumeration/drm_enum.c tag=edid
/* Does the monitor have speakers? CEA extension block, tag 1 = short audio descriptors. */
static void edid_audio(int fd, drmModeConnector *c)
{
    for (int i = 0; i < c->count_props; i++) {
        drmModePropertyRes *p = drmModeGetProperty(fd, c->props[i]);
        if (p && !strcmp(p->name, "EDID") && c->prop_values[i]) {
            drmModePropertyBlobRes *b = drmModeGetPropertyBlob(fd, c->prop_values[i]);
            const unsigned char *e = b ? b->data : NULL;
            for (unsigned x = 128; e && x + 127 < b->length; x += 128)
                for (unsigned o = x + 4; e[x] == 2 && o < x + e[x + 2]; o += (e[o] & 31) + 1)
                    if (e[o] >> 5 == 1)
                        for (unsigned k = o + 1; k + 2 <= o + (e[o] & 31); k += 3)
                            printf("      audio format %u, %u channels, rates mask 0x%02x\n",
                                   e[k] >> 3 & 15, (e[k] & 7) + 1, e[k + 1]);
            drmModeFreePropertyBlob(b);
        }
        drmModeFreeProperty(p);
    }
}
```

| Check | Command |
|---|---|
| The screen has speakers | `edid-decode`: "Audio Data Block" |
| The driver transmits it | `cat /proc/asound/card0/eld#0.*`: `monitor_present 1`, `eld_valid 1` |
| The jack is seen | `amixer -c 0 contents`: controls `HDMI/DP,pcm=3 Jack` |
| The server uses it | `wpctl status`: a profile with HDMI is active |

If the ELD is empty, the problem is in the graphics driver or in the cable, and not in ALSA.

## PipeWire, GStreamer, and the desktop

PipeWire publishes the V4L2 and libcamera cameras as nodes of class `Video/Source`. A sandboxed application does not open `/dev/video0`: it asks the **camera portal**, the user accepts, and the portal gives a restricted PipeWire connection.

```mermaid
---
title: One webcam through two providers
---
flowchart LR
  W["Webcam: /dev/video0"]:::hw --> V[SPA plug-in v4l2]:::kernel
  W --> L[SPA plug-in libcamera]:::kernel
  V --> WP[WirePlumber: hides the duplicates]:::sec
  L --> WP
  WP --> N["Node Video/Source"]:::good
  N --> P[Portal and permission of the user]:::user
  P --> B[Browser, OBS, Snapshot]:::user
  N --> G[pipewiresrc]:::user
  W --> D[v4l2src, ffmpeg -f v4l2: exclusive]:::bad
```

```bash
wpctl status | sed -n '/^Video/,/^Settings/p'
pw-dump | jq -r '.[] | select(.info.props["media.class"]=="Video/Source")
  | .info.props["node.name"]'
gst-device-monitor-1.0 Video/Source          # devices, caps, and a ready gst-launch line
ffmpeg -hide_banner -sources v4l2            # devices seen by libavdevice
```

GStreamer has one provider per API: `v4l2deviceprovider`, `libcameraprovider`, `pipewiredeviceprovider`. A provider can **hide** another one, to avoid double entries. In our test, the libcamera provider was installed, it did not support the virtual camera `vivid`, and it nevertheless hid the V4L2 provider: the list was empty, although `v4l2src` worked. `gst_device_monitor_set_show_all_devices(monitor, TRUE)` (option `-i` of the tool) shows all of them.

### How discovery differs by subsystem

| Subsystem | List | Event of change | Exclusive? | Needs a service |
|---|---|---|---|---|
| V4L2 | `scandir` of `/sys/class/video4linux`, then ioctls | udev `video4linux` | Streaming only | No |
| Media Controller | `/dev/media*`, `MEDIA_IOC_G_TOPOLOGY` | udev `media` | Pipeline lock while streaming | No |
| libcamera | `CameraManager::cameras()` | `cameraAdded`, `cameraRemoved` | Yes, by `acquire` | No |
| DRM | `drmGetDevices2` | udev `drm` with `HOTPLUG=1` | Master only | No |
| ALSA | `snd_card_next` | udev `sound`, control events | Yes, on `hw:` | No |
| MIDI | Sequencer clients | Announce port `0:1` | No | No |
| PipeWire | Registry | `global`, `global_remove` | No | Yes |
| Bluetooth | BlueZ on D-Bus: `org.bluez.Device1` | `InterfacesAdded` | By profile | `bluetoothd` |
| Network cameras | WS-Discovery (ONVIF), mDNS (`avahi-browse -rt _rtsp._tcp`) | Announcements, timeouts | No | Sometimes Avahi |

## Common failures

| Symptom | Check | Correction |
|---|---|---|
| No `/dev/video*` | `lsusb -t`: driver `[none]` | Load `uvcvideo`; read `dmesg` |
| `/dev/video1` does not stream | `v4l2-ctl -D -d 1`: "Metadata Capture" | Use the other node |
| Black or green picture from a laptop camera | `media-ctl -p`: IPU6 or IPU7 | Use libcamera and not the raw node |
| Low frame rate | `--get-parm`, exposure controls, `speed` in sysfs | MJPG format, fixed exposure, USB 3 port |
| The camera works alone, not two together | `dmesg`, `ENOSPC` | Other USB controller, compressed format |
| "No signal" on an HDMI card | `--query-dv-timings` | Source, cable, HDCP |
| The browser sees no camera | `wpctl status`, portal | PipeWire permission; not the driver |
| `cam -l` is empty | `LIBCAMERA_LOG_LEVELS=*:DEBUG cam -l` | No pipeline handler, or no right on `/dev/media*` |

## Tests

The programs ran in the virtual machine with `vivid` (camera), `vicodec` (codec), `vimc` (graph), and a virtio GPU. `v4l2-ctl`, `media-ctl`, and `cam` gave the same lists. On the real laptop, only sysfs, `lsusb`, and udev were read: no camera was started. Real ISP cameras, Raspberry Pi tools, HDMI capture, and `qcam` were not tested.

## Summary

- First decide which subsystem owns the device: V4L2, libcamera, DRM, or the network.
- Read `device_caps` to know the role of a node. One camera has several nodes.
- Enumeration works on a busy camera. `REQBUFS` and `STREAMON` show the conflicts: `EBUSY`, `ENOSPC`, `EPIPE`.
- An ISP camera is a graph. Every pad needs a consistent format, including on the branches that you do not use.
- libcamera works with configurations and requests. Accept `Adjusted`, and release every reference before the end.
- Screens are DRM connectors. Their EDID also describes their audio.
- An empty list in a framework can come from a provider that hides another one.
