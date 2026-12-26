// frames.cpp: video frames in a sealed memfd, passed through a Unix socket.
// frames send SOCKET COUNT FPS  |  frames recv SOCKET
// g++ -std=c++23 -O2 -Wall -o frames frames.cpp
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <print>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

struct Hello {
    char magic[4];
    std::uint32_t w, h, slots, size;
};
struct Ready {
    std::uint32_t slot, seq;
    std::uint64_t t;
};
using Clock = std::chrono::steady_clock;  // CLOCK_MONOTONIC on Linux
constexpr std::uint32_t W = 1920, H = 1080, slots = 4, size = W * H * 3 / 2;

/// Owns a descriptor. Movable, not copyable: a double close() is impossible.
class Fd {
    int fd_;

public:
    explicit Fd(int fd, const char *what = "descriptor") : fd_(fd) {
        if (fd < 0) throw std::system_error(errno, std::generic_category(), what);
    }
    Fd(Fd &&o) noexcept : fd_(std::exchange(o.fd_, -1)) {}
    ~Fd() {
        if (fd_ >= 0) close(fd_);
    }
    int get() const { return fd_; }
};

// BOOK:frames
/// Owns a mapping and gives each slot as a span: the length travels with the pointer.
template <typename Byte>
class Frames {
    std::span<Byte> all_;
    std::uint32_t size_;

public:
    Frames(int fd, std::uint32_t n, std::uint32_t size) : size_(size) {
        const int access = std::is_const_v<Byte> ? PROT_READ : PROT_READ | PROT_WRITE;
        void *p = mmap(nullptr, std::size_t{n} * size, access, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) throw std::system_error(errno, std::generic_category(), "mmap");
        all_ = {static_cast<Byte *>(p), std::size_t{n} * size};
    }
    Frames(const Frames &) = delete;
    ~Frames() { munmap(const_cast<std::uint8_t *>(all_.data()), all_.size()); }
    std::span<Byte> operator[](std::uint32_t i) const {
        if (i >= all_.size() / size_) throw std::out_of_range("slot");  // data of a peer
        return all_.subspan(std::size_t{i} * size_, size_);
    }
};
// BOOK:end

ssize_t message(int s, Hello &h, int &fd, bool sending) {
    alignas(cmsghdr) char c[CMSG_SPACE(sizeof(int))]{};
    iovec io{&h, sizeof h};
    msghdr m{.msg_name = nullptr,
             .msg_namelen = 0,
             .msg_iov = &io,
             .msg_iovlen = 1,
             .msg_control = c,
             .msg_controllen = sizeof c,
             .msg_flags = 0};
    auto *x = CMSG_FIRSTHDR(&m);
    if (sending) {
        x->cmsg_len = CMSG_LEN(sizeof(int)), x->cmsg_level = SOL_SOCKET,
        x->cmsg_type = SCM_RIGHTS;
        std::memcpy(CMSG_DATA(x), &fd, sizeof fd);
        return sendmsg(s, &m, MSG_NOSIGNAL);
    }
    const auto r = recvmsg(s, &m, MSG_CMSG_CLOEXEC);
    if (r == sizeof h && (x = CMSG_FIRSTHDR(&m))) std::memcpy(&fd, CMSG_DATA(x), sizeof fd);
    return r;
}

std::uint64_t ns(Clock::time_point t) {
    return std::chrono::nanoseconds(t.time_since_epoch()).count();
}

void send_all(int s, std::uint32_t count, int fps) {
    const Fd mem(memfd_create("frames", MFD_CLOEXEC | MFD_ALLOW_SEALING), "memfd_create");
    if (ftruncate(mem.get(), off_t{slots} * size)) throw std::runtime_error("ftruncate");
    const Frames<std::uint8_t> frames(mem.get(), slots, size);
    fcntl(mem.get(), F_ADD_SEALS,
          F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_FUTURE_WRITE | F_SEAL_SEAL);
    Hello h{{'F', 'R', 'M', '1'}, W, H, slots, size};
    int fd = mem.get();
    message(s, h, fd, true);
    const auto start = Clock::now();
    for (std::uint32_t q = 0; q < count; q++) {
        std::uint32_t back;
        if (q >= slots && recv(s, &back, sizeof back, 0) != sizeof back)
            throw std::runtime_error("peer");
        if (fps)
            std::this_thread::sleep_until(start +
                                          std::chrono::nanoseconds(q * 1'000'000'000LL / fps));
        std::ranges::fill(frames[q % slots], static_cast<std::uint8_t>(q));
        const Ready r{q % slots, q, ns(Clock::now())};
        send(s, &r, sizeof r, MSG_NOSIGNAL);
    }
    // Read the last answers: close() with unread data gives ECONNRESET to the receiver.
    for (auto n = std::min(count, slots); n > 0; n--)
        if (std::uint32_t back; recv(s, &back, sizeof back, 0) != sizeof back) break;
}

void receive_all(int s) {
    Hello h{};
    int fd = -1;
    message(s, h, fd, false);
    const Fd mem(fd);
    if (std::memcmp(h.magic, "FRM1", 4) || !(fcntl(fd, F_GET_SEALS) & F_SEAL_SHRINK) ||
        lseek(fd, 0, SEEK_END) < off_t{h.slots} * h.size)
        throw std::runtime_error("bad hello");
    const Frames<const std::uint8_t> frames(fd, h.slots, h.size);
    std::vector<std::uint64_t> late;
    int errors = 0;
    std::uint64_t first = 0, last = 0;
    for (Ready r; recv(s, &r, sizeof r, 0) == sizeof r;) {
        last = ns(Clock::now());
        if (late.empty()) first = last;
        late.push_back(last - r.t);
        const auto f = frames[r.slot];
        for (std::size_t i = 0; i < f.size(); i += 4096) errors += f[i] != (r.seq & 255);
        send(s, &r.slot, sizeof r.slot, MSG_NOSIGNAL);
    }
    if (late.empty()) throw std::runtime_error("no frame");
    std::ranges::sort(late);
    const auto n = late.size();
    std::println(R"({{"frames":{},"errors":{},"p50_us":{},"p95_us":{},"fps":{:.0f}}})", n, errors,
                 late[n / 2] / 1000, late[n * 95 / 100] / 1000,
                 (n - 1) * 1e9 / (last - first + 1));
}

int main(int argc, char **argv) try {
    if (argc < 3) return 2;
    const Fd s(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0), "socket");
    sockaddr_un a{.sun_family = AF_UNIX, .sun_path = {}};
    std::strncpy(a.sun_path, argv[2], sizeof a.sun_path - 1);
    auto *address = reinterpret_cast<sockaddr *>(&a);
    if (std::string_view(argv[1]) == "send") {
        unlink(argv[2]);
        if (bind(s.get(), address, sizeof a) || listen(s.get(), 1))
            throw std::runtime_error("bind");
        const Fd peer(accept(s.get(), nullptr, nullptr), "accept");
        send_all(peer.get(), std::stoul(argv[3]), std::stoi(argv[4]));
    } else {
        for (int i = 0; connect(s.get(), address, sizeof a) && i < 200; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        receive_all(s.get());
    }
} catch (const std::exception &e) {
    std::println(stderr, "{}", e.what());
    return 1;
}
