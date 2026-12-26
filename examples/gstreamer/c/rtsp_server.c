/* rtsp_server.c: serve one encoded source to many RTSP clients.
 *   ./rtsp_server [PORT]     then: ffplay rtsp://localhost:8554/live */
#include <gst/rtsp-server/rtsp-server.h>

/* BOOK:media */
static void on_media(GstRTSPMediaFactory *f, GstRTSPMedia *media, gpointer unused)
{
    GstElement *bin = gst_rtsp_media_get_element(media);
    GstElement *enc = gst_bin_get_by_name_recurse_up(GST_BIN(bin), "enc");
    g_object_set(enc, "bitrate", 1500, NULL);       /* access to the elements of the pipeline */
    g_print("media prepared\n");
    gst_object_unref(enc);
    gst_object_unref(bin);
}
/* BOOK:end */

static void on_client(GstRTSPServer *s, GstRTSPClient *c, gpointer unused)
{
    g_print("client connected from %s\n",
            gst_rtsp_connection_get_ip(gst_rtsp_client_get_connection(c)));
}

/* Sessions of clients that disappeared must be removed regularly. */
static gboolean cleanup(gpointer server)
{
    GstRTSPSessionPool *pool = gst_rtsp_server_get_session_pool(server);
    gst_rtsp_session_pool_cleanup(pool);
    g_object_unref(pool);
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    /* BOOK:main */
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    GstRTSPServer *srv = gst_rtsp_server_new();
    gst_rtsp_server_set_service(srv, argc > 1 ? argv[1] : "8554");
    GstRTSPMountPoints *mounts = gst_rtsp_server_get_mount_points(srv);
    GstRTSPMediaFactory *f = gst_rtsp_media_factory_new();
    gst_rtsp_media_factory_set_launch(f,        /* the payloaders must be named pay0, pay1 ... */
        "( videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=25/1"
        " ! x264enc name=enc tune=zerolatency speed-preset=veryfast key-int-max=50"
        " ! h264parse ! rtph264pay name=pay0 pt=96 config-interval=1"
        " audiotestsrc is-live=true wave=ticks ! opusenc ! rtpopuspay name=pay1 pt=97 )");
    gst_rtsp_media_factory_set_shared(f, TRUE);     /* one encoder for all the clients */
    g_signal_connect(f, "media-configure", G_CALLBACK(on_media), NULL);
    gst_rtsp_mount_points_add_factory(mounts, "/live", f);      /* takes the ownership of f */
    g_object_unref(mounts);
    g_signal_connect(srv, "client-connected", G_CALLBACK(on_client), NULL);
    if (!gst_rtsp_server_attach(srv, NULL)) {
        g_printerr("the port is already used\n");
        return 1;
    }
    /* BOOK:end */
    g_timeout_add_seconds(2, cleanup, srv);
    g_print("rtsp://localhost:%s/live\n", gst_rtsp_server_get_service(srv));
    g_main_loop_run(loop);
    return 0;
}
