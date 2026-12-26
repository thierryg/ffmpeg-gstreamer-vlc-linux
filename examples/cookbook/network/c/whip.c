/* whip.c: forward an RTP stream (Opus, UDP) to a WHIP server, with webrtcbin of GStreamer.
 *   whip RTP_PORT URL
 * Build: gcc -O2 -Wall whip.c -o whip $(pkg-config --cflags --libs gstreamer-webrtc-1.0
 * gstreamer-sdp-1.0) */
#define GST_USE_UNSTABLE_API
#include <glib-unix.h>
#include <signal.h>
#include <gst/gst.h>
#include <gst/webrtc/webrtc.h>

#include "http.h"

static const char *endpoint;
static GMainLoop *loop;

static void offer_ready(GstPromise *promise, gpointer webrtc) {
    GstWebRTCSessionDescription *offer = NULL;
    gst_structure_get(gst_promise_get_reply(promise), "offer",
                      GST_TYPE_WEBRTC_SESSION_DESCRIPTION, &offer, NULL);
    gst_promise_unref(promise);
    g_signal_emit_by_name(webrtc, "set-local-description", offer, NULL); /* starts ICE */
    gst_webrtc_session_description_free(offer);
}

static void on_negotiation(GstElement *webrtc, gpointer data) {
    GstPromise *p = gst_promise_new_with_change_func(offer_ready, webrtc, NULL);
    g_signal_emit_by_name(webrtc, "create-offer", NULL, p);
    (void)data;
}

/* BOOK:whip */
/* All candidates are known: one POST is enough. A slow call: run it in another thread. */
static void on_gathering(GObject *webrtc, GParamSpec *spec, gpointer data) {
    GstWebRTCICEGatheringState state;
    GstWebRTCSessionDescription *local = NULL, *remote;
    GstSDPMessage *sdp;
    size_t size;
    g_object_get(webrtc, "ice-gathering-state", &state, NULL);
    if (state != GST_WEBRTC_ICE_GATHERING_STATE_COMPLETE) return;
    g_object_get(webrtc, "local-description", &local, NULL);
    char *offer = gst_sdp_message_as_text(local->sdp);
    char *answer = http(endpoint, "application/sdp", offer, &size);
    if (answer && gst_sdp_message_new_from_text(answer, &sdp) == GST_SDP_OK) {
        remote = gst_webrtc_session_description_new(GST_WEBRTC_SDP_TYPE_ANSWER, sdp);
        g_signal_emit_by_name(webrtc, "set-remote-description", remote, NULL);
        gst_webrtc_session_description_free(remote);
    } else {
        g_printerr("the WHIP server refused the offer\n");
        g_main_loop_quit(loop);
    }
    free(answer);
    g_free(offer);
    gst_webrtc_session_description_free(local);
    (void)spec, (void)data;
}
/* BOOK:end */

static void on_connection(GObject *webrtc, GParamSpec *spec, gpointer data) {
    GstWebRTCPeerConnectionState s;
    g_object_get(webrtc, "connection-state", &s, NULL);
    g_printerr("connection: %s\n", (const char *[]){"new", "connecting", "connected",
                                                    "disconnected", "failed", "closed"}[s]);
    (void)spec, (void)data;
}

static gboolean stop(gpointer data) {
    (void)data;
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    if (argc < 3) return g_printerr("usage: whip RTP_PORT URL\n"), 2;
    endpoint = argv[2];
    g_autofree char *text =
        g_strdup_printf("udpsrc address=127.0.0.1 port=%s "
                        "caps=\"application/x-rtp,media=audio,encoding-name=OPUS,"
                        "clock-rate=48000,payload=111,encoding-params=(string)2\" ! webrtcbin "
                        "name=w bundle-policy=max-bundle",
                        argv[1]);
    GstElement *pipeline = gst_parse_launch(text, NULL),
               *w = gst_bin_get_by_name(GST_BIN(pipeline), "w");
    GArray *t;
    g_signal_emit_by_name(w, "get-transceivers", &t);
    g_object_set(g_array_index(t, GstWebRTCRTPTransceiver *, 0), "direction",
                 GST_WEBRTC_RTP_TRANSCEIVER_DIRECTION_SENDONLY, NULL);
    g_array_unref(t);
    g_signal_connect(w, "on-negotiation-needed", G_CALLBACK(on_negotiation), NULL);
    g_signal_connect(w, "notify::ice-gathering-state", G_CALLBACK(on_gathering), NULL);
    g_signal_connect(w, "notify::connection-state", G_CALLBACK(on_connection), NULL);
    loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGINT, stop, NULL);
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    g_main_loop_run(loop);
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(w);
    gst_object_unref(pipeline);
    return 0;
}
