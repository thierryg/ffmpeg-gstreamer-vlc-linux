// probe FILE: duration, bit rate, and one line for each stream.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>
}
#include <expected>
#include <memory>
#include <print>
#include <span>
#include <string>

// BOOK:probe
struct Close { void operator()(AVFormatContext *f) const { avformat_close_input(&f); } };
using Input = std::unique_ptr<AVFormatContext, Close>;

std::expected<Input, std::string> open(const char *url) {
    const auto fail = [](int e) {
        char b[AV_ERROR_MAX_STRING_SIZE];
        return std::unexpected(std::string(av_make_error_string(b, sizeof b, e)));
    };
    AVFormatContext *raw = nullptr;
    if (int r = avformat_open_input(&raw, url, nullptr, nullptr); r < 0) return fail(r);
    Input in(raw);                                         // closed on every path from here
    if (int r = avformat_find_stream_info(raw, nullptr); r < 0) return fail(r);
    return in;
}

void show(const AVFormatContext &f) {
    const double d = f.duration == AV_NOPTS_VALUE ? 0 : double(f.duration) / AV_TIME_BASE;
    std::println("{}, {:.2f} s, {} kbit/s", f.iformat->name, d, f.bit_rate / 1000);
    for (const AVStream *s : std::span(f.streams, f.nb_streams)) {
        const auto &p = *s->codecpar;
        std::print("#{} {}", s->index, avcodec_get_name(p.codec_id));
        if (p.codec_type == AVMEDIA_TYPE_VIDEO)
            std::print(" {}x{} {} {:.2f} fps", p.width, p.height,
                       av_get_pix_fmt_name(AVPixelFormat(p.format)), av_q2d(s->avg_frame_rate));
        else if (p.codec_type == AVMEDIA_TYPE_AUDIO)
            std::print(" {} Hz {} channels", p.sample_rate, p.ch_layout.nb_channels);
        std::println("");
    }
}
// BOOK:end

int main(int argc, char **argv) {
    if (argc != 2) return std::println(stderr, "usage: probe FILE"), 2;
    av_log_set_level(AV_LOG_FATAL);
    const auto in = open(argv[1]);
    if (!in) return std::println(stderr, "{}: {}", argv[1], in.error()), 1;
    show(**in);
}
