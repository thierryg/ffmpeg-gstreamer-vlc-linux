/* record_branch.c: add and remove a recording branch while the pipeline plays.
 *   live source ! tee ! queue ! fakesink          (the preview, never interrupted)
 *                  tee ! queue ! x264enc ! mp4mux ! filesink     (added after 1 s, removed after 3 s)
 * The file is valid because only the branch receives the end of stream. */
#include <gst/gst.h>

typedef struct {
    GMainLoop *loop;
    GstElement *pipe, *tee, *bin;
    GstPad *teepad;
    const char *file;
    int preview, rc;
} App;

static GstPadProbeReturn count(GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
    ((App *)data)->preview++;
    return GST_PAD_PROBE_OK;
}

/* BOOK:start */
static gboolean start_recording(gpointer data)
{
    App *a = data;
    GError *err = NULL;

    a->bin = gst_parse_bin_from_description(
        "queue name=q ! videoconvert ! x264enc tune=zerolatency speed-preset=ultrafast"
        " key-int-max=30 ! h264parse ! mp4mux ! filesink name=f async=false", TRUE, &err);
    GstElement *f = gst_bin_get_by_name(GST_BIN(a->bin), "f");
    g_object_set(f, "location", a->file, NULL);
    gst_object_unref(f);
    g_object_set(a->bin, "message-forward", TRUE, NULL);    /* tells when the branch is at EOS */

    gst_bin_add(GST_BIN(a->pipe), a->bin);
    gst_element_sync_state_with_parent(a->bin);             /* ready BEFORE it receives data */
    a->teepad = gst_element_request_pad_simple(a->tee, "src_%u");
    GstPad *sink = gst_element_get_static_pad(a->bin, "sink");
    GstPadLinkReturn r = gst_pad_link(a->teepad, sink);
    gst_object_unref(sink);
    g_print("recording started: %s\n", gst_pad_link_get_name(r));
    return G_SOURCE_REMOVE;
}
/* BOOK:end */

/* BOOK:stop */
/* Called when no buffer passes through the pad: it is safe to unlink. */
static GstPadProbeReturn on_blocked(GstPad *teepad, GstPadProbeInfo *info, gpointer data)
{
    App *a = data;
    GstPad *sink = gst_element_get_static_pad(a->bin, "sink");

    gst_pad_unlink(teepad, sink);
    gst_pad_send_event(sink, gst_event_new_eos());      /* only for this branch */
    gst_object_unref(sink);
    return GST_PAD_PROBE_REMOVE;
}

static gboolean stop_recording(gpointer data)
{
    App *a = data;
    gst_pad_add_probe(a->teepad, GST_PAD_PROBE_TYPE_IDLE, on_blocked, a, NULL);
    return G_SOURCE_REMOVE;
}

/* The bin forwards the EOS message of filesink: the index of the file is written. */
static void branch_done(App *a)
{
    gst_element_set_state(a->bin, GST_STATE_NULL);
    gst_bin_remove(GST_BIN(a->pipe), a->bin);           /* drops the last reference */
    gst_element_release_request_pad(a->tee, a->teepad);
    gst_object_unref(a->teepad);
    a->bin = NULL;
    g_print("recording finished, the preview continues\n");
}
/* BOOK:end */

static gboolean quit(gpointer data)
{
    g_main_loop_quit(((App *)data)->loop);
    return G_SOURCE_REMOVE;
}

static gboolean on_message(GstBus *bus, GstMessage *m, gpointer data)
{
    App *a = data;

    if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ELEMENT
            && gst_message_has_name(m, "GstBinForwarded") && a->bin) {
        GstMessage *in = NULL;
        gst_structure_get(gst_message_get_structure(m), "message", GST_TYPE_MESSAGE, &in, NULL);
        if (in && GST_MESSAGE_TYPE(in) == GST_MESSAGE_EOS)
            branch_done(a);
        if (in)
            gst_message_unref(in);
    } else if (GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gst_message_parse_error(m, &e, NULL);
        g_printerr("%s: %s\n", GST_OBJECT_NAME(m->src), e->message);
        g_clear_error(&e);
        a->rc = 1;
        g_main_loop_quit(a->loop);
    }
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv)
{
    App a = { .file = argc > 1 ? argv[1] : "record.mp4" };

    gst_init(&argc, &argv);
    a.loop = g_main_loop_new(NULL, FALSE);
    a.pipe = gst_parse_launch("videotestsrc is-live=true ! video/x-raw,format=I420,width=640,height=360,"
                              "framerate=30/1 ! tee name=t ! queue ! fakesink name=preview"
                              " sync=true", NULL);
    a.tee = gst_bin_get_by_name(GST_BIN(a.pipe), "t");
    GstElement *pv = gst_bin_get_by_name(GST_BIN(a.pipe), "preview");
    GstPad *pad = gst_element_get_static_pad(pv, "sink");
    gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, count, &a, NULL);
    GstBus *bus = gst_element_get_bus(a.pipe);
    gst_bus_add_watch(bus, on_message, &a);
    g_timeout_add(1000, start_recording, &a);
    g_timeout_add(3000, stop_recording, &a);
    g_timeout_add(4000, quit, &a);
    gst_element_set_state(a.pipe, GST_STATE_PLAYING);
    g_main_loop_run(a.loop);
    g_print("preview received %d frames in 4 s\n", a.preview);
    if (a.preview < 110 || a.bin)
        a.rc = 1;
    gst_element_set_state(a.pipe, GST_STATE_NULL);
    gst_object_unref(pad);
    gst_object_unref(pv);
    gst_object_unref(a.tee);
    gst_object_unref(bus);
    gst_object_unref(a.pipe);
    return a.rc;
}
