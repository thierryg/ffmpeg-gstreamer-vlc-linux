// video.cpp: capture devices of V4L2. The enumerations become a generator of the caller.
// g++ -std=c++23 -O2 -Wall -o video video.cpp
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <generator>
#include <print>
#include <set>
#include <string>

// BOOK:video
/// All V4L2 enumerations have the same shape: set "index", call, until the driver says EINVAL.
template <unsigned long Request, typename T>
std::generator<const T &> enumerate(int fd, T query) {
    for (query.index = 0; ioctl(fd, Request, &query) == 0; query.index++) co_yield query;
}

std::string best(int fd, __u32 fourcc) {
    __u32 w = 0, h = 0;
    v4l2_frmsizeenum sizes{};
    sizes.pixel_format = fourcc;
    for (const auto &s : enumerate<VIDIOC_ENUM_FRAMESIZES>(fd, sizes)) {
        const bool one = s.type == V4L2_FRMSIZE_TYPE_DISCRETE;
        const __u32 sw = one ? s.discrete.width : s.stepwise.max_width;
        const __u32 sh = one ? s.discrete.height : s.stepwise.max_height;
        if (__u64{sw} * sh > __u64{w} * h) w = sw, h = sh;
        if (!one) break;  // stepwise: a single answer describes all
    }
    // The intervals of the largest size: the same loop on VIDIOC_ENUM_FRAMEINTERVALS.
    // BOOK:end
    double fps = 0;
    v4l2_frmivalenum intervals{};
    intervals.pixel_format = fourcc, intervals.width = w, intervals.height = h;
    for (const auto &i : enumerate<VIDIOC_ENUM_FRAMEINTERVALS>(fd, intervals)) {
        const auto f = i.type == V4L2_FRMIVAL_TYPE_DISCRETE ? i.discrete : i.stepwise.min;
        if (f.numerator) fps = std::max(fps, double(f.denominator) / f.numerator);
        if (i.type != V4L2_FRMIVAL_TYPE_DISCRETE) break;
    }
    return std::format("{}x{}@{:.2f}", w, h, fps);
}

int main() {
    std::set<std::filesystem::path> nodes;
    for (const auto &e : std::filesystem::directory_iterator("/dev"))
        if (e.path().filename().string().starts_with("video")) nodes.insert(e.path());
    for (const auto &node : nodes) {
        const int fd = open(node.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        v4l2_capability c{};
        constexpr auto capture = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE;
        if (ioctl(fd, VIDIOC_QUERYCAP, &c) == 0 && c.device_caps & capture) {
            v4l2_fmtdesc query{};
            query.type = c.device_caps & V4L2_CAP_VIDEO_CAPTURE
                             ? V4L2_BUF_TYPE_VIDEO_CAPTURE
                             : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
            std::string formats;
            for (const auto &f : enumerate<VIDIOC_ENUM_FMT>(fd, query)) {
                std::string name;
                for (int i = 0; i < 4; i++)
                    name += static_cast<char>(f.pixelformat >> 8 * i & 127);
                if (f.pixelformat >> 31) name += "-BE";  // bit 31: big-endian variant
                formats += std::format("{}\"{}\":\"{}\"", formats.empty() ? "" : ",", name,
                                       best(fd, f.pixelformat));
            }
            std::println(R"({{"device":"{}","driver":"{}","card":"{}","formats":{{{}}}}})",
                         node.string(), reinterpret_cast<const char *>(c.driver),
                         reinterpret_cast<const char *>(c.card), formats);
        }
        close(fd);
    }
}
