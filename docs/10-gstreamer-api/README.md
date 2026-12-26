# The GStreamer API

This chapter explains the objects of the library and the rules that connect them: ownership, threads, states, time, negotiation, memory. The next one uses them in complete programs. The language is C, because all the bindings expose the same objects with the same names.

```bash
sudo apt install libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    libgstreamer-plugins-bad1.0-dev libgstrtspserver-1.0-dev
gcc -Wall play.c -o play \
    $(pkg-config --cflags --libs gstreamer-1.0 gstreamer-video-1.0 gstreamer-app-1.0)
```

| Library | Content |
|---|---|
| `gstreamer-1.0` | Elements, pads, caps, buffers, events, clock, registry |
| `gstreamer-base-1.0` | Base classes: source, sink, transform, aggregator, adapter |
| `gstreamer-video-1.0`, `gstreamer-audio-1.0` | Formats, strides, converters, base classes of codecs |
| `gstreamer-app-1.0` | `appsrc` and `appsink` |
| `gstreamer-pbutils-1.0` | Discoverer, encoding profiles, descriptions of codecs |
| `gstreamer-allocators-1.0` | DMA-BUF and file descriptor memory, DRM formats |
| `gstreamer-gl-1.0`, `-va-1.0`, `-cuda-1.0`, `-vulkan-1.0` | Hardware memories and contexts |
| `gstreamer-webrtc-1.0`, `gstreamer-sdp-1.0`, `gstreamer-rtsp-server-1.0` | Communication |
| `gstreamer-controller-1.0` | Properties that change with the time |

## GObject in five minutes

GStreamer uses GObject, the object system of GLib. Four mechanisms are enough to read all the code.

| Mechanism | In C | Remark |
|---|---|---|
| Reference counting | `gst_object_ref()`, `gst_object_unref()` | The object is freed when the count is zero |
| Properties | `g_object_set(e, "bitrate", 4000, NULL)` | The list ends with `NULL`. The C type must be exact |
| Signals | `g_signal_connect(e, "pad-added", G_CALLBACK(f), data)` | The function runs in the thread that emits the signal |
| Main loop | `g_main_loop_run()` | Runs timers and the bus watch in one thread |

```mermaid
---
title: The two families of objects
---
flowchart LR
  subgraph O["GstObject: name, parent, lock, properties, signals"]
    E[GstElement]:::user --> B[GstBin]:::user --> P[GstPipeline]:::user
    F["GstPad, GstBus, GstClock"]:::net
    A["GstAllocator, GstBufferPool"]:::kernel
    R["GstPluginFeature, GstElementFactory"]:::net
  end
  subgraph M["GstMiniObject: reference count, copy on write"]
    D["GstBuffer, GstMemory"]:::good
    C["GstCaps, GstSample"]:::good
    V["GstEvent, GstQuery, GstMessage"]:::good
  end
```

Large objects are `GObject`s. Objects that exist by thousands, such as buffers, are lighter `GstMiniObject`s: no properties, no signals, and a rule of **copy on write**.

### Ownership

Most of the leaks and crashes come from ownership. The documentation of each function says it with annotations.

| Annotation | Meaning | Examples |
|---|---|---|
| `(transfer full)` on the return value | You must release it | `gst_element_get_bus()`, `gst_element_get_static_pad()`, `gst_pad_get_current_caps()`, `gst_bin_get_by_name()` |
| `(transfer none)` on the return value | Do not release it | `gst_element_get_factory()`, `gst_sample_get_buffer()`, `gst_caps_get_structure()` |
| `(transfer full)` on an argument | The function takes your reference | `gst_pad_push()`, `gst_app_src_push_buffer()`, `gst_element_post_message()`, `gst_pad_send_event()` |
| `(transfer floating)` on an argument | The container becomes the owner | `gst_bin_add()`, `gst_element_add_pad()` |

- A new element has a **floating** reference: `gst_bin_add()` takes it. You then own nothing, and the pointer is valid as long as the bin exists. To keep it longer, take a reference.
- `g_object_get(e, "caps", &c, NULL)` always gives a copy or a reference: release it.
- A mini object is writable only when its count is 1. Call `buf = gst_buffer_make_writable(buf)` before a change: it copies only if someone else has a reference.

> [!CAUTION]
> `g_object_set(e, "max-size-time", 0, NULL)` is a bug on some machines: the property is a 64-bit integer, and the variadic call passes 32 bits. Write `(guint64)0`, or use `gst_util_set_object_arg(G_OBJECT(e), "max-size-time", "0")`, which converts text to the correct type.

## The pipeline

There are three ways to build a graph.

| Method | Advantage | Limit |
|---|---|---|
| `gst_parse_launch("...")` | One line, the same text as in the shell | The errors appear at run time; danger if a part of the text comes from a user |
| `gst_element_factory_make()` and `gst_element_link()` | Complete control, correct types | Long |
| Mixed: parse a bin, then use `gst_bin_get_by_name()` | Practical | |

`gst_parse_launch()` returns an element when the text contains one element, a pipeline otherwise. It can return a valid pipeline **and** an error: test both. Never insert an untrusted string in the text: a file name such as `x ! filesink location=/etc/...` changes the graph. Set such values with `g_object_set()`.

### A complete program

```c file=examples/gstreamer/c/play.c tag=main
    a.pipeline = gst_parse_launch(argv[1], &err);
    if (!a.pipeline) {
        g_printerr("cannot build the pipeline: %s\n", err->message);
        g_clear_error(&err);
        return 1;
    }
    g_clear_error(&err);                    /* a warning can accompany a valid pipeline */
    if (!GST_IS_PIPELINE(a.pipeline)) {     /* a description with one element gives an element */
        GstElement *p = gst_pipeline_new(NULL);
        gst_bin_add(GST_BIN(p), a.pipeline);
        a.pipeline = p;
    }
    a.loop = g_main_loop_new(NULL, FALSE);
    GstBus *bus = gst_element_get_bus(a.pipeline);
    guint watch = gst_bus_add_watch(bus, on_message, &a);
    guint timer = g_timeout_add(500, show_position, &a);

    if (gst_element_set_state(a.pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
        a.status = 1;                       /* the reason is an ERROR message on the bus */
    g_main_loop_run(a.loop);

    gst_element_set_state(a.pipeline, GST_STATE_NULL);      /* always before the last unref */
    g_source_remove(timer);
    g_source_remove(watch);
    gst_object_unref(bus);
    gst_object_unref(a.pipeline);
    g_main_loop_unref(a.loop);
```

The bus delivers messages from all the threads to the main loop:

```c file=examples/gstreamer/c/play.c tag=bus
static gboolean on_message(GstBus *bus, GstMessage *msg, gpointer data)
{
    App *a = data;

    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        GError *err = NULL;
        gchar *dbg = NULL;
        gst_message_parse_error(msg, &err, &dbg);
        g_printerr("ERROR from %s: %s\n  %s\n", GST_OBJECT_NAME(msg->src), err->message,
                   dbg ? dbg : "");
        g_clear_error(&err);
        g_free(dbg);
        a->status = 1;
        g_main_loop_quit(a->loop);
        break;
    }
    case GST_MESSAGE_WARNING: {
        GError *err = NULL;
        gst_message_parse_warning(msg, &err, NULL);
        g_printerr("WARNING from %s: %s\n", GST_OBJECT_NAME(msg->src), err->message);
        g_clear_error(&err);
        break;
    }
    case GST_MESSAGE_EOS:
        g_print("end of stream\n");
        g_main_loop_quit(a->loop);
        break;
    case GST_MESSAGE_LATENCY:           /* an element changed its latency: distribute it again */
        gst_bin_recalculate_latency(GST_BIN(a->pipeline));
        break;
    case GST_MESSAGE_STATE_CHANGED:
        if (msg->src == GST_OBJECT(a->pipeline)) {      /* ignore the elements */
            GstState old, cur, pending;
            gst_message_parse_state_changed(msg, &old, &cur, &pending);
            g_print("state: %s -> %s\n", gst_element_state_get_name(old),
                    gst_element_state_get_name(cur));
            if (cur == GST_STATE_PLAYING && a->seek_to >= 0) {
                gst_element_seek_simple(a->pipeline, GST_FORMAT_TIME,
                                        GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE,
                                        (gint64)(a->seek_to * GST_SECOND));
                a->seek_to = -1;
            }
        }
        break;
    default:
        break;
    }
    return G_SOURCE_CONTINUE;
}
```

```text
$ ./play "playbin3 uri=file:///tmp/in.mkv video-sink=fakevideosink audio-sink=fakeaudiosink" 2.0
state: NULL -> READY
state: READY -> PAUSED
state: PAUSED -> PLAYING
state: PAUSED -> PAUSED
state: PAUSED -> PLAYING
position 0:00:02.322101510 / 0:00:04.008000000
end of stream
```

After the seek, the pipeline goes back to `PAUSED` for a new preroll, then to `PLAYING`.

## States

```mermaid
---
title: The four states and what happens in the transitions
---
stateDiagram-v2
  [*] --> NULL
  NULL --> READY: open the device or the library
  READY --> PAUSED: start the threads, negotiate, preroll
  PAUSED --> PLAYING: run the clock
  PLAYING --> PAUSED: stop the clock
  PAUSED --> READY: stop the threads, forget the caps
  READY --> NULL: close the device
  NULL --> [*]
```

| State | Resources | Data |
|---|---|---|
| `NULL` | None. The only state in which you can destroy an element | None |
| `READY` | Device open, no format | None |
| `PAUSED` | Threads run, format chosen | The sinks keep one buffer: the **preroll** |
| `PLAYING` | The same | The sinks follow the clock |

`gst_element_set_state()` returns before the change is finished in most cases.

| Return value | Meaning | Action |
|---|---|---|
| `SUCCESS` | Done | |
| `ASYNC` | A sink waits for its first buffer | Wait for `ASYNC_DONE`, or for the state message of the pipeline |
| `NO_PREROLL` | A **live** source: no data before `PLAYING` | Normal for cameras. Do not wait for `PAUSED` |
| `FAILURE` | An element refused | Read the error on the bus |

A bin changes its elements from the sinks to the sources, so that every element is ready before data arrive.

> [!CAUTION]
> Never call `gst_element_set_state(pipeline, GST_STATE_NULL)` from a streaming thread: a pad probe, `pad-added`, a callback of `appsink`. The function waits for the end of this same thread: it is a deadlock. Post a message, or use `gst_element_call_async()`. The bus watch and timers of the main loop are safe.

## Data, events, queries, messages

```mermaid
---
title: Four kinds of communication
---
flowchart LR
  subgraph P[Pipeline]
    A[Source]:::hw -->|"buffers, events: serialized"| B[Filter]:::user -->|"buffers, events"| C[Sink]:::good
    C -.->|"upstream events: QoS, seek, latency"| B
    B -.->|"queries: caps, allocation, latency"| C
  end
  P -->|messages on the bus| APP[Application]:::net
  APP -->|"events: seek, EOS"| P
```

| | Direction | Synchronous | Examples |
|---|---|---|---|
| Buffer | Downstream | In the streaming thread | Media data |
| Serialized event | Downstream, in order with the buffers | In the streaming thread | `STREAM_START`, `CAPS`, `SEGMENT`, `TAG`, `GAP`, `EOS` |
| Out-of-band event | Both | In the caller's thread | `FLUSH_START`, `SEEK`, `QOS`, `RECONFIGURE` |
| Query | Both | The answer is immediate | `POSITION`, `DURATION`, `CAPS`, `ALLOCATION`, `LATENCY`, `SEEKING` |
| Message | To the application | Asynchronous, in a queue | `ERROR`, `EOS`, `STATE_CHANGED`, `ELEMENT`, `QOS` |

Each pad remembers **sticky** events: `STREAM_START`, then `CAPS`, then `SEGMENT`. When you link a pad later, these events are sent again before the first buffer. An element that pushes a buffer without them gives the warning "Got data flow before segment event".

| Flow return | Value | Who must act |
|---|---|---|
| `GST_FLOW_OK` | 0 | |
| `GST_FLOW_NOT_LINKED` | -1 | Fatal only if **all** the outputs of a demultiplexer return it |
| `GST_FLOW_FLUSHING` | -2 | Normal during a seek or a stop: go out silently |
| `GST_FLOW_EOS` | -3 | No more data wanted |
| `GST_FLOW_NOT_NEGOTIATED` | -4 | The caps were refused |
| `GST_FLOW_ERROR` | -5 | An element has already posted the explanation |

## Threads

- The **application thread** calls the API and runs the main loop.
- A **streaming thread** starts at each source, each queue, each demultiplexer in pull mode, and each aggregator (`compositor`, `audiomixer`, muxers).
- All the elements between two of these points run in the same thread, by nested calls: `gst_pad_push()` of one calls the chain function of the next.

Consequences:

- A slow function in a probe or in a callback slows the complete branch.
- Properties are read by the streaming thread and written by yours. The elements lock; your callbacks must do it also.
- A **push** source gives data; in **pull** mode, a demultiplexer asks for a range of bytes. `filesrc ! qtdemux` works in pull mode, therefore it can jump to the index.

Real-time priorities and CPU affinity are set from the `STREAM_STATUS` message, of type `ENTER`: with a synchronous bus handler, it arrives in the new thread itself.

## Capabilities and negotiation

A `GstCaps` is a list of structures. Each one has a media type, optional **features** (the kind of memory), and fields. A field contains a value, a range, or a list.

```text
video/x-raw(memory:DMABuf), format=DMA_DRM, drm-format=NV12:0x0100000000000002, width=[1,4096]
\_________/ \____________/  \________________________________________________________________/
 media type    features                              fields
```

| Function | Effect |
|---|---|
| `gst_caps_from_string()`, `gst_caps_to_string()` | Text form, as in the shell |
| `gst_caps_intersect()`, `gst_caps_can_intersect()` | The common part |
| `gst_caps_is_subset()` | Is it completely accepted? |
| `gst_caps_is_fixed()`, `gst_caps_fixate()` | One format only; choose one |
| `gst_pad_query_caps()` | What the pad can do **now**, with the constraints of its neighbors |
| `gst_pad_get_current_caps()` | What was negotiated. `NULL` before the first buffer |
| `gst_pad_get_pad_template_caps()` | What the element can do in theory |

```mermaid
---
title: Negotiation of a format, then of the memory
---
sequenceDiagram
  participant S as Source
  participant T as Converter
  participant K as Sink
  S->>T: query CAPS
  T->>K: query CAPS
  K-->>T: NV12 or BGRx, up to 4096
  T-->>S: all formats, up to 4096
  Note over S: intersect, order, fixate
  S->>T: event CAPS: YUY2 1280x720
  T->>K: event CAPS: NV12 1280x720
  S->>T: query ALLOCATION
  T-->>S: pool, 4 buffers, video meta
  S->>T: buffers
```

1. The source asks its peer for the possible caps. The query crosses the graph to the sink.
2. The source intersects with its own list. The **order** of the structures is the preference.
3. It fixates: one value per field. `gst_structure_fixate_field_nearest_int()` chooses, for example, the size nearest to 320 x 240 in `videotestsrc`.
4. The `CAPS` event travels downstream. Each element configures itself, or refuses.
5. The `ALLOCATION` query proposes a buffer pool and declares the supported metadata.
6. If something changes later (a new window size, a new caps filter), a `RECONFIGURE` event goes upstream and the source negotiates again.

At run time, `gst_pad_get_current_caps()` on each pad shows the result. This function prints it for all the elements of a pipeline, with the memory features:

```c file=examples/gstreamer/c/inspect_run.c tag=caps
static void show_caps(const GValue *v, gpointer unused)
{
    GstElement *e = g_value_get_object(v);
    if (GST_IS_BIN(e))
        return;
    for (GList *l = GST_ELEMENT_PADS(e); l; l = l->next) {
        GstCaps *c = GST_PAD_IS_SRC(l->data) ? gst_pad_get_current_caps(l->data) : NULL;
        if (!c)
            continue;
        gchar *feat = gst_caps_features_to_string(gst_caps_get_features(c, 0));
        const GstStructure *s = gst_caps_get_structure(c, 0);
        const gchar *fmt = gst_structure_get_string(s, "format");
        g_print("  %-16s %s(%s) %s\n", GST_OBJECT_NAME(e), gst_structure_get_name(s), feat,
                fmt ? fmt : "");
        g_free(feat);
        gst_caps_unref(c);
    }
    if (g_strcmp0(GST_OBJECT_NAME(gst_element_get_factory(e)), "queue") == 0) {
        guint n, max;
        g_object_get(e, "current-level-buffers", &n, "max-size-buffers", &max, NULL);
        g_print("  %-16s level %u of %u buffers\n", GST_OBJECT_NAME(e), n, max);
    }
}
```

## Buffers and memory

```mermaid
---
title: What a buffer contains
---
flowchart LR
  B["GstBuffer: pts, dts, duration, flags"]:::user --> M1[GstMemory 0]:::kernel
  B --> M2[GstMemory 1]:::kernel
  B --> V["GstVideoMeta: strides, offsets"]:::net
  B --> R["Other metas: crop, ROI, captions, analytics"]:::net
  M1 --> A1["GstAllocator: SystemMemory, DMABuf, VA, CUDA"]:::hw
  B -.->|returns at the last unref| P[GstBufferPool]:::good
```

- A `GstBuffer` has metadata and one or more `GstMemory` blocks. Several buffers can share the same memory.
- A `GstMemory` belongs to a `GstAllocator`. The type of the allocator says where the data are. `gst_buffer_map()` makes them visible for the CPU: this is free for system memory, and expensive for GPU memory.
- A `GstBufferPool` recycles buffers. When the last reference disappears, the buffer returns to the pool instead of being freed.

| Memory type | Caps feature | Allocator | CPU access |
|---|---|---|---|
| System | None, or `memory:SystemMemory` | `GstAllocatorSysmem` | Direct |
| DMA-BUF | `memory:DMABuf` with `DMA_DRM`, or none with a linear format | `GstDmaBufAllocator` | Slow, needs synchronization |
| VA surface | `memory:VAMemory` | `GstVaAllocator` | By a copy |
| CUDA | `memory:CUDAMemory` | `GstCudaMemory` | By a copy |
| OpenGL texture | `memory:GLMemory` | `GstGLMemory` | By a copy, in the GL thread |
| Vulkan image | `memory:VulkanImage` | `GstVulkanImageMemory` | By a copy |
| V4L2 buffer | None or `memory:DMABuf` | `GstV4l2Allocator` | Direct, sometimes not cached |

### Pools

```c file=examples/gstreamer/c/pool.c tag=pool
    GstCaps *caps = gst_caps_from_string("video/x-raw,format=NV12,width=1366,height=768,"
                                         "framerate=30/1");
    GstVideoInfo vi;
    gst_video_info_from_caps(&vi, caps);

    GstBufferPool *pool = gst_video_buffer_pool_new();
    GstStructure *cfg = gst_buffer_pool_get_config(pool);
    gst_buffer_pool_config_set_params(cfg, caps, vi.size, 2, 4);        /* min 2, max 4 */
    gst_buffer_pool_config_add_option(cfg, GST_BUFFER_POOL_OPTION_VIDEO_META);
    gst_buffer_pool_config_add_option(cfg, GST_BUFFER_POOL_OPTION_VIDEO_ALIGNMENT);
    GstVideoAlignment al;
    gst_video_alignment_reset(&al);
    for (int i = 0; i < GST_VIDEO_MAX_PLANES; i++)
        al.stride_align[i] = 63;                            /* a mask: multiples of 64 bytes */
    gst_buffer_pool_config_set_video_alignment(cfg, &al);
    if (!gst_buffer_pool_set_config(pool, cfg))             /* takes the ownership of cfg */
        g_printerr("the pool changed the configuration\n");
    gst_buffer_pool_set_active(pool, TRUE);                 /* allocates the minimum */

    GstBuffer *b[5] = { 0 };
    GstBufferPoolAcquireParams nowait = { .flags = GST_BUFFER_POOL_ACQUIRE_FLAG_DONTWAIT };
    for (int i = 0; i < 5; i++) {
        GstFlowReturn r = gst_buffer_pool_acquire_buffer(pool, &b[i], &nowait);
        g_print("acquire %d: %s\n", i, gst_flow_get_name(r));    /* the fifth one is refused */
    }
    GstVideoMeta *m = gst_buffer_get_video_meta(b[0]);
    g_print("width 1366, stride %d, plane 1 at offset %" G_GSIZE_FORMAT "\n", m->stride[0],
            m->offset[1]);
    void *first = b[0];
    gst_buffer_unref(b[0]);                                 /* returns to the pool, not freed */
    gst_buffer_pool_acquire_buffer(pool, &b[0], NULL);
    g_print("same buffer again: %s\n", b[0] == first ? "yes" : "no");
```

```text
acquire 3: ok
acquire 4: eos
width 1366, stride 1408, plane 1 at offset 1081344
same buffer again: yes
```

With a maximum of four buffers and the flag `DONTWAIT`, the fifth request fails; without the flag, it **waits**. This is the usual reason of a pipeline that stops after exactly N frames: something keeps the buffers. The stride is 1,408 bytes and not 1,366: never compute an address from the width.

### Memory blocks

```c file=examples/gstreamer/c/pool.c tag=memory
    GstBuffer *buf = gst_buffer_new();
    gst_buffer_append_memory(buf, gst_allocator_alloc(NULL, 4096, NULL));
    gst_buffer_append_memory(buf, gst_memory_new_wrapped(GST_MEMORY_FLAG_READONLY,
        (gpointer)"static header", 13, 0, 13, NULL, NULL));
    GstBuffer *shared = gst_buffer_copy(buf);       /* new buffer, same memory: no byte copied */
    g_print("%u memories, %" G_GSIZE_FORMAT " bytes, shared: %s, dmabuf: %s\n",
            gst_buffer_n_memory(buf), gst_buffer_get_size(buf),
            gst_buffer_peek_memory(buf, 0) == gst_buffer_peek_memory(shared, 0) ? "yes" : "no",
            gst_is_dmabuf_memory(gst_buffer_peek_memory(buf, 0)) ? "yes" : "no");
    GstMapInfo map;
    if (gst_buffer_map(buf, &map, GST_MAP_READ)) {  /* 2 memories: this call merges, so copies */
        g_print("mapped %" G_GSIZE_FORMAT " contiguous bytes\n", map.size);
        gst_buffer_unmap(buf, &map);
    }
```

| Method to read the picture | Use |
|---|---|
| `gst_buffer_map()` | Bytes in one block: encoded data. With several memories it **copies** to join them |
| `gst_video_frame_map()` with `GstVideoInfo` | Raw pictures: planes and strides are correct |
| `gst_audio_buffer_map()` | Audio, interleaved or not |
| `gst_is_dmabuf_memory()`, `gst_dmabuf_memory_get_fd()` | The descriptor, without mapping |

The principles of zero-copy are in [chapter 28](../28-zero-copy-and-memory-management/README.md), the hardware memories in [chapter 26](../26-gstreamer-hardware-acceleration/README.md).

## Time

| Time | Definition |
|---|---|
| Clock time | The value of the pipeline's clock. Its origin has no meaning |
| Base time | The clock time when the pipeline went to `PLAYING`, minus the time already played |
| **Running time** | Clock time - base time. It counts only the time in `PLAYING` |
| Buffer time stamp (PTS) | A position in the stream, relative to its segment |
| **Stream time** | The position that the user sees: what `gst_element_query_position()` returns |

A `SEGMENT` event tells how to convert a time stamp. For a normal playback:

```text
running time = (PTS - segment.start) / rate + segment.base
stream time  = (PTS - segment.start) * applied_rate + segment.time
```

Use the functions `gst_segment_to_running_time()` and `gst_segment_to_stream_time()`. A sink shows a buffer when the clock reaches

```text
base time + running time of the buffer + latency of the pipeline
```

`x264enc` adds 1,000 hours to the time stamps so that no DTS is negative, and moves the segment by the same value. A program that compares raw time stamps breaks. One that compares **running times** does not see the difference.

### Clocks

The pipeline chooses one clock: that of an audio sink, else of a live source, else the system clock. The other elements adapt: a video sink drops or repeats frames, an audio sink that is not the master resamples.

| Clock | Use |
|---|---|
| `GstSystemClock` | Default, monotonic |
| Clock of an audio sink | Playback: the sound card is the reference |
| `GstNetClientClock` | Several machines show the same picture |
| `GstPtpClock` | AES67 and SMPTE ST 2110 |
| `GstNtpClock` | Absolute time for RTP and cameras |

`gst_pipeline_use_clock()` imposes one. To synchronize two pipelines, give them the same clock and the same base time, and disable the automatic value with `gst_element_set_start_time(p, GST_CLOCK_TIME_NONE)`.

### Latency

In a live pipeline a frame captured at the running time *t* reaches the sink later. Without a correction it would always be late.

```mermaid
---
title: The latency query and the latency event
---
sequenceDiagram
  participant P as Pipeline
  participant K as Sink
  participant E as Encoder
  participant S as Camera
  P->>K: query LATENCY
  K->>E: query LATENCY
  E->>S: query LATENCY
  S-->>E: live, min 33 ms, max 133 ms
  E-->>K: live, min 33 + 66 = 99 ms
  K-->>P: live, min 99 ms
  P->>K: event LATENCY 99 ms, all the sinks
  Note over K: shows each buffer 99 ms after its capture
```

- `min` is the delay that the elements add. `max` is what they can store. If `max < min`, the pipeline cannot work: the message is "Impossible to configure latency", and the cure is a larger queue.
- An element that changes its latency posts a `LATENCY` message. The application must answer with `gst_bin_recalculate_latency()`: `play.c` does it. `gst-launch-1.0` prints "Redistribute latency...".
- `gst_pipeline_set_latency()` imposes a larger value, to make several receivers equal.
- `processing-deadline` of a sink, 20 ms by default, reserves the time of the software processing.

[Chapter 41](../41-low-latency-streaming/README.md) reduces these numbers.

### Seek

```c
gst_element_seek(pipeline, 1.0, GST_FORMAT_TIME,
                 GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT | GST_SEEK_FLAG_SNAP_BEFORE,
                 GST_SEEK_TYPE_SET, 60 * GST_SECOND, GST_SEEK_TYPE_NONE, GST_CLOCK_TIME_NONE);
```

| Flag | Effect |
|---|---|
| `FLUSH` | Immediate: drops the data in the pipeline. Without it, the seek waits for the end of the current segment |
| `ACCURATE` | Exact frame, slow: decodes from the previous key frame |
| `KEY_UNIT` | The nearest key frame, fast: for a slider |
| `SEGMENT` | A `SEGMENT_DONE` message instead of `EOS`: loops without a gap |
| `TRICKMODE_KEY_UNITS` | Decodes only key frames: fast forward |
| `INSTANT_RATE_CHANGE` | Changes the speed without a flush |

## Pads

| Presence | How to obtain it | Examples |
|---|---|---|
| Always | `gst_element_get_static_pad(e, "sink")` | Filters, encoders |
| Sometimes | Signal `pad-added` | `qtdemux`, `decodebin3`, `rtspsrc`, `webrtcbin` |
| On request | `gst_element_request_pad_simple(e, "src_%u")` | `tee`, `compositor`, muxers |

A pad that you requested must be released with `gst_element_release_request_pad()`, then unreferenced. A **ghost pad** shows, on the border of a bin, a pad of an element inside it.

### Dynamic pads

The streams of a file are unknown before the first bytes are read. The link is made in the signal:

```c file=examples/gstreamer/c/transcode.c tag=dynamic
/* A queue in front of each encoder input gives each stream its own thread. */
static GstPad *add_input(App *a, const char *template)
{
    GstElement *q = gst_element_factory_make("queue", NULL);
    gst_bin_add(GST_BIN(a->pipe), q);
    GstPad *enc = gst_element_request_pad_simple(a->enc, template);
    GstPad *out = gst_element_get_static_pad(q, "src");
    if (!enc || gst_pad_link(out, enc) != GST_PAD_LINK_OK)
        g_printerr("the profile cannot accept %s\n", template);
    gst_clear_object(&enc);
    gst_object_unref(out);
    return gst_element_get_static_pad(q, "sink");
}

static void on_pad_added(GstElement *dec, GstPad *src, gpointer data)
{
    App *a = data;
    GstCaps *caps = gst_pad_query_caps(src, NULL);
    const gchar *name = gst_structure_get_name(gst_caps_get_structure(caps, 0));
    GstPad *sink = g_str_has_prefix(name, "video/") ? a->video
                 : g_str_has_prefix(name, "audio/") ? a->audio : NULL;

    if (sink && !gst_pad_is_linked(sink)) {         /* the first stream of each type */
        GstPadLinkReturn r = gst_pad_link(src, sink);
        g_print("%s (%s): %s\n", GST_PAD_NAME(src), name, gst_pad_link_get_name(r));
        g_atomic_int_add(&a->linked, r == GST_PAD_LINK_OK);
    } else {
        g_print("%s (%s): ignored\n", GST_PAD_NAME(src), name);
    }
    gst_caps_unref(caps);
}
```

`pad-added` runs in a streaming thread. The callback can link and add elements, but each added element needs `gst_element_sync_state_with_parent()`: otherwise it stays in `NULL` and returns `FLUSHING`. This is the most frequent error in dynamic pipelines.

### Probes

A probe is a function that sees everything that crosses a pad. It can measure, change, drop, or block.

| Type | Use |
|---|---|
| `GST_PAD_PROBE_TYPE_BUFFER` | Measure, modify, count |
| `GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM` | Watch caps and segments, detect `EOS` |
| `GST_PAD_PROBE_TYPE_BLOCK_DOWNSTREAM` | Stop the data before the graph is changed |
| `GST_PAD_PROBE_TYPE_IDLE` | Runs when nothing crosses the pad: the best moment for a change |
| `GST_PAD_PROBE_TYPE_QUERY_DOWNSTREAM` | See the allocation query |

| Return value | Effect |
|---|---|
| `GST_PAD_PROBE_OK` | The data continue; a blocking probe stays blocked |
| `GST_PAD_PROBE_DROP` | The data are deleted |
| `GST_PAD_PROBE_PASS` | A blocking probe lets this item pass |
| `GST_PAD_PROBE_REMOVE` | The probe is removed, and the pad is unblocked |
| `GST_PAD_PROBE_HANDLED` | You took the data and their ownership |

```c file=examples/gstreamer/c/inspect_run.c tag=probe
/* For a synchronous element, the time between the entry of a buffer and its exit is the work
 * of the element. For a queue or an encoder with delay, it is only the last step. */
static GstPadProbeReturn on_buffer(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    PadStat *st = data;
    GstBuffer *buf = GST_PAD_PROBE_INFO_BUFFER(info);
    gint64 now = g_get_monotonic_time();
    GstElement *e = gst_pad_get_parent_element(pad);

    if (!e)
        return GST_PAD_PROBE_OK;
    if (GST_PAD_IS_SINK(pad)) {
        g_object_set_data(G_OBJECT(e), "t-in", GSIZE_TO_POINTER((gsize)now));
    } else {
        gint64 in = (gint64)GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(e), "t-in"));
        if (in)
            st->busy += now - in;
        st->buffers++;
        st->bytes += gst_buffer_get_size(buf);
        if (!st->memory && gst_buffer_n_memory(buf)) {
            GstAllocator *al = gst_buffer_peek_memory(buf, 0)->allocator;
            st->memory = g_strdup(al ? al->mem_type : "?");
        }
    }
    gst_object_unref(e);
    return GST_PAD_PROBE_OK;
}
```

```text
element             buffers         KB    us/buffer  memory
x264enc0                200       1717        15872  SystemMemory
h264parse0              200       1717           68  SystemMemory
videoconvert0           200    1080000            2  SystemMemory
videotestsrc0           200    1080000            0  SystemMemory
```

`videoconvert` needs 2 microseconds: it is in passthrough. This small program replaces a profiler in many cases.

## Data from and to your program

```mermaid
---
title: appsrc and appsink
---
flowchart LR
  A[Your thread: produces frames]:::user -->|gst_app_src_push_buffer| S["appsrc: queue, max-buffers"]:::kernel
  S --> E[encoder]:::hw --> D[...]:::hw --> K["appsink: queue, max-buffers, drop"]:::kernel
  K -->|gst_app_sink_try_pull_sample| B[Your thread: uses frames]:::user
  S -.->|need-data, enough-data| A
  K -.->|new-sample| B
```

### appsrc

```c file=examples/gstreamer/c/appsrc_appsink.c tag=src
/* Runs in the streaming thread each time that the queue of appsrc wants data. */
static void on_need_data(GstAppSrc *src, guint size, gpointer data)
{
    int *n = data;

    if (*n == N) {
        gst_app_src_end_of_stream(src);
        return;
    }
    GstVideoInfo vi;
    gst_video_info_set_format(&vi, GST_VIDEO_FORMAT_I420, W, H);
    GstBuffer *buf = gst_buffer_new_allocate(NULL, vi.size, NULL);
    GstVideoFrame f;
    gst_video_frame_map(&f, &vi, buf, GST_MAP_WRITE);
    for (int y = 0; y < H; y++) {                       /* the stride, never the width */
        guint8 *row = (guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, 0)
                      + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0);
        for (int x = 0; x < W; x++)
            row[x] = luma(x, y, *n);
    }
    for (int p = 1; p < 3; p++)
        for (int y = 0; y < GST_VIDEO_FRAME_COMP_HEIGHT(&f, p); y++)
            memset((guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, p)
                   + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, p), 128,
                   GST_VIDEO_FRAME_COMP_WIDTH(&f, p));
    gst_video_frame_unmap(&f);

    GST_BUFFER_PTS(buf) = gst_util_uint64_scale(*n, GST_SECOND, FPS);
    GST_BUFFER_DURATION(buf) = gst_util_uint64_scale(1, GST_SECOND, FPS);
    gst_app_src_push_buffer(src, buf);                  /* takes the ownership of buf */
    (*n)++;
}
```

| Property | Advice |
|---|---|
| `format=time` | Always for audio and video. The default is bytes, and the time stamps are ignored |
| `caps` | Complete and fixed: format, size, frame rate |
| `is-live=true` with `min-latency` | For a camera or a game: no preroll |
| `do-timestamp=true` | The arrival time becomes the PTS: simple, for live sources |
| `max-buffers`, `max-bytes`, `max-time` | The size of the queue |
| `block=true` | The push function waits when the queue is full: natural control of a producer thread |
| `leaky-type=downstream` | Drops the old frames: natural for live |

### appsink

```c file=examples/gstreamer/c/appsrc_appsink.c tag=sink
    GstSample *s;                       /* NULL at the end of the stream or after an error */
    while ((s = gst_app_sink_try_pull_sample(GST_APP_SINK(sink), 5 * GST_SECOND))) {
        GstBuffer *buf = gst_sample_get_buffer(s);
        GstVideoInfo vi;
        GstVideoFrame f;
        gst_video_info_from_caps(&vi, gst_sample_get_caps(s));
        if (gst_video_frame_map(&f, &vi, buf, GST_MAP_READ)) {
            /* x264enc shifts the time stamps by 1000 hours, so that no DTS is negative. The
             * segment cancels the shift: compare running times, never raw time stamps. */
            guint64 t = gst_segment_to_running_time(gst_sample_get_segment(s), GST_FORMAT_TIME,
                                                    GST_BUFFER_PTS(buf));
            int n = gst_util_uint64_scale_round(t, FPS, GST_SECOND);
            for (int y = 0; y < H; y++) {
                const guint8 *row = (guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, 0)
                                    + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0);
                for (int x = 0; x < W; x++) {
                    double d = row[x] - luma(x, y, n);
                    sum += d * d;
                }
            }
            gst_video_frame_unmap(&f);
        }
        got++;
        gst_sample_unref(s);
    }
```

The program encodes 60 pictures, decodes them, and compares them with the originals: `sent 60 frames, received 60, luma PSNR 52.6 dB`.

| Property | Advice |
|---|---|
| `max-buffers` | Always set it: the default is **unlimited**, and a slow consumer fills the memory |
| `drop=true` | Live: keep the newest frame |
| `sync=false` | As fast as possible: analysis of files |
| `caps` | The format that your code expects, after a `videoconvert` |
| `emit-signals` | Prefer the callbacks of `gst_app_sink_set_callbacks()`: faster, no signal cost |

A **sample** contains the buffer, its caps, and its segment: all that you need to interpret it. Keep the reference as short as possible: it holds a buffer of the pool.

## Registry and devices

```c
GList *all = gst_element_factory_list_get_elements(
    GST_ELEMENT_FACTORY_TYPE_ENCODER | GST_ELEMENT_FACTORY_TYPE_MEDIA_VIDEO, GST_RANK_NONE);
GList *h264 = gst_element_factory_list_filter(all, caps, GST_PAD_SRC, FALSE);
h264 = g_list_sort(h264, gst_plugin_feature_rank_compare_func);
/* ... gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) contains "Hardware" ... */
gst_plugin_feature_list_free(h264);
gst_plugin_feature_list_free(all);
```

`GstDeviceMonitor` lists the devices of all the providers (V4L2, PipeWire, PulseAudio, ALSA, libcamera) and signals the changes on a bus:

```c file=examples/gstreamer/c/devices.c tag=watch
static gboolean on_message(GstBus *bus, GstMessage *m, gpointer unused)
{
    GstDevice *d = NULL;

    switch (GST_MESSAGE_TYPE(m)) {
    case GST_MESSAGE_DEVICE_ADDED:
        gst_message_parse_device_added(m, &d);
        show("added", d);
        break;
    case GST_MESSAGE_DEVICE_REMOVED:
        gst_message_parse_device_removed(m, &d);
        show("removed", d);
        break;
    default:
        break;
    }
    gst_clear_object(&d);
    return G_SOURCE_CONTINUE;
}
```

`gst_device_create_element()` then builds the correct source with the correct properties. The hotplug of a complete application is in [chapter 33](../33-device-hotplug/README.md).

`GstDiscoverer` describes a file before you build the pipeline:

```text
$ ./discover file:///tmp/in.mkv
duration 0:00:04.008000000, seekable yes
video     H.264 (Constrained Baseline Profile), 1920x1080, 30/1 frames/s, 0 kbit/s
audio     Opus, 48000 Hz, 1 channels
```

A bit rate of 0 means that the container does not declare it.

## Errors, logs, graphs

An element that fails posts an error with four parts: a **domain** and a **code** for the program, a text for the user, and a debug text for the developer.

| Domain | Codes |
|---|---|
| `GST_RESOURCE_ERROR` | `NOT_FOUND`, `OPEN_READ`, `BUSY`, `NOT_AUTHORIZED`, `NO_SPACE_LEFT` |
| `GST_STREAM_ERROR` | `DECODE`, `FORMAT`, `CODEC_NOT_FOUND`, `TYPE_NOT_FOUND`, `DECRYPT` |
| `GST_CORE_ERROR` | `NEGOTIATION`, `MISSING_PLUGIN`, `CLOCK`, `STATE_CHANGE` |
| `GST_LIBRARY_ERROR` | `INIT`, `SETTINGS`, `ENCODE` |

Use the log of GStreamer for your own code: one stream, one clock, one filter syntax.

```c file=examples/gstreamer/c/logging.c tag=main
    gst_init(&argc, &argv);
    GST_DEBUG_CATEGORY_INIT(app_debug, "app", GST_DEBUG_FG_CYAN, "My application");
    gst_debug_remove_log_function(gst_debug_log_default);
    gst_debug_add_log_function(json_log, NULL, NULL);
    if (!g_getenv("GST_DEBUG"))
        gst_debug_set_threshold_from_string("*:2,app:4", TRUE);

    GstElement *p = gst_parse_launch("videotestsrc num-buffers=5 ! fakesink", NULL);
    GST_INFO_OBJECT(p, "pipeline created with %d elements", GST_BIN_NUMCHILDREN(p));
```

A log function can replace the default output, for example to write JSON for a collector:

```c file=examples/gstreamer/c/logging.c tag=handler
static void json_log(GstDebugCategory *cat, GstDebugLevel level, const gchar *file,
                     const gchar *function, gint line, GObject *object, GstDebugMessage *message,
                     gpointer data)
{
    if (level > gst_debug_category_get_threshold(cat))      /* our handler must filter */
        return;
    if (level <= GST_LEVEL_WARNING)
        g_atomic_int_inc(&warnings);            /* called from many threads at the same time */
    gchar *msg = g_strescape(gst_debug_message_get(message), NULL);
    const gchar *obj = GST_IS_OBJECT(object) && GST_OBJECT_NAME(object)
                       ? GST_OBJECT_NAME(object) : "";
    g_print("{\"t_us\":%" G_GINT64_FORMAT ",\"level\":\"%s\",\"cat\":\"%s\",\"obj\":\"%s\","
            "\"at\":\"%s:%d\",\"msg\":\"%s\"}\n", g_get_monotonic_time(),
            gst_debug_level_get_name(level), gst_debug_category_get_name(cat), obj,
            function, line, msg);
    g_free(msg);
}
```

```text
{"t_us":328212794945,"level":"INFO","cat":"app","obj":"pipeline0",
 "at":"main:41","msg":"pipeline created with 2 elements"}
```

| Macro or function | Use |
|---|---|
| `GST_DEBUG_CATEGORY_STATIC()`, `GST_DEBUG_CATEGORY_INIT(cat, "app", 0, "...")` | Declare and create a category |
| `GST_ERROR_OBJECT`, `GST_WARNING_OBJECT`, `GST_INFO_OBJECT`, `GST_DEBUG_OBJECT`, `GST_LOG_OBJECT`, `GST_TRACE_OBJECT` | A line that shows the object |
| `GST_ELEMENT_ERROR(e, STREAM, DECODE, (text), (debug))` | Log and message on the bus |
| `gst_debug_set_threshold_from_string("2,app:5", TRUE)` | Change the levels at run time |
| `gst_debug_add_ring_buffer_logger()` | Keep only the last lines in memory, and write them after a crash |
| `GST_DEBUG_BIN_TO_DOT_FILE(bin, GST_DEBUG_GRAPH_SHOW_ALL, "name")` | The graph now, in `GST_DEBUG_DUMP_DOT_DIR` |
| `GST_DEBUG_BIN_TO_DOT_FILE_WITH_TS(...)` | The same, with the time in the name: several files |
| `gst_debug_bin_to_dot_data()` | The graph as a string: serve it on an HTTP debug page |

> [!TIP]
> Write a graph in the handler of the `ERROR` message, and on a signal such as `SIGUSR1`. An error report with a graph and the log at level 2 is enough for most of the diagnoses. The macros do nothing when the variable is not set.

## What changed in the recent versions

| Version | Important changes for a developer |
|---|---|
| 1.24, March 2024 | `playbin3` and `decodebin3` are stable and recommended; the `va` plug-in is preferred over `gstreamer-vaapi`; DMA-BUF with DRM modifiers in the caps (`format=DMA_DRM`, `drm-format`); `unixfdsink`, `intersink`, `cudaipcsink`; the `analytics` library; metadata that can be serialized; H.264 and H.265 decoders for Vulkan; WHIP and WHEP elements; Low-Latency HLS |
| 1.26, March 2025 | H.266, LCEVC, JPEG XS; many closed caption elements; `hlscmafsink` and a new `hlssink3`; fragments added during the run in `splitmuxsrc`; `rtpbin2`; a CUDA compositor and an NVENC AV1 encoder; tracers with properties, new tracers, and `gst-dots-viewer` |
| 1.28, January 2026 | Vulkan: AV1 and VP9 decoders, H.264 encoder; AMD HIP plug-in; `udmabuf` allocator, so that software decoders give DMA-BUF to the compositor; LCEVC for H.265 and H.266; `eflvmux` for Enhanced RTMP; tensor negotiation for AI models; a metadata stream type in `decodebin3`; the C++ binding `peel` |

The laboratory uses 1.26.2. This table comes from the release notes; 1.28 was not tested.

## Summary

- Know the owner of each object: `transfer full` must be released, `gst_bin_add()` takes the floating reference.
- Wait for the bus, not for the return of `set_state()`; go back to `NULL` before the last unref, and never from a streaming thread.
- Negotiation is a query to the sink, an intersection, a fixation, and a `CAPS` event; the `ALLOCATION` query then chooses the memory.
- Compare running times, never raw time stamps.
- Put limits on `appsrc` and `appsink`, map with `GstVideoFrame`, and use strides.
- Probes measure and modify; an idle probe is the right place to change the graph.
- Log with your own category, and write a DOT graph at each error.
