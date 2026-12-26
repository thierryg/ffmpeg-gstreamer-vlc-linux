// hwpick OUT [ENCODER...]: tries the encoders at the same time, then uses the best one.
#include <sys/wait.h>
#include <spawn.h>
#include <fcntl.h>
#include <unistd.h>

#include <cstring>
#include <future>
#include <print>
#include <string>
#include <vector>

using Args = std::vector<std::string>;

// BOOK:try
Args command(const std::string &name, int frames, const std::string &out) {
    const char *dev = getenv("VAAPI_DEVICE");
    Args a{"ffmpeg", "-nostdin", "-y", "-v", "error"};
    if (name.ends_with("_vaapi"))
        a.insert(a.end(), {"-vaapi_device", dev ? dev : "/dev/dri/renderD128"});
    a.insert(a.end(), {"-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30",
                       "-frames:v", std::to_string(frames),
                       "-vf", name.ends_with("_vaapi") ? "format=nv12,hwupload" : "format=nv12",
                       "-c:v", name, "-b:v", "2M"});
    if (out.empty()) a.insert(a.end(), {"-f", "null", "-"});
    else a.push_back(out);
    return a;
}

struct Result { std::string name; int status; };

Result attempt(std::string name) {
    Args a = command(name, 5, "");
    std::vector<char *> argv;
    for (auto &s : a) argv.push_back(s.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid;
    int status = -1;
    if (posix_spawnp(&pid, "ffmpeg", &fa, nullptr, argv.data(), environ) == 0)
        waitpid(pid, &status, 0);
    posix_spawn_file_actions_destroy(&fa);
    return {name, status};
}
// BOOK:end

int main(int argc, char **argv) {
    if (argc < 2) return std::println(stderr, "usage: hwpick OUT [ENCODER...]"), 2;
    std::vector<std::string> names(argv + 2, argv + argc);
    if (names.empty()) names = {"h264_nvenc", "h264_vaapi", "h264_qsv", "libx264"};
    std::vector<std::future<Result>> tests;
    for (const auto &n : names) tests.push_back(std::async(std::launch::async, attempt, n));
    std::string best;
    for (auto &t : tests) {                        // the order of preference, not of arrival
        const auto [name, status] = t.get();
        std::println("{:12} {}", name, status == 0 ? "OK" : "failed");
        if (status == 0 && best.empty()) best = name;
    }
    if (best.empty()) return 1;
    std::println("selected {}", best);
    fflush(stdout);
    Args a = command(best, 90, argv[1]);
    std::vector<char *> v;
    for (auto &s : a) v.push_back(s.data());
    v.push_back(nullptr);
    execvp(v[0], v.data());
    return perror("ffmpeg"), 1;
}
