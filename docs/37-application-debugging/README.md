# Application Debugging and Introspection

A user writes: "the video stutters since yesterday". If the application can say which device, which format, which decoder, how many lost frames, and which warnings, the answer takes five minutes. If it cannot, it takes three e-mails and a remote session. This chapter puts this knowledge inside the application, in six languages.

[Chapter 29](../29-multimedia-introspection/README.md) looks at the frameworks from outside. [Chapter 30](../30-logging-and-tracing/README.md) covers the logs and the tracers of the system. Here, the application observes itself.

## What an application should know about itself

```mermaid
---
title: Diagnostics inside a multimedia application
---
flowchart LR
  subgraph APP[Application]
    ENG[Media engine]:::user
    OBS[Observer: counters, probes]:::good
    LOG[Log filter]:::good
    EVT[Event listener]:::good
    REP[Report: JSON]:::sec
  end
  ENG -->|frames, times| OBS
  ENG -->|library messages| LOG
  ENG -->|errors, state| EVT
  DEV[Devices and hotplug]:::hw --> EVT
  OBS --> REP
  LOG --> REP
  EVT --> REP
  REP --> F[File, support ticket, monitoring]:::user
```

| Information | Question that it answers | Cost |
|---|---|---|
| Devices, with identity and state | Is it the right microphone? | At the start, then on events |
| Capabilities at run time | Could the hardware do it? | Once |
| Pipeline state | Where does it wait? | On change |
| Buffer statistics | Is something lost, and where? | A few additions per frame |
| Latency | How old is the picture or the sound? | One clock read per frame |
| Logs, filtered | What did the library complain about? | Depends on the level |
| Errors, with code and origin | What failed first? | None |
| Hardware acceleration | Is it really active? | Once per stream |
| Report | Can another person understand it? | On demand |

### Which API gives what

| | Devices | Capabilities | State | Counters | Latency | Log hook | Errors |
|---|---|---|---|---|---|---|---|
| ALSA | `snd_card_next` | `hw_params_test_*` | `snd_pcm_state` | `-EPIPE`, `avail_max` | `snd_pcm_delay` | `snd_lib_error_set_handler` | Negative code |
| PipeWire | Registry | `EnumFormat` | `pw_stream_state` | `pw-top`, profiler | `pw_stream_get_time_n` | `pw_log_set` | `error` event |
| V4L2 | sysfs, `QUERYCAP` | `ENUM_FMT` | None: errors of the ioctls | `sequence`, `FLAG_ERROR` | `timestamp` | None: kernel log | `errno` |
| libcamera | `cameras()` | `StreamFormats` | Request status | `metadata().sequence` | `metadata().timestamp` | `logSetTarget` | Return value, `disconnected` |
| GStreamer | `GstDeviceMonitor` | `gst_pad_query_caps` | `STATE_CHANGED` | Pad probes, QoS | Latency query | `gst_debug_add_log_function` | Bus `ERROR` |
| FFmpeg | `avdevice_list_input_sources` | `avcodec_get_hw_config` | None | `AVFrame` flags, your counts | Your clock | `av_log_set_callback` | Negative code |
| LibVLC | `audio_output_device_enum` | None | `media_player_get_state` | `libvlc_media_stats_t` | None | `libvlc_log_set` | Event without details |
| DRM | `drmGetDevices2` | `drmGetCap`, planes | — | `fdinfo` | Page flip events | `drm.debug` | `errno` |

Three gaps are visible in this table. FFmpeg has no notion of state: your program is the state machine. V4L2 has no log: the reason of an `EINVAL` is in the kernel log, if it is anywhere. And the error event of LibVLC contains no reason: only the log has it.

## The common design

### One log format

Each library has its own levels and its own callback. Translate them all into one structure.

| Severity | GStreamer | FFmpeg (`AV_LOG_`) | LibVLC | PipeWire | Go `slog` |
|---|---|---|---|---|---|
| Error | `ERROR` (1) | `FATAL` 8, `ERROR` 16 | `ERROR` 4 | 1 | 8 |
| Warning | `WARNING` (2) | `WARNING` 24 | `WARNING` 3 | 2 | 4 |
| Information | `FIXME` (3), `INFO` (4) | `INFO` 32, `VERBOSE` 40 | `NOTICE` 2 | 3 | 0 |
| Debug | `DEBUG` (5) | `DEBUG` 48 | `DEBUG` 0 | 4 | −4 |
| Trace | `LOG` (6), `TRACE` (7) | `TRACE` 56 | — | 5 | — |

In GStreamer, FFmpeg, and PipeWire a higher number means *more details*. In LibVLC and in Go it means *more serious*. A comparison copied from one to the other keeps exactly the wrong half.

| Rule for a log callback | Reason |
|---|---|
| Expect any thread, several at once | The libraries call it from their workers |
| Never call the library from it | Deadlock: a lock may be held |
| Do not block: copy, queue, return | You are in the audio thread, perhaps |
| Count before you filter | The number of hidden warnings is information |
| Keep a reference on the callback (Python, Node.js) | The garbage collector frees it: crash |
| Remove passwords from URLs | RTSP addresses contain them |

### Errors

```mermaid
---
title: From the first error to the user
---
sequenceDiagram
  participant K as Kernel
  participant S as Source element
  participant D as Decoder
  participant B as Bus or return code
  participant A as Application
  participant U as User
  K-->>S: ENODEV
  S->>B: ERROR: resource, code READ, source v4l2src0
  S->>D: flow error
  D->>B: ERROR: internal data stream error
  B-->>A: first message
  A->>A: keep the first, ignore the consequences
  A->>A: domain and code decide: retry, replace, or stop
  A-->>U: "The camera was disconnected. Waiting."
  A->>A: details in the report
```

The first error is the cause. The next ones are consequences: "Internal data stream error" is never the reason of anything. Keep the domain, the code, and the origin, and use them in the decisions. The text changes with the version and the language.

| Class of error | Examples | Reaction |
|---|---|---|
| Temporary | `EAGAIN`, `EBUSY`, network timeout | Retry with a delay |
| Device gone | `ENODEV` | Wait for the event ([Chapter 33](../33-device-hotplug/README.md)) |
| Damaged data | `AVERROR_INVALIDDATA`, `FLAG_ERROR` | Count, continue |
| Refused configuration | `EINVAL`, "not negotiated" | Other format; do not retry the same |
| Missing component | `MISSING_PLUGIN`, `ENOSYS` | Software fallback, message for the user |
| Bug | Assertion, `ENOMEM` | Stop, report |

### Three kinds of latency

| Measure | How | Contains |
|---|---|---|
| Age of a captured frame | `clock_gettime(CLOCK_MONOTONIC)` − time stamp of the buffer | Transfer, driver, waiting |
| Delay of the audio output | `snd_pcm_delay`, `pw_time.delay` | Frames between your write and the loudspeaker |
| Pipeline latency | Latency query of GStreamer | What the elements *announce*, not a measurement |

> [!NOTE]
> Compare only equal clocks. V4L2 and ALSA time stamps use the monotonic clock in the usual configuration. `gettimeofday()` or `time.time()` give values that are wrong by years, or by milliseconds after an NTP correction.

## C: a GStreamer application

`gst_diag` runs any pipeline and writes a report. It uses four mechanisms.

**Probes.** A buffer probe on a pad sees each buffer in the streaming thread. It must be short.

```c file=examples/diagnostics/gst_diag.c tag=stats
typedef struct {                        /* one per probed pad, written by a streaming thread */
    gchar *name;
    guint64 buffers, bytes, discont;
    GstClockTime last_pts, gap_max;
    gint64 wall_first, wall_last, wall_jitter_max;
    gint dmabuf, sysmem;
} PadStats;

static GMutex lock;
static GPtrArray *stats;                /* of PadStats */
static GString *messages;               /* JSON array content: warnings and errors */
static guint log_level = GST_LEVEL_WARNING, log_count[GST_LEVEL_COUNT], qos_dropped;

static GstPadProbeReturn on_buffer(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    PadStats *s = data;
    GstBuffer *b = GST_PAD_PROBE_INFO_BUFFER(info);
    gint64 now = g_get_monotonic_time();
    GstMemory *m = gst_buffer_peek_memory(b, 0);
    g_mutex_lock(&lock);
    if (s->buffers++) {
        s->wall_jitter_max = MAX(s->wall_jitter_max, now - s->wall_last);
        if (GST_BUFFER_PTS_IS_VALID(b) && GST_CLOCK_TIME_IS_VALID(s->last_pts) &&
            GST_BUFFER_PTS(b) > s->last_pts)
            s->gap_max = MAX(s->gap_max, GST_BUFFER_PTS(b) - s->last_pts);
        s->discont += GST_BUFFER_FLAG_IS_SET(b, GST_BUFFER_FLAG_DISCONT);
    } else
        s->wall_first = now;
    s->wall_last = now;
    s->last_pts = GST_BUFFER_PTS(b);
    s->bytes += gst_buffer_get_size(b);
    if (m && gst_memory_is_type(m, "dmabuf")) s->dmabuf++; else s->sysmem++;
    g_mutex_unlock(&lock);
    return GST_PAD_PROBE_OK;
}
```

**Dynamic elements.** `decodebin` and `playbin` create their elements later. The signal `deep-element-added` announces each of them, at any depth. This is how the program knows which decoder was really chosen.

```c file=examples/diagnostics/gst_diag.c tag=elements
/* "deep-element-added": each element, including those that decodebin or playbin create later */
static void on_element(GstBin *bin, GstBin *sub, GstElement *e, gpointer data)
{
    GstElementFactory *f = gst_element_get_factory(e);
    const gchar *klass = f ? gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) : "";
    if (klass &&
        (strstr(klass, "Decoder") || strstr(klass, "Encoder") || strstr(klass, "Sink"))) {
        GstPad *pad = gst_element_get_static_pad(e, strstr(klass, "Sink") ? "sink" : "src");
        if (pad) {
            PadStats *s = g_new0(PadStats, 1);
            s->name = g_strdup_printf("%s:%s", GST_OBJECT_NAME(e), GST_OBJECT_NAME(pad));
            s->last_pts = GST_CLOCK_TIME_NONE;
            g_mutex_lock(&lock);
            g_ptr_array_add(stats, s);
            g_mutex_unlock(&lock);
            gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, on_buffer, s, NULL);
            gst_object_unref(pad);
        }
    }
}
```

**Log.** `GST_DEBUG` decides what the library produces. The log function decides what the application keeps, and in which form.

```c file=examples/diagnostics/gst_diag.c tag=log
/* Replaces the default output of GST_DEBUG. GST_DEBUG still chooses what is produced (the
 * threshold of each category); this function chooses what the application keeps. */
static void on_log(GstDebugCategory *cat, GstDebugLevel level, const gchar *file,
                   const gchar *func, gint line, GObject *obj, GstDebugMessage *msg,
                   gpointer data)
{
    g_atomic_int_inc((gint *)&log_count[level]);
    if (level <= log_level)
        fprintf(
            stderr, "{\"level\":\"%s\",\"category\":\"%s\",\"object\":\"%s\",\"text\":\"%s\"}\n",
            gst_debug_level_get_name(level), gst_debug_category_get_name(cat),
            obj && GST_IS_OBJECT(obj) ? GST_OBJECT_NAME(obj) : "", gst_debug_message_get(msg));
}
```

**Bus and report.** The main loop records the errors with their domain and code, the QoS messages, and the time until `PLAYING`:

```c file=examples/diagnostics/gst_diag.c tag=bus
int main(int argc, char **argv)
{
    if (argc < 2)
        return fprintf(stderr, "usage: %s \"PIPELINE\" [REPORT.json]\n", argv[0]), 2;
    if (g_getenv("APP_LOG"))
        log_level = atoi(g_getenv("APP_LOG"));
    gst_init(&argc, &argv);
    gst_debug_set_active(TRUE);
    if (gst_debug_get_default_threshold() < GST_LEVEL_WARNING)
        gst_debug_set_default_threshold(GST_LEVEL_WARNING);
    gst_debug_remove_log_function(gst_debug_log_default);
    gst_debug_add_log_function(on_log, NULL, NULL);
    stats = g_ptr_array_new();
    messages = g_string_new("");

    GError *err = NULL;
    GstElement *p = gst_pipeline_new("diag"),
               *user = gst_parse_bin_from_description(argv[1], FALSE, &err);
    if (!user)
        return fprintf(stderr, "syntax: %s\n", err->message), 2;
    g_signal_connect(p, "deep-element-added", G_CALLBACK(on_element), NULL);
    gst_bin_add(GST_BIN(p), user);
    gint64 t0 = g_get_monotonic_time(), startup = -1;
    const char *result = "eos";
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    for (gboolean run = TRUE; run;) {
        GstMessage *m = gst_bus_timed_pop(bus, 10 * GST_SECOND);
        if (!m) { result = "timeout"; break; }
        gchar *dbg = NULL;
        GError *e = NULL;
        switch (GST_MESSAGE_TYPE(m)) {
        case GST_MESSAGE_ERROR: case GST_MESSAGE_WARNING:
            if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
                gst_message_parse_error(m, &e, &dbg);
                result = "error";
                run = FALSE;
            } else
                gst_message_parse_warning(m, &e, &dbg);
            /* domain + code are stable and can be tested; the text can be translated */
            g_string_append_printf(messages,
                                   "%s\n    {\"source\": \"%s\", \"domain\": \"%s\", "
                                   "\"code\": %d, \"text\": \"%s\"}",
                                   messages->len ? "," : "", GST_MESSAGE_SRC_NAME(m),
                                   g_quark_to_string(e->domain), e->code,
                                   g_strescape(e->message, NULL));
            break;
        case GST_MESSAGE_STATE_CHANGED: {
            GstState now;
            gst_message_parse_state_changed(m, NULL, &now, NULL);
            if (GST_MESSAGE_SRC(m) == GST_OBJECT(p) && now == GST_STATE_PLAYING && startup < 0)
                startup = g_get_monotonic_time() - t0;
            break;
        }
        case GST_MESSAGE_LATENCY: gst_bin_recalculate_latency(GST_BIN(p)); break;
        case GST_MESSAGE_QOS: qos_dropped++; break;
        case GST_MESSAGE_EOS: run = FALSE; break;
        default: break;
        }
        gst_message_unref(m);
    }
    FILE *out = argc > 2 ? fopen(argv[2], "w") : stdout;
    if (out)
        report(p, out, result, startup);
    if (out && out != stdout)
        fclose(out);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(bus);
    gst_object_unref(p);
    return strcmp(result, "eos") != 0;
}
```

```c file=examples/diagnostics/gst_diag.c tag=report
static void report_elements(GstElement *pipeline, FILE *out)
{
    GstIterator *it = gst_bin_iterate_recurse(GST_BIN(pipeline));
    GValue v = G_VALUE_INIT;
    const char *sep = "";
    fprintf(out, "  \"elements\": [");
    while (gst_iterator_next(it, &v) == GST_ITERATOR_OK) {
        GstElement *e = g_value_get_object(&v);
        GstElementFactory *f = gst_element_get_factory(e);
        const gchar *klass =
            f ? gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) : "";
        GstPad *pad = gst_element_get_static_pad(e, "src");
        GstCaps *caps = pad ? gst_pad_get_current_caps(pad) : NULL;
        gchar *c = caps ? gst_caps_to_string(caps) : g_strdup("");
        gchar *esc = g_strescape(c, NULL);
        GstState st;
        gst_element_get_state(e, &st, NULL, 0);
        fprintf(out, "%s\n    {\"name\": \"%s\", \"factory\": \"%s\", \"state\": \"%s\", "
                "\"hardware\": %s, \"src_caps\": \"%s\"}", sep, GST_OBJECT_NAME(e),
                f ? GST_OBJECT_NAME(f) : "", gst_element_state_get_name(st),
                klass && strstr(klass, "Hardware") ? "true" : "false", esc);
        sep = ",";
        g_free(esc); g_free(c);
        if (caps) gst_caps_unref(caps);
        if (pad) gst_object_unref(pad);
        g_value_reset(&v);
    }
    gst_iterator_free(it);
    fprintf(out, "\n  ],\n");
}

static void report_devices(FILE *out)
{
    GstDeviceMonitor *m = gst_device_monitor_new();
    const char *sep = "";
    gst_device_monitor_add_filter(m, NULL, NULL);             /* everything */
    fprintf(out, "  \"devices\": [");
    GList *list = gst_device_monitor_get_devices(m);          /* one probe, without start() */
    for (GList *l = list; l; l = l->next, sep = ",") {
        gchar *n = gst_device_get_display_name(l->data),
              *k = gst_device_get_device_class(l->data);
        fprintf(out, "%s\n    {\"class\": \"%s\", \"name\": \"%s\"}", sep, k, n);
        g_free(n); g_free(k);
    }
    g_list_free_full(list, gst_object_unref);
    gst_object_unref(m);
    fprintf(out, "\n  ],\n");
}

static void report(GstElement *pipeline, FILE *out, const char *result, gint64 startup_us)
{
    GstQuery *q = gst_query_new_latency();
    gboolean live = FALSE;
    GstClockTime lo = 0, hi = 0;
    if (gst_element_query(pipeline, q))
        gst_query_parse_latency(q, &live, &lo, &hi);
    gst_query_unref(q);
    fprintf(out,
            "{\n  \"result\": \"%s\",\n  \"gstreamer\": \"%d.%d.%d\",\n  \"startup_ms\": %.1f,\n"
            "  \"live\": %s, \"latency_ms\": %.1f, \"qos_dropped\": %u,\n",
            result, GST_VERSION_MAJOR, GST_VERSION_MINOR, GST_VERSION_MICRO, startup_us / 1e3,
            live ? "true" : "false", lo / 1e6, qos_dropped);
    report_devices(out);
    report_elements(pipeline, out);
    fprintf(out, "  \"pads\": [");
    g_mutex_lock(&lock);
    for (guint i = 0; i < stats->len; i++) {
        PadStats *s = g_ptr_array_index(stats, i);
        double sec = (s->wall_last - s->wall_first) / 1e6;
        fprintf(out,
                "%s\n    {\"pad\": \"%s\", \"buffers\": %" G_GUINT64_FORMAT ", \"rate\": %.1f, "
                "\"kbit_s\": %.0f, \"max_interval_ms\": %.1f, \"max_pts_gap_ms\": %.1f, "
                "\"dmabuf\": %d, \"system_memory\": %d}",
                i ? "," : "", s->name, s->buffers, sec > 0 ? (s->buffers - 1) / sec : 0,
                sec > 0 ? s->bytes * 8 / sec / 1000 : 0, s->wall_jitter_max / 1e3,
                s->gap_max / 1e6, s->dmabuf, s->sysmem);
    }
    g_mutex_unlock(&lock);
    fprintf(
        out,
        "\n  ],\n  \"log_counts\": {\"error\": %u, \"warning\": %u},\n  \"messages\": [%s]\n}\n",
        log_count[GST_LEVEL_ERROR], log_count[GST_LEVEL_WARNING], messages->str);
}
```

```console
$ ./gst_diag "v4l2src num-buffers=60 ! 
              video/x-raw,format=YUY2,width=640,height=360,framerate=30/1 ! videoconvert !
              x264enc tune=zerolatency ! h264parse ! decodebin ! fakesink sync=true"
{
  "result": "eos",
  "gstreamer": "1.26.2",
  "startup_ms": 3231.3,
  "live": true, "latency_ms": 53.3, "qos_dropped": 1,
  "elements": [
    {"name": "avdec_h264-0", "factory": "avdec_h264", "state": "PLAYING", "hardware": false,
     "src_caps": "video/x-raw, format=(string)Y444, width=(int)640, ..."},
    ...
  ],
  "pads": [
    {"pad": "fakesink0:sink", "buffers": 60, "rate": 30.9, "max_interval_ms": 43.8,
     "max_pts_gap_ms": 3059.5, "dmabuf": 0, "system_memory": 60},
    {"pad": "x264enc0:src", "buffers": 60, "rate": 12.0, "max_interval_ms": 3054.6, ...}
  ],
  "log_counts": {"error": 3, "warning": 17}
}
```

This report explains a bad start. The interval of 3054 ms between two buffers at the output of the encoder shows that `decodebin` needed three seconds to load its plug-ins on this busy machine, and the camera lost frames in that time. `Y444` is a second finding: `videoconvert` chose 4:4:4 because nobody asked for `I420`, and no hardware decoder accepts this profile. Both errors are invisible in the picture.

With a missing file, the first error is explicit:

```console
"messages": [{"source": "filesrc0", "domain": "gst-resource-error-quark", "code": 3,
              "text": "Resource not found."}]
```

```mermaid
---
title: Which threads touch the counters
---
flowchart LR
  T1[Streaming thread: capture]:::kernel -->|probe| M[(Counters, one mutex)]:::good
  T2[Streaming thread: after a queue]:::kernel -->|probe| M
  T3[Threads of the library: log]:::sec -->|atomic counters| M
  T4[Main thread: bus]:::user -->|reads for the report| M
```

A mutex that is held for less than a microsecond is acceptable at 60 or even 1000 buffers per second. Do not format text, and do not write a file, while you hold it.

## C++: an FFmpeg decoder

FFmpeg gives no events. The program must observe each call. `std::expected` carries the step and the code:

```cpp file=examples/diagnostics/ff_diag.cpp tag=error
struct Error { std::string where; int code; };
template <class T> using Result = std::expected<T, Error>;
static std::unexpected<Error> fail(const char *where, int code)
{
    return std::unexpected(Error{ where, code });
}
static std::string text(int code)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> b{};
    return av_make_error_string(b.data(), b.size(), code);
}
```

The log callback receives the context of the component. `av_log_format_line2` builds the text; `AVClass` gives the name:

```cpp file=examples/diagnostics/ff_diag.cpp tag=log
static std::atomic<unsigned> n_error, n_warning;
static int min_level = AV_LOG_WARNING;
// Called from any thread: count everything, print what the application wants, with the component
static void on_log(void *ctx, int level, const char *fmt, va_list ap)
{
    if (level <= AV_LOG_ERROR) n_error++;
    else if (level <= AV_LOG_WARNING) n_warning++;
    if (level > min_level) return;
    char line[1024];
    int prefix = 0; // no "[h264 @ 0x...]" prefix: we add our own
    av_log_format_line2(ctx, level, fmt, ap, line, sizeof line, &prefix);
    const AVClass *c = ctx ? *static_cast<AVClass **>(ctx) : nullptr;
    std::string s = line;
    while (!s.empty() && s.back() == '\n') s.pop_back();
    if (!s.empty())
        std::println(stderr, "level={} component={} {}", level, c ? c->item_name(ctx) : "-", s);
}
```

### Is the hardware really used?

The option `-hwaccel vaapi` and the field `hw_device_ctx` are only a *request*. The decision is taken in `get_format`, for each sequence. If the profile is not supported, the hardware format is not in the list, FFmpeg takes the software format, and everything works, with ten times more CPU.

```cpp file=examples/diagnostics/ff_diag.cpp tag=hw
struct HwState { AVPixelFormat wanted = AV_PIX_FMT_NONE; bool offered = false, refused = false; };

// The decoder offers formats in order of preference. This is the exact place where an application
// silently falls back to software: record the decision.
static AVPixelFormat get_format(AVCodecContext *c, const AVPixelFormat *list)
{
    auto *hw = static_cast<HwState *>(c->opaque);
    for (const AVPixelFormat *p = list; *p != AV_PIX_FMT_NONE; p++)
        if (*p == hw->wanted) { hw->offered = true; return *p; }
    hw->refused = hw->wanted != AV_PIX_FMT_NONE;
    return avcodec_default_get_format(c, list);
}

static void list_capabilities()
{
    std::print("  \"hw_types_compiled\": [");
    for (auto t = AV_HWDEVICE_TYPE_NONE;
         (t = av_hwdevice_iterate_types(t)) != AV_HWDEVICE_TYPE_NONE;) {
        AVBufferRef *ref = nullptr; // compiled is one thing, working is another
        int saved = std::exchange(min_level, AV_LOG_QUIET);
        int err = av_hwdevice_ctx_create(&ref, t, nullptr, nullptr, 0);
        min_level = saved;
        std::print("{}{{\"type\": \"{}\", \"opens\": {}}}",
                   t == av_hwdevice_iterate_types(AV_HWDEVICE_TYPE_NONE) ? "" : ", ",
                   av_hwdevice_get_type_name(t), err >= 0);
        av_buffer_unref(&ref);
    }
    std::println("],");
}
```

```mermaid
---
title: Where the decision between hardware and software is taken
---
sequenceDiagram
  participant A as Application
  participant C as avcodec
  participant H as Hardware driver
  A->>H: av_hwdevice_ctx_create
  H-->>A: device, or error
  A->>C: avcodec_open2 with hw_device_ctx, get_format
  A->>C: first packet with the sequence header
  C->>H: is this profile supported?
  C-->>A: get_format: vaapi, yuv420p
  A-->>C: choose vaapi, record "active"
  Note over C,A: If the list has only yuv420p, the hardware was refused
  C-->>A: frame with hw_frames_ctx: the proof
```

| Evidence | Value |
|---|---|
| `AVFrame.format` is `vaapi`, `cuda`, `drm_prime` | Certain: the frame is in the GPU |
| `AVFrame.hw_frames_ctx` is set | Certain; `sw_format` gives the content |
| `get_format` offered the format | Necessary, not sufficient |
| `av_hwdevice_ctx_create` succeeded | The device opens. Nothing about the codec |
| The name of the decoder is `h264_cuvid`, `h264_v4l2m2m` | Certain for these separate decoders |
| The CPU load is low | A hint |

```cpp file=examples/diagnostics/ff_diag.cpp tag=decode
struct Stats {
    unsigned frames = 0, corrupt = 0;
    int packets = 0;
    double decode_ms = 0;
    std::string pix, sw;
    std::string decoder;
    HwState hw;
    std::vector<double> ms;
};

static Result<Stats> decode(const char *file, AVHWDeviceType type, const char *device)
{
    Stats st;
    AVFormatContext *raw = nullptr;
    if (int e = avformat_open_input(&raw, file, nullptr, nullptr); e < 0) return fail("open", e);
    Format fmt{ raw };
    if (int e = avformat_find_stream_info(raw, nullptr); e < 0) return fail("stream info", e);
    const AVCodec *dec = nullptr;
    int idx = av_find_best_stream(raw, AVMEDIA_TYPE_VIDEO, -1, -1, &dec, 0);
    if (idx < 0) return fail("video stream", idx);
    st.decoder = dec->name;
    Codec ctx{ avcodec_alloc_context3(dec) };
    avcodec_parameters_to_context(ctx.get(), raw->streams[idx]->codecpar);
    if (type != AV_HWDEVICE_TYPE_NONE) {
        for (int i = 0; const AVCodecHWConfig *c = avcodec_get_hw_config(dec, i); i++)
            if (c->device_type == type && c->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
                st.hw.wanted = c->pix_fmt;
        if (st.hw.wanted == AV_PIX_FMT_NONE)
            return fail("decoder has no such hardware config", AVERROR(ENOSYS));
        if (int e = av_hwdevice_ctx_create(&ctx->hw_device_ctx, type, device, nullptr, 0); e < 0)
            return fail("hardware device", e);
    }
    ctx->opaque = &st.hw;
    ctx->get_format = get_format;
    if (int e = avcodec_open2(ctx.get(), dec, nullptr); e < 0) return fail("open decoder", e);

    Packet pkt{ av_packet_alloc() };
    Frame frame{ av_frame_alloc() };
    auto t0 = Clock::now();
    auto drain = [&] {
        while (avcodec_receive_frame(ctx.get(), frame.get()) >= 0) {
            auto t = Clock::now();
            st.ms.push_back(
                std::chrono::duration<double, std::milli>(t - std::exchange(t0, t)).count());
            if (st.frames++ == 0) {
                st.pix = av_get_pix_fmt_name(AVPixelFormat(frame->format));
                if (frame->hw_frames_ctx)
                    st.sw = av_get_pix_fmt_name(reinterpret_cast<AVHWFramesContext *>(
                        frame->hw_frames_ctx->data)->sw_format);
            }
            st.corrupt += frame->decode_error_flags || frame->flags & AV_FRAME_FLAG_CORRUPT;
        }
    };
    while (av_read_frame(raw, pkt.get()) >= 0) {
        if (pkt->stream_index == idx && ++st.packets) {
            if (int e = avcodec_send_packet(ctx.get(), pkt.get());
                e < 0 && e != AVERROR_INVALIDDATA)
                return fail("decode", e);
            drain();
        }
        av_packet_unref(pkt.get());
    }
    avcodec_send_packet(ctx.get(), nullptr);
    drain();
    return st;
}
```

```console
$ ./ff_diag t.mp4
  "decoder": "h264", "frame_format": "yuv420p", "surface_content": "",
  "hardware": {"requested": false, "active": false, "refused_by_decoder": false},
  "packets": 90, "frames": 90, "corrupt": 0,
  "frame_ms": {"p50": 0.60, "p99": 1.86, "max": 8.92},
  "log": {"errors": 0, "warnings": 0}
$ ./ff_diag t.mp4 vaapi          # in a machine without a GPU
  "error": {"step": "hardware device", "code": -542398533, 
            "text": "Generic error in an external library"},
```

The text of FFmpeg says nothing here. The *step* says it all: the device did not open, and the codec was not even asked. On the laptop with its two GPUs, the same program shows the two other cases:

```console
$ ./ff_diag t.mp4 vaapi /dev/dri/renderD128           # H.264 High, 4:2:0
  "decoder": "h264", "frame_format": "vaapi", "surface_content": "nv12",
  "hardware": {"requested": true, "active": true, "refused_by_decoder": false},
  "frame_ms": {"p50": 0.89, "p99": 4.47, "max": 10.07},
$ ./ff_diag t444.mp4 vaapi /dev/dri/renderD128        # H.264 High 4:4:4
  "decoder": "h264", "frame_format": "yuv444p", "surface_content": "",
  "hardware": {"requested": true, "active": false, "refused_by_decoder": true},
  "frame_ms": {"p50": 8.10, "p99": 13.61, "max": 38.19},
  "log": {"errors": 0, "warnings": 0}
```

The second file was decoded by the CPU, although VA-API was requested and its device had opened. There was no error and no warning. Only `get_format` knew it. The name of the decoder is `h264` in both cases, so it proves nothing.

## Go: a V4L2 capture

The program uses only the standard library. The structures of the kernel are written in Go; a wrong size gives `ENOTTY`, because the size is a part of the ioctl number.

```go file=examples/diagnostics/v4l2_diag.go tag=abi
// Structures of linux/videodev2.h for 64-bit systems. The size is a part of the ioctl number:
// a wrong layout gives ENOTTY, not a corrupted memory.
type capability struct {
	Driver           [16]byte
	Card, Bus        [32]byte
	Version          uint32
	Caps, DeviceCaps uint32
	_                [3]uint32
}
type format struct {
	Type                                                  uint32
	_                                                     uint32
	Width, Height, Pixfmt, Field, Bytesperline, Sizeimage uint32
	_                                                     [176]byte
}
type requestBuffers struct{ Count, Type, Memory, Caps, Flags uint32 }
type buffer struct {
	Index, Type, BytesUsed, Flags, Field uint32
	_                                    uint32
	Sec, Usec                            int64
	_                                    [16]byte // time code
	Sequence, Memory                     uint32
	Offset                               uint64 // union: offset, user pointer, or DMA-BUF descriptor
	Length, _, _, _                      uint32
}

func iowr(nr, size uintptr) uintptr { return 3<<30 | size<<16 | 'V'<<8 | nr }

var (
	querycap  = 2<<30 | unsafe.Sizeof(capability{})<<16 | 'V'<<8 | 0
	gFmt      = iowr(4, unsafe.Sizeof(format{}))
	reqbufs   = iowr(8, unsafe.Sizeof(requestBuffers{}))
	querybuf  = iowr(9, unsafe.Sizeof(buffer{}))
	qbuf      = iowr(15, unsafe.Sizeof(buffer{}))
	dqbuf     = iowr(17, unsafe.Sizeof(buffer{}))
	streamon  = uintptr(1<<30 | 4<<16 | 'V'<<8 | 18)
	streamoff = uintptr(1<<30 | 4<<16 | 'V'<<8 | 19)
)

func ioctl[T any](fd int, req uintptr, arg *T) error {
	for {
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, uintptr(fd), req, uintptr(unsafe.Pointer(arg)))
		if e == syscall.EINTR {
			continue
		}
		if e != 0 {
			return e
		}
		return nil
	}
}

```

Each dequeued buffer has a sequence number, a time stamp, and flags. That is enough for a complete diagnosis:

```go file=examples/diagnostics/v4l2_diag.go tag=capture
func capture(path string, count int, log *slog.Logger) (r report, err error) {
	wrap := func(step string, e error) error { return fmt.Errorf("%s: %s: %w", path, step, e) }
	fd, err := syscall.Open(path, syscall.O_RDWR|syscall.O_NONBLOCK|syscall.O_CLOEXEC, 0)
	if err != nil {
		return r, wrap("open", err)
	}
	defer syscall.Close(fd)
	f := format{Type: 1}
	if err = ioctl(fd, gFmt, &f); err != nil {
		return r, wrap("VIDIOC_G_FMT", err)
	}
	fourcc := *(*[4]byte)(unsafe.Pointer(&f.Pixfmt))
	r.Device, r.Format = path, fmt.Sprintf("%s %dx%d", fourcc, f.Width, f.Height)
	r.Stride = f.Bytesperline
	rb := requestBuffers{Count: 4, Type: 1, Memory: 1}
	if err = ioctl(fd, reqbufs, &rb); err != nil {
		return r, wrap("VIDIOC_REQBUFS", err) // EBUSY: another application is streaming
	}
	r.Buffers = rb.Count
	for i := range rb.Count {
		b := buffer{Index: i, Type: 1, Memory: 1}
		if err = ioctl(fd, querybuf, &b); err != nil {
			return r, wrap("VIDIOC_QUERYBUF", err)
		}
		m, e := syscall.Mmap(fd, int64(b.Offset), int(b.Length), syscall.PROT_READ, syscall.MAP_SHARED)
		if e != nil {
			return r, wrap("mmap", e)
		}
		defer syscall.Munmap(m)
		if err = ioctl(fd, qbuf, &b); err != nil {
			return r, wrap("VIDIOC_QBUF", err)
		}
	}
	typ := uint32(1)
	if err = ioctl(fd, streamon, &typ); err != nil {
		return r, wrap("VIDIOC_STREAMON", err)
	}
	defer ioctl(fd, streamoff, &typ)
	ep, err := syscall.EpollCreate1(syscall.EPOLL_CLOEXEC)
	if err != nil {
		return r, wrap("epoll", err)
	}
	defer syscall.Close(ep)
	ev := syscall.EpollEvent{Events: syscall.EPOLLIN, Fd: int32(fd)}
	_ = syscall.EpollCtl(ep, syscall.EPOLL_CTL_ADD, fd, &ev)

	var last time.Duration
	var seq uint32
	var gaps, ages []float64
	r.QueuedMin = int(rb.Count)
	first, start := time.Duration(0), time.Now()
	for r.Frames < count {
		evs := make([]syscall.EpollEvent, 1)
		n, e := syscall.EpollWait(ep, evs, 2000)
		if e == syscall.EINTR {
			continue
		}
		if n == 0 {
			return r, wrap("wait", errors.New("no frame for 2 s"))
		}
		b := buffer{Type: 1, Memory: 1}
		if err = ioctl(fd, dqbuf, &b); errors.Is(err, syscall.EAGAIN) {
			continue
		} else if err != nil {
			return r, wrap("VIDIOC_DQBUF", err) // ENODEV: the camera was disconnected
		}
		var ts syscall.Timespec // the time stamps use CLOCK_MONOTONIC (flag 0x2000), not the wall clock
		_, _, _ = syscall.Syscall(syscall.SYS_CLOCK_GETTIME, 1, uintptr(unsafe.Pointer(&ts)), 0)
		now, stamp := time.Duration(ts.Nano()), time.Duration(b.Sec*1e9+b.Usec*1e3)
		if r.Frames == 0 {
			first = stamp
			log.Info("first frame", "after", time.Since(start), "sequence", b.Sequence)
			r.TimeSource = "end of frame"
			if b.Flags&0x10000 != 0 { // V4L2_BUF_FLAG_TSTAMP_SRC_SOE
				r.TimeSource = "start of exposure"
			}
		} else {
			if d := b.Sequence - seq; d > 1 {
				r.Lost += d - 1
				log.Warn("frames lost", "count", d-1, "sequence", b.Sequence)
			}
			gaps = append(gaps, (stamp-last).Seconds()*1e3)
		}
		if b.Flags&0x40 != 0 {
			r.Errors++
		}
		queued := 0 // ask the driver for the state of each buffer
		for i := range rb.Count {
			q := buffer{Index: i, Type: 1, Memory: 1}
			if ioctl(fd, querybuf, &q) == nil && q.Flags&2 != 0 {
				queued++
			}
		}
		r.QueuedMin = min(r.QueuedMin, queued)
		ages = append(ages, (now-stamp).Seconds()*1e3)
		log.Debug("frame", "sequence", b.Sequence, "bytes", b.BytesUsed, "queued", queued)
		seq, last = b.Sequence, stamp
		r.Frames++
		if err = ioctl(fd, qbuf, &b); err != nil {
			return r, wrap("VIDIOC_QBUF", err)
		}
	}
	if last > first {
		r.Fps = float64(r.Frames-1) / (last - first).Seconds()
	}
	r.IntervalMs = [3]float64{percentile(gaps, .5), percentile(gaps, .99), percentile(gaps, 1)}
	r.AgeMs = [2]float64{percentile(ages, .5), percentile(ages, 1)}
	return r, nil
}

```

| Field of the report | Interpretation |
|---|---|
| `Lost` > 0 | Holes in the sequence: the driver had no free buffer. The application is too slow, or has too few buffers |
| `Lost` = 0, `Fps` too low | The camera is slow: exposure, format, bandwidth |
| `Errors` > 0 | Damaged frames: USB cable, CSI-2 signal |
| `QueuedMin` = 0 | The next delay will lose a frame |
| `AgeMs` | Real age of the picture when the application gets it |
| `TimeSource` | Start of the exposure, or end of the frame: a difference of one frame time |

```console
$ ./v4l2_diag -d /dev/video0 -n 60
{"time":"...","level":"INFO","msg":"first frame","component":"v4l2","after":228439,"sequence":0}
  "Format": "YUYV 640x360", "Stride": 1280, "Buffers": 4,
  "Frames": 60, "Lost": 0, "Errors": 0, "Fps": 29.91,
  "IntervalMs": [32.0, 37.1, 37.4],
  "AgeMs": [0.27, 1.50],
  "QueuedMin": 3,
  "TimeSource": "start of exposure"
```

In a first run, `AgeMs` was **−179 ms**: the pictures came from the future. The virtual driver announced "end of frame", but it had written the planned end of the period. A negative age always means that a time stamp does not have the meaning that you think. Look at the flags before you publish a latency figure.

## Rust: an ALSA output

```rust file=examples/diagnostics/alsa_diag.rs tag=error
#[derive(Debug)]
struct AlsaError { step: &'static str, code: c_int }
impl std::fmt::Display for AlsaError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        // SAFETY: static string of alsa-lib
        let text = unsafe { CStr::from_ptr(snd_strerror(self.code)) }.to_string_lossy();
        write!(f, "{}: {} ({})", self.step, text, self.code)
    }
}
impl std::error::Error for AlsaError {}
fn check(step: &'static str, rc: c_int) -> Result<c_int, AlsaError> {
    if rc < 0 { Err(AlsaError { step, code: rc }) } else { Ok(rc) }
}
```

`snd_pcm_avail_delay` gives the two values at the same instant: the space in the buffer, and the time until a new sample is heard.

```rust file=examples/diagnostics/alsa_diag.rs tag=play
fn play(device: &str, seconds: f64, stall: Option<Duration>) -> Result<Stats, AlsaError> {
    const RATE: f64 = 48000.0;
    let name = CString::new(device).unwrap();
    let mut pcm = std::ptr::null_mut();
    let mut st = Stats { delay_min: i64::MAX, ..Default::default() };
    // SAFETY: the handle is used by this thread only and closed at the end
    unsafe {
        check("open", snd_pcm_open(&mut pcm, name.as_ptr(), 0, 0))?;
        check("set_params", snd_pcm_set_params(pcm, 2 /* S16_LE */, 3 /* RW_INTERLEAVED */, 2,
                                               RATE as c_uint, 0, 50_000))?;
        let (mut buf, mut per) = (0, 0);
        snd_pcm_get_params(pcm, &mut buf, &mut per);
        (st.buffer, st.period) = (buf, per);
        let mut block = vec![0i16; per as usize * 2];
        let (start, mut phase, mut stall) = (Instant::now(), 0f64, stall);
        let mut drift: Vec<(f64, f64)> = vec![];     // (wall clock, frames really played)
        while start.elapsed().as_secs_f64() < seconds {
            for s in block.chunks_exact_mut(2) {
                let v = (phase.sin() * 3000.0) as i16;        // -20 dBFS
                s.fill(v);
                phase += 440.0 * std::f64::consts::TAU / RATE;
            }
            let n = snd_pcm_writei(pcm, block.as_ptr().cast(), per);
            if n < 0 {                                        // -EPIPE: XRUN; -ENODEV: unplugged
                if n as c_int == -32 { st.xruns += 1; drift.clear(); }
                check("write", snd_pcm_recover(pcm, n as c_int, 1))?;
                continue;
            }
            st.frames += n as u64;
            let (mut avail, mut delay) = (0, 0);
            if snd_pcm_avail_delay(pcm, &mut avail, &mut delay) == 0 {
                st.delay_min = st.delay_min.min(delay);
                st.delay_max = st.delay_max.max(delay);
                st.delay_sum += delay;
                st.samples += 1;
                drift.push((start.elapsed().as_secs_f64(), st.frames as f64 - delay as f64));
            }
            if start.elapsed().as_secs_f64() > seconds / 2.0 {
                if let Some(d) = stall.take() { std::thread::sleep(d); }
            }
        }
        if let (Some(a), Some(b)) = (drift.get(10), drift.last()) {
            st.drift_ppm = ((b.1 - a.1) / (b.0 - a.0) / RATE - 1.0) * 1e6;
        }
        let state = CStr::from_ptr(snd_pcm_state_name(snd_pcm_state(pcm)));
        st.state = state.to_string_lossy().into_owned();
        snd_pcm_close(pcm);
    }
    Ok(st)
}
```

```console
$ ./alsa_diag hw:Loopback,0 3
  "state": "RUNNING", "buffer_ms": 50.0, "period_ms": 12.5,
  "delay_ms": {"min": 12.5, "mean": 44.0, "max": 50.0},
  "frames": 146400, "xruns": 0, "drift_ppm": 6
$ ./alsa_diag hw:Loopback,0 3 --stall 300
  "frames": 134400, "xruns": 1, "drift_ppm": -2
```

The option `--stall` stops the program for 300 ms, more than the 50 ms of the buffer. The counter must then show one XRUN. A diagnostic tool that has never seen the error that it looks for is not tested.

| Value | Good | Suspect |
|---|---|---|
| `xruns` | 0 | More than 0: scheduling, too small buffer |
| `delay_ms.min` | More than one period | Close to 0: the next delay is an XRUN |
| `drift_ppm` | −100 to 100 | More: wrong rate, or a resampler |
| `state` | `RUNNING` | `XRUN`, `SUSPENDED`, `DISCONNECTED` |

The drift compares the sound card with the system clock. Over three seconds it has an uncertainty of some tens of ppm; measure for a minute to have a useful value.

## Python: a LibVLC player

```python file=examples/diagnostics/vlc_diag.py tag=log
class LogFilter:
    """libvlc_log_set(): the callback runs in VLC threads, and it must not call LibVLC."""

    def __init__(self, instance, level, component):
        self.min = {v: k for k, v in LEVELS.items()}[level]
        self.component = re.compile(component)
        self.counts, self.decoder, self.errors = {}, [], []
        libc = ctypes.CDLL(None)
        get_context = ctypes.CFUNCTYPE(None, ctypes.c_void_p, *[ctypes.c_void_p] * 3)(
            ("libvlc_log_get_context", vlc.dll)
        )

        @vlc.CallbackDecorators.LogCb
        def callback(_data, lvl, ctx, fmt, args):
            buf = ctypes.create_string_buffer(1024)
            libc.vsnprintf(buf, len(buf), fmt, ctypes.cast(args, ctypes.c_void_p))
            text = buf.value.decode(errors="replace")
            mod, src, line = ctypes.c_char_p(), ctypes.c_char_p(), ctypes.c_uint()
            get_context(ctx, ctypes.byref(mod), ctypes.byref(src), ctypes.byref(line))
            module = (mod.value or b"?").decode()
            name = LEVELS.get(lvl, "?")
            self.counts[name] = self.counts.get(name, 0) + 1
            if re.search(
                r"Using .* for hardware decoding|using .*decoder module|codec .* started", text
            ):
                self.decoder.append(f"{module}: {text}")  # the proof of what really decodes
            if lvl >= 4:
                self.errors.append(f"{module}: {text}")
            if lvl >= self.min and self.component.search(module):
                print(
                    json.dumps({"level": name, "component": module, "text": text}),
                    file=sys.stderr,
                )

        self.callback = callback  # keep a reference: ctypes does not
        instance.log_set(callback, None)


```

The binding gives the arguments of the message as a C `va_list`, so the program calls `vsnprintf` from the C library. The function `libvlc_log_get_context` gives the module name, such as `avcodec` or `vaapi`: filter by it.

LibVLC has no function that says "the decoder is VA-API". The log is the only evidence: `Using ... for hardware decoding`, or its absence.

```python file=examples/diagnostics/vlc_diag.py tag=devices
def audio_outputs(instance, player):
    out = {}
    mods = head = instance.audio_output_list_get()
    while mods:
        m = mods.contents
        devs = d = instance.audio_output_device_list_get(m.name)
        names = []
        while d:
            names.append((d.contents.device or b"").decode())
            d = d.contents.next
        out[m.name.decode()] = names
        if devs:
            vlc.libvlc_audio_output_device_list_release(devs)
        mods = m.next
    vlc.libvlc_audio_output_list_release(head)
    return out


```

```python file=examples/diagnostics/vlc_diag.py tag=main
def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("file")
    ap.add_argument("--seconds", type=float, default=10)
    ap.add_argument("--hw", default="any")
    ap.add_argument("--log", default="error", choices=LEVELS.values())
    ap.add_argument("--component", default=".")
    ap.add_argument("--vout", default="dummy")
    ap.add_argument("--aout", default="adummy")
    a = ap.parse_args()
    inst = vlc.Instance(
        ["--no-video-title-show", f"--avcodec-hw={a.hw}", f"--vout={a.vout}", f"--aout={a.aout}"]
    )
    log = LogFilter(inst, a.log, a.component)
    player, media = inst.media_player_new(), inst.media_new_path(a.file)
    player.set_media(media)
    t0, events, done = time.monotonic(), [], threading.Event()

    def on_event(ev):  # VLC thread: record and leave, never call the player here
        events.append([round(time.monotonic() - t0, 3), str(ev.type).rpartition(".")[2]])
        if ev.type in (
            vlc.EventType.MediaPlayerEndReached,
            vlc.EventType.MediaPlayerEncounteredError,
        ):
            done.set()

    for name in ("Opening", "Playing", "Vout", "EndReached", "EncounteredError", "ESAdded"):
        player.event_manager().event_attach(
            getattr(vlc.EventType, "MediaPlayer" + name), on_event
        )

    rc = player.play()
    finished = done.wait(a.seconds)
    st = vlc.MediaStats()
    media.get_stats(st)
    tracks = [
        {"codec": t.codec.to_bytes(4, "little").decode(errors="replace"), "type": str(t.type)}
        for t in media.tracks_get() or []
    ]
    report = {
        "libvlc": vlc.libvlc_get_version().decode(),
        "started": rc == 0,
        "finished": finished,
        "state": str(player.get_state()),
        "events": events,
        "tracks": tracks,
        "decoder_evidence": log.decoder,
        "stats": {
            k: getattr(st, k)
            for k in (
                "decoded_video",
                "displayed_pictures",
                "lost_pictures",
                "decoded_audio",
                "played_abuffers",
                "lost_abuffers",
                "demux_corrupted",
                "demux_discontinuity",
            )
        },
        "log_counts": log.counts,
        "errors": log.errors[:10],
        "audio_outputs": audio_outputs(inst, player),
    }
    player.stop()
    player.release()
    print(json.dumps(report, indent=2))
    return 0 if st.decoded_video or st.decoded_audio else 1


```

```console
$ ./vlc_diag.py t.mp4 --seconds 6
  "libvlc": "3.0.24 Vetinari", "started": true, "finished": true, "state": "State.Ended",
  "events": [[0.023, "MediaPlayerOpening"], [1.246, "MediaPlayerPlaying"],
             [2.84, "MediaPlayerVout"], [5.889, "MediaPlayerEndReached"]],
  "decoder_evidence": ["avcodec: codec (h264) started",
                       "main: using video decoder module \"avcodec\""],
  "stats": {"decoded_video": 181, "displayed_pictures": 59, "lost_pictures": 0, ...},
```

> [!WARNING]
> The file has 90 pictures. LibVLC 3 reports 181 decoded and 59 displayed. The counters of LibVLC are updated at intervals, and some count blocks and not pictures. Use them for a trend (`lost_pictures` that grows), and never as an exact measurement.

An event callback runs in a thread of VLC. Calling `player.stop()` from it is a deadlock. Set a flag, and act in your own thread.

## Node.js: the PipeWire graph

A web or Electron application has no native access to PipeWire. The tools `pw-dump` and `pw-top` give the same data. `execFile` avoids the shell, and with it the injection of commands by a device name.

```javascript file=examples/diagnostics/pw_diag.mjs tag=error
class ToolError extends Error {}
async function tool(file, args, timeout = 5000) {
  try {                       // execFile: no shell, so no quoting problem and no injection
    const env = { ...process.env, LC_ALL: 'C' };
    const { stdout } = await run(file, args, { timeout, maxBuffer: 64 << 20, env });
    return stdout;
  } catch (e) {
    const why = e.code === 'ENOENT' ? 'command not installed'
      : e.killed ? 'timeout' : (e.stderr || e.message).trim();
    throw new ToolError(`${file}: ${why}`, { cause: e });
  }
}
```

```javascript file=examples/diagnostics/pw_diag.mjs tag=analyze
function analyze(objects) {
  const byType = (t) => objects.filter((o) => o.type === `PipeWire:Interface:${t}`);
  const prop = (o, k) => o.info?.props?.[k];
  const links = byType('Link').map((l) => ({
    from: l.info['output-node-id'], to: l.info['input-node-id'],
    state: l.info.state, error: l.info.error }));
  const nodes = byType('Node').filter((n) => prop(n, 'media.class')).map((n) => {
    const f = n.info.params?.Format?.[0];    // the negotiated format; empty when idle
    return { id: n.id, name: prop(n, 'node.name'), class: prop(n, 'media.class'),
             state: n.info.state, error: n.info.error ?? null, api: prop(n, 'device.api') ?? null,
             format: f ? `${f.format ?? f.mediaSubtype} ${f.rate ?? ''} Hz ${f.channels ?? ''} ch`
                       : null,
             latency: prop(n, 'node.latency') ?? null,
             links: links.filter((l) => l.from === n.id || l.to === n.id).length };
  });
  const devices = byType('Device').map((d) => ({
    id: d.id, name: prop(d, 'device.name'), api: prop(d, 'device.api'),
    path: prop(d, 'api.alsa.path') ?? prop(d, 'api.v4l2.path'),
    profile: d.info.params?.Profile?.[0]?.name ?? null,
    profiles: (d.info.params?.EnumProfile ?? [])
      .map((p) => p.name + (p.available === 'no' ? ' (unavailable)' : '')) }));
  return { nodes, devices, links };
}
function problems({ nodes, devices }) {
  const out = [];
  for (const n of nodes) {
    if (n.state === 'error') out.push(`${n.name}: error state: ${n.error}`);
    if (n.class.startsWith('Stream/') && n.links === 0)
      out.push(`${n.name}: stream without a link: no device matches`);
  }
  for (const d of devices)
    if (d.profile === 'off') out.push(`${d.name}: profile "off": the card is disabled`);
  if (!nodes.some((n) => n.class === 'Audio/Source')) out.push('no microphone node');
  return out;
}
```

```javascript file=examples/diagnostics/pw_diag.mjs tag=main
// "pw-top -b" prints blocks of lines. The first block has no measurements: use the last one.
async function timing() {
  const text = await tool('pw-top', ['-b', '-n', '3']);
  const block = text.split(/^S\s+ID/m).at(-1);
  return block.split('\n').slice(1).map((l) => l.trim().split(/\s+/))
    .filter((c) => /^\d+$/.test(c[1]))
    .map(([state, id, quantum, rate, wait, busy, , , errors]) =>
      ({ state, id: +id, quantum: +quantum, rate: +rate, wait, busy, xruns: +errors || 0 }));
}
const report = { host: 'HOST', problems: [] };
try {
  Object.assign(report, analyze(JSON.parse(await tool('pw-dump', []))));
  report.problems = problems(report);
  log('info', 'graph', 'collected',
      { nodes: report.nodes.length, devices: report.devices.length });
} catch (e) {
  log('error', 'pw-dump', e.message);
  report.problems.push(e.message);
}
report.timing = await timing().catch((e) => (log('warn', 'pw-top', e.message), []));
for (const t of report.timing.filter((x) => x.xruns))
  report.problems.push(`node ${t.id}: ${t.xruns} XRUN`);
for (const p of report.problems) log('warn', 'analysis', p);
const text = JSON.stringify(report, null, 2);
if (opt.json) await writeFile(opt.json, text); else console.log(text);
process.exitCode = report.nodes ? 0 : 1;
```

```console
$ node pw_diag.mjs
{"time":"...","level":"info","component":"graph","message":"collected","nodes":4,"devices":2}
  "problems": [],
  "nodes": [
    {"name": "alsa_output.platform-snd_aloop.0.analog-stereo", "class": "Audio/Sink",
     "state": "running", "format": "S32P 48000 Hz 2 ch", "links": 2},
```

The function `problems` is the valuable part. It turns data into sentences: "stream without a link: no device matches", "profile off: the card is disabled". Add a rule each time you solve a new case. [Chapter 35](../35-automated-diagnostics/README.md) develops this idea.

## Comparison of the six programs

| | C, GStreamer | C++, FFmpeg | Go, V4L2 | Rust, ALSA | Python, LibVLC | Node.js, PipeWire |
|---|---|---|---|---|---|---|
| Device enumeration | `GstDeviceMonitor` | `av_input_video_device_next` | `/dev/video*`, `QUERYCAP` | `snd_card_next` | `audio_output_device_list_get` | `pw-dump` |
| Capabilities | Current caps | `hwdevice_iterate_types`, and a real opening | `G_FMT` | Buffer and period | Tracks | Profiles, formats |
| State | `STATE_CHANGED` | Step of the error | Step of the error | `snd_pcm_state` | `get_state`, events | `info.state` |
| Statistics | Probes | Frames, times per frame | Sequence, errors | XRUN, frames | `media.get_stats` | Links, XRUN of `pw-top` |
| Latency | Query | Decoding time | Age of the frame | `avail_delay` | None | `node.latency`, quantum |
| Log | Log function, JSON | `av_log_set_callback` | `slog` | Error type | `log_set` | JSON on stderr |
| Filter | `GST_DEBUG`, `APP_LOG` | `FF_LOG` | `-v` | — | `--log`, `--component` | `--level` |
| Hardware status | Class of the factory | `get_format`, `hw_frames_ctx` | Not applicable | Not applicable | Log text | Not applicable |
| Hotplug | `hotplug_gst.cpp` | None in FFmpeg: udev | `ENODEV` | `-ENODEV` | None: udev | `hotplug_pipewire.mjs` |
| Report | JSON | JSON | JSON | JSON | JSON | JSON |

For DRM and libcamera, the programs of [Chapter 23](../23-video-device-enumeration/README.md) give the same kind of information. For libcamera, `logSetTarget(LoggingTargetFile)` and `logSetLevel("Camera", "DEBUG")` control the log from inside the program. For the use of a GPU by your own process, read `/proc/self/fdinfo/N` of the DRM descriptor: `drm-engine-video` counts the nanoseconds of the video engine. This value proves that the hardware works, for any library that uses this descriptor.

## Debugging the application itself

| Tool | Finds | Multimedia remark |
|---|---|---|
| `gdb -p PID`, then `thread apply all bt` | Deadlocks: who waits for whom | The names of the threads (`v4l2src0:src`) say which part of the pipeline |
| `coredumpctl gdb` | Reason of a crash | Install the debug symbols, or use `debuginfod` |
| AddressSanitizer | Overflows, use after free | Typical: ignored stride, buffer used after `unmap` |
| ThreadSanitizer | Data races | Many false reports from libraries without instrumentation |
| `valgrind` | Leaks | 20 times slower: not in real time; use a `fakesink` |
| `GST_TRACERS=leaks` | Objects that are not freed | Prints them at the end |
| `strace -f -e trace=ioctl,openat -p PID` | Which node, which ioctl, which error | The best tool for V4L2 and ALSA |
| `perf top -p PID` | Hot functions | A pixel conversion at the top means a wrong format |

```bash
strace -f -y -e trace=openat,ioctl ./app 2>&1 | grep -E '/dev/(video|snd|dri)' | grep ' = -1'
```

This line shows all the failed operations on the multimedia devices, without any change in the program. `EINVAL` on `VIDIOC_ENUM_FMT` is normal: it is the end of the list.

> [!CAUTION]
> A breakpoint in a streaming thread stops the thread, not the clock. The live source loses frames, the network peer leaves, and the behavior that you study is no longer the original one. For timing problems, use counters and traces, and not a debugger.

## Reports for support

| Include | Do not include |
|---|---|
| Versions: application, libraries, kernel, driver | Passwords in URLs, tokens |
| Device names, IDs, formats | Serial numbers, MAC addresses, host and user names |
| Selected decoder and encoder, evidence of hardware | Complete paths of private files |
| Counters, percentiles | Images or sound, without an explicit agreement |
| First error, last 200 lines of the log | The complete environment |

Offer the report in the interface ("Copy the diagnostic information"), show its content to the user before it is sent, and give the format a version number.

## Tests

`tests/diagnostics.vm.sh` compiles the six programs and runs them in the virtual machine, on `vivid`, `snd-aloop`, and a private PipeWire session. It also provokes a missing file, a missing GPU, and an XRUN. All eight checks passed. `ff_diag` was also run with VA-API and CUDA on the two GPUs of the laptop. The programs were not run with real cameras or microphones.

## Summary

- Build the diagnosis into the application: devices, state, counters, latency, errors, and hardware status, in one JSON report.
- Keep the first error with its domain, code, and origin. The others are consequences.
- A log callback runs in any thread. Count, copy, return.
- "Hardware requested" is not "hardware used". The proof is in the frame.
- Lost frames, slow camera, and old frames are three different problems. The sequence number, the interval, and the age tell them apart.
- Check the meaning of a time stamp before you publish a latency.
- Provoke each error once. A detector that has never fired proves nothing.
