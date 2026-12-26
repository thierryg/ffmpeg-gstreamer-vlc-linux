/* transcode.c: a graph built by hand, with dynamic pads and an encodebin profile.
 *   ./transcode file:///tmp/in.mkv /tmp/out.mp4
 * uridecodebin3 creates one pad per stream; each one is linked to a pad of encodebin2. The pads of
 * encodebin2 are requested BEFORE the start: a multiplexer refuses new streams once it has written
 * its header, and the audio pad often appears earlier than the video pad. */
#include <gst/gst.h>
#include <gst/pbutils/pbutils.h>

typedef struct { GstElement *pipe, *enc; GstPad *video, *audio; int linked; } App;

/* BOOK:profile */
static GstEncodingProfile *mp4_profile(void)
{
    GstCaps *c = gst_caps_from_string("video/quicktime,variant=iso");
    GstEncodingContainerProfile *cont = gst_encoding_container_profile_new("mp4", NULL, c, NULL);
    gst_caps_unref(c);

    c = gst_caps_from_string("video/x-h264,profile=high");
    GstCaps *restrict_raw = gst_caps_from_string(
        "video/x-raw,format=I420,width=(int)[1,1280],height=(int)[1,720]");
    gst_encoding_container_profile_add_profile(cont, GST_ENCODING_PROFILE(
        gst_encoding_video_profile_new(c, NULL, restrict_raw, 0)));     /* 0: any number */
    gst_caps_unref(c);
    gst_caps_unref(restrict_raw);

    c = gst_caps_from_string("audio/mpeg,mpegversion=4");
    gst_encoding_container_profile_add_profile(cont, GST_ENCODING_PROFILE(
        gst_encoding_audio_profile_new(c, NULL, NULL, 0)));
    gst_caps_unref(c);
    return GST_ENCODING_PROFILE(cont);
}
/* BOOK:end */

/* BOOK:dynamic */
/* A queue in front of each encoder input gives each stream its own thread. */
static GstPad *add_input(App *a, const char *template)
{
    GstElement *q = gst_element_factory_make("queue", NULL);
    gst_bin_add(GST_BIN(a->pipe), q);
    GstPad *enc = gst_element_request_pad_simple(a->enc, template);
    GstPad *out = gst_element_get_static_pad(q, "src");
    if (!enc || gst_pad_link(out, enc) != GST_PAD_LINK_OK)
        g_printerr("the profile cannot accept %s\n", template);
    gst_clear_object(&enc);
    gst_object_unref(out);
    return gst_element_get_static_pad(q, "sink");
}

static void on_pad_added(GstElement *dec, GstPad *src, gpointer data)
{
    App *a = data;
    GstCaps *caps = gst_pad_query_caps(src, NULL);
    const gchar *name = gst_structure_get_name(gst_caps_get_structure(caps, 0));
    GstPad *sink = g_str_has_prefix(name, "video/") ? a->video
                 : g_str_has_prefix(name, "audio/") ? a->audio : NULL;

    if (sink && !gst_pad_is_linked(sink)) {         /* the first stream of each type */
        GstPadLinkReturn r = gst_pad_link(src, sink);
        g_print("%s (%s): %s\n", GST_PAD_NAME(src), name, gst_pad_link_get_name(r));
        g_atomic_int_add(&a->linked, r == GST_PAD_LINK_OK);
    } else {
        g_print("%s (%s): ignored\n", GST_PAD_NAME(src), name);
    }
    gst_caps_unref(caps);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    App a = { 0 };

    gst_init(&argc, &argv);
    if (argc != 3) {
        g_printerr("usage: %s INPUT_URI OUTPUT.mp4\n", argv[0]);
        return 2;
    }
    a.pipe = gst_pipeline_new("transcode");
    GstElement *dec = gst_element_factory_make("uridecodebin3", "dec");
    a.enc = gst_element_factory_make("encodebin2", "enc");
    GstElement *sink = gst_element_factory_make("filesink", "sink");
    if (!dec || !a.enc || !sink) {
        g_printerr("a plug-in is missing: gst-inspect-1.0 encodebin2 uridecodebin3\n");
        return 1;
    }
    GstEncodingProfile *prof = mp4_profile();
    g_object_set(dec, "uri", argv[1], NULL);
    g_object_set(a.enc, "profile", prof, NULL);
    gst_encoding_profile_unref(prof);
    g_object_set(sink, "location", argv[2], NULL);
    gst_bin_add_many(GST_BIN(a.pipe), dec, a.enc, sink, NULL);
    gst_element_link(a.enc, sink);

    /* BOOK:discover */
    GstDiscoverer *d = gst_discoverer_new(10 * GST_SECOND, NULL);
    GstDiscovererInfo *info = gst_discoverer_discover_uri(d, argv[1], NULL);
    GList *vs = info ? gst_discoverer_info_get_video_streams(info) : NULL;
    GList *as = info ? gst_discoverer_info_get_audio_streams(info) : NULL;
    if (vs)
        a.video = add_input(&a, "video_%u");
    if (as)
        a.audio = add_input(&a, "audio_%u");
    /* BOOK:end */
    gst_discoverer_stream_info_list_free(vs);
    gst_discoverer_stream_info_list_free(as);
    g_clear_object(&info);
    g_object_unref(d);
    g_signal_connect(dec, "pad-added", G_CALLBACK(on_pad_added), &a);

    gst_element_set_state(a.pipe, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(a.pipe);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, 60 * GST_SECOND,
                                               GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    int rc = !m || GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR || !a.linked;
    if (m && GST_MESSAGE_TYPE(m) == GST_MESSAGE_ERROR) {
        GError *e = NULL;
        gst_message_parse_error(m, &e, NULL);
        g_printerr("%s\n", e->message);
        g_clear_error(&e);
    }
    GstIterator *it = gst_bin_iterate_recurse(GST_BIN(a.pipe));     /* what was plugged? */
    GValue v = G_VALUE_INIT;
    while (gst_iterator_next(it, &v) == GST_ITERATOR_OK) {
        GstElementFactory *f = gst_element_get_factory(g_value_get_object(&v));
        const gchar *k = f ? gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) : "";
        if (strstr(k, "Decoder") || strstr(k, "Encoder") || strstr(k, "Muxer"))
            g_print("used: %-14s %s\n", GST_OBJECT_NAME(f), k);
        g_value_reset(&v);
    }
    g_value_unset(&v);
    gst_iterator_free(it);
    if (m)
        gst_message_unref(m);
    gst_object_unref(bus);
    gst_element_set_state(a.pipe, GST_STATE_NULL);
    gst_clear_object(&a.video);
    gst_clear_object(&a.audio);
    gst_object_unref(a.pipe);
    g_print(rc ? "FAILED\n" : "done\n");
    return rc;
}
