// whip.cpp: forward an RTP stream (Opus, UDP) to a WHIP server, with libdatachannel.
//   whip RTP_PORT URL
// Build: see CMakeLists.txt (downloads and compiles libdatachannel)
#include <arpa/inet.h>
#include <csignal>
#include <sys/socket.h>

#include <condition_variable>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <rtc/rtc.hpp>
#include <stdexcept>

#include "../c/http.h"

volatile std::sig_atomic_t stopped = 0;

struct Publisher {
    rtc::PeerConnection pc{[] {
        rtc::Configuration c; // c.iceServers is empty: no STUN server
        c.disableAutoNegotiation = true;
        return c;
    }()};
    std::shared_ptr<rtc::Track> track;
    static constexpr rtc::SSRC ssrc = 0xC0DE;

    // BOOK:whip
    explicit Publisher(const std::string &url) {
        std::mutex m;
        std::condition_variable gathered;
        bool done = false;
        pc.onStateChange([](auto s) { std::cerr << "connection: " << s << '\n'; });
        pc.onGatheringStateChange([&](auto s) { // called from a thread of the library
            if (s != rtc::PeerConnection::GatheringState::Complete) return;
            {
                std::lock_guard lock(m);
                done = true;
            }
            gathered.notify_one();
        });
        rtc::Description::Audio audio("0", rtc::Description::Direction::SendOnly);
        audio.addOpusCodec(111);
        audio.addSSRC(ssrc, "cookbook");
        track = pc.addTrack(audio);
        pc.setLocalDescription(rtc::Description::Type::Offer);
        {
            std::unique_lock lock(m);
            gathered.wait(lock, [&] { return done; });
        }
        const std::string offer = *pc.localDescription();
        std::size_t n = 0;
        std::unique_ptr<char, decltype(&free)> answer(
            http(url.c_str(), "application/sdp", offer.c_str(), &n), &free);
        if (!answer) throw std::runtime_error("the WHIP server refused the offer");
        pc.setRemoteDescription(rtc::Description(std::string(answer.get(), n), "answer"));
        pc.onGatheringStateChange(nullptr); // the variables of this function disappear
    }
    void forward(std::byte *packet, std::size_t n) { // a complete RTP packet; SRTP is added here
        const auto id = htonl(ssrc);
        std::memcpy(packet + 8, &id, 4);
        if (track->isOpen()) track->send(packet, n);
    }
};
// BOOK:end

int main(int argc, char **argv) try {
    if (argc < 3) return std::cerr << "usage: whip RTP_PORT URL\n", 2;
    rtc::InitLogger(rtc::LogLevel::Warning);
    struct sigaction sa{};
    sa.sa_handler = [](int) { stopped = 1; }; // without SA_RESTART: recv() returns
    sigaction(SIGINT, &sa, nullptr);
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{.sin_family = AF_INET,
                  .sin_port = htons(static_cast<std::uint16_t>(std::atoi(argv[1])))};
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a)) return perror("bind"), 1;
    Publisher p(argv[2]);
    std::byte b[1500];
    for (ssize_t n; !stopped && (n = recv(fd, b, sizeof b, 0)) >= 12;)
        p.forward(b, static_cast<std::size_t>(n));
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
