// thumbnail.cpp: extract one picture per position, without playing the file.
//   ./thumbnail file:///tmp/demo.mp4 /tmp/thumb 0.5 1.5 2.5      -> /tmp/thumb-0.ppm ...
#include "gst_raii.hpp"
#include <format>
#include <fstream>
#include <gst/app/app.h>
#include <gst/video/video.h>
#include <print>
#include <ranges>
#include <vector>

using namespace std::chrono_literals;
using namespace gstx;

static std::expected<void, Error> write_ppm(GstSample *s, const std::string &path)
{
    GstVideoInfo vi;
    GstVideoFrame f;
    if (!gst_video_info_from_caps(&vi, gst_sample_get_caps(s))
            || !gst_video_frame_map(&f, &vi, gst_sample_get_buffer(s), GST_MAP_READ))
        return std::unexpected{Error{"sample", "not a video frame"}};
    std::ofstream out{path, std::ios::binary};
    out << std::format("P6\n{} {}\n255\n", vi.width, vi.height);
    const auto *row = static_cast<const char *>(GST_VIDEO_FRAME_PLANE_DATA(&f, 0));
    for (int y = 0; y < vi.height; ++y, row += GST_VIDEO_FRAME_PLANE_STRIDE(&f, 0))
        out.write(row, vi.width * 3);
    gst_video_frame_unmap(&f);
    return {};
}

// BOOK:main
static std::expected<int, Error> thumbnails(const std::string &uri, const std::string &base,
                                            std::span<const double> at)
{
    auto p = Pipeline::parse("uridecodebin3 name=d ! videoconvertscale ! video/x-raw,format=RGB,"
                             "width=320,pixel-aspect-ratio=1/1 ! appsink name=s sync=false");
    if (!p) return std::unexpected{p.error()};
    g_object_set(p->element("d").get(), "uri", uri.c_str(), nullptr);
    auto sink = p->element("s");

    if (auto r = p->set_state(GST_STATE_PAUSED, 10s); !r) return std::unexpected{r.error()};
    int n = 0;
    for (auto [i, t] : at | std::views::enumerate) {
        const auto pos = static_cast<gint64>(t * GST_SECOND);
        if (!gst_element_seek_simple(p->get(), GST_FORMAT_TIME,
                GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE), pos))
            return std::unexpected{Error{"seek", std::format("cannot seek to {} s", t)}};
        Sample s{gst_app_sink_try_pull_preroll(GST_APP_SINK(sink.get()), 5 * GST_SECOND)};
        if (!s) return std::unexpected{p->pop_error().value_or(Error{"sink", "no frame"})};
        const auto name = std::format("{}-{}.ppm", base, i);
        if (auto r = write_ppm(s.get(), name); !r) return std::unexpected{r.error()};
        std::println("{} at {:.3f} s", name,
                     double(GST_BUFFER_PTS(gst_sample_get_buffer(s.get()))) / GST_SECOND);
        ++n;
    }
    return n;
}

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    if (argc < 4) {
        std::println(stderr, "usage: {} URI BASENAME SECONDS...", argv[0]);
        return 2;
    }
    std::vector<double> at;
    for (int i = 3; i < argc; ++i) at.push_back(std::stod(argv[i]));
    if (auto r = thumbnails(argv[1], argv[2], at); !r) {
        std::println(stderr, "{}: {}", r.error().source, r.error().text);
        return 1;
    }
}
// BOOK:end
