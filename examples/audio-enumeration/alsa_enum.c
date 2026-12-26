/* alsa_enum.c: enumerate every ALSA card, PCM device and capability, without starting a stream.
 * Build: gcc -O2 -Wall -o alsa_enum alsa_enum.c -lasound
 * Usage: ./alsa_enum [--hints] [--open]
 *   --hints  also list the names of the configuration (plug-ins), as "aplay -L" does
 *   --open   open each free hw: device to test formats, rates and channels (no sound) */
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <string.h>

/* BOOK:caps */
static void print_capabilities(const char *name, snd_pcm_stream_t dir)
{
    static const snd_pcm_format_t formats[] = {
        SND_PCM_FORMAT_S16_LE, SND_PCM_FORMAT_S24_3LE, SND_PCM_FORMAT_S24_LE,
        SND_PCM_FORMAT_S32_LE, SND_PCM_FORMAT_FLOAT_LE, SND_PCM_FORMAT_IEC958_SUBFRAME_LE };
    static const unsigned rates[] = { 8000, 16000, 32000, 44100, 48000, 96000, 192000 };
    snd_pcm_t *pcm;
    snd_pcm_hw_params_t *hw;
    unsigned lo, hi;
    snd_pcm_uframes_t blo, bhi;

    /* NONBLOCK: a device in use returns -EBUSY at once in place of waiting for its release */
    int err = snd_pcm_open(&pcm, name, dir, SND_PCM_NONBLOCK);
    if (err < 0) {
        printf("      cannot open: %s\n", snd_strerror(err));
        return;
    }
    snd_pcm_hw_params_alloca(&hw);
    if ((err = snd_pcm_hw_params_any(pcm, hw)) < 0) { /* the complete configuration space */
        printf("      no configuration: %s\n", snd_strerror(err));
        snd_pcm_close(pcm);
        return;
    }
    printf("      formats :");
    for (size_t i = 0; i < sizeof formats / sizeof *formats; i++)
        if (snd_pcm_hw_params_test_format(pcm, hw, formats[i]) == 0)
            printf(" %s", snd_pcm_format_name(formats[i]));
    printf("\n      rates   :");
    for (size_t i = 0; i < sizeof rates / sizeof *rates; i++)
        if (snd_pcm_hw_params_test_rate(pcm, hw, rates[i], 0) == 0)
            printf(" %u", rates[i]);
    snd_pcm_hw_params_get_rate_min(hw, &lo, NULL);
    snd_pcm_hw_params_get_rate_max(hw, &hi, NULL);
    printf("  (range %u-%u)\n      channels:", lo, hi);
    snd_pcm_hw_params_get_channels_min(hw, &lo);
    snd_pcm_hw_params_get_channels_max(hw, &hi);
    for (unsigned c = lo; c <= hi && c <= 32; c++)
        if (snd_pcm_hw_params_test_channels(pcm, hw, c) == 0)
            printf(" %u", c);
    snd_pcm_hw_params_get_buffer_size_min(hw, &blo);
    snd_pcm_hw_params_get_buffer_size_max(hw, &bhi);
    printf("\n      buffer  : %lu-%lu frames, mmap %s, pause %s\n", blo, bhi,
           snd_pcm_hw_params_test_access(pcm, hw, SND_PCM_ACCESS_MMAP_INTERLEAVED) ? "no" : "yes",
           snd_pcm_hw_params_can_pause(hw) ? "yes" : "no");
    snd_pcm_close(pcm);
}
/* BOOK:end */

/* BOOK:cards */
static int list_card(int card, int open_devices)
{
    char ctl_name[16], hw_name[32], *name = NULL, *longname = NULL;
    snd_ctl_t *ctl;
    snd_ctl_card_info_t *ci;
    snd_pcm_info_t *pi;
    int dev = -1, found = 0, err;

    snprintf(ctl_name, sizeof ctl_name, "hw:%d", card);
    if ((err = snd_ctl_open(&ctl, ctl_name, 0)) < 0) {       /* /dev/snd/controlC<card> */
        fprintf(stderr, "card %d: %s\n", card, snd_strerror(err));
        return 0;
    }
    snd_ctl_card_info_alloca(&ci);
    snd_ctl_card_info(ctl, ci);
    snd_card_get_name(card, &name);
    snd_card_get_longname(card, &longname);
    printf("card %d: id=%s driver=%s name=\"%s\"\n        long=\"%s\" mixer=\"%s\"\n", card,
           snd_ctl_card_info_get_id(ci), snd_ctl_card_info_get_driver(ci), name, longname,
           snd_ctl_card_info_get_mixername(ci));
    free(name);
    free(longname);

    if (snd_pcm_info_malloc(&pi) < 0)
        return 0;
    while (snd_ctl_pcm_next_device(ctl, &dev) == 0 && dev >= 0) {
        for (int dir = SND_PCM_STREAM_PLAYBACK; dir <= SND_PCM_STREAM_CAPTURE; dir++) {
            snd_pcm_info_set_device(pi, dev);
            snd_pcm_info_set_subdevice(pi, 0);
            snd_pcm_info_set_stream(pi, dir);
            if ((err = snd_ctl_pcm_info(ctl, pi)) < 0) {
                if (err != -ENOENT)                          /* ENOENT: no such direction */
                    printf("  pcm %d: %s\n", dev, snd_strerror(err));
                continue;
            }
            snprintf(hw_name, sizeof hw_name, "hw:%d,%d", card, dev);
            printf("  %-8s %-7s \"%s\" (%s), %s: %u free of %u\n", hw_name,
                   dir ? "capture" : "play", snd_pcm_info_get_name(pi), snd_pcm_info_get_id(pi),
                   snd_pcm_info_get_subdevice_name(pi),
                   snd_pcm_info_get_subdevices_avail(pi), snd_pcm_info_get_subdevices_count(pi));
            if (open_devices)
                print_capabilities(hw_name, dir);
            found++;
        }
    }
    snd_pcm_info_free(pi);
    snd_ctl_close(ctl);
    return found;
}
/* BOOK:end */

/* BOOK:hints */
static void list_hints(void)
{
    void **hints;
    if (snd_device_name_hint(-1, "pcm", &hints) < 0)         /* -1: all the cards */
        return;
    for (void **h = hints; *h; h++) {
        char *name = snd_device_name_get_hint(*h, "NAME");
        char *desc = snd_device_name_get_hint(*h, "DESC");
        char *ioid = snd_device_name_get_hint(*h, "IOID");   /* NULL: both directions */
        if (desc)
            for (char *p = desc; (p = strchr(p, '\n')); )
                *p = ' ';
        printf("%-34s %-6s %s\n", name, ioid ? ioid : "both", desc ? desc : "");
        free(name); free(desc); free(ioid);
    }
    snd_device_name_free_hint(hints);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    int card = -1, n = 0, hints = 0, open_devices = 0;
    for (int i = 1; i < argc; i++) {
        hints |= !strcmp(argv[i], "--hints");
        open_devices |= !strcmp(argv[i], "--open");
    }
    while (snd_card_next(&card) == 0 && card >= 0)
        n += list_card(card, open_devices);
    printf("%d PCM streams\n", n);
    if (hints)
        list_hints();
    snd_config_update_free_global();                         /* clean report under valgrind */
    return n ? 0 : 1;
}
