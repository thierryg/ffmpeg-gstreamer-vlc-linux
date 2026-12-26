/* discover.c: describe a file without playing it.   ./discover file:///tmp/demo.mp4 */
#include <gst/pbutils/pbutils.h>

int main(int argc, char **argv)
{
    GError *err = NULL;

    gst_init(&argc, &argv);
    if (argc < 2)
        return 2;
    GstDiscoverer *d = gst_discoverer_new(5 * GST_SECOND, &err);
    GstDiscovererInfo *info = d ? gst_discoverer_discover_uri(d, argv[1], &err) : NULL;
    if (!info || gst_discoverer_info_get_result(info) != GST_DISCOVERER_OK) {
        g_printerr("cannot analyze: %s\n", err ? err->message : "missing plug-in or timeout");
        return 1;
    }
    g_print("duration %" GST_TIME_FORMAT ", seekable %s\n",
            GST_TIME_ARGS(gst_discoverer_info_get_duration(info)),
            gst_discoverer_info_get_seekable(info) ? "yes" : "no");
    GList *l = gst_discoverer_info_get_stream_list(info);
    for (GList *i = l; i; i = i->next) {
        GstCaps *c = gst_discoverer_stream_info_get_caps(i->data);
        gchar *desc = gst_pb_utils_get_codec_description(c);
        g_print("%-9s %s", gst_discoverer_stream_info_get_stream_type_nick(i->data), desc);
        if (GST_IS_DISCOVERER_VIDEO_INFO(i->data)) {
            GstDiscovererVideoInfo *v = i->data;
            g_print(", %ux%u, %u/%u frames/s, %u kbit/s", gst_discoverer_video_info_get_width(v),
                    gst_discoverer_video_info_get_height(v),
                    gst_discoverer_video_info_get_framerate_num(v),
                    gst_discoverer_video_info_get_framerate_denom(v),
                    gst_discoverer_video_info_get_bitrate(v) / 1000);
        } else if (GST_IS_DISCOVERER_AUDIO_INFO(i->data)) {
            GstDiscovererAudioInfo *a = i->data;
            g_print(", %u Hz, %u channels", gst_discoverer_audio_info_get_sample_rate(a),
                    gst_discoverer_audio_info_get_channels(a));
        }
        g_print("\n");
        g_free(desc);
        gst_caps_unref(c);
    }
    gst_discoverer_stream_info_list_free(l);
    gst_discoverer_info_unref(info);
    g_object_unref(d);
    return 0;
}
