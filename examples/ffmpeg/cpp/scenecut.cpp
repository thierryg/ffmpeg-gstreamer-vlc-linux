// scenecut.cpp: find the cuts of a video. Usage: scenecut FILE [THRESHOLD]
#include "ffmpeg.hpp"
#include <algorithm>
#include <cstdlib>
#include <numeric>
#include <ranges>
#include <vector>

// BOOK:main
int main(int argc, char **argv) {
    if (argc < 2) return std::println(stderr, "usage: {} FILE [THRESHOLD]", argv[0]), 2;
    const double limit = argc > 2 ? std::atof(argv[2]) : 25;
    constexpr int W = 160, H = 90;
    auto dec = ff::Decoder::open(argv[1]);
    if (!dec) return std::println(stderr, "{}: {}", argv[1], dec.error().message()), 1;

    ff::Scaler sws;
    std::vector<uint8_t> now(W * H), before;
    int n = 0, cuts = 0;
    for (const AVFrame &f : dec->frames()) {
        // sws_getCachedContext rebuilds the scaler only when the input changes
        sws.reset(sws_getCachedContext(sws.release(), f.width, f.height, AVPixelFormat(f.format),
                                       W, H, AV_PIX_FMT_GRAY8, SWS_AREA,
                                       nullptr, nullptr, nullptr));
        uint8_t *dst[]{now.data()};
        const int stride[]{W};
        sws_scale(sws.get(), f.data, f.linesize, 0, f.height, dst, stride);
        if (!before.empty()) {
            double diff = std::ranges::fold_left(
                std::views::zip_transform([](int a, int b) { return std::abs(a - b); },
                                          now, before),
                0.0, std::plus{}) / now.size();
            if (diff > limit)
                std::println("cut at {:.3f} s (difference {:.1f})",
                             dec->seconds(f), diff), ++cuts;
        }
        before = now;
        ++n;
    }
    std::println("{} frames, {} cuts", n, cuts);
}
// BOOK:end
