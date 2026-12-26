/* logjson.c: messages of FFmpeg, GStreamer, and the application in one JSON stream, in process.
 * JOB=id ./logjson FILE
 * gcc -std=gnu17 -O2 -Wall -o logjson logjson.c \
 *     $(pkg-config --cflags --libs gstreamer-1.0 libavformat libavcodec libavutil) */
#include <gst/gst.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <time.h>

/* The only function that writes. printf() of one line under a lock: lines are never mixed. */
static void emit(const char *level, const char *source, const char *component, const char *msg)
{
    static GMutex lock;
    struct timespec t;
    const char *job = g_getenv("JOB");
    gchar *text = g_strescape(msg, NULL);              /* quotes, \n; UTF-8 becomes \ooo */
    for (gchar *p = text; *p; p++)
        if (*p == '\\' && g_ascii_isdigit(p[1]))       /* octal does not exist in JSON */
            *p = '/';
    g_mutex_lock(&lock);
    clock_gettime(CLOCK_REALTIME, &t);                 /* inside the lock: the file is sorted */
    printf("{\"ts\":%ld.%06ld,\"level\":\"%s\",\"source\":\"%s\",\"component\":\"%s\","
           "\"job\":\"%s\",\"msg\":\"%s\"}\n", t.tv_sec, t.tv_nsec / 1000, level, source,
           component, job ? job : "-", text);
    g_mutex_unlock(&lock);
    g_free(text);
}

// BOOK:log
/* Called from the threads of the decoder. A message can arrive in several pieces. */
static void on_av(void *ctx, int level, const char *format, va_list args)
{
    static _Thread_local char line[1024];
    static _Thread_local int prefix = 1;
    char part[1024];
    if (level > av_log_get_level())
        return;                                        /* the filter is OUR task */
    av_log_format_line2(ctx, level, format, args, part, sizeof part, &(int){ 0 });
    g_strlcat(line, strchr(part, ']') && prefix ? strrchr(part, ']') + 2 : part, sizeof line);
    prefix = strchr(line, '\n') != NULL;
    if (!prefix)
        return;
    const AVClass *c = ctx ? *(AVClass **)ctx : NULL;
    emit(level <= AV_LOG_ERROR ? "ERROR" : level <= AV_LOG_WARNING ? "WARN" : "INFO", "ffmpeg",
         c ? c->item_name(ctx) : "-", g_strchomp(line));
    line[0] = 0;
}

static void on_gst(GstDebugCategory *cat, GstDebugLevel level, const gchar *file, const gchar *f,
                   gint line, GObject *object, GstDebugMessage *m, gpointer user)
{
    if (level <= gst_debug_category_get_threshold(cat))
        emit(level == GST_LEVEL_ERROR ? "ERROR" : level == GST_LEVEL_WARNING ? "WARN" : "INFO",
             "gst", gst_debug_category_get_name(cat), gst_debug_message_get(m));
}
// BOOK:end

static void decode(const char *file)
{
    AVFormatContext *in = NULL;
    const AVCodec *codec;
    if (avformat_open_input(&in, file, NULL, NULL) || avformat_find_stream_info(in, NULL) < 0)
        return;
    int n = av_find_best_stream(in, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0), frames = 0;
    AVCodecContext *c = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(c, in->streams[n]->codecpar);
    avcodec_open2(c, codec, NULL);
    AVPacket *p = av_packet_alloc();
    AVFrame *f = av_frame_alloc();
    for (int end = 0; !end;) {
        end = av_read_frame(in, p) < 0;
        if (end || p->stream_index == n)
            avcodec_send_packet(c, end ? NULL : p);
        av_packet_unref(p);
        while (avcodec_receive_frame(c, f) == 0)
            frames++;
    }
    char text[64];
    snprintf(text, sizeof text, "libavcodec decoded %d frames", frames);
    emit("INFO", "app", "decode", text);
    av_frame_free(&f), av_packet_free(&p), avcodec_free_context(&c), avformat_close_input(&in);
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 2)
        return 2;
    gst_debug_set_active(TRUE);
    gst_debug_set_default_threshold(GST_LEVEL_WARNING);
    gst_debug_remove_log_function(NULL);               /* the default output on stderr */
    gst_debug_add_log_function(on_gst, NULL, NULL);
    emit("INFO", "app", "main", "start");
    gchar *text = g_strdup_printf("filesrc location=\"%s\" ! qtdemux ! h264parse ! avdec_h264 ! "
                                  "fakesink sync=false", argv[1]);
    GstElement *pipe = gst_parse_launch(text, NULL);
    /* gst-libav has just installed ITS callback: ours must come after the plug-in is loaded. */
    if (!g_getenv("TRAP"))
        av_log_set_callback(on_av);
    av_log_set_level(AV_LOG_WARNING);
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(pipe);
    GstMessage *m = gst_bus_timed_pop_filtered(bus, 20 * GST_SECOND,
                                               GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
    emit("INFO", "app", "gst", m ? GST_MESSAGE_TYPE_NAME(m) : "timeout");
    gst_element_set_state(pipe, GST_STATE_NULL);
    decode(argv[1]);
    if (m)
        gst_message_unref(m);
    gst_object_unref(bus), gst_object_unref(pipe), g_free(text);
    return 0;
}
