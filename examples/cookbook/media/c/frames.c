/* frames URI OUT.mkv: appsink -> negative of the luma plane -> appsrc. OUT "-": no encoder. */
#include <gst/app/app.h>
#include <gst/gst.h>

static int failed(GstElement *p)                           /* prints the error of a pipeline */
{
    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR);
    GError *e = NULL;
    gst_object_unref(bus);
    if (!m)
        return 0;
    gst_message_parse_error(m, &e, NULL);
    g_printerr("%s: %s\n", GST_OBJECT_NAME(m->src), e->message);
    g_error_free(e);
    gst_message_unref(m);
    return 1;
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc != 3)
        return g_printerr("usage: frames URI OUT.mkv\n"), 2;
    GstElement *a = gst_parse_launch("uridecodebin3 name=file ! videoconvert"
        " ! video/x-raw,format=I420 ! appsink name=in sync=false max-buffers=4", NULL);
    GstElement *b = gst_parse_launch(g_str_equal(argv[2], "-")
        ? "appsrc name=out format=time block=true max-buffers=4 ! fakesink name=file"
        : "appsrc name=out format=time block=true max-buffers=4 ! x264enc speed-preset=ultrafast"
          " ! h264parse ! matroskamux ! filesink name=file", NULL);
    GstElement *f = gst_bin_get_by_name(GST_BIN(a), "file"),
               *g = gst_bin_get_by_name(GST_BIN(b), "file");
    g_object_set(f, "uri", argv[1], NULL);
    if (!g_str_equal(argv[2], "-"))
        g_object_set(g, "location", argv[2], NULL);
    GstAppSink *in = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(a), "in"));
    GstAppSrc *out = GST_APP_SRC(gst_bin_get_by_name(GST_BIN(b), "out"));
    gst_element_set_state(a, GST_STATE_PLAYING);
    gst_element_set_state(b, GST_STATE_PLAYING);
    gint64 t0 = g_get_monotonic_time();
    int n = 0, bad = 0;
    /* BOOK:loop */
    while (!bad) {
        GstSample *s = gst_app_sink_try_pull_sample(in, 100 * GST_MSECOND);
        if (!s) {                                           /* end, error, or a slow source */
            if (gst_app_sink_is_eos(in))
                break;
            bad = failed(a);                                /* then EOS never arrives */
            continue;
        }
        gint w = 0, h = 0;
        GstCaps *caps = gst_sample_get_caps(s);
        GstStructure *st = gst_caps_get_structure(caps, 0);
        gst_structure_get_int(st, "width", &w), gst_structure_get_int(st, "height", &h);
        gst_app_src_set_caps(out, caps);                    /* no effect when it is equal */

        GstBuffer *buf = gst_buffer_ref(gst_sample_get_buffer(s));
        gst_sample_unref(s);                                /* now we are the only owner */
        buf = gst_buffer_make_writable(buf);                /* copies only if it is shared */
        GstMapInfo m;
        if (!gst_buffer_map(buf, &m, GST_MAP_READWRITE))
            return g_printerr("memory not accessible\n"), 1;
        for (gsize i = 0; i < (gsize)w * h; i++)            /* I420: the luma plane is first */
            m.data[i] = 255 - m.data[i];
        gst_buffer_unmap(buf, &m);
        if (gst_app_src_push_buffer(out, buf) != GST_FLOW_OK)       /* takes the ownership */
            break;
        n++;
    }
    gst_app_src_end_of_stream(out);
    /* BOOK:end */
    GstBus *bus = gst_element_get_bus(b);
    if (!bad) {
        GstMessage *m = gst_bus_timed_pop_filtered(bus, 10 * GST_SECOND,
                                                   GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
        bad = !m || GST_MESSAGE_TYPE(m) != GST_MESSAGE_EOS;
        if (m)
            gst_message_unref(m);
    }
    double t = (double)(g_get_monotonic_time() - t0) / 1e6;
    if (!bad)
        g_print("%d frames, %.0f frames/s\n", n, n / t);
    gst_element_set_state(a, GST_STATE_NULL), gst_element_set_state(b, GST_STATE_NULL);
    gst_object_unref(in), gst_object_unref(out), gst_object_unref(f), gst_object_unref(g);
    gst_object_unref(bus), gst_object_unref(a), gst_object_unref(b);
    return bad;
}
