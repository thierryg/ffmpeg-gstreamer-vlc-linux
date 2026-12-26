// player.cpp: play a file without a window, seek one time, report the events. C++23.
//   g++ -std=c++23 player.cpp -o player $(pkg-config --cflags --libs libvlc)
#include <print>
#include "vlc.hpp"
using namespace std::chrono_literals;

template <class... F> struct overloaded : F... { using F::operator()...; };

int main(int argc, char **argv)
{
    if (argc < 2) { std::println(stderr, "usage: {} FILE", argv[0]); return 2; }
    auto vlc = vlcxx::make_instance({"--quiet", "--vout=vdummy", "--aout=adummy"});
    if (!vlc) { std::println(stderr, "{}", vlc.error()); return 1; }

    vlcxx::Media media{libvlc_media_new_path(vlc->get(), argv[1])};
    vlcxx::Player player{libvlc_media_player_new_from_media(media.get())};
    vlcxx::EventQueue events{player.get()};     // declared after the player: destroyed before it

    if (libvlc_media_player_play(player.get()) < 0) return 1;
    int status = -1, times = 0;
    while (status < 0) {
        auto ev = events.pop(10s);
        if (!ev) { std::println(stderr, "no event for 10 s"); status = 1; break; }
        std::visit(overloaded{
            [&](vlcxx::Playing) {
                std::println("playing, length {} ms, seek to 50 %",
                             libvlc_media_player_get_length(player.get()));
                libvlc_media_player_set_position(player.get(), .5f);
            },
            [&](vlcxx::Time t) { if (times++ % 5 == 0) std::println("time {}", t.value); },
            [&](vlcxx::Ended) { std::println("end"); status = 0; },
            [&](vlcxx::Failed) { std::println("error"); status = 1; }}, *ev);
    }
    libvlc_media_player_stop(player.get());
    return status;
}
