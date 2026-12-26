// convert IN OUT [LIMIT]: H.264 + AAC with progress. LIMIT seconds or Ctrl-C cancels.
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <print>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
struct Close { void operator()(FILE *f) const { fclose(f); } };
using File = std::unique_ptr<FILE, Close>;
struct Failure { int status; std::string text; };

// BOOK:run
// Runs a command and gives each line of its standard output to "line".
std::expected<void, Failure> run(std::vector<std::string> args, std::stop_token stop,
                                 const std::function<void(std::string_view)> &line) {
    int out[2];
    File errors(tmpfile());
    if (!errors || pipe2(out, O_CLOEXEC)) return std::unexpected(Failure{-1, strerror(errno)});
    std::vector<char *> argv;
    for (auto &a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_adddup2(&fa, fileno(errors.get()), 2);
    posix_spawnattr_t attr;                            // our blocked signals are inherited:
    sigset_t none;                                     // ffmpeg would never see SIGINT
    sigemptyset(&none);
    posix_spawnattr_init(&attr);
    posix_spawnattr_setsigmask(&attr, &none);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
    pid_t pid;
    const int r = posix_spawnp(&pid, argv[0], &fa, &attr, argv.data(), environ);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&fa);
    close(out[1]);
    File in(fdopen(out[0], "r"));
    if (r) return std::unexpected(Failure{-1, strerror(r)});
    int status = 0;
    {
        std::stop_callback on_stop(stop, [pid] { kill(pid, SIGINT); });
        for (char b[256]; fgets(b, sizeof b, in.get());) line(b);
        siginfo_t i;
        waitid(P_PID, pid, &i, WEXITED | WNOWAIT);     // the pid stays valid for the callback
    }
    waitpid(pid, &status, 0);
    if (status == 0) return {};
    std::string last;
    rewind(errors.get());
    for (char b[512]; fgets(b, sizeof b, errors.get());) last = b;
    return std::unexpected(Failure{WIFEXITED(status) ? WEXITSTATUS(status) : -1, last});
}
// BOOK:end

int main(int argc, char **argv) {
    if (argc < 3) return std::println(stderr, "usage: convert IN OUT [LIMIT]"), 2;
    sigset_t set;
    sigemptyset(&set), sigaddset(&set, SIGINT), sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, nullptr);           // one thread receives the signals
    std::stop_source stop;
    const timespec limit{argc > 3 ? atoi(argv[3]) : 1 << 30, 0};
    std::thread([&, limit] {
        sigtimedwait(&set, nullptr, &limit);
        stop.request_stop();
    }).detach();

    double total = 0;
    (void)run({"ffprobe", "-v", "error", "-show_entries", "format=duration", "-of",
               "csv=p=0", argv[1]}, stop.get_token(),
              [&](std::string_view l) { total = atof(l.data()); });
    const fs::path out = argv[2], tmp = out.parent_path() / (".part-" + out.filename().string());
    const auto progress = [&](std::string_view l) {
        long long us;
        if (sscanf(l.data(), "out_time_us=%lld", &us) == 1 && total > 0)
            std::print(stderr, "\r{:3.0f} %", us / 1e4 / total);
    };
    const auto r = run({"ffmpeg", "-nostdin", "-y", "-v", "error", "-progress", "pipe:1", "-i",
                        argv[1], "-c:v", "libx264", "-c:a", "aac", tmp},
                       stop.get_token(), progress);
    std::error_code ec;
    if (r) return fs::rename(tmp, out), std::println(stderr, "\rdone "), 0;
    fs::remove(tmp, ec);
    if (stop.stop_requested()) return std::println(stderr, "\rcanceled"), 130;
    std::print(stderr, "\rffmpeg failed ({}): {}", r.error().status, r.error().text);
    return 1;
}
