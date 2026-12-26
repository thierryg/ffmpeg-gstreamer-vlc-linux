// vlc.hpp: a small C++23 layer over LibVLC 3: ownership, errors, and events as a queue.
#pragma once
#include <chrono>
#include <condition_variable>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>
#include <vlc/vlc.h>

namespace vlcxx {
// BOOK:raii
template <auto Release>
struct Deleter { void operator()(auto *p) const noexcept { Release(p); } };
template <class T, auto Release>
using Handle = std::unique_ptr<T, Deleter<Release>>;

using Instance = Handle<libvlc_instance_t, libvlc_release>;
using Media    = Handle<libvlc_media_t, libvlc_media_release>;
using Player   = Handle<libvlc_media_player_t, libvlc_media_player_release>;

inline std::expected<Instance, std::string> make_instance(std::vector<const char *> args)
{
    if (auto *p = libvlc_new(static_cast<int>(args.size()), args.data()))
        return Instance{p};
    const char *e = libvlc_errmsg();
    return std::unexpected(e ? e : "libvlc_new failed: check the options and the plug-in path");
}
// BOOK:end

// BOOK:queue
struct Playing {};
struct Ended {};
struct Failed {};
struct Time { std::chrono::milliseconds value; };
using Event = std::variant<Playing, Ended, Failed, Time>;

// LibVLC calls push() from its threads; the application calls pop() from its own thread,
// where every LibVLC function is allowed.
class EventQueue {
public:
    explicit EventQueue(libvlc_media_player_t *mp) : em_{libvlc_media_player_event_manager(mp)}
    {
        for (auto t : types) libvlc_event_attach(em_, t, &EventQueue::push, this);
    }
    ~EventQueue()                       // must run before the player is released
    {
        for (auto t : types) libvlc_event_detach(em_, t, &EventQueue::push, this);
    }
    EventQueue(const EventQueue &) = delete;
    EventQueue &operator=(const EventQueue &) = delete;

    std::optional<Event> pop(std::chrono::milliseconds timeout)
    {
        std::unique_lock lock{mutex_};
        if (!cond_.wait_for(lock, timeout, [this] { return !queue_.empty(); }))
            return std::nullopt;
        Event e = queue_.front();
        queue_.pop_front();
        return e;
    }

private:
    static constexpr libvlc_event_type_t types[] = {
        libvlc_MediaPlayerPlaying, libvlc_MediaPlayerEndReached,
        libvlc_MediaPlayerEncounteredError, libvlc_MediaPlayerTimeChanged};
    static void push(const libvlc_event_t *ev, void *self)
    {
        auto &q = *static_cast<EventQueue *>(self);
        Event e = Playing{};
        if (ev->type == libvlc_MediaPlayerEndReached) e = Ended{};
        if (ev->type == libvlc_MediaPlayerEncounteredError) e = Failed{};
        if (ev->type == libvlc_MediaPlayerTimeChanged)
            e = Time{std::chrono::milliseconds{ev->u.media_player_time_changed.new_time}};
        std::lock_guard lock{q.mutex_};
        q.queue_.push_back(e);
        q.cond_.notify_one();
    }
    libvlc_event_manager_t *em_;
    std::mutex mutex_;
    std::condition_variable cond_;
    std::deque<Event> queue_;
};
// BOOK:end
}  // namespace vlcxx
