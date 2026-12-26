// ff_diag.cpp: introspection inside an application that uses FFmpeg. Decodes a file,
// with hardware when asked, and prints a JSON report: decoder, format, timing, errors.
// Build: g++ -std=c++23 -O2 -Wall -o ff_diag ff_diag.cpp (one line)
//            $(pkg-config --cflags --libs libavdevice libavformat libavcodec libavutil)
// Usage: ./ff_diag FILE [none|vaapi|cuda|qsv|vulkan [DEVICE]]      FF_LOG=quiet..trace
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <memory>
#include <print>
#include <string>
#include <utility>
#include <vector>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/log.h>
#include <libavutil/pixdesc.h>
}
using Clock = std::chrono::steady_clock;

// BOOK:error
struct Error { std::string where; int code; };
template <class T> using Result = std::expected<T, Error>;
static std::unexpected<Error> fail(const char *where, int code)
{
    return std::unexpected(Error{ where, code });
}
static std::string text(int code)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> b{};
    return av_make_error_string(b.data(), b.size(), code);
}
// BOOK:end

// BOOK:log
static std::atomic<unsigned> n_error, n_warning;
static int min_level = AV_LOG_WARNING;
// Called from any thread: count everything, print what the application wants, with the component
static void on_log(void *ctx, int level, const char *fmt, va_list ap)
{
    if (level <= AV_LOG_ERROR) n_error++;
    else if (level <= AV_LOG_WARNING) n_warning++;
    if (level > min_level) return;
    char line[1024];
    int prefix = 0; // no "[h264 @ 0x...]" prefix: we add our own
    av_log_format_line2(ctx, level, fmt, ap, line, sizeof line, &prefix);
    const AVClass *c = ctx ? *static_cast<AVClass **>(ctx) : nullptr;
    std::string s = line;
    while (!s.empty() && s.back() == '\n') s.pop_back();
    if (!s.empty())
        std::println(stderr, "level={} component={} {}", level, c ? c->item_name(ctx) : "-", s);
}
// BOOK:end

template <auto F> struct Del { void operator()(auto *p) const { F(&p); } };
using Format = std::unique_ptr<AVFormatContext, Del<avformat_close_input>>;
using Codec = std::unique_ptr<AVCodecContext, Del<avcodec_free_context>>;
using Frame = std::unique_ptr<AVFrame, Del<av_frame_free>>;
using Packet = std::unique_ptr<AVPacket, Del<av_packet_free>>;

// BOOK:hw
struct HwState { AVPixelFormat wanted = AV_PIX_FMT_NONE; bool offered = false, refused = false; };

// The decoder offers formats in order of preference. This is the exact place where an application
// silently falls back to software: record the decision.
static AVPixelFormat get_format(AVCodecContext *c, const AVPixelFormat *list)
{
    auto *hw = static_cast<HwState *>(c->opaque);
    for (const AVPixelFormat *p = list; *p != AV_PIX_FMT_NONE; p++)
        if (*p == hw->wanted) { hw->offered = true; return *p; }
    hw->refused = hw->wanted != AV_PIX_FMT_NONE;
    return avcodec_default_get_format(c, list);
}

static void list_capabilities()
{
    std::print("  \"hw_types_compiled\": [");
    for (auto t = AV_HWDEVICE_TYPE_NONE;
         (t = av_hwdevice_iterate_types(t)) != AV_HWDEVICE_TYPE_NONE;) {
        AVBufferRef *ref = nullptr; // compiled is one thing, working is another
        int saved = std::exchange(min_level, AV_LOG_QUIET);
        int err = av_hwdevice_ctx_create(&ref, t, nullptr, nullptr, 0);
        min_level = saved;
        std::print("{}{{\"type\": \"{}\", \"opens\": {}}}",
                   t == av_hwdevice_iterate_types(AV_HWDEVICE_TYPE_NONE) ? "" : ", ",
                   av_hwdevice_get_type_name(t), err >= 0);
        av_buffer_unref(&ref);
    }
    std::println("],");
}
// BOOK:end

// BOOK:decode
struct Stats {
    unsigned frames = 0, corrupt = 0;
    int packets = 0;
    double decode_ms = 0;
    std::string pix, sw;
    std::string decoder;
    HwState hw;
    std::vector<double> ms;
};

static Result<Stats> decode(const char *file, AVHWDeviceType type, const char *device)
{
    Stats st;
    AVFormatContext *raw = nullptr;
    if (int e = avformat_open_input(&raw, file, nullptr, nullptr); e < 0) return fail("open", e);
    Format fmt{ raw };
    if (int e = avformat_find_stream_info(raw, nullptr); e < 0) return fail("stream info", e);
    const AVCodec *dec = nullptr;
    int idx = av_find_best_stream(raw, AVMEDIA_TYPE_VIDEO, -1, -1, &dec, 0);
    if (idx < 0) return fail("video stream", idx);
    st.decoder = dec->name;
    Codec ctx{ avcodec_alloc_context3(dec) };
    avcodec_parameters_to_context(ctx.get(), raw->streams[idx]->codecpar);
    if (type != AV_HWDEVICE_TYPE_NONE) {
        for (int i = 0; const AVCodecHWConfig *c = avcodec_get_hw_config(dec, i); i++)
            if (c->device_type == type && c->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
                st.hw.wanted = c->pix_fmt;
        if (st.hw.wanted == AV_PIX_FMT_NONE)
            return fail("decoder has no such hardware config", AVERROR(ENOSYS));
        if (int e = av_hwdevice_ctx_create(&ctx->hw_device_ctx, type, device, nullptr, 0); e < 0)
            return fail("hardware device", e);
    }
    ctx->opaque = &st.hw;
    ctx->get_format = get_format;
    if (int e = avcodec_open2(ctx.get(), dec, nullptr); e < 0) return fail("open decoder", e);

    Packet pkt{ av_packet_alloc() };
    Frame frame{ av_frame_alloc() };
    auto t0 = Clock::now();
    auto drain = [&] {
        while (avcodec_receive_frame(ctx.get(), frame.get()) >= 0) {
            auto t = Clock::now();
            st.ms.push_back(
                std::chrono::duration<double, std::milli>(t - std::exchange(t0, t)).count());
            if (st.frames++ == 0) {
                st.pix = av_get_pix_fmt_name(AVPixelFormat(frame->format));
                if (frame->hw_frames_ctx)
                    st.sw = av_get_pix_fmt_name(reinterpret_cast<AVHWFramesContext *>(
                        frame->hw_frames_ctx->data)->sw_format);
            }
            st.corrupt += frame->decode_error_flags || frame->flags & AV_FRAME_FLAG_CORRUPT;
        }
    };
    while (av_read_frame(raw, pkt.get()) >= 0) {
        if (pkt->stream_index == idx && ++st.packets) {
            if (int e = avcodec_send_packet(ctx.get(), pkt.get());
                e < 0 && e != AVERROR_INVALIDDATA)
                return fail("decode", e);
            drain();
        }
        av_packet_unref(pkt.get());
    }
    avcodec_send_packet(ctx.get(), nullptr);
    drain();
    return st;
}
// BOOK:end

// BOOK:main
int main(int argc, char **argv)
{
    if (argc < 2) return std::println("usage: ff_diag FILE [HWTYPE [DEVICE]]"), 2;
    static constexpr std::array names{ "quiet", "panic",   "fatal", "error", "warning",
                                       "info",  "verbose", "debug", "trace" };
    if (const char *l = std::getenv("FF_LOG"))
        if (auto it = std::ranges::find(names, std::string_view(l),
                                        [](auto s) { return std::string_view(s); });
            it != names.end())
            min_level = (it - names.begin() - 1) * 8;
    av_log_set_level(AV_LOG_TRACE); // the callback receives and filters everything
    av_log_set_callback(on_log);
    avdevice_register_all();
    AVHWDeviceType type =
        argc > 2 ? av_hwdevice_find_type_by_name(argv[2]) : AV_HWDEVICE_TYPE_NONE;

    std::println("{{\n  \"ffmpeg\": \"{}\",", av_version_info());
    std::print("  \"input_devices\": [");
    for (const AVInputFormat *d = nullptr; (d = av_input_video_device_next(d));)
        std::print("\"{}\", ", d->name);
    std::println("null],");
    list_capabilities();
    n_error = n_warning = 0;
    Result<Stats> r = decode(argv[1], type, argc > 3 ? argv[3] : nullptr);
    int rc = 0;
    if (r && r->frames) {
        std::ranges::sort(r->ms);
        auto pct = [&](double q) { return r->ms[size_t(q * (r->ms.size() - 1))]; };
        std::println(
            "  \"decoder\": \"{}\", \"frame_format\": \"{}\", \"surface_content\": \"{}\",",
            r->decoder, r->pix, r->sw);
        std::println(
            "  \"hardware\": {{\"requested\": {}, \"active\": {}, \"refused_by_decoder\": {}}},",
            type != AV_HWDEVICE_TYPE_NONE, r->hw.offered && !r->sw.empty(), r->hw.refused);
        std::println("  \"packets\": {}, \"frames\": {}, \"corrupt\": {},", r->packets, r->frames,
                     r->corrupt);
        std::println("  \"frame_ms\": {{\"p50\": {:.2f}, \"p99\": {:.2f}, \"max\": {:.2f}}},",
                     pct(.5), pct(.99), pct(1));
    } else {
        rc = 1;
        std::println("  \"error\": {{\"step\": \"{}\", \"code\": {}, \"text\": \"{}\"}},",
                     r ? "no frame" : r.error().where, r ? 0 : r.error().code,
                     r ? "" : text(r.error().code));
    }
    std::println("  \"log\": {{\"errors\": {}, \"warnings\": {}}}\n}}", n_error.load(),
                 n_warning.load());
    return rc;
}
// BOOK:end
