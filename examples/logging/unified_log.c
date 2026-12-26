/* unified_log.c: messages of FFmpeg, GStreamer and LibVLC in one stream of JSON lines.
 *
 * Every line has the same fields: wall-clock time, monotonic time, severity (syslog number and
 * name), framework, component, thread, correlation identifier, message.
 *
 *   cc unified_log.c -o unified_log $(pkg-config --cflags --libs libavformat libavutil \
 *      gstreamer-1.0 libvlc)
 *   MM_SESSION=call-42 ./unified_log FILE          JSON lines on standard error
 *   MM_JOURNAL=/run/systemd/journal/socket ...     also structured entries in the journal
 */
#define _GNU_SOURCE
#include <gst/gst.h>
#include <libavformat/avformat.h>
#include <libavutil/log.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <vlc/vlc.h>

static const char *names[] = {"emerg", "alert", "crit", "err", "warning", "notice", "info",
                              "debug"};
static const char *session = "none";
static int journal = -1;
static struct sockaddr_un journal_addr = {.sun_family = AF_UNIX};

/* BOOK:emit */
static void escape(char *out, size_t size, const char *in)
{
    size_t n = 0;
    for (; *in && n + 7 < size; in++) {
        unsigned char c = *in;
        if (c == '"' || c == '\\')
            n += snprintf(out + n, size - n, "\\%c", c);
        else if (c < 0x20)
            n += snprintf(out + n, size - n, "\\u%04x", c);
        else
            out[n++] = c;
    }
    out[n] = 0;
}

/* One line, one write(): lines of different threads never mix. No global lock is held. */
static void emit(int prio, const char *framework, const char *component, const char *text)
{
    struct timespec w, m;
    char msg[2048], comp[128], line[2600];
    clock_gettime(CLOCK_REALTIME, &w);      /* to compare with other computers */
    clock_gettime(CLOCK_MONOTONIC, &m);     /* to compare with the kernel; never jumps */
    escape(msg, sizeof msg, text);
    escape(comp, sizeof comp, component);
    int n = snprintf(line, sizeof line,
        "{\"time\":%lld.%06ld,\"mono\":%lld.%06ld,\"priority\":%d,\"severity\":\"%s\","
        "\"framework\":\"%s\",\"component\":\"%s\",\"tid\":%ld,\"session\":\"%s\","
        "\"message\":\"%s\"}\n",
        (long long)w.tv_sec, w.tv_nsec / 1000, (long long)m.tv_sec, m.tv_nsec / 1000, prio,
        names[prio], framework, comp, syscall(SYS_gettid), session, msg);
    if (write(STDERR_FILENO, line, n) < 0)
        return;
    if (journal >= 0) {                     /* native protocol: FIELD=value, one per line */
        n = snprintf(line, sizeof line,
            "PRIORITY=%d\nSYSLOG_IDENTIFIER=%s\nMM_FRAMEWORK=%s\nMM_COMPONENT=%s\n"
            "MM_SESSION=%s\nMESSAGE=%s\n",
            prio, "unified_log", framework, comp, session, msg);
        sendto(journal, line, n, MSG_NOSIGNAL, (void *)&journal_addr, sizeof journal_addr);
    }
}
/* BOOK:end */

/* BOOK:ffmpeg */
static void on_ffmpeg(void *ctx, int level, const char *fmt, va_list ap)
{
    static __thread char part[1024];        /* av_log() can send a line in several pieces */
    static __thread size_t used;
    if (level > av_log_get_level())         /* the callback receives every level: filter here */
        return;
    used += vsnprintf(part + used, sizeof part - used, fmt, ap);
    if (used >= sizeof part)
        used = sizeof part - 1;
    if (!used || (part[used - 1] != '\n' && used < sizeof part - 1))
        return;
    part[strcspn(part, "\n")] = 0;
    used = 0;
    int prio = level <= AV_LOG_FATAL ? 2 : level <= AV_LOG_ERROR ? 3 :
               level <= AV_LOG_WARNING ? 4 : level <= AV_LOG_INFO ? 6 : 7;
    AVClass *c = ctx ? *(AVClass **)ctx : NULL;
    emit(prio, "ffmpeg", c ? c->item_name(ctx) : "-", part);
}
/* BOOK:end */

/* BOOK:gst */
static void on_gst(GstDebugCategory *cat, GstDebugLevel level, const gchar *file,
                   const gchar *func, gint line, GObject *obj, GstDebugMessage *m, gpointer user)
{
    (void)file; (void)func; (void)line; (void)user;
    if (level > gst_debug_category_get_threshold(cat))
        return;
    char comp[128];
    snprintf(comp, sizeof comp, "%s%s%s", gst_debug_category_get_name(cat), obj ? ":" : "",
             obj && GST_IS_OBJECT(obj) && GST_OBJECT_NAME(obj) ? GST_OBJECT_NAME(obj) : "");
    int prio = level == GST_LEVEL_ERROR ? 3 : level <= GST_LEVEL_FIXME ? 4 :
               level == GST_LEVEL_INFO ? 6 : 7;
    emit(prio, "gstreamer", comp, gst_debug_message_get(m));
}
/* BOOK:end */

/* BOOK:vlc */
static void on_vlc(void *user, int level, const libvlc_log_t *ctx, const char *fmt, va_list ap)
{
    (void)user;
    const char *module = NULL, *file = NULL;
    unsigned line;
    char text[1024];
    libvlc_log_get_context(ctx, &module, &file, &line);
    vsnprintf(text, sizeof text, fmt, ap);
    emit(level == LIBVLC_ERROR ? 3 : level == LIBVLC_WARNING ? 4 : level == LIBVLC_NOTICE ? 5 : 7,
         "vlc", module ? module : "-", text);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "/nonexistent.mp4", *s = getenv("MM_JOURNAL");
    if (getenv("MM_SESSION"))
        session = getenv("MM_SESSION");
    if (s) {
        journal = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        strncpy(journal_addr.sun_path, s, sizeof journal_addr.sun_path - 1);
    }
    /* install the callbacks before any other call to the libraries */
    av_log_set_callback(on_ffmpeg);
    av_log_set_level(AV_LOG_WARNING);
    gst_debug_add_log_function(on_gst, NULL, NULL);
    gst_debug_remove_log_function(gst_debug_log_default);
    gst_init(NULL, NULL);
    gst_debug_set_active(TRUE);
    gst_debug_set_default_threshold(GST_LEVEL_WARNING);

    AVFormatContext *f = NULL;
    int r = avformat_open_input(&f, path, NULL, NULL);
    if (r < 0)
        av_log(NULL, AV_LOG_ERROR, "%s: %s\n", path, av_err2str(r));
    avformat_close_input(&f);

    char desc[600];
    snprintf(desc, sizeof desc, "filesrc location=\"%s\" ! decodebin ! fakesink", path);
    GstElement *p = gst_parse_launch(desc, NULL);
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstMessage *m = gst_bus_timed_pop_filtered(gst_element_get_bus(p), 3 * GST_SECOND,
                                               GST_MESSAGE_ERROR | GST_MESSAGE_EOS);
    if (m)
        gst_message_unref(m);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);

    const char *args[] = {"--no-audio", "--vout=dummy", "--quiet"};
    libvlc_instance_t *v = libvlc_new(3, args);
    libvlc_log_set(v, on_vlc, NULL);
    libvlc_media_t *md = libvlc_media_new_path(v, path);
    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(md);
    libvlc_media_player_play(mp);
    sleep(1);
    libvlc_media_player_stop(mp);
    libvlc_media_player_release(mp);
    libvlc_media_release(md);
    libvlc_log_unset(v);
    libvlc_release(v);
    return 0;
}
