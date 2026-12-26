/* vlc_to_gst.c: LibVLC opens and decodes anything, GStreamer processes the frames.
 *   cc vlc_to_gst.c -o vlc_to_gst $(pkg-config --cflags --libs libvlc gstreamer-app-1.0 \
 *      gstreamer-video-1.0) -pthread
 *   ./vlc_to_gst FILE_OR_URL 'GStreamer description after appsrc' */
#include <gst/app/gstappsrc.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <string.h>
#include <vlc/vlc.h>

struct bridge {
    GstAppSrc *src;
    GstBufferPool *pool;
    GstVideoInfo vi;
    GstClockTime t0;
    guint frames;
    unsigned want_w, want_h;        /* visible size: v_format can receive the padded size */
};
struct pic { GstBuffer *buf; GstVideoFrame vf; };

/* BOOK:bridge */
static unsigned v_format(void **opaque, char *chroma, unsigned *w, unsigned *h,
                         unsigned *pitches, unsigned *lines)
{
    struct bridge *b = *opaque;
    memcpy(chroma, "I420", 4);
    if (b->want_w) { *w = b->want_w; *h = b->want_h; }
    *w &= ~1u; *h &= ~1u;           /* 4:2:0 needs even sizes */
    gst_video_info_set_format(&b->vi, GST_VIDEO_FORMAT_I420, *w, *h);
    GstCaps *caps = gst_video_info_to_caps(&b->vi);
    gst_app_src_set_caps(b->src, caps);

    b->pool = gst_video_buffer_pool_new();
    GstStructure *cf = gst_buffer_pool_get_config(b->pool);
    gst_buffer_pool_config_set_params(cf, caps, b->vi.size, 4, 0);
    gst_buffer_pool_set_config(b->pool, cf);
    gst_buffer_pool_set_active(b->pool, TRUE);
    gst_caps_unref(caps);
    for (int i = 0; i < 3; i++) {
        pitches[i] = GST_VIDEO_INFO_PLANE_STRIDE(&b->vi, i);
        lines[i]   = GST_VIDEO_INFO_COMP_HEIGHT(&b->vi, i);
    }
    return 4;
}
static void *v_lock(void *opaque, void **planes)    /* LibVLC writes in a buffer of the pool */
{
    struct bridge *b = opaque;
    struct pic *p = g_new0(struct pic, 1);
    gst_buffer_pool_acquire_buffer(b->pool, &p->buf, NULL);
    gst_video_frame_map(&p->vf, &b->vi, p->buf, GST_MAP_WRITE);
    for (int i = 0; i < 3; i++) planes[i] = GST_VIDEO_FRAME_PLANE_DATA(&p->vf, i);
    return p;
}
static void v_unlock(void *opaque, void *id, void *const *planes)
{
    (void)opaque; (void)planes;
    gst_video_frame_unmap(&((struct pic *)id)->vf);
}
static void v_display(void *opaque, void *id)       /* called at the time of presentation */
{
    struct bridge *b = opaque;
    struct pic *p = id;
    GstClockTime now = g_get_monotonic_time() * 1000;
    if (!b->frames++) b->t0 = now;
    GST_BUFFER_PTS(p->buf) = now - b->t0;
    gst_app_src_push_buffer(b->src, p->buf);        /* takes the ownership of the buffer */
    g_free(p);
}
/* BOOK:end */

static void on_end(const libvlc_event_t *ev, void *src)
{
    (void)ev;
    gst_app_src_end_of_stream(src);
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 3) return 2;
    g_autofree char *d = g_strdup_printf("appsrc name=in format=time is-live=true ! %s", argv[2]);
    GError *err = NULL;
    GstElement *pipe = gst_parse_launch(d, &err);
    if (err) { g_printerr("%s\n", err->message); return 1; }
    struct bridge b = { .src = GST_APP_SRC(gst_bin_get_by_name(GST_BIN(pipe), "in")) };
    gst_element_set_state(pipe, GST_STATE_PLAYING);

    const char *args[] = { "--quiet", "--no-audio" };
    libvlc_instance_t *vlc = libvlc_new(2, args);
    libvlc_media_t *m = strstr(argv[1], "://") ? libvlc_media_new_location(vlc, argv[1])
                                               : libvlc_media_new_path(vlc, argv[1]);
    libvlc_media_track_t **t;
    libvlc_media_parse_with_options(m, libvlc_media_parse_network, 3000);
    while (!libvlc_media_get_parsed_status(m)) g_usleep(5000);
    unsigned n = libvlc_media_tracks_get(m, &t);
    for (unsigned i = 0; i < n; i++)
        if (t[i]->i_type == libvlc_track_video) {
            b.want_w = t[i]->video->i_width;
            b.want_h = t[i]->video->i_height;
        }
    if (n) libvlc_media_tracks_release(t, n);
    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(m);
    libvlc_media_release(m);
    libvlc_video_set_callbacks(mp, v_lock, v_unlock, v_display, &b);
    libvlc_video_set_format_callbacks(mp, v_format, NULL);
    libvlc_event_manager_t *em = libvlc_media_player_event_manager(mp);
    libvlc_event_attach(em, libvlc_MediaPlayerEndReached, on_end, b.src);
    libvlc_event_attach(em, libvlc_MediaPlayerEncounteredError, on_end, b.src);
    libvlc_media_player_play(mp);

    GstBus *bus = gst_element_get_bus(pipe);
    GstMessage *msg = gst_bus_timed_pop_filtered(bus, 60 * GST_SECOND,
                                                 GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    int ok = msg && GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS && b.frames;
    g_print("%u frames through the bridge, %s\n", b.frames, ok ? "end of stream" : "error");
    libvlc_media_player_stop(mp);
    libvlc_media_player_release(mp);
    libvlc_release(vlc);
    gst_element_set_state(pipe, GST_STATE_NULL);
    return !ok;
}
