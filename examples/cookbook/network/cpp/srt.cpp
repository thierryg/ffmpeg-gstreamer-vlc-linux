// srt.cpp: MPEG-TS over SRT, libsrt behind a small RAII class (same contract as srt.c).
// Build: g++ -std=c++23 -O2 -Wall srt.cpp -o srt $(pkg-config --cflags --libs srt)
#include <arpa/inet.h>
#include <srt/srt.h>

#include <array>
#include <cstdlib>
#include <expected>
#include <iostream>
#include <print>
#include <span>
#include <string>
#include <thread>
#include <utility>

class Srt {
    SRTSOCKET s_ = SRT_INVALID_SOCK;
    struct Adopt {}; // SRTSOCKET is an int: avoid a mistake
    Srt(Adopt, SRTSOCKET s) : s_(s) {}
    template <class T> void set(SRT_SOCKOPT o, const T &v) {
        srt_setsockflag(s_, o, &v, sizeof v);
    }

    // BOOK:raii
public:
    using Result = std::expected<Srt, std::string>;
    explicit Srt(int latency) : s_(srt_create_socket()) {
        set(SRTO_LATENCY, latency);
        if (const char *p = std::getenv("SRT_PASS"))
            srt_setsockflag(s_, SRTO_PASSPHRASE, p, static_cast<int>(std::string_view(p).size()));
    }
    Srt(Srt &&o) noexcept : s_(std::exchange(o.s_, SRT_INVALID_SOCK)) {}
    Srt &operator=(Srt &&o) noexcept { return std::swap(s_, o.s_), *this; }
    ~Srt() {
        if (s_ != SRT_INVALID_SOCK) srt_close(s_);
    }

    static Result connect(const sockaddr_in &to, int latency) {
        Srt s(latency);
        if (srt_connect(s.s_, reinterpret_cast<const sockaddr *>(&to), sizeof to) == SRT_ERROR)
            return std::unexpected(srt_getlasterror_str());
        return s;
    }
    static Result accept_one(const sockaddr_in &me, int latency) {
        Srt s(latency);
        if (srt_bind(s.s_, reinterpret_cast<const sockaddr *>(&me), sizeof me) == SRT_ERROR ||
            srt_listen(s.s_, 1) == SRT_ERROR)
            return std::unexpected(srt_getlasterror_str());
        return Srt(Adopt{}, srt_accept(s.s_, nullptr, nullptr)); // the listener closes here
    }
    bool send(std::span<const char> b) {
        return srt_sendmsg2(s_, b.data(), int(b.size()), nullptr) > 0;
    }
    std::span<char> receive(std::span<char> b) {
        const int n = srt_recvmsg(s_, b.data(), static_cast<int>(b.size()));
        return b.first(n > 0 ? static_cast<std::size_t>(n) : 0);
    }
    // BOOK:end
    SRT_TRACEBSTATS statistics() {
        SRT_TRACEBSTATS t;
        srt_bstats(s_, &t, 0);
        return t;
    }
};

int run(int argc, char **argv) {
    const bool caller = argc == 5;
    const int latency = std::atoi(argv[argc - 1]);
    sockaddr_in a{.sin_family = AF_INET,
                  .sin_port = htons(static_cast<std::uint16_t>(std::atoi(argv[argc - 2])))};
    if (caller) inet_pton(AF_INET, argv[2], &a.sin_addr);
    auto s = caller ? Srt::connect(a, latency) : Srt::accept_one(a, latency);
    if (!s) return std::println(stderr, "{}", s.error()), 1;
    std::array<char, 1316> b;
    if (caller) {
        while (std::cin.read(b.data(), b.size()), std::cin.gcount() > 0)
            if (!s->send(std::span(b).first(static_cast<std::size_t>(std::cin.gcount()))))
                return 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(latency + 200));
        const auto t = s->statistics();
        std::println(stderr, "sent {} packets, retransmitted {}, rtt {:.1f} ms", t.pktSentTotal,
                     t.pktRetransTotal, t.msRTT);
    } else {
        for (auto p = s->receive(b); !p.empty(); p = s->receive(b))
            std::cout.write(p.data(), std::ssize(p));
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4)
        return std::println(stderr, "usage: srt listen PORT LATENCY | call HOST PORT LATENCY"), 2;
    std::ios::sync_with_stdio(false);
    srt_startup();
    const int r = run(argc, argv);
    srt_cleanup(); // after the destructor of the socket
    return r;
}
