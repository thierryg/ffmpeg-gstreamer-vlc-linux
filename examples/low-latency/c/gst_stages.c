/* gst_stages.c: where does the time go? Measures the residence time of each frame in each element
 * of a GStreamer pipeline, the level of the queues, and the declared latency.
 *   gst_stages 'PIPELINE'       (elements are discovered automatically; stops at end of stream)
 * Build: gcc -O2 -Wall gst_stages.c -o gst_stages $(pkg-config --cflags --libs gstreamer-1.0) */
#include <gst/gst.h>
#include <stdlib.h>

typedef struct {
    gchar *name;
    GstElement *e;
    GHashTable *in;              /* PTS -> time of entry */
    GArray *ms;                  /* residence times */
    guint max_level;
    GMutex lock;
} Stage;

/* BOOK:probe */
static GstPadProbeReturn on_in(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    Stage *s = data;
    gint64 pts = (gint64)GST_BUFFER_PTS(GST_PAD_PROBE_INFO_BUFFER(info));
    g_mutex_lock(&s->lock);
    if (!g_hash_table_contains(s->in, &pts))         /* first buffer of this picture */
        g_hash_table_insert(s->in, g_memdup2(&pts, sizeof pts),
                            GSIZE_TO_POINTER((gsize)g_get_monotonic_time()));
    g_mutex_unlock(&s->lock);
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(s->e), "current-level-buffers")) {
        guint level;
        g_object_get(s->e, "current-level-buffers", &level, NULL);
        s->max_level = MAX(s->max_level, level);
    }
    return GST_PAD_PROBE_OK;
}

static GstPadProbeReturn on_out(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    Stage *s = data;
    gint64 now = g_get_monotonic_time();
    gint64 pts = (gint64)GST_BUFFER_PTS(GST_PAD_PROBE_INFO_BUFFER(info));
    g_mutex_lock(&s->lock);
    gpointer t = g_hash_table_lookup(s->in, &pts);
    if (!t) {                  /* the element rewrites time stamps (x264enc): oldest frame */
        GHashTableIter it;
        gpointer k, v;
        g_hash_table_iter_init(&it, s->in);
        while (g_hash_table_iter_next(&it, &k, &v))
            if (!t || *(gint64 *)k < pts) { pts = *(gint64 *)k; t = v; }
    }
    if (t) {
        gdouble ms = (now - (gint64)GPOINTER_TO_SIZE(t)) / 1000.0;
        g_array_append_val(s->ms, ms);
        g_hash_table_remove(s->in, &pts);
    }
    g_mutex_unlock(&s->lock);
    return GST_PAD_PROBE_OK;
}
/* BOOK:end */

static gint cmp(gconstpointer a, gconstpointer b)
{
    gdouble x = *(const gdouble *)a, y = *(const gdouble *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
    GError *err = NULL;
    gst_init(&argc, &argv);
    GstElement *p = argc > 1 ? gst_parse_launch(argv[1], &err) : NULL;
    if (!p || err) { g_printerr("%s\n", err ? err->message : "usage: gst_stages PIPELINE"); return 2; }

    GPtrArray *stages = g_ptr_array_new();
    GstIterator *it = gst_bin_iterate_sorted(GST_BIN(p));        /* from the sinks to the sources */
    GValue v = G_VALUE_INIT;
    while (gst_iterator_next(it, &v) == GST_ITERATOR_OK) {
        GstElement *e = g_value_get_object(&v);
        GstPad *in = gst_element_get_static_pad(e, "sink"), *out = gst_element_get_static_pad(e, "src");
        if (in && out) {
            Stage *s = g_new0(Stage, 1);
            s->name = gst_element_get_name(e);
            s->e = e;
            s->in = g_hash_table_new_full(g_int64_hash, g_int64_equal, g_free, NULL);
            s->ms = g_array_new(FALSE, FALSE, sizeof(gdouble));
            gst_pad_add_probe(in, GST_PAD_PROBE_TYPE_BUFFER, on_in, s, NULL);
            gst_pad_add_probe(out, GST_PAD_PROBE_TYPE_BUFFER, on_out, s, NULL);
            g_ptr_array_insert(stages, 0, s);
        }
        if (in) gst_object_unref(in);
        if (out) gst_object_unref(out);
        g_value_reset(&v);
    }
    gst_iterator_free(it);

    gst_element_set_state(p, GST_STATE_PLAYING);
    gst_element_get_state(p, NULL, NULL, 5 * GST_SECOND);
    /* BOOK:query */
    GstQuery *q = gst_query_new_latency();
    if (gst_element_query(p, q)) {
        gboolean live;
        GstClockTime min, max;
        gst_query_parse_latency(q, &live, &min, &max);
        g_print("declared latency: live=%d min=%.1f ms max=%s\n", live, min / 1e6,
                GST_CLOCK_TIME_IS_VALID(max) ? "limited" : "unlimited");
    }
    gst_query_unref(q);
    /* BOOK:end */

    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, GST_CLOCK_TIME_NONE,
                                               GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    int rc = GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR;
    if (rc) { gst_message_parse_error(m, &err, NULL); g_printerr("%s\n", err->message); }
    g_print("%-18s %7s %8s %8s %8s %6s\n", "element", "frames", "p50 ms", "p95 ms", "max ms", "queue");
    for (guint i = 0; i < stages->len; i++) {
        Stage *s = stages->pdata[i];
        guint n = s->ms->len;
        if (!n) { g_print("%-18s   (no frame)\n", s->name); continue; }
        g_array_sort(s->ms, cmp);
        gdouble *d = (gdouble *)s->ms->data;
        g_print("%-18s %7u %8.2f %8.2f %8.2f", s->name, n, d[n / 2], d[(guint)((n - 1) * .95)], d[n - 1]);
        if (s->max_level) g_print(" %6u", s->max_level);
        g_print("\n");
    }
    gst_message_unref(m);
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return rc;
}
