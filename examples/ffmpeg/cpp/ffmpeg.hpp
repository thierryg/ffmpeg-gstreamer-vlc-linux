// ffmpeg.hpp: a thin C++23 layer over libav*: ownership with unique_ptr, errors with
// std::expected, frames with std::generator. No virtual function, no copy of the media data.
#pragma once
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#include <expected>
#include <generator>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <system_error>

namespace ff {

// BOOK:raii
// One deleter for every libav* function of the form void f(T **).
template <auto Free> struct Deleter {
    template <class T> void operator()(T *p) const { Free(&p); }
};
using Packet  = std::unique_ptr<AVPacket, Deleter<av_packet_free>>;
using Frame   = std::unique_ptr<AVFrame, Deleter<av_frame_free>>;
using Codec   = std::unique_ptr<AVCodecContext, Deleter<avcodec_free_context>>;
using Input   = std::unique_ptr<AVFormatContext, Deleter<avformat_close_input>>;
using Scaler  = std::unique_ptr<SwsContext, decltype([](SwsContext *s) { sws_freeContext(s); })>;

// An std::error_category for AVERROR codes: they become normal C++ errors.
struct Category : std::error_category {
    const char *name() const noexcept override { return "ffmpeg"; }
    std::string message(int e) const override {
        char b[AV_ERROR_MAX_STRING_SIZE];
        return av_make_error_string(b, sizeof b, e);
    }
};
inline const Category category;
template <class T> using Result = std::expected<T, std::error_code>;
inline auto fail(int e) { return std::unexpected(std::error_code(e, category)); }
// BOOK:end

// BOOK:decoder
class Decoder {
public:
    static Result<Decoder> open(const std::string &url, AVMediaType type = AVMEDIA_TYPE_VIDEO) {
        AVFormatContext *raw = nullptr;
        if (int r = avformat_open_input(&raw, url.c_str(), nullptr, nullptr); r < 0)
            return fail(r);
        Decoder d;
        d.in_.reset(raw);
        if (int r = avformat_find_stream_info(raw, nullptr); r < 0) return fail(r);
        const AVCodec *c = nullptr;
        d.index_ = av_find_best_stream(raw, type, -1, -1, &c, 0);
        if (d.index_ < 0) return fail(d.index_);
        d.dec_.reset(avcodec_alloc_context3(c));
        avcodec_parameters_to_context(d.dec_.get(), d.stream().codecpar);
        d.dec_->pkt_timebase = d.stream().time_base;
        d.dec_->thread_count = 0;
        if (int r = avcodec_open2(d.dec_.get(), c, nullptr); r < 0) return fail(r);
        return d;
    }

    // The frame is valid until the next iteration. Leaving the loop early is safe.
    std::generator<const AVFrame &> frames() {
        Packet pkt{av_packet_alloc()};
        Frame frame{av_frame_alloc()};
        for (bool end = false; !end;) {
            end = av_read_frame(in_.get(), pkt.get()) < 0;
            if (!end && pkt->stream_index != index_) { av_packet_unref(pkt.get()); continue; }
            avcodec_send_packet(dec_.get(), end ? nullptr : pkt.get());
            av_packet_unref(pkt.get());
            while (avcodec_receive_frame(dec_.get(), frame.get()) >= 0) {
                co_yield *frame;
                av_frame_unref(frame.get());
            }
        }
    }
    AVStream &stream() const { return *in_->streams[index_]; }
    double seconds(const AVFrame &f) const {
        return f.best_effort_timestamp * av_q2d(stream().time_base);
    }

private:
    Decoder() = default;
    Input in_;
    Codec dec_;
    int index_ = -1;
};
// BOOK:end
} // namespace ff
