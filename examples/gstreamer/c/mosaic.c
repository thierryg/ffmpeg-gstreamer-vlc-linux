/* mosaic.c: compositor and audiomixer with request pads, and an animation made by a controller.
 *   ./mosaic out.mkv */
#include <gst/controller/controller.h>
#include <gst/gst.h>

/* BOOK:pads */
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
/* BOOK:end */

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    GstElement *p = gst_parse_launch(
        "compositor name=mix background=black ! video/x-raw,format=I420,width=640,height=180"
        " ! x264enc ! h264parse ! mux. "
        "audiomixer name=amix ! audioconvert ! opusenc ! mux. "
        "audiotestsrc num-buffers=140 freq=440 volume=0.2 ! amix. "
        "audiotestsrc num-buffers=140 freq=660 volume=0.2 ! amix. "
        "matroskamux name=mux ! filesink name=out", NULL);
    GstElement *mix = gst_bin_get_by_name(GST_BIN(p), "mix");
    GstElement *out = gst_bin_get_by_name(GST_BIN(p), "out");
    g_object_set(out, "location", argc > 1 ? argv[1] : "mosaic.mkv", NULL);
    add_input(p, mix, 0, 0, 0);
    add_input(p, mix, 1, 320, 0);
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, 30 * GST_SECOND,
                                               GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    int rc = !m || GST_MESSAGE_TYPE(m) != GST_MESSAGE_EOS;
    if (m)
        gst_message_unref(m);
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(mix);
    gst_object_unref(out);
    gst_object_unref(p);
    g_print("%s\n", rc ? "failed" : "written");
    return rc;
}
