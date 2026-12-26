/* gst_diag.c: introspection inside a GStreamer application, with a JSON report.
 * Build: gcc -O2 -Wall -o gst_diag gst_diag.c
 *            $(pkg-config --cflags --libs gstreamer-1.0)
 * Usage: ./gst_diag "PIPELINE" [REPORT.json]
 *        APP_LOG=0..7 selects the severity of our own log */
#include <gst/gst.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* BOOK:stats */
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
/* BOOK:end */

/* BOOK:elements */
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
/* BOOK:end */

/* BOOK:log */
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
/* BOOK:end */

/* BOOK:report */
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
/* BOOK:end */

/* BOOK:bus */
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
/* BOOK:end */
