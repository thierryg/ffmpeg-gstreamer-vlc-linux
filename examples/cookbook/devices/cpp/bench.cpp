// bench.cpp: measure a command. bench [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]
// g++ -std=c++23 -O2 -Wall -o bench bench.cpp
#include <fcntl.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <print>
#include <ranges>
#include <string>
#include <vector>

// BOOK:bench
using namespace std::chrono;
struct Sample {
    double wall, cpu, rss;
};

Sample run(char **argv) {
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    const auto start = steady_clock::now();  // steady_clock, not high_resolution_clock
    pid_t pid = 0;
    int status = 0;
    rusage u{};
    if (posix_spawnp(&pid, argv[0], &quiet, nullptr, argv, environ))
        throw std::runtime_error("spawn");
    wait4(pid, &status, 0, &u);
    const duration<double, std::milli> wall = steady_clock::now() - start;
    posix_spawn_file_actions_destroy(&quiet);
    if (status) throw std::runtime_error(std::format("status {}", status));
    const auto ms = [](timeval t) { return t.tv_sec * 1e3 + t.tv_usec / 1e3; };
    return {wall.count(), ms(u.ru_utime) + ms(u.ru_stime), u.ru_maxrss / 1024.0};
}

/// Works with a pointer to member: median(samples, &Sample::wall).
double median(std::vector<Sample> s, double Sample::*field) {
    std::ranges::nth_element(s, s.begin() + s.size() / 2, {}, field);
    return s[s.size() / 2].*field;
}
// BOOK:end

int main(int argc, char **argv) try {
    int warm = 1, runs = 10;
    for (int o; (o = getopt(argc, argv, "+w:n:")) != -1;)
        (o == 'w' ? warm : runs) = std::stoi(optarg);
    if (optind >= argc || runs < 1) return 2;
    std::vector<Sample> s;
    for (int i = 0; i < warm + runs; i++)
        if (const auto x = run(argv + optind); i >= warm) s.push_back(x);
    const auto [lo, hi] = std::ranges::minmax(s | std::views::transform(&Sample::wall));
    std::println(
        R"({{"runs":{},"wall_ms":[{:.1f},{:.1f},{:.1f}],"cpu_ms":{:.1f},"rss_mib":{:.1f}}})",
        runs, lo, median(s, &Sample::wall), hi, median(s, &Sample::cpu),
        std::ranges::max(s, {}, &Sample::rss).rss);
} catch (const std::exception &e) {
    std::println(stderr, "{}", e.what());
    return 1;
}
