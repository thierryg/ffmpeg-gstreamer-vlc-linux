/* appsrc_appsink.c: the program produces frames, GStreamer encodes and decodes them, and the
 * program receives the result: appsrc ! encoder ! decoder ! appsink.  Prints the PSNR. */
#include <gst/app/app.h>
#include <gst/video/video.h>
#include <math.h>

enum { W = 640, H = 360, FPS = 30, N = 60 };

static guint8 luma(int x, int y, int n)
{
    return 128 + 60 * sin((x + 4 * n) / 40.0) + 60 * cos(y / 30.0);
}

/* BOOK:src */
/* Runs in the streaming thread each time that the queue of appsrc wants data. */
static void on_need_data(GstAppSrc *src, guint size, gpointer data)
{
    int *n = data;

    if (*n == N) {
        gst_app_src_end_of_stream(src);
        return;
    }
    GstVideoInfo vi;
    gst_video_info_set_format(&vi, GST_VIDEO_FORMAT_I420, W, H);
    GstBuffer *buf = gst_buffer_new_allocate(NULL, vi.size, NULL);
    GstVideoFrame f;
    gst_video_frame_map(&f, &vi, buf, GST_MAP_WRITE);
    for (int y = 0; y < H; y++) {                       /* the stride, never the width */
        guint8 *row = (guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, 0)
                      + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0);
        for (int x = 0; x < W; x++)
            row[x] = luma(x, y, *n);
    }
    for (int p = 1; p < 3; p++)
        for (int y = 0; y < GST_VIDEO_FRAME_COMP_HEIGHT(&f, p); y++)
            memset((guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, p)
                   + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, p), 128,
                   GST_VIDEO_FRAME_COMP_WIDTH(&f, p));
    gst_video_frame_unmap(&f);

    GST_BUFFER_PTS(buf) = gst_util_uint64_scale(*n, GST_SECOND, FPS);
    GST_BUFFER_DURATION(buf) = gst_util_uint64_scale(1, GST_SECOND, FPS);
    gst_app_src_push_buffer(src, buf);                  /* takes the ownership of buf */
    (*n)++;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    GError *err = NULL;
    int sent = 0, got = 0;
    double sum = 0;

    gst_init(&argc, &argv);
    GstElement *p = gst_parse_launch(
        "appsrc name=src format=time is-live=false max-buffers=4 block=false"
        " caps=video/x-raw,format=I420,width=640,height=360,framerate=30/1"
        " ! x264enc quantizer=20 pass=quant ! h264parse ! avdec_h264 ! videoconvert"
        " ! appsink name=sink max-buffers=4 sync=false caps=video/x-raw,format=I420", &err);
    if (!p) {
        g_printerr("%s\n", err->message);
        return 1;
    }
    GstElement *src = gst_bin_get_by_name(GST_BIN(p), "src");
    GstElement *sink = gst_bin_get_by_name(GST_BIN(p), "sink");
    GstAppSrcCallbacks cb = { .need_data = on_need_data };
    gst_app_src_set_callbacks(GST_APP_SRC(src), &cb, &sent, NULL);
    gst_element_set_state(p, GST_STATE_PLAYING);

    /* BOOK:sink */
    GstSample *s;                       /* NULL at the end of the stream or after an error */
    while ((s = gst_app_sink_try_pull_sample(GST_APP_SINK(sink), 5 * GST_SECOND))) {
        GstBuffer *buf = gst_sample_get_buffer(s);
        GstVideoInfo vi;
        GstVideoFrame f;
        gst_video_info_from_caps(&vi, gst_sample_get_caps(s));
        if (gst_video_frame_map(&f, &vi, buf, GST_MAP_READ)) {
            /* x264enc shifts the time stamps by 1000 hours, so that no DTS is negative. The
             * segment cancels the shift: compare running times, never raw time stamps. */
            guint64 t = gst_segment_to_running_time(gst_sample_get_segment(s), GST_FORMAT_TIME,
                                                    GST_BUFFER_PTS(buf));
            int n = gst_util_uint64_scale_round(t, FPS, GST_SECOND);
            for (int y = 0; y < H; y++) {
                const guint8 *row = (guint8 *)GST_VIDEO_FRAME_PLANE_DATA(&f, 0)
                                    + y * GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0);
                for (int x = 0; x < W; x++) {
                    double d = row[x] - luma(x, y, n);
                    sum += d * d;
                }
            }
            gst_video_frame_unmap(&f);
        }
        got++;
        gst_sample_unref(s);
    }
    /* BOOK:end */
    g_print("sent %d frames, received %d, luma PSNR %.1f dB\n", sent, got,
            got ? 10 * log10(255.0 * 255.0 / (sum / got / (W * H))) : 0.0);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(src);
    gst_object_unref(sink);
    gst_object_unref(p);
    return got != N;
}
