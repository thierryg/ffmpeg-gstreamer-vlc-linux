/* audio.c: one JSON line for each PCM of each sound card, with its limits. Nothing is recorded.
 * gcc -std=gnu17 -O2 -Wall -o audio audio.c -lasound */
#include <alsa/asoundlib.h>

// BOOK:audio
static void pcm(const char *card, int c, int d, snd_pcm_stream_t dir)
{
    char name[32];
    snd_pcm_t *h;
    snd_pcm_hw_params_t *p;
    unsigned cmin, cmax, rmin, rmax;
    int sub = 0;
    snprintf(name, sizeof name, "hw:%d,%d", c, d);
    if (snd_pcm_open(&h, name, dir, SND_PCM_NONBLOCK) < 0)
        return;                          /* no such direction, or busy (EBUSY) */
    snd_pcm_hw_params_alloca(&p);
    snd_pcm_hw_params_any(h, p);         /* "all that is possible", not a choice */
    snd_pcm_hw_params_get_channels_min(p, &cmin);
    snd_pcm_hw_params_get_channels_max(p, &cmax);
    snd_pcm_hw_params_get_rate_min(p, &rmin, &sub);
    snd_pcm_hw_params_get_rate_max(p, &rmax, &sub);
    printf("{\"pcm\":\"%s\",\"card\":\"%s\",\"direction\":\"%s\",\"channels\":[%u,%u],"
           "\"rates\":[%u,%u],\"formats\":[", name, card, snd_pcm_stream_name(dir),
           cmin, cmax, rmin, rmax);
    const char *sep = "";
    for (snd_pcm_format_t f = 0; f <= SND_PCM_FORMAT_LAST; f++)
        if (snd_pcm_hw_params_test_format(h, p, f) == 0) {
            printf("%s\"%s\"", sep, snd_pcm_format_name(f));
            sep = ",";
        }
    puts("]}");
    snd_pcm_close(h);
}
// BOOK:end

int main(void)
{
    for (int c = -1; snd_card_next(&c) == 0 && c >= 0;) {
        char ctl[16], *card = NULL;
        snd_ctl_t *h;
        snprintf(ctl, sizeof ctl, "hw:%d", c);
        if (snd_card_get_name(c, &card) < 0 || snd_ctl_open(&h, ctl, 0) < 0)
            continue;
        for (int d = -1; snd_ctl_pcm_next_device(h, &d) == 0 && d >= 0;) {
            pcm(card, c, d, SND_PCM_STREAM_PLAYBACK);
            pcm(card, c, d, SND_PCM_STREAM_CAPTURE);
        }
        snd_ctl_close(h);
        free(card);
    }
    return 0;
}
