// hotplug_gst.cpp: GstDeviceMonitor merges the providers: ALSA, PipeWire, V4L2...
// Build: g++ -std=c++23 -O2 -Wall -o hotplug_gst hotplug_gst.cpp
//            $(pkg-config --cflags --libs gstreamer-1.0)
// Usage: [SHOW_ALL=1] ./hotplug_gst [SECONDS]
#include <cstdlib>
#include <gst/gst.h>
#include <memory>
#include <print>
#include <string>

// BOOK:raii
template <auto Free> struct Deleter { void operator()(auto *p) const { Free(p); } };
using Object = std::unique_ptr<GstDevice, Deleter<gst_object_unref>>;
using Props = std::unique_ptr<GstStructure, Deleter<gst_structure_free>>;
using Caps = std::unique_ptr<GstCaps, Deleter<gst_caps_unref>>;
using Text = std::unique_ptr<gchar, Deleter<g_free>>;
using Message = std::unique_ptr<GstMessage, Deleter<gst_message_unref>>;

static void show(const char *what, GstDevice *raw)
{
    Text name{ gst_device_get_display_name(raw) }, klass{ gst_device_get_device_class(raw) };
    Caps caps{ gst_device_get_caps(raw) };
    Props props{ gst_device_get_properties(raw) };
    std::string path = "-";
    for (const char *key : { "device.path", "api.alsa.path", "node.name", "object.path" })
        if (const char *v = props ? gst_structure_get_string(props.get(), key) : nullptr) {
            path = v;
            break;
        }
    std::println("{:<8} {:<14} \"{}\" {} ({} caps structures)", what, klass.get(), name.get(),
                 path, caps ? gst_caps_get_size(caps.get()) : 0);
    std::fflush(stdout);
}
// BOOK:end

// BOOK:monitor
int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    std::unique_ptr<GstDeviceMonitor, Deleter<gst_object_unref>> mon{ gst_device_monitor_new() };
    gst_device_monitor_add_filter(mon.get(), "Video/Source", nullptr);
    gst_device_monitor_add_filter(mon.get(), "Audio/Source", nullptr);
    gst_device_monitor_add_filter(mon.get(), "Audio/Sink", nullptr);
    // A provider can hide another one: libcamera and PipeWire hide V4L2. A virtual camera
    // that they do not publish is then invisible, unless all the providers are requested.
    gst_device_monitor_set_show_all_devices(mon.get(), g_getenv("SHOW_ALL") != nullptr);
    std::unique_ptr<GstBus, Deleter<gst_object_unref>> bus{ gst_device_monitor_get_bus(
        mon.get()) };
    if (!gst_device_monitor_start(mon.get()))
        return std::println("no device provider could start"), 1;
    GList *list = gst_device_monitor_get_devices(mon.get());
    for (GList *l = list; l; l = l->next)
        show("list", GST_DEVICE(l->data));
    g_list_free_full(list, gst_object_unref);
    std::println("ready");
    std::fflush(stdout);

    const gint64 end =
        argc > 1 ? g_get_monotonic_time() + std::atoi(argv[1]) * G_USEC_PER_SEC : G_MAXINT64;
    while (g_get_monotonic_time() < end) {
        Message msg{ gst_bus_timed_pop(bus.get(), 200 * GST_MSECOND) };
        if (!msg)
            continue;
        GstDevice *raw = nullptr;
        if (GST_MESSAGE_TYPE(msg.get()) == GST_MESSAGE_DEVICE_ADDED) {
            gst_message_parse_device_added(msg.get(), &raw);
            Object dev{ raw };
            show("added", raw);
            // The device creates the right source element, already configured
            GstElement *src = gst_device_create_element(raw, nullptr);
            if (src) {
                std::println("         element: {}",
                             GST_OBJECT_NAME(gst_element_get_factory(src)));
                gst_object_unref(gst_object_ref_sink(src));
            }
        } else if (GST_MESSAGE_TYPE(msg.get()) == GST_MESSAGE_DEVICE_REMOVED) {
            gst_message_parse_device_removed(msg.get(), &raw);
            Object dev{ raw };
            show("removed", raw);
        }
    }
    gst_device_monitor_stop(mon.get());
}
// BOOK:end
