/* play.c: complete life of a pipeline: parse, bus, state, position, seek, clean end.
 *   ./play "videotestsrc num-buffers=90 ! videoconvert ! fakesink sync=true"
 *   ./play "playbin3 uri=file:///tmp/demo.mp4" 2.0        (seek to 2 s when it plays) */
#include <gst/gst.h>
#include <stdlib.h>

typedef struct {
    GMainLoop *loop;
    GstElement *pipeline;
    double seek_to;             /* seconds, < 0: no seek */
    int status;
} App;

/* BOOK:bus */
static gboolean on_message(GstBus *bus, GstMessage *msg, gpointer data)
{
    App *a = data;

    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        GError *err = NULL;
        gchar *dbg = NULL;
        gst_message_parse_error(msg, &err, &dbg);
        g_printerr("ERROR from %s: %s\n  %s\n", GST_OBJECT_NAME(msg->src), err->message,
                   dbg ? dbg : "");
        g_clear_error(&err);
        g_free(dbg);
        a->status = 1;
        g_main_loop_quit(a->loop);
        break;
    }
    case GST_MESSAGE_WARNING: {
        GError *err = NULL;
        gst_message_parse_warning(msg, &err, NULL);
        g_printerr("WARNING from %s: %s\n", GST_OBJECT_NAME(msg->src), err->message);
        g_clear_error(&err);
        break;
    }
    case GST_MESSAGE_EOS:
        g_print("end of stream\n");
        g_main_loop_quit(a->loop);
        break;
    case GST_MESSAGE_LATENCY:           /* an element changed its latency: distribute it again */
        gst_bin_recalculate_latency(GST_BIN(a->pipeline));
        break;
    case GST_MESSAGE_STATE_CHANGED:
        if (msg->src == GST_OBJECT(a->pipeline)) {      /* ignore the elements */
            GstState old, cur, pending;
            gst_message_parse_state_changed(msg, &old, &cur, &pending);
            g_print("state: %s -> %s\n", gst_element_state_get_name(old),
                    gst_element_state_get_name(cur));
            if (cur == GST_STATE_PLAYING && a->seek_to >= 0) {
                gst_element_seek_simple(a->pipeline, GST_FORMAT_TIME,
                                        GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE,
                                        (gint64)(a->seek_to * GST_SECOND));
                a->seek_to = -1;
            }
        }
        break;
    default:
        break;
    }
    return G_SOURCE_CONTINUE;
}
/* BOOK:end */

static gboolean show_position(gpointer data)
{
    App *a = data;
    gint64 pos, dur;

    if (gst_element_query_position(a->pipeline, GST_FORMAT_TIME, &pos)) {
        if (!gst_element_query_duration(a->pipeline, GST_FORMAT_TIME, &dur))
            dur = GST_CLOCK_TIME_NONE;
        g_print("position %" GST_TIME_FORMAT " / %" GST_TIME_FORMAT "\n",
                GST_TIME_ARGS(pos), GST_TIME_ARGS(dur));
    }
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv)
{
    App a = { .seek_to = -1 };
    GError *err = NULL;

    gst_init(&argc, &argv);
    if (argc < 2) {
        g_printerr("usage: %s PIPELINE [SEEK_SECONDS]\n", argv[0]);
        return 2;
    }
    if (argc > 2)
        a.seek_to = atof(argv[2]);

    /* BOOK:main */
    a.pipeline = gst_parse_launch(argv[1], &err);
    if (!a.pipeline) {
        g_printerr("cannot build the pipeline: %s\n", err->message);
        g_clear_error(&err);
        return 1;
    }
    g_clear_error(&err);                    /* a warning can accompany a valid pipeline */
    if (!GST_IS_PIPELINE(a.pipeline)) {     /* a description with one element gives an element */
        GstElement *p = gst_pipeline_new(NULL);
        gst_bin_add(GST_BIN(p), a.pipeline);
        a.pipeline = p;
    }
    a.loop = g_main_loop_new(NULL, FALSE);
    GstBus *bus = gst_element_get_bus(a.pipeline);
    guint watch = gst_bus_add_watch(bus, on_message, &a);
    guint timer = g_timeout_add(500, show_position, &a);

    if (gst_element_set_state(a.pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
        a.status = 1;                       /* the reason is an ERROR message on the bus */
    g_main_loop_run(a.loop);

    gst_element_set_state(a.pipeline, GST_STATE_NULL);      /* always before the last unref */
    g_source_remove(timer);
    g_source_remove(watch);
    gst_object_unref(bus);
    gst_object_unref(a.pipeline);
    g_main_loop_unref(a.loop);
    /* BOOK:end */
    return a.status;
}
