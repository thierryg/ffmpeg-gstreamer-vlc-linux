/* gstlumastat.c: a video filter. It measures the mean luma of each frame, posts a message when
 * the picture is black, and can apply a gain in place.
 *   GST_PLUGIN_PATH=bin gst-launch-1.0 -m videotestsrc pattern=black ! lumastat ! fakesink */
#include <gst/video/gstvideofilter.h>
#include <gst/video/video.h>

GST_DEBUG_CATEGORY_STATIC(lumastat_debug);
#define GST_CAT_DEFAULT lumastat_debug

/* BOOK:type */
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
/* BOOK:end */

/* BOOK:props */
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
/* BOOK:end */

/* BOOK:work */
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
/* BOOK:end */

/* BOOK:class */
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
/* BOOK:end */

/* BOOK:plugin */
static gboolean plugin_init(GstPlugin *p)
{
    return GST_ELEMENT_REGISTER(lumastat, p);
}

#define PACKAGE "lumastat"
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR, GST_VERSION_MINOR, lumastat, "Luma statistics",
                  plugin_init, "1.0", "LGPL", PACKAGE, "https://example.org/")
/* BOOK:end */
