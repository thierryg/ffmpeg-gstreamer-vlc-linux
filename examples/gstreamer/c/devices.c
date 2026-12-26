/* devices.c: list the devices known by GStreamer, then watch for changes.
 *   ./devices [SECONDS]        only enumerates: no camera or microphone is opened */
#include <gst/gst.h>
#include <stdlib.h>

static void show(const char *what, GstDevice *d)
{
    gchar *name = gst_device_get_display_name(d), *cls = gst_device_get_device_class(d);
    GstCaps *caps = gst_device_get_caps(d);
    GstStructure *pr = gst_device_get_properties(d);
    GstElement *e = gst_device_create_element(d, NULL);     /* configured, still in NULL */

    g_print("%s: %s\n  class   %s\n", what, name, cls);
    if (e)
        g_print("  element %s\n", GST_OBJECT_NAME(gst_element_get_factory(e)));
    if (pr) {
        const char *keys[] = { "device.path", "device.api", "node.name", "api.v4l2.cap.driver" };
        for (guint i = 0; i < G_N_ELEMENTS(keys); i++)
            if (gst_structure_get_string(pr, keys[i]))
                g_print("  %s = %s\n", keys[i], gst_structure_get_string(pr, keys[i]));
        gst_structure_free(pr);
    }
    for (guint i = 0; caps && i < MIN(gst_caps_get_size(caps), 3); i++) {
        gchar *s = gst_structure_to_string(gst_caps_get_structure(caps, i));
        g_print("  caps    %.90s\n", s);
        g_free(s);
    }
    if (e)
        gst_object_unref(gst_object_ref_sink(e));
    gst_clear_caps(&caps);
    g_free(name);
    g_free(cls);
}

/* BOOK:watch */
static gboolean on_message(GstBus *bus, GstMessage *m, gpointer unused)
{
    GstDevice *d = NULL;

    switch (GST_MESSAGE_TYPE(m)) {
    case GST_MESSAGE_DEVICE_ADDED:
        gst_message_parse_device_added(m, &d);
        show("added", d);
        break;
    case GST_MESSAGE_DEVICE_REMOVED:
        gst_message_parse_device_removed(m, &d);
        show("removed", d);
        break;
    default:
        break;
    }
    gst_clear_object(&d);
    return G_SOURCE_CONTINUE;
}
/* BOOK:end */

static gboolean quit(gpointer loop) { g_main_loop_quit(loop); return G_SOURCE_REMOVE; }

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    /* BOOK:main */
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    GstDeviceMonitor *mon = gst_device_monitor_new();
    GstCaps *raw = gst_caps_new_empty_simple("video/x-raw");
    gst_device_monitor_add_filter(mon, "Video/Source", raw);    /* cameras that give raw video */
    gst_device_monitor_add_filter(mon, "Audio/Source", NULL);   /* microphones */
    gst_device_monitor_add_filter(mon, "Audio/Sink", NULL);     /* outputs */
    gst_caps_unref(raw);
    GstBus *bus = gst_device_monitor_get_bus(mon);
    gst_bus_add_watch(bus, on_message, NULL);
    if (!gst_device_monitor_start(mon)) {
        g_printerr("no device provider could start\n");
        return 1;
    }
    GList *l = gst_device_monitor_get_devices(mon);
    g_print("%u devices\n", g_list_length(l));
    for (GList *i = l; i; i = i->next)
        show("present", i->data);
    g_list_free_full(l, gst_object_unref);
    /* BOOK:end */
    if (argc > 1) {
        g_timeout_add(atoi(argv[1]) * 1000, quit, loop);
        g_main_loop_run(loop);
    }
    gst_device_monitor_stop(mon);
    gst_object_unref(bus);
    gst_object_unref(mon);
    g_main_loop_unref(loop);
    return 0;
}
