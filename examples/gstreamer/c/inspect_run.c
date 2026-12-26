/* inspect_run.c: look inside a running pipeline: negotiated caps, memory type, time spent in each
 * element, queue levels, latency.
 *   ./inspect_run "videotestsrc num-buffers=200 ! videoconvert ! x264enc ! fakesink" */
#include <gst/gst.h>

typedef struct {
    gchar *name;            /* element:pad */
    gint64 last_in;         /* monotonic time of the last buffer on the sink pad, us */
    gint64 busy;            /* total time between the input and the next output, us */
    guint buffers;
    guint64 bytes;
    gchar *memory;
} PadStat;

static GPtrArray *stats;

/* BOOK:probe */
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
/* BOOK:end */

static void watch_pads(const GValue *v, gpointer unused)
{
    GstElement *e = g_value_get_object(v);
    if (GST_IS_BIN(e))
        return;
    for (GList *l = GST_ELEMENT_PADS(e); l; l = l->next) {
        PadStat *st = g_new0(PadStat, 1);
        st->name = g_strdup_printf("%s", GST_OBJECT_NAME(e));
        if (GST_PAD_IS_SRC(l->data))
            g_ptr_array_add(stats, st);
        gst_pad_add_probe(l->data, GST_PAD_PROBE_TYPE_BUFFER, on_buffer, st, NULL);
    }
}

/* BOOK:caps */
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
/* BOOK:end */

int main(int argc, char **argv)
{
    GError *err = NULL;

    gst_init(&argc, &argv);
    GstElement *p = gst_parse_launch(argc > 1 ? argv[1] : "videotestsrc num-buffers=200"
        " ! video/x-raw,width=1280,height=720 ! videoconvert ! x264enc tune=zerolatency"
        " ! h264parse ! fakesink", &err);
    if (!p) {
        g_printerr("%s\n", err->message);
        return 1;
    }
    stats = g_ptr_array_new();
    GstIterator *it = gst_bin_iterate_recurse(GST_BIN(p));
    gst_iterator_foreach(it, watch_pads, NULL);
    gst_iterator_free(it);

    gst_element_set_state(p, GST_STATE_PAUSED);
    if (gst_element_get_state(p, NULL, NULL, 10 * GST_SECOND) == GST_STATE_CHANGE_FAILURE)
        g_printerr("preroll failed\n");
    g_print("negotiated caps after preroll:\n");
    it = gst_bin_iterate_sorted(GST_BIN(p));
    gst_iterator_foreach(it, show_caps, NULL);
    gst_iterator_free(it);
    /* BOOK:latency */
    GstQuery *q = gst_query_new_latency();
    if (gst_element_query(p, q)) {
        gboolean live;
        GstClockTime min, max;
        gst_query_parse_latency(q, &live, &min, &max);
        g_print("latency: live=%d min=%" GST_TIME_FORMAT "\n", live, GST_TIME_ARGS(min));
    }
    gst_query_unref(q);
    /* BOOK:end */

    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, 60 * GST_SECOND,
                                               GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    int rc = !m || GST_MESSAGE_TYPE(m) != GST_MESSAGE_EOS;
    g_print("%-18s %8s %10s %12s  %s\n", "element", "buffers", "KB", "us/buffer", "memory");
    for (guint i = 0; i < stats->len; i++) {
        PadStat *s = stats->pdata[i];
        g_print("%-18s %8u %10" G_GUINT64_FORMAT " %12.0f  %s\n", s->name, s->buffers,
                s->bytes / 1024, s->buffers ? (double)s->busy / s->buffers : 0.0,
                s->memory ? s->memory : "-");
    }
    if (m)
        gst_message_unref(m);
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return rc;
}
