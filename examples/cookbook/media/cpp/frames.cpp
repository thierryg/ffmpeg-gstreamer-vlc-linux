// frames URI OUT.mkv: appsink -> negative of the luma plane -> appsrc. OUT "-": no encoder.
#include <gst/app/app.h>
#include <gst/gst.h>

#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>

template <auto F> struct Free { template <class T> void operator()(T *p) const { if (p) F(p); } };
template <class T> using Object = std::unique_ptr<T, Free<gst_object_unref>>;
using Sample = std::unique_ptr<GstSample, Free<gst_sample_unref>>;
using Buffer = std::unique_ptr<GstBuffer, Free<gst_buffer_unref>>;
using Message = std::unique_ptr<GstMessage, Free<gst_message_unref>>;

struct Pipeline {
    Object<GstElement> p;
    explicit Pipeline(const std::string &d) : p(gst_parse_launch(d.c_str(), nullptr)) {}
    ~Pipeline() { gst_element_set_state(p.get(), GST_STATE_NULL); }
    template <class T> Object<T> get(const char *n) const {
        return Object<T>(reinterpret_cast<T *>(gst_bin_get_by_name(GST_BIN(p.get()), n)));
    }
    void play() const { gst_element_set_state(p.get(), GST_STATE_PLAYING); }
    // The text of an error, or nothing. With a time: waits for the end of stream.
    std::optional<std::string> error(GstClockTime t = 0) const {
        const Object<GstBus> bus(gst_element_get_bus(p.get()));
        const auto types = GstMessageType(
            GST_MESSAGE_ERROR | (t ? GST_MESSAGE_EOS : GST_MESSAGE_UNKNOWN));
        const Message m(gst_bus_timed_pop_filtered(bus.get(), t, types));
        if (!m) return t ? std::optional<std::string>("timeout") : std::nullopt;
        if (GST_MESSAGE_TYPE(m.get()) == GST_MESSAGE_EOS) return std::nullopt;
        GError *e = nullptr;
        gst_message_parse_error(m.get(), &e, nullptr);
        const std::unique_ptr<GError, Free<g_error_free>> guard(e);
        return e->message;
    }
};

// BOOK:loop
class Pixels {                                              // maps a buffer during its lifetime
    GstBuffer *b_;
    GstMapInfo m_{};
    bool ok_;
public:
    explicit Pixels(GstBuffer *b) : b_(b), ok_(gst_buffer_map(b, &m_, GST_MAP_READWRITE)) {}
    ~Pixels() { if (ok_) gst_buffer_unmap(b_, &m_); }
    Pixels(const Pixels &) = delete;
    std::span<guint8> bytes() const { return {m_.data, ok_ ? m_.size : 0}; }
};

std::expected<int, std::string> process(const Pipeline &source, GstAppSink *in, GstAppSrc *out) {
    for (int n = 0;; n++) {
        Sample s;
        while (!(s = Sample(gst_app_sink_try_pull_sample(in, 100 * GST_MSECOND)))) {
            if (gst_app_sink_is_eos(in)) return gst_app_src_end_of_stream(out), n;
            if (auto e = source.error()) return std::unexpected(*e);    // EOS never arrives
        }
        GstCaps *caps = gst_sample_get_caps(s.get());       // borrowed from the sample
        int w = 0, h = 0;
        gst_structure_get(gst_caps_get_structure(caps, 0), "width", G_TYPE_INT, &w,
                          "height", G_TYPE_INT, &h, nullptr);
        gst_app_src_set_caps(out, caps);
        Buffer b(gst_buffer_ref(gst_sample_get_buffer(s.get())));
        s.reset();                                          // now we are the only owner
        b.reset(gst_buffer_make_writable(b.release()));
        {
            const Pixels pixels(b.get());                   // a name: it must live for the loop
            for (guint8 &v : pixels.bytes().first(std::size_t(w) * h)) v = 255 - v;
        }                                                   // unmapped before the push
        if (gst_app_src_push_buffer(out, b.release()) != GST_FLOW_OK)
            return std::unexpected("appsrc refused the buffer");
    }
}
// BOOK:end

int main(int argc, char **argv) {
    gst_init(&argc, &argv);
    if (argc != 3) return std::println(stderr, "usage: frames URI OUT.mkv"), 2;
    const bool save = std::string_view(argv[2]) != "-";
    const Pipeline a("uridecodebin3 name=file ! videoconvert ! video/x-raw,format=I420"
                     " ! appsink name=in sync=false max-buffers=4");
    const Pipeline b(std::string("appsrc name=out format=time block=true max-buffers=4 ! ")
        + (save ? "x264enc speed-preset=ultrafast ! h264parse ! matroskamux ! filesink name=file"
                : "fakesink"));
    g_object_set(a.get<GstElement>("file").get(), "uri", argv[1], nullptr);
    if (save) g_object_set(b.get<GstElement>("file").get(), "location", argv[2], nullptr);
    a.play(), b.play();
    const auto t0 = std::chrono::steady_clock::now();
    const auto n = process(a, a.get<GstAppSink>("in").get(), b.get<GstAppSrc>("out").get());
    const auto e = n ? b.error(10 * GST_SECOND) : std::optional(n.error());
    if (e) return std::println(stderr, "{}", *e), 1;
    const std::chrono::duration<double> t = std::chrono::steady_clock::now() - t0;
    std::println("{} frames, {:.0f} frames/s", *n, *n / t.count());
}
