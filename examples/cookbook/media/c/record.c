/* record URI OUT.flac [LIMIT]: records at real speed. Ctrl-C or LIMIT stops cleanly. */
#include <glib-unix.h>
#include <gst/gst.h>

typedef struct { GMainLoop *loop; GstElement *pipeline; int status; } App;

/* BOOK:bus */
static gboolean stop(gpointer data)                    /* Ctrl-C or time limit */
{
    App *a = data;
    g_print("stop: end of stream sent\n");
    gst_element_send_event(a->pipeline, gst_event_new_eos());   /* do not quit here */
    return G_SOURCE_REMOVE;                            /* a second Ctrl-C kills the program */
}

static gboolean on_message(GstBus *bus, GstMessage *m, gpointer data)
{
    (void)bus;
    App *a = data;
    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_TAG) {
        GstTagList *tags = NULL;
        gchar *title = NULL;
        gst_message_parse_tag(m, &tags);
        if (gst_tag_list_get_string(tags, GST_TAG_TITLE, &title))
            g_print("title: %s\n", title);
        g_free(title);
        gst_tag_list_unref(tags);
    } else if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gchar *debug = NULL;
        gst_message_parse_error(m, &e, &debug);
        g_printerr("%s: %s\n  %s\n", GST_OBJECT_NAME(m->src), e->message, debug ? debug : "");
        g_error_free(e);
        g_free(debug);
        a->status = 1;
        g_main_loop_quit(a->loop);
    } else if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_EOS) {
        g_main_loop_quit(a->loop);                     /* all the sinks have finished */
    }
    return G_SOURCE_CONTINUE;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 3)
        return g_printerr("usage: record URI OUT.flac [LIMIT]\n"), 2;
    App a = { .loop = g_main_loop_new(NULL, FALSE) };
    a.pipeline = gst_parse_launch("uridecodebin3 name=in ! audioconvert ! clocksync"
                                  " ! flacenc ! filesink name=out", NULL);
    if (!a.pipeline)
        return g_printerr("an element is missing\n"), 1;
    GstElement *in = gst_bin_get_by_name(GST_BIN(a.pipeline), "in"),
               *out = gst_bin_get_by_name(GST_BIN(a.pipeline), "out");
    g_object_set(in, "uri", argv[1], NULL);            /* not in the string: no escaping */
    g_object_set(out, "location", argv[2], NULL);
    gst_object_unref(in), gst_object_unref(out);
    GstBus *bus = gst_element_get_bus(a.pipeline);
    gst_bus_add_watch(bus, on_message, &a);
    g_unix_signal_add(SIGINT, stop, &a);
    if (argc > 3)
        g_timeout_add((guint)(g_ascii_strtod(argv[3], NULL) * 1000), stop, &a);
    gst_element_set_state(a.pipeline, GST_STATE_PLAYING);
    g_main_loop_run(a.loop);
    gst_element_set_state(a.pipeline, GST_STATE_NULL);
    gst_bus_remove_watch(bus);
    gst_object_unref(bus), gst_object_unref(a.pipeline), g_main_loop_unref(a.loop);
    return a.status;
}
