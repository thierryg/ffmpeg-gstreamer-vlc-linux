/* webrtc_loopback.c: two webrtcbin in one program. The signaling channel is a function call; in
 * a real application it is a WebSocket. Shows the offer/answer exchange and the ICE candidates. */
#include <gst/gst.h>
#include <gst/sdp/sdp.h>
#define GST_USE_UNSTABLE_API
#include <gst/webrtc/webrtc.h>

static GMainLoop *loop;
static GstElement *pipe_, *tx, *rx;
static gint frames;

/* BOOK:signal */
static void on_answer(GstPromise *pr, gpointer unused)
{
    GstWebRTCSessionDescription *sd = NULL;
    gst_structure_get(gst_promise_get_reply(pr), "answer",
                      GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &sd, NULL);
    gst_promise_unref(pr);
    g_signal_emit_by_name(rx, "set-local-description", sd, NULL);
    g_signal_emit_by_name(tx, "set-remote-description", sd, NULL);   /* "network" to the sender */
    gst_webrtc_session_description_free(sd);
}

static void on_offer(GstPromise *pr, gpointer unused)
{
    GstWebRTCSessionDescription *sd = NULL;
    gst_structure_get(gst_promise_get_reply(pr), "offer",
                      GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &sd, NULL);
    gst_promise_unref(pr);
    gchar *txt = gst_sdp_message_as_text(sd->sdp);
    gchar **l = g_strsplit(txt, "\r\n", -1);
    for (int i = 0; l[i]; i++)
        if (g_str_has_prefix(l[i], "m=") || g_str_has_prefix(l[i], "a=rtpmap")
                || g_str_has_prefix(l[i], "a=setup"))
            g_print("offer: %s\n", l[i]);
    g_strfreev(l);
    g_free(txt);
    g_signal_emit_by_name(tx, "set-local-description", sd, NULL);
    g_signal_emit_by_name(rx, "set-remote-description", sd, NULL);    /* the "network" */
    gst_webrtc_session_description_free(sd);
    g_signal_emit_by_name(rx, "create-answer", NULL,
                          gst_promise_new_with_change_func(on_answer, NULL, NULL));
}

static void on_negotiation_needed(GstElement *e, gpointer unused)
{
    g_signal_emit_by_name(e, "create-offer", NULL,
                          gst_promise_new_with_change_func(on_offer, NULL, NULL));
}

static void on_ice(GstElement *from, guint mline, gchar *candidate, gpointer to)
{
    g_signal_emit_by_name(to, "add-ice-candidate", mline, candidate);
}
/* BOOK:end */

static GstPadProbeReturn on_frame(GstPad *p, GstPadProbeInfo *i, gpointer unused)
{
    if (g_atomic_int_add(&frames, 1) == 59)
        g_main_loop_quit(loop);
    return GST_PAD_PROBE_OK;
}

static void on_track(GstElement *e, GstPad *src, gpointer unused)
{
    if (GST_PAD_DIRECTION(src) != GST_PAD_SRC)
        return;
    GstElement *b = gst_parse_bin_from_description(
        "rtpvp8depay ! vp8dec ! fakesink name=s sync=false", TRUE, NULL);
    GstElement *s = gst_bin_get_by_name(GST_BIN(b), "s");
    GstPad *sp = gst_element_get_static_pad(s, "sink"), *in;
    gst_pad_add_probe(sp, GST_PAD_PROBE_TYPE_BUFFER, on_frame, NULL, NULL);
    gst_bin_add(GST_BIN(pipe_), b);
    gst_element_sync_state_with_parent(b);
    in = gst_element_get_static_pad(b, "sink");
    g_print("track received: %s\n", gst_pad_link_get_name(gst_pad_link(src, in)));
    gst_object_unref(in);
    gst_object_unref(sp);
    gst_object_unref(s);
}

static void on_state(GstElement *e, GParamSpec *ps, gpointer name)
{
    GstWebRTCPeerConnectionState st;
    g_object_get(e, "connection-state", &st, NULL);
    gchar *s = g_enum_to_string(GST_TYPE_WEBRTC_PEER_CONNECTION_STATE, st);
    g_print("%s: %s\n", (char *)name, s);
    g_free(s);
}

static gboolean timeout(gpointer unused) { g_main_loop_quit(loop); return FALSE; }

int main(int argc, char **argv)
{
    GError *err = NULL;

    gst_init(&argc, &argv);
    loop = g_main_loop_new(NULL, FALSE);
    pipe_ = gst_parse_launch(
        "webrtcbin name=rx bundle-policy=max-bundle latency=50 "
        "webrtcbin name=tx bundle-policy=max-bundle "
        "videotestsrc is-live=true ! video/x-raw,width=320,height=240,framerate=30/1"
        " ! vp8enc deadline=1 keyframe-max-dist=60 ! rtpvp8pay pt=96"
        " ! application/x-rtp,media=video,encoding-name=VP8,payload=96 ! tx.", &err);
    if (!pipe_) {
        g_printerr("%s\n", err->message);
        return 1;
    }
    tx = gst_bin_get_by_name(GST_BIN(pipe_), "tx");
    rx = gst_bin_get_by_name(GST_BIN(pipe_), "rx");
    g_signal_connect(tx, "on-negotiation-needed", G_CALLBACK(on_negotiation_needed), NULL);
    g_signal_connect(tx, "on-ice-candidate", G_CALLBACK(on_ice), rx);
    g_signal_connect(rx, "on-ice-candidate", G_CALLBACK(on_ice), tx);
    g_signal_connect(rx, "pad-added", G_CALLBACK(on_track), NULL);
    g_signal_connect(tx, "notify::connection-state", G_CALLBACK(on_state), "sender");
    gst_element_set_state(pipe_, GST_STATE_PLAYING);
    g_timeout_add_seconds(15, timeout, NULL);
    g_main_loop_run(loop);
    g_print("decoded frames: %d\n", g_atomic_int_get(&frames));
    gst_element_set_state(pipe_, GST_STATE_NULL);
    gst_object_unref(tx);
    gst_object_unref(rx);
    gst_object_unref(pipe_);
    return g_atomic_int_get(&frames) < 60;
}
