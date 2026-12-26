// record URI OUT.flac [LIMIT]: decodes at real speed and records. Ctrl-C or LIMIT stops cleanly.
#include <gst/gst.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <expected>
#include <format>
#include <memory>
#include <print>
#include <string>

template <auto F> struct Free { template <class T> void operator()(T *p) const { if (p) F(p); } };
using Element = std::unique_ptr<GstElement, Free<gst_object_unref>>;
using Message = std::unique_ptr<GstMessage, Free<gst_message_unref>>;

std::atomic<bool> interrupted;                          // lock-free: allowed in a signal handler

// BOOK:bus
// No main loop: one thread waits for the bus, at most 100 ms, then looks at the other conditions.
std::expected<void, std::string> run(GstElement *pipeline, double limit) {
    using clock = std::chrono::steady_clock;
    const auto end = clock::now() + std::chrono::duration<double>(limit);
    const std::unique_ptr<GstBus, Free<gst_object_unref>> bus(gst_element_get_bus(pipeline));
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    for (bool stopping = false;;) {
        if (!stopping && (interrupted || clock::now() >= end)) {
            std::println("stop: end of stream sent");
            stopping = gst_element_send_event(pipeline, gst_event_new_eos());
        }
        const auto wanted = GstMessageType(GST_MESSAGE_EOS | GST_MESSAGE_ERROR | GST_MESSAGE_TAG);
        const Message m(gst_bus_timed_pop_filtered(bus.get(), 100 * GST_MSECOND, wanted));
        if (!m) continue;
        switch (GST_MESSAGE_TYPE(m.get())) {
        case GST_MESSAGE_EOS: return {};
        case GST_MESSAGE_ERROR: {
            GError *e = nullptr;
            gst_message_parse_error(m.get(), &e, nullptr);
            const std::unique_ptr<GError, Free<g_error_free>> guard(e);
            return std::unexpected(std::format("{}: {}", GST_OBJECT_NAME(m->src), e->message));
        }
        default: {
            GstTagList *tags = nullptr;
            gchar *title = nullptr;
            gst_message_parse_tag(m.get(), &tags);
            if (gst_tag_list_get_string(tags, GST_TAG_TITLE, &title))
                std::println("title: {}", title);
            g_free(title), gst_tag_list_unref(tags);
        }
        }
    }
}
// BOOK:end

int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    if (argc < 3) return std::println(stderr, "usage: record URI OUT.flac [LIMIT]"), 2;
    std::signal(SIGINT, [](int) { interrupted = true; });
    const Element p(gst_parse_launch("uridecodebin3 name=in ! audioconvert ! clocksync"
                                     " ! flacenc ! filesink name=out", nullptr));
    if (!p) return std::println(stderr, "an element is missing"), 1;
    const Element in(gst_bin_get_by_name(GST_BIN(p.get()), "in")),
        out(gst_bin_get_by_name(GST_BIN(p.get()), "out"));
    g_object_set(in.get(), "uri", argv[1], nullptr);
    g_object_set(out.get(), "location", argv[2], nullptr);
    const auto r = run(p.get(), argc > 3 ? atof(argv[3]) : 1e9);
    gst_element_set_state(p.get(), GST_STATE_NULL);
    if (!r) std::println(stderr, "{}", r.error());
    return r ? 0 : 1;
}
