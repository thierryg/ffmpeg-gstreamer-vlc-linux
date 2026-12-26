# GStreamer Applications

This chapter builds complete programs. Each one answers a question that appears in real projects: convert with a profile, record without stopping the preview, mix, serve RTSP, connect with WebRTC, survive to the loss of a camera. All were compiled and run in the laboratory.

| Program | Language | Subject | Result of the test |
|---|---|---|---|
| `c/transcode.c` | C | `uridecodebin3`, `encodebin2`, discoverer | MP4, H.264 High and AAC-LC |
| `c/record_branch.c` | C | Add and remove a branch while the pipeline runs | 59 frames recorded, preview not interrupted |
| `c/mosaic.c` | C | `compositor`, `audiomixer`, animation | 640x180 with a fade |
| `c/rtsp_server.c` | C | RTSP server with one shared encoder | H.264 and Opus read by `ffprobe` |
| `c/webrtc_loopback.c` | C | Two `webrtcbin` in one process | 60 frames decoded |
| `c/inspect_run.c` | C | Caps, memory, time per element, latency | Table in this chapter |
| `cpp/thumbnail.cpp` | C++23 | RAII, exact seek, `appsink` | Three pictures |
| `rust/segmenter` | Rust | `splitmuxsink`, clean stop | Three files of 2 s |
| `go/main.go` | Go | Audio meter with `appsink` | -27.1 dBFS on a known tone |
| `python/recorder.py` | Python | Restart of a source, continuous file | One restart, no hole |
| `nodejs/snapshot-server.mjs` | Node.js | HTTP server of pictures and of the graph | JPEG 640x360 |

```bash
make -C examples/gstreamer/c                    # programs in bin/
tests/run.sh tests/gst-c.sh                     # build and run all the C programs
tests/run.sh tests/gst-languages.sh             # the other languages
```

## Architecture of an application

```mermaid
---
title: The three groups of threads of an application
---
flowchart LR
  subgraph M[Main thread]
    L[GLib main loop]:::user --> B[Bus watch]:::user
    L --> T[Timers, user interface]:::user
  end
  subgraph S[Streaming threads]
    P1[capture]:::hw --> P2[encode]:::hw --> P3[write or send]:::good
  end
  subgraph W[Your workers]
    W1[analysis, storage, network API]:::net
  end
  P1 -->|messages| B
  P2 -.->|appsink, bounded queue| W1
  W1 -.->|post an element message| B
  B -->|set_state, properties, events| S
```

| Rule | Reason |
|---|---|
| Change the state only from the main thread | A streaming thread cannot wait for itself |
| Do nothing slow in a callback of a pad or of `appsink` | It is the thread of the video |
| Handle `ERROR`, `EOS`, `LATENCY`, `CLOCK_LOST` | Without `LATENCY`, a live pipeline is late; `CLOCK_LOST` needs `PAUSED`, then `PLAYING` |
| Give names to the elements | Logs, graphs, and `gst_bin_get_by_name()` become readable |
| Write the graph at each error | The best information for support |
| One pipeline per independent function | An error stops a complete pipeline, not the process |

On Linux, a program can also use its own loop: `gst_bus_get_pollfd()` gives a file descriptor for `epoll`, and `gst_bus_pop()` reads the messages.

## Transcode with a profile

`encodebin2` builds the encoding side of the graph from a description: a container, and one profile per stream. It chooses the encoders by rank, adds converters, parsers, and queues, and can copy a stream that has already the correct format.

```c file=examples/gstreamer/c/transcode.c tag=profile
static GstEncodingProfile *mp4_profile(void)
{
    GstCaps *c = gst_caps_from_string("video/quicktime,variant=iso");
    GstEncodingContainerProfile *cont = gst_encoding_container_profile_new("mp4", NULL, c, NULL);
    gst_caps_unref(c);

    c = gst_caps_from_string("video/x-h264,profile=high");
    GstCaps *restrict_raw = gst_caps_from_string(
        "video/x-raw,format=I420,width=(int)[1,1280],height=(int)[1,720]");
    gst_encoding_container_profile_add_profile(cont, GST_ENCODING_PROFILE(
        gst_encoding_video_profile_new(c, NULL, restrict_raw, 0)));     /* 0: any number */
    gst_caps_unref(c);
    gst_caps_unref(restrict_raw);

    c = gst_caps_from_string("audio/mpeg,mpegversion=4");
    gst_encoding_container_profile_add_profile(cont, GST_ENCODING_PROFILE(
        gst_encoding_audio_profile_new(c, NULL, NULL, 0)));
    gst_caps_unref(c);
    return GST_ENCODING_PROFILE(cont);
}
```

The restriction applies to the raw video **before** the encoder. It limits the size to 1280 x 720 and imposes 4:2:0.

> [!NOTE]
> If the restriction contains only the height, the result is wrong: our first version produced 1920 x 720 with a source of 1920 x 1080. The converter kept the width, because nothing forbade it. Limit both dimensions.

```mermaid
---
title: The graph of transcode.c
---
flowchart LR
  subgraph D[uridecodebin3]
    S[source]:::hw --> DM[demuxer]:::user --> DV[avdec_h264]:::user
    DM --> DA[opusdec]:::user
  end
  subgraph E[encodebin2, MP4 profile]
    CV[convert, scale]:::user --> EV[x264enc]:::user --> MX[mp4mux]:::good
    CA[convert, resample]:::user --> EA[voaacenc]:::user --> MX
  end
  DV -->|"pad-added: video_0"| Q1[queue]:::kernel --> CV
  DA -->|"pad-added: audio_0"| Q2[queue]:::kernel --> CA
  MX --> F[filesink]:::good
```

The decoder creates its pads later, in an unknown order. The inputs of the encoder must exist **before** the start:

```c file=examples/gstreamer/c/transcode.c tag=discover
    GstDiscoverer *d = gst_discoverer_new(10 * GST_SECOND, NULL);
    GstDiscovererInfo *info = gst_discoverer_discover_uri(d, argv[1], NULL);
    GList *vs = info ? gst_discoverer_info_get_video_streams(info) : NULL;
    GList *as = info ? gst_discoverer_info_get_audio_streams(info) : NULL;
    if (vs)
        a.video = add_input(&a, "video_%u");
    if (as)
        a.audio = add_input(&a, "audio_%u");
```

Why use a discoverer? A multiplexer writes the list of the streams in its header. If the audio pad appears 20 ms before the video pad, `mp4mux` starts with audio only, and then refuses the video with "Couldn't find a compatible muxer pad". The error depends on the timing: it does not appear on the developer's machine, and appears in production. The discoverer says which streams exist, and the program prepares the two inputs.

```text
used: voaacenc       Codec/Encoder/Audio
used: x264enc        Codec/Encoder/Video
used: avdec_h264     Codec/Decoder/Video
used: opusdec        Codec/Decoder/Audio/Converter
```

On this machine without the GPU devices, the software codecs are chosen. With the GPUs, `decodebin3` takes a hardware decoder, but `encodebin2` never takes a VA-API or a Quick Sync encoder, because their rank is 0. [Chapter 26](../26-gstreamer-hardware-acceleration/README.md) explains how to change it.

`GstTranscoder` (`gst-transcoder-1.0`, `uritranscodebin`) offers the same function in one object, for simple cases.

## Record while the preview continues

A video surveillance program shows a camera permanently, and records only when it is asked. The recording branch is added to the running graph, and removed later. The preview must not lose a frame.

```mermaid
---
title: Add and remove a branch
---
sequenceDiagram
  participant A as Application
  participant T as tee
  participant B as Recording branch
  participant F as MP4 file
  Note over A,F: start
  A->>B: create queue, encoder, muxer, filesink
  A->>B: sync_state_with_parent
  A->>T: request pad, link
  T->>B: frames
  Note over A,F: stop
  A->>T: IDLE probe on the tee pad
  T-->>A: nothing crosses the pad now
  A->>T: unlink
  A->>B: event EOS
  B->>F: end of the encoder, index moov
  B-->>A: message GstBinForwarded, EOS
  A->>B: state NULL, remove, release the pad
```

```c file=examples/gstreamer/c/record_branch.c tag=start
static gboolean start_recording(gpointer data)
{
    App *a = data;
    GError *err = NULL;

    a->bin = gst_parse_bin_from_description(
        "queue name=q ! videoconvert ! x264enc tune=zerolatency speed-preset=ultrafast"
        " key-int-max=30 ! h264parse ! mp4mux ! filesink name=f async=false", TRUE, &err);
    GstElement *f = gst_bin_get_by_name(GST_BIN(a->bin), "f");
    g_object_set(f, "location", a->file, NULL);
    gst_object_unref(f);
    g_object_set(a->bin, "message-forward", TRUE, NULL);    /* tells when the branch is at EOS */

    gst_bin_add(GST_BIN(a->pipe), a->bin);
    gst_element_sync_state_with_parent(a->bin);             /* ready BEFORE it receives data */
    a->teepad = gst_element_request_pad_simple(a->tee, "src_%u");
    GstPad *sink = gst_element_get_static_pad(a->bin, "sink");
    GstPadLinkReturn r = gst_pad_link(a->teepad, sink);
    gst_object_unref(sink);
    g_print("recording started: %s\n", gst_pad_link_get_name(r));
    return G_SOURCE_REMOVE;
}
```

`async=false` on the new file sink is important: without it, the running pipeline waits for the preroll of the new sink, and the preview stops for a moment. The time stamps of the branch continue those of the camera: if the file must start at zero, shift them with `gst_pad_set_offset()`.

```c file=examples/gstreamer/c/record_branch.c tag=stop
/* Called when no buffer passes through the pad: it is safe to unlink. */
static GstPadProbeReturn on_blocked(GstPad *teepad, GstPadProbeInfo *info, gpointer data)
{
    App *a = data;
    GstPad *sink = gst_element_get_static_pad(a->bin, "sink");

    gst_pad_unlink(teepad, sink);
    gst_pad_send_event(sink, gst_event_new_eos());      /* only for this branch */
    gst_object_unref(sink);
    return GST_PAD_PROBE_REMOVE;
}

static gboolean stop_recording(gpointer data)
{
    App *a = data;
    gst_pad_add_probe(a->teepad, GST_PAD_PROBE_TYPE_IDLE, on_blocked, a, NULL);
    return G_SOURCE_REMOVE;
}

/* The bin forwards the EOS message of filesink: the index of the file is written. */
static void branch_done(App *a)
{
    gst_element_set_state(a->bin, GST_STATE_NULL);
    gst_bin_remove(GST_BIN(a->pipe), a->bin);           /* drops the last reference */
    gst_element_release_request_pad(a->tee, a->teepad);
    gst_object_unref(a->teepad);
    a->bin = NULL;
    g_print("recording finished, the preview continues\n");
}
```

Three errors are frequent here:

1. **Remove the branch without `EOS`.** The encoder still contains frames, and the MP4 index is not written.
2. **Set the state `NULL` from the probe.** It is a streaming thread: deadlock. The program posts a message, and the main loop does the work.
3. **Send `EOS` to the whole pipeline.** The preview stops also. The event goes only to the sink pad of the branch.

A bin hides the `EOS` of one sink: the pipeline posts `EOS` only when all its sinks have finished. With the property `message-forward`, the bin of the branch sends the message of its `filesink` to the application, inside an element message named `GstBinForwarded`.

> [!TIP]
> When the parts must be really independent, use several pipelines connected by `intersink`/`intersrc` (1.24, Rust), `appsink`/`appsrc`, or `unixfdsink` between processes. An error of the disk then never touches the preview.

## Compose pictures and mix sounds

`compositor` and `audiomixer` are **aggregators**: they have request pads, one thread, and an output rhythm. The position is a property of the pad, not of the element.

```c file=examples/gstreamer/c/mosaic.c tag=pads
static void add_input(GstElement *pipe, GstElement *mix, int i, int x, int y)
{
    gchar *d = g_strdup_printf("videotestsrc num-buffers=90 pattern=%d ! video/x-raw,width=320,"
                               "height=180,framerate=30/1 ! queue", i ? 18 : 0);
    GstElement *in = gst_parse_bin_from_description(d, TRUE, NULL);
    gst_bin_add(GST_BIN(pipe), in);
    GstPad *src = gst_element_get_static_pad(in, "src");
    GstPad *sink = gst_element_request_pad_simple(mix, "sink_%u");
    g_object_set(sink, "xpos", x, "ypos", y, "zorder", i + 1, NULL);  /* properties of the PAD */
    gst_pad_link(src, sink);

    if (i == 1) {               /* the second picture fades in during one second */
        GstControlSource *cs = gst_interpolation_control_source_new();
        g_object_set(cs, "mode", GST_INTERPOLATION_MODE_LINEAR, NULL);
        gst_object_add_control_binding(GST_OBJECT(sink),
            gst_direct_control_binding_new(GST_OBJECT(sink), "alpha", cs));
        gst_timed_value_control_source_set(GST_TIMED_VALUE_CONTROL_SOURCE(cs), 0, 0.0);
        gst_timed_value_control_source_set(GST_TIMED_VALUE_CONTROL_SOURCE(cs), GST_SECOND, 1.0);
        gst_object_unref(cs);
    }
    gst_object_unref(src);
    gst_object_unref(sink);
    g_free(d);
}
```

A **controller** changes a property with the running time. Here `alpha` goes from 0 to 1 in one second. The value is computed for each frame, in the streaming thread: it is exact, which a timer in the application cannot be.

![Output of mosaic.c after 0.4 s: the second picture is still transparent](../img/gst-mosaic.png)

| Mixer | Memory | Remark |
|---|---|---|
| `compositor` | System | All formats, blends in software with several threads |
| `glvideomixer` | GLMemory | Any OpenGL ES 2 GPU |
| `vacompositor` | VAMemory | Intel and AMD, low power |
| `cudacompositor` | CUDAMemory | NVIDIA, since 1.26; not in the Debian packages |
| `vulkancompositor` | VulkanImage | In development |
| `audiomixer` | System | Mixes, inputs with different delays |
| `liveadder` | System | `audiomixer` in a live configuration |
| `audiointerleave` | System | N mono inputs give one stream with N channels |

With live inputs, an aggregator waits for all its inputs until the deadline given by the latency. An input that stops must not block the output: `ignore-inactive-pads=true`, `force-live=true`, and `latency` in nanoseconds. A production mixer keeps one permanent input, for example a black picture, so that the output always exists. We saw that a `compositor` that loses its last input restarts its time stamps.

## Survive the loss of a source

A network camera restarts, a USB cable moves. A robust recorder keeps the same file and shows a black picture during the interruption.

```python file=examples/gstreamer/python/recorder.py tag=init
    def __init__(self, path, source, seconds, fail_at):
        self.source, self.src, self.restarts, self.rc = source, None, 0, 0
        self.loop = GLib.MainLoop()
        # A permanent black input keeps the mixer running and its output format constant.
        self.pipe = Gst.parse_launch(
            f"videotestsrc is-live=true pattern=black ! {CAPS} ! queue ! mix."
            f" compositor name=mix ignore-inactive-pads=true ! {CAPS}"
            " ! x264enc tune=zerolatency speed-preset=veryfast key-int-max=60 ! h264parse"
            f" ! matroskamux ! filesink location={path}")
        self.mix = self.pipe.get_by_name("mix")
        bus = self.pipe.get_bus()
        bus.add_signal_watch()
        bus.connect("message", self.on_message)
        self.add_source()
        GLib.timeout_add_seconds(seconds, self.finish)
        if fail_at:
            GLib.timeout_add_seconds(fail_at, self.simulate_failure)
```

The source is a separate bin. When it fails, the program removes this bin only, waits, and creates it again:

```python file=examples/gstreamer/python/recorder.py tag=source
    def add_source(self):
        print("source: start", flush=True)
        self.src = Gst.parse_bin_from_description(
            f"{self.source} ! videoconvertscale ! {CAPS}"
            " ! queue leaky=downstream max-size-buffers=4",
            True)
        self.pipe.add(self.src)
        self.pad = self.mix.request_pad_simple("sink_%u")
        self.src.get_static_pad("src").link(self.pad)
        self.src.sync_state_with_parent()
        return GLib.SOURCE_REMOVE

    def remove_source(self):
        self.src.set_state(Gst.State.NULL)
        self.mix.release_request_pad(self.pad)
        self.pipe.remove(self.src)
        self.src = None

    def on_message(self, bus, msg):
        if msg.type == Gst.MessageType.EOS:
            self.loop.quit()
        elif msg.type == Gst.MessageType.ERROR:
            err, _ = msg.parse_error()
            if self.src and msg.src.has_as_ancestor(self.src):  # only the source failed
                print(f"source: {err.message} Restart in 1 s", flush=True)
                self.remove_source()
                self.restarts += 1
                GLib.timeout_add_seconds(1, self.add_source)
            else:
                print("fatal:", err.message, file=sys.stderr)
                self.rc = 1
                self.loop.quit()
```

```mermaid
---
title: Life of a supervised source
---
stateDiagram-v2
  [*] --> Connecting
  Connecting --> Running: first buffer
  Connecting --> Waiting: error or time-out
  Running --> Waiting: error, end of stream, watchdog
  Waiting --> Connecting: delay 1 s, 2 s, 4 s, maximum 30 s
  Running --> [*]: stop, end of stream to the file
```

```text
source: start
source: Simulated failure. Restart in 1 s
source: start
finished, 1 restart(s)
184 frames in the file
```

| In the program | Reason |
|---|---|
| Black live input in the mixer, `ignore-inactive-pads=true` | The output and its time stamps never stop |
| `has_as_ancestor()` on the origin of the error | An error of the source is repaired; an error of the disk is fatal |
| `queue leaky=downstream` in the source bin | A slow encoder never blocks the camera |
| The removal runs in the bus handler | It is the main thread: `NULL` is allowed |

| To add for production | Reason |
|---|---|
| `watchdog timeout=2000` at the end of the source bin | A camera can stop without an error: silence must become an error |
| A delay that grows: 1 s, 2 s, 4 s, maximum 30 s | Do not attack a server that restarts |
| A pad offset equal to the current running time, for sources that are not live | Their time stamps start at zero, and the mixer is already at 12 s |

The element `fallbacksrc` of the Rust plug-ins does this work in one element. Debian does not package it.

## An RTSP server

`gst-rtsp-server` gives a complete server: sessions, UDP, TCP, multicast, authentication, TLS. You describe the pipeline that produces the packets.

```c file=examples/gstreamer/c/rtsp_server.c tag=media
static void on_media(GstRTSPMediaFactory *f, GstRTSPMedia *media, gpointer unused)
{
    GstElement *bin = gst_rtsp_media_get_element(media);
    GstElement *enc = gst_bin_get_by_name_recurse_up(GST_BIN(bin), "enc");
    g_object_set(enc, "bitrate", 1500, NULL);       /* access to the elements of the pipeline */
    g_print("media prepared\n");
    gst_object_unref(enc);
    gst_object_unref(bin);
}
```

```c file=examples/gstreamer/c/rtsp_server.c tag=main
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    GstRTSPServer *srv = gst_rtsp_server_new();
    gst_rtsp_server_set_service(srv, argc > 1 ? argv[1] : "8554");
    GstRTSPMountPoints *mounts = gst_rtsp_server_get_mount_points(srv);
    GstRTSPMediaFactory *f = gst_rtsp_media_factory_new();
    gst_rtsp_media_factory_set_launch(f,        /* the payloaders must be named pay0, pay1 ... */
        "( videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=25/1"
        " ! x264enc name=enc tune=zerolatency speed-preset=veryfast key-int-max=50"
        " ! h264parse ! rtph264pay name=pay0 pt=96 config-interval=1"
        " audiotestsrc is-live=true wave=ticks ! opusenc ! rtpopuspay name=pay1 pt=97 )");
    gst_rtsp_media_factory_set_shared(f, TRUE);     /* one encoder for all the clients */
    g_signal_connect(f, "media-configure", G_CALLBACK(on_media), NULL);
    gst_rtsp_mount_points_add_factory(mounts, "/live", f);      /* takes the ownership of f */
    g_object_unref(mounts);
    g_signal_connect(srv, "client-connected", G_CALLBACK(on_client), NULL);
    if (!gst_rtsp_server_attach(srv, NULL)) {
        g_printerr("the port is already used\n");
        return 1;
    }
```

- `name=pay0`, `pay1`... are mandatory names: one per stream.
- `shared=TRUE`: one encoder for all the clients. Without it, each client starts its own pipeline.
- The pipeline is created when the first client arrives and is destroyed after the last one.
- `appsrc` in the description, with the signal `media-configure`, serves the frames of your program.

RTSP is explained in [chapter 17](../17-streaming-protocols/README.md), RTP in [chapter 39](../39-transport-protocols/README.md).

## WebRTC

`webrtcbin` implements the media part of WebRTC: ICE, DTLS, SRTP, RTCP, data channels. It does **not** transport the signaling: you exchange the descriptions and the candidates with your own channel, usually a WebSocket.

```mermaid
---
title: Offer and answer with webrtcbin
---
sequenceDiagram
  participant A as Program A
  participant WA as webrtcbin A
  participant WB as webrtcbin B
  participant B as Program B
  WA->>A: on-negotiation-needed
  A->>WA: create-offer
  WA-->>A: offer SDP
  A->>WA: set-local-description
  A->>B: offer, through your signaling
  B->>WB: set-remote-description
  B->>WB: create-answer, set-local-description
  B->>A: answer
  A->>WA: set-remote-description
  WA->>B: ICE candidates, one by one
  WB->>A: ICE candidates
  WA->>WB: STUN, DTLS, then SRTP
  WB->>B: pad-added: the received stream
```

The functions of `webrtcbin` are **action signals** that answer by a `GstPromise`. This program connects two of them in one process, so it needs no server:

```c file=examples/gstreamer/c/webrtc_loopback.c tag=signal
static void on_answer(GstPromise *pr, gpointer unused)
{
    GstWebRTCSessionDescription *sd = NULL;
    gst_structure_get(gst_promise_get_reply(pr), "answer",
                      GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &sd, NULL);
    gst_promise_unref(pr);
    g_signal_emit_by_name(rx, "set-local-description", sd, NULL);
    g_signal_emit_by_name(tx, "set-remote-description", sd, NULL);   /* "network" to the sender */
    gst_webrtc_session_description_free(sd);
}

static void on_offer(GstPromise *pr, gpointer unused)
{
    GstWebRTCSessionDescription *sd = NULL;
    gst_structure_get(gst_promise_get_reply(pr), "offer",
                      GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &sd, NULL);
    gst_promise_unref(pr);
    gchar *txt = gst_sdp_message_as_text(sd->sdp);
    gchar **l = g_strsplit(txt, "\r\n", -1);
    for (int i = 0; l[i]; i++)
        if (g_str_has_prefix(l[i], "m=") || g_str_has_prefix(l[i], "a=rtpmap")
                || g_str_has_prefix(l[i], "a=setup"))
            g_print("offer: %s\n", l[i]);
    g_strfreev(l);
    g_free(txt);
    g_signal_emit_by_name(tx, "set-local-description", sd, NULL);
    g_signal_emit_by_name(rx, "set-remote-description", sd, NULL);    /* the "network" */
    gst_webrtc_session_description_free(sd);
    g_signal_emit_by_name(rx, "create-answer", NULL,
                          gst_promise_new_with_change_func(on_answer, NULL, NULL));
}

static void on_negotiation_needed(GstElement *e, gpointer unused)
{
    g_signal_emit_by_name(e, "create-offer", NULL,
                          gst_promise_new_with_change_func(on_offer, NULL, NULL));
}

static void on_ice(GstElement *from, guint mline, gchar *candidate, gpointer to)
{
    g_signal_emit_by_name(to, "add-ice-candidate", mline, candidate);
}
```

```text
offer: m=video 9 UDP/TLS/RTP/SAVPF 96
offer: a=setup:actpass
offer: a=rtpmap:96 VP8/90000
sender: GST_WEBRTC_PEER_CONNECTION_STATE_CONNECTED
track received: ok
decoded frames: 60
```

| | `webrtcbin` | `webrtcsink`, `webrtcsrc` | `whipclientsink`, `whepclientsrc` |
|---|---|---|---|
| Plug-in set | bad (C) | Rust | Rust |
| Signaling | Yours | Included, several variants | HTTP, standard |
| Congestion control | By you, from the statistics | Included, changes the bit rate | Included |
| Encoder choice | By you | Automatic, with hardware | Automatic |
| In Debian 13 | Yes | No | No |
| Use | Special needs, embedded | Most of the applications | Publish to a media server |

The connection to browsers, NAT traversal, and media servers are in [chapter 42](../42-real-time-communication/README.md).

## Measure your pipeline

`inspect_run.c` runs any description, and prints what was negotiated, the latency, and the time that each element spends. Its functions `probe` and `caps` are in [chapter 10](../10-gstreamer-api/README.md); the latency is a query:

```c file=examples/gstreamer/c/inspect_run.c tag=latency
    GstQuery *q = gst_query_new_latency();
    if (gst_element_query(p, q)) {
        gboolean live;
        GstClockTime min, max;
        gst_query_parse_latency(q, &live, &min, &max);
        g_print("latency: live=%d min=%" GST_TIME_FORMAT "\n", live, GST_TIME_ARGS(min));
    }
    gst_query_unref(q);
```

```text
$ ./inspect_run
negotiated caps after preroll:
  x264enc0         video/x-h264(memory:SystemMemory)
  videoconvert0    video/x-raw(memory:SystemMemory) Y444_10LE
latency: live=0 min=0:00:00.000000000
element             buffers         KB    us/buffer  memory
x264enc0                200       1717        15872  SystemMemory
h264parse0              200       1717           68  SystemMemory
```

Two facts are visible at once: the encoder needs 16 ms per frame, so 60 frames per second are the limit, and the format is `Y444_10LE`, which nobody asked for.

## C++23 with RAII

The C API needs an `unref` on each path, and this is not possible by hand when functions throw exceptions. A small header of 100 lines is enough: a smart pointer for each type, and a pipeline class that returns to `NULL` in its destructor.

```cpp file=examples/gstreamer/cpp/gst_raii.hpp tag=ptr
template <auto Free> struct Deleter {
    template <class T> void operator()(T *p) const noexcept { Free(p); }
};
template <class T> using Object = std::unique_ptr<T, Deleter<gst_object_unref>>;
using Caps = std::unique_ptr<GstCaps, Deleter<gst_caps_unref>>;
using Sample = std::unique_ptr<GstSample, Deleter<gst_sample_unref>>;
using Message = std::unique_ptr<GstMessage, Deleter<gst_message_unref>>;
using String = std::unique_ptr<gchar, Deleter<g_free>>;

struct Error {
    std::string source, text;
};
```

```cpp file=examples/gstreamer/cpp/gst_raii.hpp tag=pipeline
class Pipeline {
    Object<GstElement> p_;
    explicit Pipeline(GstElement *p) : p_{p} {}

public:
    static std::expected<Pipeline, Error> parse(const std::string &description)
    {
        GError *e = nullptr;
        GstElement *p = gst_parse_launch(description.c_str(), &e);
        if (e) {
            Error err{"parse", e->message};
            g_error_free(e);
            if (p) gst_object_unref(p);
            return std::unexpected{std::move(err)};
        }
        return Pipeline{p};
    }
    Pipeline(Pipeline &&) = default;
    Pipeline &operator=(Pipeline &&) = default;
    ~Pipeline() { if (p_) gst_element_set_state(p_.get(), GST_STATE_NULL); }

    GstElement *get() const { return p_.get(); }
    Object<GstElement> element(std::string_view name) const
    {
        return Object<GstElement>{
            gst_bin_get_by_name(GST_BIN(p_.get()), std::string{name}.c_str())};
    }

    // Change the state and wait for the end of the change (preroll for PAUSED).
    std::expected<void, Error> set_state(GstState s, std::chrono::nanoseconds limit)
    {
        gst_element_set_state(p_.get(), s);
        if (gst_element_get_state(p_.get(), nullptr, nullptr, limit.count())
                == GST_STATE_CHANGE_SUCCESS)
            return {};
        if (auto e = pop_error()) return std::unexpected{std::move(*e)};
        return std::unexpected{Error{"pipeline", "state change failed or timed out"}};
    }
    std::optional<Error> pop_error() const
    {
        Object<GstBus> bus{gst_element_get_bus(p_.get())};
        Message m{gst_bus_pop_filtered(bus.get(), GST_MESSAGE_ERROR)};
        if (!m) return std::nullopt;
        GError *e = nullptr;
        gst_message_parse_error(m.get(), &e, nullptr);
        Error r{GST_OBJECT_NAME(m->src), e->message};
        g_error_free(e);
        return r;
    }
};
```

The program uses `std::expected` to report the errors of the bus, seeks to exact positions, and saves pictures:

```cpp file=examples/gstreamer/cpp/thumbnail.cpp tag=main
static std::expected<int, Error> thumbnails(const std::string &uri, const std::string &base,
                                            std::span<const double> at)
{
    auto p = Pipeline::parse("uridecodebin3 name=d ! videoconvertscale ! video/x-raw,format=RGB,"
                             "width=320,pixel-aspect-ratio=1/1 ! appsink name=s sync=false");
    if (!p) return std::unexpected{p.error()};
    g_object_set(p->element("d").get(), "uri", uri.c_str(), nullptr);
    auto sink = p->element("s");

    if (auto r = p->set_state(GST_STATE_PAUSED, 10s); !r) return std::unexpected{r.error()};
    int n = 0;
    for (auto [i, t] : at | std::views::enumerate) {
        const auto pos = static_cast<gint64>(t * GST_SECOND);
        if (!gst_element_seek_simple(p->get(), GST_FORMAT_TIME,
                GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), pos))
            return std::unexpected{Error{"seek", std::format("cannot seek to {} s", t)}};
        Sample s{gst_app_sink_try_pull_preroll(GST_APP_SINK(sink.get()), 5 * GST_SECOND)};
        if (!s) return std::unexpected{p->pop_error().value_or(Error{"sink", "no frame"})};
        const auto name = std::format("{}-{}.ppm", base, i);
        if (auto r = write_ppm(s.get(), name); !r) return std::unexpected{r.error()};
        std::println("{} at {:.3f} s", name,
                     double(GST_BUFFER_PTS(gst_sample_get_buffer(s.get()))) / GST_SECOND);
        ++n;
    }
    return n;
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 4) {
        std::println(stderr, "usage: {} URI BASENAME SECONDS...", argv[0]);
        return 2;
    }
    std::vector<double> at;
    for (int i = 3; i < argc; ++i) at.push_back(std::stod(argv[i]));
    if (auto r = thumbnails(argv[1], argv[2], at); !r) {
        std::println(stderr, "{}: {}", r.error().source, r.error().text);
        return 1;
    }
}
```

The exact seek needs `GST_SEEK_FLAG_ACCURATE` and a wait for `ASYNC_DONE`: the new preroll is the picture that you want. The old binding `gstreamermm` is no longer maintained; `peel`, generated from the introspection data, is announced with GStreamer 1.28 and was not tested.

## Rust

The crates of `gstreamer-rs` are maintained by the GStreamer project itself. They are the best choice for a new application or a new plug-in: ownership and types are verified by the compiler.

```rust file=examples/gstreamer/rust/segmenter/src/main.rs tag=build
fn build(dir: &Path, seconds: u64, frames: i32) -> Result<gst::Pipeline> {
    let src = gst::ElementFactory::make("videotestsrc")
        .property("is-live", false)
        .property("num-buffers", frames)
        .property_from_str("pattern", "ball")
        .build()?;
    let caps = gst::Caps::builder("video/x-raw")
        .field("format", "I420")
        .field("width", 640i32)
        .field("height", 360i32)
        .field("framerate", gst::Fraction::new(30, 1))
        .build();
    let filter = gst::ElementFactory::make("capsfilter").property("caps", &caps).build()?;
    let enc = gst::ElementFactory::make("x264enc")
        .property_from_str("tune", "zerolatency")
        .property("bitrate", 800u32)
        .build()
        .context("x264enc is in gst-plugins-ugly")?;
    let parse = gst::ElementFactory::make("h264parse").build()?;
    let sink = gst::ElementFactory::make("splitmuxsink")
        .property("max-size-time", seconds * gst::ClockTime::SECOND.nseconds())
        .property("send-keyframe-requests", true) // the encoder cuts exactly at the limit
        .property("muxer-factory", "matroskamux")
        .build()?;
    // The closure gives the name of each file.
    let dir = dir.to_owned();
    sink.connect("format-location", false, move |args| {
        let n = args[1].get::<u32>().expect("fragment number");
        let path = dir.join(format!("segment-{n:04}.mkv"));
        Some(path.to_string_lossy().to_value())
    });

    let pipeline = gst::Pipeline::with_name("segmenter");
    pipeline.add_many([&src, &filter, &enc, &parse, &sink])?;
    gst::Element::link_many([&src, &filter, &enc, &parse, &sink])?;
    Ok(pipeline)
}
```

```rust file=examples/gstreamer/rust/segmenter/src/main.rs tag=run
fn run(pipeline: &gst::Pipeline) -> Result<()> {
    let bus = pipeline.bus().expect("a pipeline has a bus");
    pipeline.set_state(gst::State::Playing)?;
    let result = loop {
        let Some(msg) = bus.timed_pop(gst::ClockTime::from_seconds(20)) else {
            break Err(anyhow!("no message during 20 s"));
        };
        match msg.view() {
            gst::MessageView::Eos(_) => break Ok(()),
            gst::MessageView::Error(e) => {
                let src = e.src().map(|s| s.path_string()).unwrap_or_default();
                break Err(anyhow!("{src}: {} ({:?})", e.error(), e.debug()));
            }
            gst::MessageView::Element(e) => {
                // splitmuxsink announces each finished file
                let closed = "splitmuxsink-fragment-closed";
                if let Some(s) = e.structure().filter(|s| s.name() == closed) {
                    println!("closed {} at {}", s.get::<String>("location")?,
                             s.get::<gst::ClockTime>("running-time")?);
                }
            }
            _ => (),
        }
    };
    pipeline.set_state(gst::State::Null)?;
    result
}
```

```text
closed segment-0000.mkv at 0:00:02.000000000
closed segment-0001.mkv at 0:00:04.000000000
closed segment-0002.mkv at 0:00:05.966666666
```

The version of the crate depends on the compiler: 0.24 needs Rust 1.83, and 0.25 needs 1.92. Set `rust-version` in `Cargo.toml` with `resolver = "3"`: Cargo then selects dependencies that your compiler can build.

## Go

```go file=examples/gstreamer/go/main.go tag=meter
type meter struct {
	sum  float64
	peak float64
	n    int
}

func (m *meter) add(s []int16) {
	for _, v := range s {
		x := float64(v) / 32768
		m.sum += x * x
		m.peak = math.Max(m.peak, math.Abs(x))
	}
	m.n += len(s)
}

func db(x float64) float64 { return 20 * math.Log10(math.Max(x, 1e-6)) }

// onSample runs in the streaming thread of GStreamer: it must return quickly.
func (m *meter) onSample(sink gstapp.AppSink) gst.FlowReturn {
	sample := sink.PullSample()
	if sample == nil {
		return gst.FlowEOS
	}
	info, ok := sample.GetBuffer().Map(gst.MapRead)
	if !ok {
		return gst.FlowError
	}
	defer info.Unmap()
	m.add(info.Int16Data(binary.LittleEndian))
	if m.n >= 24000 {
		rms := db(math.Sqrt(m.sum / float64(m.n)))
		bar := strings.Repeat("#", max(0, int(rms+60)/2))
		fmt.Printf("RMS %6.1f dBFS  peak %6.1f dBFS %s\n", rms, db(m.peak), bar)
		*m = meter{}
	}
	return gst.FlowOK
}

```

```go file=examples/gstreamer/go/main.go tag=main
	desc := "uridecodebin3 name=dec ! audioconvert ! audioresample" +
		" ! appsink name=out sync=false caps=audio/x-raw,format=S16LE,channels=1,rate=48000"
	el, err := gst.ParseLaunch(desc)
	if err != nil {
		return err
	}
	pipeline := el.(gst.Pipeline)
	defer pipeline.SetState(gst.StateNull)
	pipeline.GetByName("dec").SetObjectProperty("uri", uri)
	sink := pipeline.GetByName("out").(gstapp.AppSink)
	m := &meter{}
	sink.SetCallbacks(&gstapp.AppSinkCallbacks{NewSample: m.onSample})

	pipeline.SetState(gst.StatePlaying)
	msg := pipeline.GetBus().TimedPopFiltered(
		gst.ClockTime(30*time.Second), gst.MessageEOS|gst.MessageError)
	switch {
	case msg == nil:
		return fmt.Errorf("timeout")
	case msg.Type() == gst.MessageError:
		debug, gerr := msg.ParseError()
		return fmt.Errorf("%w (%s)", gerr, debug)
	}
	return nil
```

`github.com/go-gst/go-gst` was rewritten in 2026: the module is now generated from the introspection data, the old `v1.x` versions are retracted, and it needs Go 1.25. The first build is long, about one to two minutes, because of cgo.

## Python

The binding uses GObject Introspection: all the API is available, and the names are those of C without prefixes. Install `python3-gst-1.0`, which adds convenient overrides.

| Subject | Advice |
|---|---|
| Speed | Orchestration costs nothing: the elements are C. A Python function on each 4K frame is slow |
| Threads | Probes and `appsink` callbacks take the GIL. Use a bounded queue and a worker process |
| Pictures | `buf.map(Gst.MapFlags.READ)` as a context, then `numpy.frombuffer()` without copy |
| Exceptions | An exception in a callback is printed and ignored: catch it, and post a message |
| Versions | `caps.get_structure(0)` became a context manager in 1.26. `caps.to_string()` works everywhere |

## Node.js

`node-gtk` gives the same introspection to JavaScript. The program below is an HTTP server: `/snapshot.jpg` returns the last picture of a pipeline, `/pipeline.dot` the current graph.

```javascript file=examples/gstreamer/nodejs/snapshot-server.mjs tag=pipeline
// The streaming threads must never call JavaScript: no pad probe, no "new-sample" signal.
// appsink keeps only the newest picture, and JavaScript pulls it when a client asks.
const pipeline = Gst.parseLaunch(`${source} ! videoconvertscale ! video/x-raw,width=640,height=360
    ! videorate ! video/x-raw,framerate=5/1 ! jpegenc quality=85
    ! appsink name=out max-buffers=1 drop=true sync=false`);
const sink = pipeline.getByName('out');
const bus = pipeline.getBus();
pipeline.setState(Gst.State.PLAYING);

function snapshot() {
  const sample = sink.tryPullSample(1e9);       // wait 1 s at most, in nanoseconds
  if (!sample) return null;
  const buffer = sample.getBuffer();
  return Buffer.from(buffer.extractDup(0, buffer.getSize()));
}

const watch = setInterval(() => {               // the bus is a queue: polling is enough
  const msg = bus.popFiltered(Gst.MessageType.ERROR | Gst.MessageType.EOS);
  if (msg) {
    console.error(msg.type === Gst.MessageType.ERROR ? msg.parseError()[0].message
                                                     : 'end of stream');
    stop(1);
  }
}, 200);
```

The module is compiled at installation and needs `libgirepository1.0-dev`, `libcairo2-dev`, and `python3-setuptools`. Callbacks from streaming threads are dangerous in this environment: use the properties of the elements, and pull the samples from the JavaScript thread. For a service in production, control a GStreamer process written in another language.

The comparison of the languages for all the frameworks is in [chapter 16](../16-language-bindings/README.md).

## From the prototype to production

| Subject | What to do |
|---|---|
| Pipeline text | Do not run `gst-launch-1.0` in a service: no handling of errors, no restart, no graph |
| Missing plug-ins | At the start, test each factory and name the Debian package in the message |
| Hardware | Try the real chain with a synthetic source, then choose: [chapter 26](../26-gstreamer-hardware-acceleration/README.md) |
| Supervision | `watchdog`, a counter of frames, and `WatchdogSec=` of systemd |
| Memory | Limits on all the queues; test one night with the `leaks` tracer and a small run |
| Stop | On `SIGTERM`: event `EOS`, wait with a limit, then `NULL` |
| Security | Files from users are parsed by C code: another process, no network, `seccomp`. [Chapter 20](../20-quality-security-deployment/README.md) |
| Logs | Level 2 permanently, ring buffer for the rest |
| Debug | [Chapter 37](../37-application-debugging/README.md): gdb, sanitizers, core files |

## Summary

- The main loop decides, the streaming threads work, and the bus connects them.
- `encodebin2` with a profile gives the format; request its inputs before the start, with the help of the discoverer.
- Add a branch with `sync_state_with_parent()`; remove it with an idle probe, an `EOS` in the branch, and a cleanup in the main thread.
- Properties of the pads of `compositor` give the positions; a controller animates them exactly.
- Put each unreliable source in its own bin, with a watchdog and a permanent input in the mixer.
- `webrtcbin` does the media and leaves the signaling to you.
- C, C++, Rust, Go, Python, and Node.js use the same objects. Rust is the safest for new code, Python the fastest to write.
