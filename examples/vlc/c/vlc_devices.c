/* vlc_devices.c: what LibVLC can use on this machine: audio outputs and their devices,
 * filters, equalizer presets, discovery services.
 *   cc vlc_devices.c -o vlc_devices $(pkg-config --cflags --libs libvlc) */
#include <stdio.h>
#include <vlc/vlc.h>

int main(void)
{
    const char *args[] = { "--quiet" };
    libvlc_instance_t *vlc = libvlc_new(1, args);
    if (!vlc) return 1;
    printf("LibVLC %s, %s\n", libvlc_get_version(), libvlc_get_compiler());
    /* BOOK:audio */
    libvlc_audio_output_t *outs = libvlc_audio_output_list_get(vlc);
    for (libvlc_audio_output_t *o = outs; o; o = o->p_next) {
        printf("audio output %-8s %s\n", o->psz_name, o->psz_description);
        libvlc_audio_output_device_t *devs =
            libvlc_audio_output_device_list_get(vlc, o->psz_name);
        for (libvlc_audio_output_device_t *d = devs; d; d = d->p_next)
            printf("    device %-34s %s\n", d->psz_device, d->psz_description);
        libvlc_audio_output_device_list_release(devs);
    }
    libvlc_audio_output_list_release(outs);
    /* BOOK:end */
    libvlc_module_description_t *f = libvlc_video_filter_list_get(vlc);
    printf("video filters:");
    for (libvlc_module_description_t *p = f; p; p = p->p_next) printf(" %s", p->psz_shortname);
    libvlc_module_description_list_release(f);
    printf("\nequalizer presets:");
    for (unsigned i = 0; i < libvlc_audio_equalizer_get_preset_count(); i++)
        printf(" %s,", libvlc_audio_equalizer_get_preset_name(i));
    printf("\n");
    libvlc_media_discoverer_description_t **sd;
    size_t n = libvlc_media_discoverer_list_get(vlc, libvlc_media_discoverer_lan, &sd);
    for (size_t i = 0; i < n; i++)
        printf("LAN discovery: %s (%s)\n", sd[i]->psz_name, sd[i]->psz_longname);
    libvlc_media_discoverer_list_release(sd, n);
    libvlc_rd_description_t **rd;
    n = libvlc_renderer_discoverer_list_get(vlc, &rd);
    for (size_t i = 0; i < n; i++)
        printf("renderer discovery: %s (%s)\n", rd[i]->psz_name, rd[i]->psz_longname);
    libvlc_renderer_discoverer_list_release(rd, n);
    libvlc_release(vlc);
    return 0;
}
