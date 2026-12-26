/* rtsp_server.c: RTSP server with GStreamer. One encoder for all clients (shared media).
 *   cc rtsp_server.c -o rtsp_server $(pkg-config --cflags --libs gstreamer-rtsp-server-1.0 gstreamer-rtsp-1.0)
 *   ./rtsp_server [PORT]          then:  ffplay -rtsp_transport tcp rtsp://HOST:PORT/live */
#include <gst/gst.h>
#include <gst/rtsp-server/rtsp-server.h>

static void on_client(GstRTSPServer *s, GstRTSPClient *c, gpointer d)
{
    (void)s; (void)d;
    GstRTSPConnection *cn = gst_rtsp_client_get_connection(c);
    g_print("client %s\n", gst_rtsp_connection_get_ip(cn));
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    /* BOOK:server */
    GstRTSPServer *server = gst_rtsp_server_new();
    g_object_set(server, "service", argc > 1 ? argv[1] : "8554", NULL);

    GstRTSPMediaFactory *f = gst_rtsp_media_factory_new();
    /* pay0, pay1... are the streams of the SDP. config-interval=-1 repeats SPS and PPS. */
    gst_rtsp_media_factory_set_launch(f,
        "( videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=30/1 "
        "! x264enc tune=zerolatency speed-preset=veryfast bitrate=1000 key-int-max=30 "
        "! rtph264pay name=pay0 pt=96 config-interval=-1 "
        "audiotestsrc is-live=true ! audioconvert ! opusenc ! rtpopuspay name=pay1 pt=97 )");
    gst_rtsp_media_factory_set_shared(f, TRUE);     /* one pipeline for all the clients */
    gst_rtsp_media_factory_set_latency(f, 100);     /* of the RECORD jitter buffer, ms */

    GstRTSPMountPoints *m = gst_rtsp_server_get_mount_points(server);
    gst_rtsp_mount_points_add_factory(m, "/live", f);
    g_object_unref(m);
    /* BOOK:end */
    g_signal_connect(server, "client-connected", G_CALLBACK(on_client), NULL);
    if (!gst_rtsp_server_attach(server, NULL)) {
        g_printerr("cannot listen: is the port in use?\n");
        return 1;
    }
    g_print("rtsp://127.0.0.1:%s/live\n", argc > 1 ? argv[1] : "8554");
    g_main_loop_run(g_main_loop_new(NULL, FALSE));
    return 0;
}
