// AES67 sender: L24, 48 kHz, 1 ms or 125 us packets, RTP time stamps derived from the TAI clock.
//
//   aes67 HOST PORT SECONDS [PACKET_US] [CHANNELS]      also prints the SDP
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <print>
#include <span>
#include <vector>

constexpr std::int64_t second = 1'000'000'000;
constexpr int rate = 48000;

std::int64_t tai() {
    timespec t{};
    clock_gettime(CLOCK_TAI, &t);
    return t.tv_sec * second + t.tv_nsec;
}

// BOOK:sdp
std::string sdp(std::string_view host, int port, int packet_us, int channels) {
    return std::format(
        "v=0\r\no=- 1 1 IN IP4 {0}\r\ns=AES67 example\r\nc=IN IP4 {0}\r\nt=0 0\r\n"
        "m=audio {1} RTP/AVP 97\r\na=rtpmap:97 L24/{2}/{3}\r\na=ptime:{4}\r\n"
        "a=ts-refclk:ptp=IEEE1588-2008:00-00-00-FF-FE-00-00-00:0\r\n"      // the grandmaster
        "a=mediaclk:direct=0\r\n",                       // RTP time = media clock, offset 0
        host, port, rate, channels, packet_us / 1000.0);
}
// BOOK:end

// BOOK:send
void stream(int fd, int seconds, int packet_us, int channels) {
    const int samples = rate * packet_us / 1'000'000;    // 48 for 1 ms, 6 for 125 us
    std::vector<std::uint8_t> p(12 + samples * channels * 3);
    // First sample on a multiple of the packet time since the epoch: all senders are aligned.
    std::int64_t sample = (tai() / second + 1) * rate;
    std::uint16_t seq = 0;
    const std::int64_t end = sample + std::int64_t{seconds} * rate;
    for (; sample < end; sample += samples) {
        p[0] = 0x80, p[1] = 97;
        const auto put32 = [&](int at, std::uint32_t v) {
            for (int i = 0; i < 4; i++) p[at + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
        };
        p[2] = static_cast<std::uint8_t>(seq >> 8), p[3] = static_cast<std::uint8_t>(seq);
        seq++;
        put32(4, static_cast<std::uint32_t>(sample));    // the time stamp counts samples
        put32(8, 0x00AE5067);
        for (int i = 0; i < samples; i++) {
            const double phase = std::fmod(1000.0 * static_cast<double>(sample + i) / rate, 1.0);
            const double x = std::sin(2 * std::numbers::pi * phase) / 2;
            const int v = static_cast<int>(x * 8388607);
            for (int c = 0; c < channels; c++) {         // interleaved, big-endian, 3 bytes
                auto *b = &p[12 + (i * channels + c) * 3];
                b[0] = static_cast<std::uint8_t>(v >> 16);
                b[1] = static_cast<std::uint8_t>(v >> 8), b[2] = static_cast<std::uint8_t>(v);
            }
        }
        // A packet leaves when its last sample exists.
        const std::int64_t due = (sample + samples) / rate * second
                               + (sample + samples) % rate * second / rate;
        const timespec t{due / second, due % second};
        clock_nanosleep(CLOCK_TAI, TIMER_ABSTIME, &t, nullptr);
        send(fd, p.data(), p.size(), 0);
    }
}
// BOOK:end

int main(int argc, char **argv) {
    const std::span a(argv, argc);
    if (argc < 4) return std::cerr << "usage: aes67 HOST PORT SECONDS [PACKET_US] [CHANNELS]\n", 2;
    const int port = std::atoi(a[2]), us = argc > 4 ? std::atoi(a[4]) : 1000,
              ch = argc > 5 ? std::atoi(a[5]) : 2;
    const int fd = socket(AF_INET, SOCK_DGRAM, 0), dscp = 34 << 2;                // AF41
    setsockopt(fd, IPPROTO_IP, IP_TOS, &dscp, sizeof dscp);
    sockaddr_in to{};
    to.sin_family = AF_INET, to.sin_port = htons(static_cast<std::uint16_t>(port));
    inet_pton(AF_INET, a[1], &to.sin_addr);
    if (connect(fd, reinterpret_cast<sockaddr *>(&to), sizeof to)) return perror("connect"), 1;
    std::cout << sdp(a[1], port, us, ch) << std::flush;
    stream(fd, std::atoi(a[3]), us, ch);
    close(fd);
}
