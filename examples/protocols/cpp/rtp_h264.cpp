// rtp_h264.cpp: a small RTP packetizer and depacketizer for H.264 (RFC 3550, RFC 6184).
//   rtp_h264 send HOST PORT FPS [LOSS%] < in.h264     Annex B elementary stream
//   rtp_h264 recv PORT > out.h264
// Single NAL unit packets and FU-A fragments. LOSS drops packets on purpose.
// Build: g++ -std=c++23 -O2 -Wall rtp_h264.cpp -o rtp_h264
#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <iostream>
#include <iterator>
#include <print>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
constexpr std::size_t kMtuPayload = 1200;       // leaves room for IPv6, SRTP, and tunnels

void append(Bytes& to, View what) { to.insert(to.end(), what.begin(), what.end()); }

// BOOK:header
struct RtpHeader {
    bool marker{};                              // last packet of the picture
    std::uint8_t type{96};                      // dynamic payload type, defined in the SDP
    std::uint16_t seq{};
    std::uint32_t ts{}, ssrc{};                 // 90 kHz clock for video

    void write(Bytes& out) const {
        out.insert(out.end(), {0x80, std::uint8_t(marker << 7 | type),
            std::uint8_t(seq >> 8), std::uint8_t(seq),
            std::uint8_t(ts >> 24), std::uint8_t(ts >> 16), std::uint8_t(ts >> 8),
            std::uint8_t(ts),
            std::uint8_t(ssrc >> 24), std::uint8_t(ssrc >> 16), std::uint8_t(ssrc >> 8),
            std::uint8_t(ssrc)});
    }
    static std::expected<std::pair<RtpHeader, View>, const char*> parse(View p) {
        if (p.size() < 12 || p[0] >> 6 != 2) return std::unexpected("not RTP version 2");
        std::size_t off = 12 + 4 * (p[0] & 15);                     // contributing sources
        if (p[0] & 0x10) {                                          // header extension
            if (p.size() < off + 4) return std::unexpected("truncated extension");
            off += 4 + 4 * (p[off + 2] << 8 | p[off + 3]);
        }
        std::size_t pad = p[0] & 0x20 ? p.back() : 0;
        if (off + pad > p.size()) return std::unexpected("truncated packet");
        auto be32 = [&](int i) {
            return std::uint32_t(p[i]) << 24 | p[i+1] << 16 | p[i+2] << 8 | p[i+3];
        };
        RtpHeader h{bool(p[1] >> 7), std::uint8_t(p[1] & 127), std::uint16_t(p[2] << 8 | p[3]),
                    be32(4), be32(8)};
        return std::pair{h, p.subspan(off, p.size() - off - pad)};
    }
};
// BOOK:end

std::vector<View> split_annexb(View s) {        // NAL units between start codes
    std::vector<View> out;
    std::size_t start = 0;
    bool in = false;
    for (std::size_t i = 0; i + 2 < s.size(); ++i)
        if (s[i] == 0 && s[i+1] == 0 && s[i+2] == 1) {
            if (in) {
                std::size_t end = i;
                while (end > start && s[end-1] == 0) --end;
                out.push_back(s.subspan(start, end - start));
            }
            start = i += 3; in = true; --i;
        }
    if (in) out.push_back(s.subspan(start));
    return out;
}

// BOOK:packetize
template <class Send>
void packetize(View nal, RtpHeader& h, bool last_of_picture, Send&& send) {
    if (nal.size() <= kMtuPayload) {                        // single NAL unit packet
        h.marker = last_of_picture;
        Bytes p; h.write(p);
        append(p, nal);
        send(p); ++h.seq;
        return;
    }
    const std::uint8_t indicator = (nal[0] & 0xe0) | 28, type = nal[0] & 0x1f;      // FU-A
    for (View rest = nal.subspan(1); !rest.empty();) {
        const auto n = std::min(rest.size(), kMtuPayload - 2);
        const bool first = rest.size() == nal.size() - 1, end = n == rest.size();
        h.marker = end && last_of_picture;
        Bytes p; h.write(p);
        p.push_back(indicator);
        p.push_back(std::uint8_t(first << 7 | end << 6 | type));
        append(p, rest.first(n));
        send(p); ++h.seq;
        rest = rest.subspan(n);
    }
}
// BOOK:end

int send_mode(const std::string& host, int port, double fps, double loss) {
    Bytes in{std::istreambuf_iterator<char>(std::cin), {}};
    sockaddr_in a{.sin_family = AF_INET, .sin_port = htons(port), .sin_addr = {}, .sin_zero = {}};
    inet_pton(AF_INET, host.c_str(), &a.sin_addr);
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    std::mt19937 rng{42};
    std::uniform_real_distribution<> pct{0, 100};
    RtpHeader h{.seq = std::uint16_t(rng()), .ts = std::uint32_t(rng()), .ssrc = std::uint32_t(rng())};
    std::size_t sent = 0, dropped = 0;
    auto out = [&](const Bytes& p) {
        ++sent;
        if (pct(rng) < loss) { ++dropped; return; }
        sendto(s, p.data(), p.size(), 0, reinterpret_cast<sockaddr*>(&a), sizeof a);
        if (sent % 20 == 0)                                 // pacing: no burst of 100 packets
            std::this_thread::sleep_for(std::chrono::microseconds(200));
    };
    auto due = std::chrono::steady_clock::now();
    const auto nals = split_annexb(in);
    for (std::size_t i = 0; i < nals.size(); ++i) {
        const int t = nals[i][0] & 31;
        const bool vcl = t >= 1 && t <= 5;
        // One slice per picture is assumed: a new slice is a new picture
        packetize(nals[i], h, vcl, out);
        if (vcl) {
            h.ts += std::uint32_t(std::lround(90000 / fps));
            due += std::chrono::microseconds(std::lround(1e6 / fps));
            std::this_thread::sleep_until(due);
        }
    }
    std::println(stderr, "sender: {} NAL units, {} packets, {} dropped on purpose", nals.size(), sent, dropped);
    close(s);
    return 0;
}

int recv_mode(int port) {
    sockaddr_in a{.sin_family = AF_INET, .sin_port = htons(port), .sin_addr = {}, .sin_zero = {}};
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) { perror("bind"); return 1; }
    pollfd p{.fd = s, .events = POLLIN, .revents = 0};
    std::array<std::uint8_t, 2048> buf;
    Bytes nal;
    std::size_t packets = 0, lost = 0, broken = 0;
    std::uint16_t expected = 0;
    bool started = false, damaged = false;
    double jitter = 0, last_transit = 0;
    auto emit = [&](View v) {
        constexpr std::uint8_t sc[] = {0, 0, 0, 1};
        fwrite(sc, 1, 4, stdout); fwrite(v.data(), 1, v.size(), stdout);
    };
    while (poll(&p, 1, packets ? 2000 : 15000) > 0) {
        const auto n = recv(s, buf.data(), buf.size(), 0);
        const auto r = RtpHeader::parse({buf.data(), std::size_t(n)});
        if (!r) continue;
        const auto& [h, pay] = *r;
        // BOOK:receive
        // Arrival time in RTP units; interarrival jitter of RFC 3550, section 6.4.1
        const double now = std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count() * 90000;
        const double transit = now - h.ts;
        if (started) jitter += (std::abs(transit - last_transit) - jitter) / 16;
        last_transit = transit;
        const std::uint16_t gap = h.seq - expected;             // modulo 65536
        if (started && gap != 0) {
            if (gap > 32768) continue;                          // late or duplicated packet
            lost += gap; damaged = true;
        }
        started = true; expected = h.seq + 1; ++packets;
        if (pay.empty()) continue;
        if (const int t = pay[0] & 31; t < 24) {                // single NAL unit
            emit(pay); damaged = false;
        } else if (t == 28 && pay.size() > 2) {                 // FU-A
            if (pay[1] & 0x80) {                                // start of the NAL unit
                nal.assign(1, std::uint8_t((pay[0] & 0xe0) | (pay[1] & 31)));
                damaged = false;
            }
            append(nal, pay.subspan(2));
            if (pay[1] & 0x40) {                                // end
                if (damaged) ++broken; else emit(nal);
            }
        }
        // BOOK:end
    }
    std::println(stderr, "receiver: {} packets, {} lost ({:.2f} %), {} incomplete NAL units, jitter {:.2f} ms",
                 packets, lost, 100.0 * lost / std::max<std::size_t>(1, packets + lost), broken, jitter / 90);
    return 0;
}

int main(int argc, char** argv) {
    std::span args(argv, argc);
    if (argc >= 5 && std::string(args[1]) == "send")
        return send_mode(args[2], std::stoi(args[3]), std::stod(args[4]), argc > 5 ? std::stod(args[5]) : 0);
    if (argc == 3 && std::string(args[1]) == "recv") return recv_mode(std::stoi(args[2]));
    std::println(stderr, "usage: rtp_h264 send HOST PORT FPS [LOSS%] | recv PORT");
    return 2;
}
