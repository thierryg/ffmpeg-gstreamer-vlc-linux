/* logging.c: a debug category of the application, and all the GStreamer logs as JSON lines.
 *   GST_DEBUG=app:5,GST_STATES:4 ./logging */
#include <gst/gst.h>

GST_DEBUG_CATEGORY_STATIC(app_debug);
#define GST_CAT_DEFAULT app_debug

static gint warnings;

/* BOOK:handler */
static void json_log(GstDebugCategory *cat, GstDebugLevel level, const gchar *file,
                     const gchar *function, gint line, GObject *object, GstDebugMessage *message,
                     gpointer data)
{
    if (level > gst_debug_category_get_threshold(cat))      /* our handler must filter */
        return;
    if (level <= GST_LEVEL_WARNING)
        g_atomic_int_inc(&warnings);            /* called from many threads at the same time */
    gchar *msg = g_strescape(gst_debug_message_get(message), NULL);
    const gchar *obj = GST_IS_OBJECT(object) && GST_OBJECT_NAME(object)
                       ? GST_OBJECT_NAME(object) : "";
    g_print("{\"t_us\":%" G_GINT64_FORMAT ",\"level\":\"%s\",\"cat\":\"%s\",\"obj\":\"%s\","
            "\"at\":\"%s:%d\",\"msg\":\"%s\"}\n", g_get_monotonic_time(),
            gst_debug_level_get_name(level), gst_debug_category_get_name(cat), obj,
            function, line, msg);
    g_free(msg);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    /* BOOK:main */
    gst_init(&argc, &argv);
    GST_DEBUG_CATEGORY_INIT(app_debug, "app", GST_DEBUG_FG_CYAN, "My application");
    gst_debug_remove_log_function(gst_debug_log_default);
    gst_debug_add_log_function(json_log, NULL, NULL);
    if (!g_getenv("GST_DEBUG"))
        gst_debug_set_threshold_from_string("*:2,app:4", TRUE);

    GstElement *p = gst_parse_launch("videotestsrc num-buffers=5 ! fakesink", NULL);
    GST_INFO_OBJECT(p, "pipeline created with %d elements", GST_BIN_NUMCHILDREN(p));
    /* BOOK:end */
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstBus *bus = gst_element_get_bus(p);
    gst_message_unref(gst_bus_timed_pop_filtered(bus, GST_CLOCK_TIME_NONE, GST_MESSAGE_EOS));
    GST_WARNING_OBJECT(p, "a warning made for the test");
    gst_object_unref(bus);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    return g_atomic_int_get(&warnings) != 1;
}
