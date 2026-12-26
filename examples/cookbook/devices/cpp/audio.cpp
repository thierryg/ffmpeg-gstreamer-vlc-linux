// audio.cpp: the PCM devices of ALSA with RAII. One JSON line for each direction.
// g++ -std=c++23 -O2 -Wall -o audio audio.cpp -lasound
#include <alsa/asoundlib.h>

#include <memory>
#include <print>
#include <string>

// BOOK:audio
using Pcm = std::unique_ptr<snd_pcm_t, decltype(&snd_pcm_close)>;
using Params = std::unique_ptr<snd_pcm_hw_params_t, decltype(&snd_pcm_hw_params_free)>;

void describe(const std::string &card, int c, int d, snd_pcm_stream_t dir) {
    const auto name = std::format("hw:{},{}", c, d);
    snd_pcm_t *raw = nullptr;
    if (snd_pcm_open(&raw, name.c_str(), dir, SND_PCM_NONBLOCK) < 0) return;
    const Pcm pcm(raw, snd_pcm_close);  // closed on each path, also with an exception
    snd_pcm_hw_params_t *space = nullptr;
    snd_pcm_hw_params_malloc(&space);
    const Params p(space, snd_pcm_hw_params_free);
    snd_pcm_hw_params_any(pcm.get(), p.get());

    // The four getters have the same shape: one small lambda replaces four local variables.
    int sub = 0;
    const auto get = [&](auto function, auto... more) {
        unsigned v = 0;
        function(p.get(), &v, more...);
        return v;
    };
    std::string formats;
    for (int f = 0; f <= SND_PCM_FORMAT_LAST; f++)
        if (const auto fmt = static_cast<snd_pcm_format_t>(f);
            snd_pcm_hw_params_test_format(pcm.get(), p.get(), fmt) == 0)
            formats +=
                std::format("{}\"{}\"", formats.empty() ? "" : ",", snd_pcm_format_name(fmt));
    std::println(R"({{"pcm":"{}","card":"{}","direction":"{}","channels":[{},{}],)"
                 R"("rates":[{},{}],"formats":[{}]}})",
                 name, card, snd_pcm_stream_name(dir), get(snd_pcm_hw_params_get_channels_min),
                 get(snd_pcm_hw_params_get_channels_max),
                 get(snd_pcm_hw_params_get_rate_min, &sub),
                 get(snd_pcm_hw_params_get_rate_max, &sub), formats);
}
// BOOK:end

int main() {
    for (int c = -1; snd_card_next(&c) == 0 && c >= 0;) {
        char *card = nullptr;
        snd_ctl_t *raw = nullptr;
        if (snd_card_get_name(c, &card) < 0) continue;
        const std::unique_ptr<char, decltype(&std::free)> keep(card, std::free);
        if (snd_ctl_open(&raw, std::format("hw:{}", c).c_str(), 0) < 0) continue;
        const std::unique_ptr<snd_ctl_t, decltype(&snd_ctl_close)> ctl(raw, snd_ctl_close);
        for (int d = -1; snd_ctl_pcm_next_device(raw, &d) == 0 && d >= 0;)
            for (auto dir : {SND_PCM_STREAM_PLAYBACK, SND_PCM_STREAM_CAPTURE})
                describe(card, c, d, dir);
    }
}
