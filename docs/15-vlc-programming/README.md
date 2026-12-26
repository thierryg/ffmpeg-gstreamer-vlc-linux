# VLC Architecture and Modules

VLC is a small core and several hundred modules. The core knows threads, clocks, and queues; it does not know a single codec or protocol. This chapter follows the data through the program, then adds a video filter to VLC without changing its source code.

## Core and modules

```mermaid
---
title: Layers of VLC 3
---
flowchart TB
  APP["vlc program, or your application"]:::user --> LIB["libvlc.so.5: public C API"]:::good
  LIB --> CORE["libvlccore.so.9: threads, input, clock, playlist, variables"]:::kernel
  CORE --> M1["access, demux"]:::net
  CORE --> M2["codec, packetizer"]:::net
  CORE --> M3["video filter, video output"]:::net
  CORE --> M4["audio filter, audio output"]:::net
  CORE --> M5["interface, stream output, logger"]:::net
```

| File | Interface | Stability |
|---|---|---|
| `libvlc.so.5` | LibVLC, for applications | Stable during the whole life of version 3 |
| `libvlccore.so.9` | Internal, for modules | Source stable in version 3; changes completely in version 4 |
| `plugins/*/lib*_plugin.so` | One entry function; its name contains the version of the interface: `vlc_entry__3_0_0ft64` | Must match the core |

A module is a shared object. It declares one or more **capabilities** ("video decoder", "access", "vout display"), and a **score** for each. The core asks for a capability; the modules are tried in the order of their scores. The `Open()` function of a module either accepts, and returns `VLC_SUCCESS`, or refuses. The next one is then tried. This is the VLC equivalent of the rank and the caps negotiation of GStreamer.

```mermaid
---
title: Selection of a module by capability and score
---
sequenceDiagram
  participant C as Core
  participant A as Module A, score 100
  participant B as Module B, score 60
  C->>C: list of the modules with the capability, sorted
  C->>A: Open(object)
  A-->>C: VLC_EGENERIC, format not supported
  C->>B: Open(object)
  B-->>C: VLC_SUCCESS
  Note over C,B: log line: using ... module "B"
  C->>B: callbacks, for each picture or block
  C->>B: Close(object)
```

A score of 0 means "never automatic": the module must be named by the user. All optional filters use it.

## The path of the data

```mermaid
---
title: Threads and queues during playback
---
flowchart LR
  subgraph T1[Input thread]
    AC["access + stream filter"]:::hw --> DX[demux]:::hw --> ES["es_out: tracks, clock"]:::kernel
  end
  subgraph T2[One thread for each decoder]
    F1["block FIFO"]:::kernel --> PK[packetizer]:::user --> DE[decoder]:::user
  end
  subgraph T3[Video output thread]
    PF["picture FIFO"]:::kernel --> VF[filters]:::user --> DI["display: gl, x11"]:::net
  end
  subgraph T4[Audio output]
    AF["filters, resampler"]:::user --> AO["aout: pulse, alsa"]:::net
  end
  ES --> F1
  DE --> PF
  DE --> AF
```

| Stage | Capability | Structure | Remark |
|---|---|---|---|
| Access | `access` | Bytes, `block_t` | `file`, `http`, `srt`, `v4l2` |
| Stream filter | `stream_filter` | Bytes | Decompression, cache, `adaptive` for HLS and DASH |
| Demultiplexer | `demux` | `block_t` with PTS and DTS | One `es_out_id_t` for each track |
| Elementary stream output | core | — | Selects the tracks, converts the times |
| Packetizer | `packetizer` | Complete frames | H.264 NAL units to access units |
| Decoder | `video decoder`, `audio decoder` | `picture_t`, `block_t` | `avcodec` is the main one |
| Converter, filter | `video converter`, `video filter` | `picture_t` | `swscale`, `yuvp`, your module |
| Display | `vout display` | `picture_t` in a pool | `gl`, `xcb_x11` |
| Audio output | `audio output` | `block_t` | `pulse`, `alsa` |

### The clock

The demultiplexer gives the reference times of the stream (PCR). `es_out` converts them to the time of the machine:

```text
date on the system clock = reference + (PTS - PCR reference) / rate + caching delay
```

- The **caching** delay (`--network-caching` and others) is added to every date. It absorbs the jitter, and it is the main part of the latency.
- When a PCR arrives too late, VLC increases the delay (`ES_OUT_SET_(GROUP_)PCR is called too late`). The latency then grows and does not come back.
- The video output waits for the date of each picture. More than 20 ms late: the picture is dropped, unless `--no-drop-late-frames`.
- The audio output compares its real delay with the dates. It resamples slightly to correct a drift, and it inserts silence or flushes for a large error.

In VLC 4 the audio output can become the master clock, as in `ffplay`, and the display uses the timing information of the compositor.

### Pictures

A `picture_t` has a format (`video_format_t`), up to 5 planes, a date, and a reference count.

| Field | Meaning |
|---|---|
| `p[i].p_pixels` | First byte of the plane |
| `p[i].i_pitch` | Bytes between two lines, with padding |
| `p[i].i_visible_pitch`, `i_visible_lines` | Useful area |
| `date` | Presentation time, in µs of the system clock |
| `context` | Reference to a GPU surface, for hardware formats |

Hardware pictures have an opaque chroma, such as `VAOP` (VA-API, 8 bits) or `VAO0` (10 bits). Their planes contain nothing that the CPU can read. A normal filter must refuse them; VLC then inserts a converter, which copies the picture to system memory.

## Write a video filter

The module `lumabar` draws a vertical bar with the mean luma of each picture, and can invert the picture. It needs the package `libvlccore-dev` (`pkg-config vlc-plugin`).

### Descriptor

The macros produce the entry function. They declare the name, the capability, the callbacks, and the options, which appear in `vlc -p lumabar` and in the preferences.

```c file=examples/vlc/module/lumabar.c tag=descriptor
vlc_module_begin()
    set_shortname("Luma bar")
    set_description("Draws the mean luma of each picture")
    set_category(CAT_VIDEO)
    set_subcategory(SUBCAT_VIDEO_VFILTER)
    set_capability("video filter", 0)   /* score 0: never chosen automatically */
    add_shortcut("lumabar")
    set_callbacks(Open, Close)
    add_integer_with_range("lumabar-width", 16, 2, 256, N_("Bar width"), N_("In pixels"), false)
    add_bool("lumabar-invert", false, N_("Invert"), N_("Invert the luma plane"), false)
vlc_module_end()
```

### Open and Close

```c file=examples/vlc/module/lumabar.c tag=open
/* Open() is a negotiation: refuse what the filter cannot process. */
static int Open(vlc_object_t *obj)
{
    filter_t *f = (filter_t *)obj;
    vlc_fourcc_t c = f->fmt_in.video.i_chroma;

    if ((c != VLC_CODEC_I420 && c != VLC_CODEC_J420 && c != VLC_CODEC_NV12)
        || c != f->fmt_out.video.i_chroma) {
        msg_Err(f, "chroma %4.4s is not supported", (const char *)&c);
        return VLC_EGENERIC;
    }
    struct filter_sys_t *sys = malloc(sizeof *sys);
    if (!sys)
        return VLC_ENOMEM;
    /* options written in a chain, --sout '...vfilter=lumabar{invert,width=32}...' */
    static const char *const opts[] = { "width", "invert", NULL };
    config_ChainParse(f, "lumabar-", opts, f->p_cfg);
    sys->width = var_InheritInteger(f, "lumabar-width");
    sys->invert = var_InheritBool(f, "lumabar-invert");
    sys->count = 0;
    f->p_sys = sys;
    f->pf_video_filter = Filter;
    msg_Info(f, "attached, %ux%u", f->fmt_in.video.i_visible_width,
             f->fmt_in.video.i_visible_height);
    return VLC_SUCCESS;
}

static void Close(vlc_object_t *obj)
{
    free(((filter_t *)obj)->p_sys);
}
```

`config_ChainParse()` reads the options written in a chain, `lumabar{invert,width=32}`. Without this call the braces are accepted and ignored, which is a frequent error.

### Process a picture

```c file=examples/vlc/module/lumabar.c tag=filter
struct filter_sys_t { int width; bool invert; unsigned long count; };

/* One picture in, one picture out. The input reference is ours: release it. */
static picture_t *Filter(filter_t *f, picture_t *in)
{
    struct filter_sys_t *sys = f->p_sys;
    picture_t *out = filter_NewPicture(f);
    if (!out) {
        picture_Release(in);
        return NULL;
    }
    picture_Copy(out, in);              /* pixels, date and properties */

    plane_t *y = &out->p[Y_PLANE];
    uint64_t sum = 0;
    for (int r = 0; r < y->i_visible_lines; r++) {
        uint8_t *row = y->p_pixels + r * y->i_pitch;    /* always the pitch, never the width */
        for (int c = 0; c < y->i_visible_pitch; c++) {
            if (sys->invert) row[c] = 255 - row[c];
            sum += row[c];
        }
    }
    unsigned mean = sum / ((uint64_t)y->i_visible_lines * y->i_visible_pitch);
    int top = y->i_visible_lines - (int)(mean * y->i_visible_lines / 255);
    int w = __MIN(sys->width, y->i_visible_pitch);
    for (int r = 0; r < y->i_visible_lines; r++)
        memset(y->p_pixels + r * y->i_pitch, r < top ? 16 : 235, w);
    if (sys->count++ % 25 == 0)
        msg_Dbg(f, "picture %lu, mean luma %u", sys->count - 1, mean);
    picture_Release(in);
    return out;
}
```

Rules of this function:

- The input picture belongs to the filter: release it or return it.
- The date must be copied. `picture_Copy()` does it; `picture_CopyPixels()` does not.
- Return `NULL` to drop a picture.
- Use the pitch to go to the next line.
- The function runs in the thread of the video output. At 60 pictures per second, all the filters share 16 ms.

### Build and load

```bash
make -C examples/vlc/module
export VLC_PLUGIN_PATH=$PWD/examples/vlc/module/bin       # added to the standard directory
vlc -p lumabar                                            # is the module visible?
cvlc -vv --video-filter=lumabar --lumabar-invert --vout=vdummy in.mp4 vlc://quit
T='transcode{vcodec=h264,vfilter=lumabar{invert}}'
cvlc in.mp4 --sout "#$T:std{access=file,mux=mp4,dst=o.mp4}" vlc://quit
```

```text
main filter debug: looking for video filter module matching "lumabar,chain": 51 candidates
lumabar filter error: chroma VAOP is not supported
main filter debug: looking for video filter module matching "lumabar,chain": 51 candidates
lumabar filter: attached, 640x360
```

This output shows the negotiation. VLC first proposes the format of the hardware decoder; the module refuses; VLC then proposes I420.

| Problem | Cause |
|---|---|
| Module absent from `vlc --list` | File not named `lib*_plugin.so`, wrong path, or old `plugins.dat`: use `--reset-plugins-cache` |
| Module ignored although the file is found | Compiled for another version of the core |
| `Open()` never called | Score 0 and no `--video-filter`, or a wrong capability string |
| Crash in the first picture | `f->pf_video_filter` not set, or the visible width used as pitch |

Debug the module with `gdb -ex run --args cvlc --vout=vdummy --video-filter=lumabar in.mp4`. AddressSanitizer works with `LD_PRELOAD=$(gcc -print-file-name=libasan.so)`.

### Other module types

| To add | Capability | Main callbacks |
|---|---|---|
| A protocol or a device | `access` | `pf_read` or `pf_block`, `pf_seek`, `pf_control` |
| A file format | `demux` | `pf_demux`, `pf_control` |
| A codec | `video decoder` | `pf_decode`, `pf_flush` |
| An audio effect | `audio filter` | `pf_audio_filter` |
| An overlay | `sub source` | `pf_sub_source` |
| A display | `vout display` | `pool`, `prepare`, `display`, `control` |
| A remote control | `interface` | A thread of the module |
| A site parser | Lua script in `lua/playlist/` | `probe()`, `parse()` |

A Lua script is the simplest extension: no compilation, and no dependency on the version of the core. Put it in `~/.local/share/vlc/lua/`.

## Extend VLC, or embed it?

```mermaid
---
title: Which level of programming?
---
flowchart TB
  Q1{"Is the source or the format unknown to VLC?"}:::sec
  Q1 -->|yes| Q2{"Only your application needs it?"}:::sec
  Q2 -->|yes| A["libvlc_media_new_callbacks()"]:::good
  Q2 -->|no| B["access or demux module"]:::kernel
  Q1 -->|no| Q3{"Do you need the pixels?"}:::sec
  Q3 -->|to analyze| C["LibVLC video callbacks"]:::good
  Q3 -->|to modify in VLC| D["video filter module"]:::kernel
  Q3 -->|no| E["LibVLC player, or rc and http interfaces"]:::good
```

| Criterion | LibVLC application | Module | Remote control of `vlc` |
|---|---|---|---|
| Language | Any with a binding | C, C++ | Any |
| Stability of the interface | High | Low: rewrite for version 4 | High |
| Crash of the media code | Stops your program | Stops VLC | Stops VLC only |
| Access to the pixels | A copy, at the presentation rate | Direct | No |
| License | LGPL 2.1 or later | LGPL 2.1 or later; some modules are GPL | Separate program |

> [!NOTE]
> The library is LGPL, but some modules, such as `x264`, are GPL. If you distribute an application with LibVLC, check the list of the modules that you ship.

## Debug the core

| Question | Tool |
|---|---|
| Which modules are used? | `cvlc -vv`, then search for `using ... module` |
| Which thread uses the CPU? | `top -H -p $(pgrep -n vlc)`; `perf top -p PID` |
| Where does it block? | `gdb -p PID -batch -ex 'thread apply all bt'` |
| Which file does it read? | `strace -f -e trace=openat,connect -p PID` |
| Late or lost pictures | `stats` in the rc interface, or `libvlc_media_get_stats()` |

In gdb, look at the function names of the traces: `Run` in `input.c` is the input, `DecoderThread` is a decoder, and `Thread` in `video_output.c` is the display. Install `vlc-dbgsym` from the Debian debug archive for complete names.

## Summary

- The core distributes the work; modules with a capability and a score do it.
- `Open()` is a negotiation. A module must refuse the formats that it cannot process, in particular the opaque GPU formats.
- One input thread, one thread for each decoder, one video output thread; FIFOs connect them.
- The caching delay is part of the clock: it decides the latency.
- Prefer LibVLC to a module when the need belongs to one application only.
