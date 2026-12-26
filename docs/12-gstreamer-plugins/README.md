# Writing GStreamer Plug-ins

Write an element when your processing must live in a graph: it is then reusable from the shell, from all the languages, and inside `playbin3`. If the need is only to see or modify a few buffers, a pad probe or an `appsink` is shorter.

| Need | Best tool |
|---|---|
| Count, measure, change time stamps | Pad probe |
| Give pictures to another library | `appsink` |
| Produce frames from your program | `appsrc` |
| Reusable filter, encoder, protocol | Element |
| Fixed group of existing elements | A bin, with ghost pads |

## Choose a language and a base class

| | C | Rust | Python |
|---|---|---|---|
| Speed of the processing | Native | Native | Slow, except with numpy or a GPU library |
| Memory errors | Possible | Prevented by the compiler | None |
| Lines of our examples | 150 (`lumastat`) | 160 (`timebar`) | 45 (`pylevel`, audio) |
| Dependencies at run time | None | None: static | Interpreter, `gst-python` loader |
| Distribution | `.so` | `.so`, larger | A `.py` file |
| Official direction | Maintenance of the existing code | **Recommended for new plug-ins** | Prototypes, AI |

Do not start from `GstElement`. The base classes manage states, negotiation, threads, seeks, and locks, and these are the difficult parts.

```mermaid
---
title: Choose the base class
---
flowchart TB
  A{"What does the element do?"}:::net
  A -->|creates data| S["GstBaseSrc, GstPushSrc"]:::good
  A -->|consumes data| K["GstBaseSink, GstVideoSink, GstAudioSink"]:::good
  A -->|one input, one output| T{"Same number of buffers?"}:::net
  T -->|yes, raw video| V[GstVideoFilter]:::good
  T -->|yes, raw audio| AF[GstAudioFilter]:::good
  T -->|yes, other| B[GstBaseTransform]:::good
  T -->|no, codec| C["GstVideoEncoder, GstVideoDecoder, GstAudioEncoder, GstAudioDecoder"]:::good
  T -->|no, bytes to frames| P[GstBaseParse]:::good
  A -->|several inputs| G["GstAggregator, GstVideoAggregator, GstAudioAggregator"]:::good
  A -->|several outputs| E[GstElement with your pads]:::bad
```

| Class | You write | It gives |
|---|---|---|
| `GstPushSrc` | `create()` or `fill()` | Thread, live mode, time stamps, `num-buffers` |
| `GstBaseSink` | `render()`, `set_caps()` | Synchronization, preroll, QoS, latency |
| `GstBaseTransform` | `transform()` or `transform_ip()`, `transform_caps()` | Passthrough, buffer pool, negotiation |
| `GstVideoFilter` | `transform_frame()` or `transform_frame_ip()` | The same, with mapped `GstVideoFrame` and `GstVideoInfo` |
| `GstVideoDecoder` | `set_format()`, `handle_frame()` | Order, time stamps, errors, missing frames |
| `GstVideoEncoder` | `set_format()`, `handle_frame()`, `finish()` | Order, key frame requests |
| `GstAggregator` | `aggregate()` | One queue per input, deadline of live sources |
| `GstBaseParse` | `handle_frame()` | Synchronization, durations, seeks |

## A video analyzer in C

`lumastat` measures the mean brightness, posts a message when the picture becomes black or visible again, and can apply a gain. It works in place, on the formats whose first plane is an 8-bit luma, and its properties can change during the playback.

### Type and templates

```c file=examples/gstreamer/c/gstlumastat.c tag=type
#define GST_TYPE_LUMA_STAT (gst_luma_stat_get_type())
G_DECLARE_FINAL_TYPE(GstLumaStat, gst_luma_stat, GST, LUMA_STAT, GstVideoFilter)

struct _GstLumaStat {
    GstVideoFilter parent;      /* first field: a GstLumaStat is a GstVideoFilter */
    gdouble gain;               /* properties, protected by the object lock */
    guint threshold;
    gdouble mean;
    gboolean black;             /* used only by the streaming thread */
};

G_DEFINE_TYPE_WITH_CODE(GstLumaStat, gst_luma_stat, GST_TYPE_VIDEO_FILTER,
    GST_DEBUG_CATEGORY_INIT(lumastat_debug, "lumastat", 0, "Luma statistics"))
GST_ELEMENT_REGISTER_DEFINE(lumastat, "lumastat", GST_RANK_NONE, GST_TYPE_LUMA_STAT)

enum { PROP_0, PROP_GAIN, PROP_THRESHOLD, PROP_MEAN };

#define CAPS GST_VIDEO_CAPS_MAKE("{ I420, NV12, YV12, NV21, GRAY8 }")
static GstStaticPadTemplate sink_t =
    GST_STATIC_PAD_TEMPLATE("sink", GST_PAD_SINK, GST_PAD_ALWAYS, GST_STATIC_CAPS(CAPS));
static GstStaticPadTemplate src_t =
    GST_STATIC_PAD_TEMPLATE("src", GST_PAD_SRC, GST_PAD_ALWAYS, GST_STATIC_CAPS(CAPS));
```

`G_DEFINE_TYPE_WITH_CODE` creates the class in the object system. The pad templates are a promise: they must contain only what the code really supports. If you write `ANY`, the pipeline links, and then crashes with a format that you did not foresee.

### Class

```c file=examples/gstreamer/c/gstlumastat.c tag=class
static void gst_luma_stat_class_init(GstLumaStatClass *k)
{
    GObjectClass *o = G_OBJECT_CLASS(k);
    GstElementClass *e = GST_ELEMENT_CLASS(k);
    const GParamFlags rw = G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | GST_PARAM_CONTROLLABLE
                           | GST_PARAM_MUTABLE_PLAYING;

    o->set_property = set_property;
    o->get_property = get_property;
    g_object_class_install_property(o, PROP_GAIN, g_param_spec_double("gain", "Gain",
        "Gain applied to the luma", 0, 8, 1, rw));
    g_object_class_install_property(o, PROP_THRESHOLD, g_param_spec_uint("threshold",
        "Threshold", "Mean luma under which the picture is black", 0, 255, 20, rw));
    g_object_class_install_property(o, PROP_MEAN, g_param_spec_double("mean", "Mean",
        "Mean luma of the last frame", 0, 255, 0, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS));

    gst_element_class_set_static_metadata(e, "Luma statistics", "Filter/Analyzer/Video",
        "Measures the mean luma and detects black pictures", "Linux Multimedia Encyclopedia");
    gst_element_class_add_static_pad_template(e, &sink_t);
    gst_element_class_add_static_pad_template(e, &src_t);
    GST_BASE_TRANSFORM_CLASS(k)->start = start;
    GST_VIDEO_FILTER_CLASS(k)->transform_frame_ip = transform_frame_ip;
}

static void gst_luma_stat_init(GstLumaStat *s)
{
    s->gain = 1;
    s->threshold = 20;
}
```

- `GST_PARAM_MUTABLE_PLAYING` declares that the property can change at any time. Without it, users must suppose the contrary.
- `GST_PARAM_CONTROLLABLE` lets a controller animate it.
- The classification, `Filter/Analyzer/Video`, is used by autopluggers and by `gst-inspect-1.0 --types`. An encoder that uses a GPU contains the word `Hardware`.

### Properties

```c file=examples/gstreamer/c/gstlumastat.c tag=props
static void set_property(GObject *o, guint id, const GValue *v, GParamSpec *ps)
{
    GstLumaStat *s = GST_LUMA_STAT(o);

    GST_OBJECT_LOCK(s);         /* the application thread writes, the streaming thread reads */
    switch (id) {
    case PROP_GAIN: s->gain = g_value_get_double(v); break;
    case PROP_THRESHOLD: s->threshold = g_value_get_uint(v); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
    }
    GST_OBJECT_UNLOCK(s);
}

static void get_property(GObject *o, guint id, GValue *v, GParamSpec *ps)
{
    GstLumaStat *s = GST_LUMA_STAT(o);

    GST_OBJECT_LOCK(s);
    switch (id) {
    case PROP_GAIN: g_value_set_double(v, s->gain); break;
    case PROP_THRESHOLD: g_value_set_uint(v, s->threshold); break;
    case PROP_MEAN: g_value_set_double(v, s->mean); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(o, id, ps);
    }
    GST_OBJECT_UNLOCK(s);
}
```

The application writes the property in its thread while the streaming thread reads it. The lock protects the value. Copy the values at the beginning of the frame, release the lock, then work: never keep it during the processing.

```mermaid
---
title: Two threads share the settings of the element
---
flowchart LR
  A["Application thread: g_object_set"]:::user -->|lock, write, unlock| P["Settings: gain, threshold"]:::kernel
  P -->|lock, copy, unlock| S["Streaming thread: work on the frame"]:::hw
  S -->|lock, write, unlock| R["Result: mean"]:::kernel
  R -->|"g_object_get"| A
  S -->|"message luma-black"| B[Bus]:::good --> A
```

### Processing

```c file=examples/gstreamer/c/gstlumastat.c tag=work
/* In-place transformation: called in the streaming thread, with the frame already mapped. */
static GstFlowReturn transform_frame_ip(GstVideoFilter *f, GstVideoFrame *fr)
{
    GstLumaStat *s = GST_LUMA_STAT(f);
    const gint w = GST_VIDEO_FRAME_WIDTH(fr), h = GST_VIDEO_FRAME_HEIGHT(fr);
    const gint stride = GST_VIDEO_FRAME_PLANE_STRIDE(fr, 0);
    guint8 *y = GST_VIDEO_FRAME_PLANE_DATA(fr, 0);
    guint64 sum = 0;

    GST_OBJECT_LOCK(s);
    const gint gain = s->gain * 256 + 0.5;
    const guint limit = s->threshold;
    GST_OBJECT_UNLOCK(s);

    for (gint j = 0; j < h; j++, y += stride)
        for (gint i = 0; i < w; i++) {
            sum += y[i];
            if (gain != 256)
                y[i] = CLAMP((y[i] - 16) * gain / 256 + 16, 0, 255);
        }
    const gdouble mean = (gdouble)sum / ((guint64)w * h);
    const gboolean black = mean < limit;

    GST_OBJECT_LOCK(s);
    s->mean = mean;
    GST_OBJECT_UNLOCK(s);
    GST_LOG_OBJECT(s, "mean %.2f at %" GST_TIME_FORMAT, mean,
                   GST_TIME_ARGS(GST_BUFFER_PTS(fr->buffer)));
    if (black != s->black) {
        s->black = black;
        gst_element_post_message(GST_ELEMENT(s), gst_message_new_element(GST_OBJECT(s),
            gst_structure_new("luma-black", "active", G_TYPE_BOOLEAN, black,
                              "mean", G_TYPE_DOUBLE, mean,
                              "timestamp", G_TYPE_UINT64, GST_BUFFER_PTS(fr->buffer), NULL)));
    }
    return GST_FLOW_OK;
}

static gboolean start(GstBaseTransform *t)
{
    GST_LUMA_STAT(t)->black = FALSE;        /* a new run must not see the previous one */
    return TRUE;
}
```

| Decision | Method |
|---|---|
| Write in the picture? | With gain 1 the pixels are only read, but `transform_frame_ip` still asks for a writable buffer. An element that never writes calls `gst_base_transform_set_passthrough(t, TRUE)` and `transform_ip_on_passthrough` |
| Report a result to the application | Element message on the bus: rare events |
| Report a result to the next elements | A `GstMeta` attached to the buffer, for example `GstVideoRegionOfInterestMeta` or the analytics metadata |
| Report a fatal problem | `GST_ELEMENT_ERROR()`, then return `GST_FLOW_ERROR` |
| Drop a frame | Return `GST_BASE_TRANSFORM_FLOW_DROPPED` |
| Be late | Watch the QoS: `gst_base_transform_is_qos_enabled()` |

### Registration and build

```c file=examples/gstreamer/c/gstlumastat.c tag=plugin
static gboolean plugin_init(GstPlugin *p)
{
    return GST_ELEMENT_REGISTER(lumastat, p);
}

#define PACKAGE "lumastat"
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR, GST_VERSION_MINOR, lumastat, "Luma statistics",
                  plugin_init, "1.0", "LGPL", PACKAGE, "https://example.org/")
```

```bash
gcc -shared -fPIC -o libgstlumastat.so gstlumastat.c \
    $(pkg-config --cflags --libs gstreamer-video-1.0)
export GST_PLUGIN_PATH=$PWD
gst-inspect-1.0 lumastat
gst-launch-1.0 -m videotestsrc num-buffers=3 pattern=black ! lumastat ! fakesink
```

```text
Factory Details:
  Rank                     none (0)
  Long-name                Luma statistics
  Klass                    Filter/Analyzer/Video
Got message #25 from element "lumastat0" (element): luma-black, active=(boolean)true,
    mean=(double)16, timestamp=(guint64)0;
```

> [!IMPORTANT]
> The file name and the plug-in name must agree: `libgstlumastat.so` contains the plug-in `lumastat`. If they differ, the loader looks for the symbol `gst_plugin_lumastat_get_desc`, does not find it, and puts the file on the blacklist.

```mermaid
---
title: Calls of a GstVideoFilter during its life
---
sequenceDiagram
  participant A as Application
  participant B as GstBaseTransform
  participant E as Your element
  A->>B: state PAUSED
  B->>E: start
  Note over B: caps event
  B->>E: transform_caps, then set_info
  loop each buffer
    B->>B: make writable, map the frame
    B->>E: transform_frame_ip
    E-->>B: GST_FLOW_OK
    B->>B: unmap, push downstream
  end
  A->>B: state READY
  B->>E: stop
```

### Negotiation in a transform

If the output format differs from the input, the element must explain the relation in both directions. The base class calls these functions many times, also before any data exist.

| Function | Question | Example: a scaler |
|---|---|---|
| `transform_caps(direction, caps, filter)` | For these caps on one side, what is possible on the other side? | The same format, any width and height |
| `fixate_caps()` | Which value do you prefer? | Keep the aspect ratio |
| `set_info()` or `set_caps()` | The choice is made: prepare | Allocate the tables |
| `propose_allocation()` | Which memory do you offer upstream? | Pool, `GstVideoMeta` |
| `decide_allocation()` | Which memory will you use downstream? | The pool of the sink |

An error in `transform_caps()` often gives `not-negotiated` in another element. Test it with a caps filter on each side.

## The same kind of filter in Rust

`timebar` draws a bar whose length follows the running time. The structure is that of `gst-plugins-rs`, the official repository.

```text
rust/plugin/
  Cargo.toml        crate-type = ["cdylib"], name = "gsttimebar"
  build.rs          gst_plugin_version_helper::info()
  src/lib.rs        gst::plugin_define!, registration
  src/imp.rs        the implementation
```

### State

```rust file=examples/gstreamer/rust/plugin/src/imp.rs tag=state
#[derive(Debug, Clone, Copy)]
struct Settings {
    period: gst::ClockTime,
}

impl Default for Settings {
    fn default() -> Self {
        Settings { period: gst::ClockTime::from_seconds(10) }
    }
}

#[derive(Default)]
pub struct TimeBar {
    settings: Mutex<Settings>, // the compiler refuses an access without the lock
}

#[glib::object_subclass]
impl ObjectSubclass for TimeBar {
    const NAME: &'static str = "GstTimeBar";
    type Type = super::TimeBar;
    type ParentType = gst_video::VideoFilter;
}
```

The settings are inside a `Mutex`. In C, the lock is a convention. Here, the code cannot read the value without it.

### Properties

```rust file=examples/gstreamer/rust/plugin/src/imp.rs tag=props
impl ObjectImpl for TimeBar {
    fn properties() -> &'static [glib::ParamSpec] {
        static PROPS: LazyLock<Vec<glib::ParamSpec>> = LazyLock::new(|| {
            vec![glib::ParamSpecUInt64::builder("period")
                .nick("Period")
                .blurb("Running time of a full bar, in nanoseconds")
                .minimum(1)
                .default_value(Settings::default().period.nseconds())
                .mutable_playing()
                .build()]
        });
        PROPS.as_ref()
    }

    fn set_property(&self, _id: usize, value: &glib::Value, pspec: &glib::ParamSpec) {
        match pspec.name() {
            "period" => {
                let v = gst::ClockTime::from_nseconds(value.get().expect("type checked"));
                gst::info!(CAT, imp = self, "period is now {v}");
                self.settings.lock().unwrap().period = v;
            }
            _ => unimplemented!(),
        }
    }

    fn property(&self, _id: usize, pspec: &glib::ParamSpec) -> glib::Value {
        match pspec.name() {
            "period" => self.settings.lock().unwrap().period.nseconds().to_value(),
            _ => unimplemented!(),
        }
    }
}
```

### Element and processing

```rust file=examples/gstreamer/rust/plugin/src/imp.rs tag=element
impl ElementImpl for TimeBar {
    fn metadata() -> Option<&'static gst::subclass::ElementMetadata> {
        static META: LazyLock<gst::subclass::ElementMetadata> = LazyLock::new(|| {
            gst::subclass::ElementMetadata::new(
                "Time bar",
                "Filter/Effect/Video",
                "Draws a bar whose length follows the running time",
                "Linux Multimedia Encyclopedia",
            )
        });
        Some(&*META)
    }

    fn pad_templates() -> &'static [gst::PadTemplate] {
        static PADS: LazyLock<Vec<gst::PadTemplate>> = LazyLock::new(|| {
            let caps = gst_video::VideoCapsBuilder::new()
                .format_list([gst_video::VideoFormat::I420, gst_video::VideoFormat::Nv12])
                .build();
            [("sink", gst::PadDirection::Sink), ("src", gst::PadDirection::Src)]
                .map(|(n, d)| {
                    gst::PadTemplate::new(n, d, gst::PadPresence::Always, &caps).unwrap()
                })
                .into()
        });
        PADS.as_ref()
    }
}

impl BaseTransformImpl for TimeBar {
    const MODE: gst_base::subclass::BaseTransformMode =
        gst_base::subclass::BaseTransformMode::AlwaysInPlace;
    const PASSTHROUGH_ON_SAME_CAPS: bool = false;
    const TRANSFORM_IP_ON_PASSTHROUGH: bool = false;
}

impl VideoFilterImpl for TimeBar {
    fn transform_frame_ip(
        &self,
        frame: &mut gst_video::VideoFrameRef<&mut gst::BufferRef>,
    ) -> Result<gst::FlowSuccess, gst::FlowError> {
        let period = self.settings.lock().unwrap().period;
        let segment = self.obj().segment();
        let time = segment
            .downcast_ref::<gst::ClockTime>()
            .and_then(|s| s.to_running_time(frame.buffer().pts()))
            .unwrap_or(gst::ClockTime::ZERO);
        let (width, height) = (frame.width() as usize, frame.height() as usize);
        let ratio = (time.nseconds() % period.nseconds()) as f64 / period.nseconds() as f64;
        let filled = (width as f64 * ratio) as usize;
        let stride = frame.plane_stride()[0] as usize;
        let bar = (height / 20).max(1);
        let luma = frame.plane_data_mut(0).map_err(|_| gst::FlowError::Error)?;
        for row in luma.chunks_mut(stride).take(height).skip(height - bar) {
            row[..filled].fill(235);
            row[filled..width].fill(40);
        }
        Ok(gst::FlowSuccess::Ok)
    }
}
```

```bash
cd examples/gstreamer/rust && cargo build --release
GST_PLUGIN_PATH=target/release gst-launch-1.0 videotestsrc ! timebar period=5000000000 \
    ! videoconvert ! autovideosink
```

A panic in the processing does not stop the program: the macro catches it, posts an error on the bus, and the element refuses the next buffers. `cargo-c` builds a normal installation, with a `pkg-config` file. The laboratory checks the pixels of the last line: 235 on the left part of the bar and 40 on the right.

## An element in Python

The plug-in `python` loads `.py` files from the directory `python/` of each `GST_PLUGIN_PATH`. This element computes the audio level with numpy.

```python file=examples/gstreamer/python/plugins/python/pylevel.py
"""pylevel: an element written in Python. It measures the RMS level of an audio stream.

    GST_PLUGIN_PATH=examples/gstreamer/python/plugins \\
        gst-launch-1.0 -m audiotestsrc num-buffers=20 volume=0.1 ! pylevel ! fakesink
The file must be in a directory named "python" inside a directory of GST_PLUGIN_PATH."""
import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstBase", "1.0")
from gi.repository import GObject, Gst, GstBase  # noqa: E402
import numpy as np  # noqa: E402

CAPS = Gst.Caps.from_string("audio/x-raw,format=S16LE,layout=interleaved,rate=[1,max],"
                            "channels=[1,max]")


class PyLevel(GstBase.BaseTransform):
    __gstmetadata__ = ("Python level", "Filter/Analyzer/Audio", "RMS level of audio",
                       "Encyclopedia")
    __gsttemplates__ = (
        Gst.PadTemplate.new("sink", Gst.PadDirection.SINK, Gst.PadPresence.ALWAYS, CAPS),
        Gst.PadTemplate.new("src", Gst.PadDirection.SRC, Gst.PadPresence.ALWAYS, CAPS))
    interval = GObject.Property(type=int, default=10, minimum=1, maximum=10000,
                                nick="Interval", blurb="Buffers between two messages")

    def __init__(self):
        super().__init__()
        self.set_in_place(True)
        self.set_passthrough(True)          # read only: the buffer is not copied
        self.n, self.total = 0, 0.0

    def do_transform_ip(self, buf):
        with buf.map(Gst.MapFlags.READ) as m:
            x = np.frombuffer(m.data, dtype="<i2").astype(np.float32) / 32768
        self.n += 1
        self.total += float(np.mean(x * x))
        if self.n == self.interval:
            db = 10 * np.log10(max(self.total / self.n, 1e-12))
            s = Gst.Structure.new_empty("pylevel")
            s.set_value("rms", float(db))
            self.post_message(Gst.Message.new_element(self, s))
            self.n, self.total = 0, 0.0
        return Gst.FlowReturn.OK


GObject.type_register(PyLevel)
__gstelementfactory__ = ("pylevel", Gst.Rank.NONE, PyLevel)
```

```text
$ GST_PLUGIN_PATH=$PWD/python/plugins gst-launch-1.0 -m audiotestsrc volume=0.1 \
      ! pylevel ! fakesink
Got message #39 from element "pylevel+pylevel0" (element): pylevel,
    rms=(double)-23.01480610421843;
```

A sine of amplitude 0.1 has a level of -20 - 3.01 = -23.01 dB: the element is correct.

> [!NOTE]
> On Debian, the package `gstreamer1.0-python3-plugin-loader` opens `libpython3.13.so`, a name that only `libpython3-dev` installs. Without it, the loader is on the blacklist and `pylevel` "does not exist". Install the package, or create a symbolic link in a directory of `LD_LIBRARY_PATH`, then delete the registry. `gst-inspect-1.0 -b` shows the problem.

## A bin as an element

Many useful elements contain no processing: they group others. `gst_parse_bin_from_description("queue ! videoconvert ! x264enc tune=zerolatency ! h264parse", TRUE, &err)` gives a bin with ghost pads. For a registered element, derive from `GstBin`, create the children in the `init` function, add ghost pads, and forward the properties with `g_object_bind_property()` or the `GstChildProxy` interface.

| Reason to write a bin | Example |
|---|---|
| Hide the choice of the hardware | An `myencoder` that contains `vah264enc`, `nvh264enc`, or `x264enc` |
| Give one name to a policy | Bit rate, key frame distance, parser |
| Create the inputs on request | `encodebin2`, `rtpbin` |

## Hardware memory in an element

An element that receives `memory:VAMemory` or `memory:CUDAMemory` declares it in its template, obtains the **context** (the device) from its neighbors, and proposes a pool of the good type.

```mermaid
---
title: Sharing of a device between elements
---
sequenceDiagram
  participant D as Decoder
  participant F as Your filter
  participant A as Application or bin
  F->>D: query CONTEXT gst.va.display.handle
  D-->>F: the same VADisplay
  Note over F: if nobody answers
  F->>A: message NEED_CONTEXT
  A-->>F: gst_element_set_context
  Note over F: last choice: create one
  F->>A: message HAVE_CONTEXT
```

If two elements open two devices, the caps are compatible but the surfaces are not: the result is a copy or an error. The libraries `gstreamer-va-1.0`, `gstreamer-cuda-1.0`, and `gstreamer-gl-1.0` contain functions for these steps: `gst_va_ensure_element_data()`, `gst_cuda_ensure_element_context()`, `gst_gl_ensure_element_data()`.

For a filter on a GPU without all this work, try first `glshader` with a GLSL fragment shader, or `gleffects`.

## Test

| Tool | Use |
|---|---|
| `GstHarness` (`gstreamer-check-1.0`) | Unit test: push a buffer, pull the result, check the caps, without a pipeline |
| `gst-validate-1.0` | Runs a pipeline and verifies the rules: segments, time stamps, states |
| `videotestsrc`, `audiotestsrc` | Known signals: calculate the expected value |
| `videocodectestsink` | Checksum of the frames, for decoders |
| `GST_DEBUG=lumastat:6` | Your own category |
| `GST_TRACERS=leaks` with `GST_DEBUG=GST_TRACER:7` | Lost objects |
| `G_DEBUG=fatal-criticals` with gdb | Stops at the first wrong call |
| AddressSanitizer, ThreadSanitizer | Memory and data races. [Chapter 37](../37-application-debugging/README.md) |
| `gst-launch-1.0 ... ! identity drop-probability=0.1 ! ...` | Lost data |

Test at least: each format of the templates, an odd width such as 1366 (strides), a change of caps during the run, `EOS` before the first buffer, a seek with flush, the sequence `PLAYING`, `NULL`, `PLAYING`, and a property that changes during the playback.

## Distribution

- System directory: `$(pkg-config --variable=pluginsdir gstreamer-1.0)`.
- The declared license matters: a GPL plug-in in an LGPL pipeline has consequences for the application. Libraries such as x264 impose it.
- Keep the rank `NONE` during the tests. Give `PRIMARY` or more only when the element is at least as good as those that it will replace in every `playbin3` of the machine.
- The binary interface of GStreamer 1.x is stable: a plug-in compiled for 1.24 works with 1.28. The contrary is not guaranteed.
- `GST_PLUGIN_STATIC_DECLARE()` and `gst_plugin_register_static()` put the plug-in inside the application.

## Common errors

| Symptom | Cause |
|---|---|
| "No such element", the file is present | Blacklist: missing symbol, wrong name. `gst-inspect-1.0 ./libgstx.so` shows the reason |
| Works with 1280 pixels, wrong colors with 1366 | The width used in place of the stride |
| `gst_mini_object_unref: assertion failed` | Unref of a buffer that was already given to `gst_pad_push()` |
| Blocked when the pipeline stops | A wait that ignores `unlock()` and flushing |
| Correct once, wrong at the second playback | State not reset in `start()` |
| All the pipeline becomes slow | Copy of the picture: the element is not in place, or it asks for a writable buffer without reason |
| Late subtitles, sound not synchronized | Latency not declared: answer the `LATENCY` query |

## Summary

- Prefer a probe, `appsink`, or a bin when they are sufficient.
- Take the most specialized base class; write only the processing.
- The templates are a contract: declare the exact formats and memories.
- Protect the properties with the object lock, copy, then work.
- Post messages for the application, attach metadata for the next elements.
- For new plug-ins, Rust is the recommended language; Python is good for prototypes.
- Test the strides, the changes of caps, the flush, and the second start.
