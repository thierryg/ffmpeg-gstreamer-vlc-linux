/* gst-hwprobe-c.c: choose the first H.264 encoder that really starts, hardware first.
 *   ./gst-hwprobe-c [OUT.mp4]     encodes 3 s with the winner; prints why the others lost */
#include <gst/gst.h>

typedef struct { const char *name, *launch; } Candidate;

/* BOOK:list */
static const Candidate list[] = {       /* same intent, different property names */
    { "vah264lpenc",  "vapostproc ! vah264lpenc bitrate=4000 rate-control=cbr key-int-max=60" },
    { "vah264enc",    "vapostproc ! vah264enc bitrate=4000 rate-control=cbr key-int-max=60" },
    { "nvh264enc",    "videoconvert ! nvh264enc bitrate=4000 rc-mode=cbr gop-size=60" },
    { "qsvh264enc",   "videoconvert ! qsvh264enc bitrate=4000 rate-control=cbr gop-size=60" },
    { "v4l2h264enc",  "videoconvert ! v4l2h264enc extra-controls=\"c,video_bitrate=4000000\"" },
    { "x264enc",      "videoconvert ! video/x-raw,format=I420 ! x264enc bitrate=4000"
                      " speed-preset=veryfast key-int-max=60" },
};
/* BOOK:end */

/* BOOK:try */
static gboolean run(const char *desc, GstClockTime limit, gchar **why)
{
    GError *err = NULL;
    GstElement *p = gst_parse_launch(desc, &err);
    if (err) {                              /* for example: no element "v4l2h264enc" */
        *why = g_strdup(err->message);
        g_clear_error(&err);
        gst_clear_object(&p);
        return FALSE;
    }
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, limit, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    gboolean ok = m && GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS;
    if (!ok && m) {
        gst_message_parse_error(m, &err, NULL);
        *why = g_strdup(err->message);
        g_clear_error(&err);
    } else if (!ok) {
        *why = g_strdup("timeout");
    }
    gst_clear_message(&m);
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return ok;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "out.mp4";

    gst_init(&argc, &argv);
    for (guint i = 0; i < G_N_ELEMENTS(list); i++) {
        gchar *why = NULL, *d = g_strdup_printf("videotestsrc num-buffers=5 ! video/x-raw,"
            "width=1920,height=1080,framerate=30/1 ! %s ! fakesink", list[i].launch);
        gboolean ok = run(d, 10 * GST_SECOND, &why);        /* the real size, a short time */
        g_free(d);
        g_print("%-12s %s\n", list[i].name, ok ? "works" : why);
        g_clear_pointer(&why, g_free);
        if (!ok)
            continue;
        d = g_strdup_printf("videotestsrc num-buffers=90 ! video/x-raw,width=1920,height=1080,"
            "framerate=30/1 ! %s ! h264parse ! mp4mux ! filesink location=%s", list[i].launch, out);
        gint64 t = g_get_monotonic_time();
        ok = run(d, 30 * GST_SECOND, &why);
        g_print("90 frames in %.2f s with %s\n", (g_get_monotonic_time() - t) / 1e6, list[i].name);
        g_free(d);
        g_free(why);
        return !ok;
    }
    return 1;
}
