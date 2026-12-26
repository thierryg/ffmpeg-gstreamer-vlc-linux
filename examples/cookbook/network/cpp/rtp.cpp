// rtp.cpp: RTP sender and receiver with the statistics of RFC 3550 (same contract as rtp.c).
// Build: g++ -std=c++23 -O2 -Wall rtp.cpp -o rtp
#include <arpa/inet.h>
#include <sys/socket.h>

#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <print>
#include <thread>

using namespace std::chrono;

// BOOK:stats
struct Statistics {
    double rate; // units of the RTP clock per second
    std::uint32_t first = 0, high = 0, received = 0, reordered = 0;
    double jitter = 0, transit = 0;

    void add(std::uint16_t seq, std::uint32_t ts, steady_clock::time_point now) {
        const double at = duration<double>(now.time_since_epoch()).count() * rate;
        if (received++ == 0) {
            first = high = seq;
        } else {
            const auto step = static_cast<std::int16_t>(seq - static_cast<std::uint16_t>(high));
            if (step > 0)
                high += step;
            else
                ++reordered;
            const double d = std::remainder(at - ts - transit, 4294967296.0);
            jitter += (std::abs(d) - jitter) / 16;
        }
        transit = at - ts;
    }
    void print() const {
        const int expected = received ? static_cast<int>(high - first + 1) : 0;
        const int lost = expected - static_cast<int>(received);
        std::println("received {}, lost {} ({:.2f} %), reordered {}, jitter {:.2f} ms", received,
                     lost, expected ? 100.0 * lost / expected : 0, reordered,
                     jitter / rate * 1000);
    }
};
// BOOK:end

template <class T> T big_endian(T v) {
    return std::endian::native == std::endian::little ? std::byteswap(v) : v;
}

struct [[gnu::packed]] Header { // 12 bytes, network order
    std::uint8_t version = 0x80, type = 96;
    std::uint16_t seq;
    std::uint32_t ts, ssrc = big_endian(0xC0DEu);
};

int receive(int fd, double rate) {
    const auto wait = [fd](int s) {
        timeval t{s, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    };
    Statistics s{rate};
    std::array<std::uint8_t, 2048> p;
    wait(10);
    for (ssize_t n; (n = recv(fd, p.data(), p.size(), 0)) > 0; wait(1)) {
        const auto now = steady_clock::now();
        if (n < 12 || p[0] >> 6 != 2 || (p[1] >= 192 && p[1] < 224)) continue; // RTCP
        const auto *h = reinterpret_cast<const Header *>(p.data());
        s.add(big_endian(std::uint16_t{h->seq}), big_endian(std::uint32_t{h->ts}), now);
    }
    s.print();
    return s.received == 0;
}

void transmit(int fd, int packets) {
    constexpr int samples = 480;
    struct [[gnu::packed]] {
        Header h;
        std::uint16_t pcm[samples];
    } p;
    auto due = steady_clock::now();
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(packets); i++, due += 10ms) {
        p.h.seq = big_endian(static_cast<std::uint16_t>(65500 + i));
        p.h.ts = big_endian(i * samples);
        for (int k = 0; k < samples; k++)
            p.pcm[k] = big_endian(static_cast<std::uint16_t>(static_cast<std::int16_t>(
                8000 * std::sin(2 * std::numbers::pi * 1000 * (i * samples + k) / 48000))));
        std::this_thread::sleep_until(due);
        send(fd, &p, sizeof p, 0);
    }
}

int main(int argc, char **argv) {
    if (argc < 3)
        return std::println(stderr, "usage: rtp send HOST PORT PACKETS | recv PORT [RATE]"), 2;
    const bool sender = argc == 5;
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{.sin_family = AF_INET,
                  .sin_port = htons(static_cast<std::uint16_t>(std::atoi(argv[sender ? 3 : 2])))};
    const auto *sa = reinterpret_cast<const sockaddr *>(&a);
    if (sender) {
        inet_pton(AF_INET, argv[2], &a.sin_addr);
        if (connect(fd, sa, sizeof a)) return perror("connect"), 1;
        return transmit(fd, std::atoi(argv[4])), 0;
    }
    if (bind(fd, sa, sizeof a)) return perror("bind"), 1;
    return receive(fd, argc > 3 ? std::atof(argv[3]) : 48000);
}
