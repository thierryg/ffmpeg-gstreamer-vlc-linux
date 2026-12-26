// latency.cpp: one-way delay and clock offset with four time stamps (same contract as latency.c).
// Build: g++ -std=c++23 -O2 -Wall latency.cpp -o latency
#include <arpa/inet.h>
#include <endian.h>
#include <sys/socket.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <print>
#include <thread>
#include <vector>

using namespace std::chrono;
using namespace std::chrono_literals;

struct Message {
    char magic[4];
    std::uint32_t seq;
    std::uint64_t t1, t2, t3;
};
static_assert(sizeof(Message) == 32);
nanoseconds skew{};

nanoseconds now() { return system_clock::now().time_since_epoch() + skew; }
std::uint64_t wire(nanoseconds t) { return htobe64(static_cast<std::uint64_t>(t.count())); }
nanoseconds host(std::uint64_t t) { return nanoseconds(static_cast<std::int64_t>(be64toh(t))); }

// BOOK:probe
struct Sample {
    nanoseconds rtt, offset, forward;
}; // forward still contains the offset

Sample exchange(const Message &m, nanoseconds t4) {
    const auto t1 = host(m.t1), t2 = host(m.t2), t3 = host(m.t3);
    return {(t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1};
}

int probe(int fd, int count) {
    std::vector<Sample> all;
    const timeval wait{0, 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    for (int i = 0; i < count; i++, std::this_thread::sleep_for(5ms)) {
        Message m{{'L', 'A', 'T', '1'}, htonl(i), wire(now()), 0, 0};
        send(fd, &m, sizeof m, 0);
        if (recv(fd, &m, sizeof m, 0) == sizeof m &&
            ntohl(m.seq) == static_cast<std::uint32_t>(i))
            all.push_back(exchange(m, now()));
    }
    if (all.empty()) return std::println(stderr, "no answer"), 1;
    const auto best = std::ranges::min(all, {}, &Sample::rtt); // projection on one member
    std::ranges::sort(all, {}, &Sample::forward);
    using ms = duration<double, std::milli>;
    const auto p = [&](std::size_t q) {
        return ms(all[(all.size() - 1) * q / 100].forward - best.offset).count();
    };
    std::println("answers {}/{}, rtt min {:.3f} ms, clock offset {:.3f} ms", all.size(), count,
                 ms(best.rtt).count(), ms(best.offset).count());
    std::println("one-way p50 {:.3f} ms, p95 {:.3f} ms, p99 {:.3f} ms, max {:.3f} ms", p(50),
                 p(95), p(99), p(100));
    return 0;
}
// BOOK:end

int serve(int fd) {
    Message m;
    sockaddr_in from;
    socklen_t len = sizeof from;
    while (recvfrom(fd, &m, sizeof m, 0, reinterpret_cast<sockaddr *>(&from), &len) >= 0) {
        const auto t2 = now();
        if (std::memcmp(m.magic, "LAT1", 4) != 0) continue;
        m.t2 = wire(t2), m.t3 = wire(now());
        sendto(fd, &m, sizeof m, 0, reinterpret_cast<sockaddr *>(&from), len);
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 3)
        return std::println(stderr, "usage: latency serve PORT | probe HOST PORT COUNT"), 2;
    if (const char *s = std::getenv("CLOCK_SKEW_MS")) skew = milliseconds(std::atoi(s));
    const bool client = argc == 5;
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{.sin_family = AF_INET,
                  .sin_port = htons(static_cast<std::uint16_t>(std::atoi(argv[client ? 3 : 2])))};
    if (client) inet_pton(AF_INET, argv[2], &a.sin_addr);
    const auto *sa = reinterpret_cast<const sockaddr *>(&a);
    if (client ? connect(fd, sa, sizeof a) : bind(fd, sa, sizeof a)) return perror("socket"), 1;
    return client ? probe(fd, std::atoi(argv[4])) : serve(fd);
}
