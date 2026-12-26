/* vlc_probe.c: describe the tracks and the metadata of a media, without playing it.
 *   cc vlc_probe.c -o vlc_probe $(pkg-config --cflags --libs libvlc) -pthread */
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <vlc/vlc.h>

static sem_t parsed;
static void on_parsed(const libvlc_event_t *ev, void *data)
{
    *(int *)data = ev->u.media_parsed_changed.new_status;
    sem_post(&parsed);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    const char *args[] = { "--quiet", "--vout=vdummy", "--aout=adummy" };
    libvlc_instance_t *vlc = libvlc_new(3, args);
    if (!vlc) return 1;
    libvlc_media_t *m = strstr(argv[1], "://") ? libvlc_media_new_location(vlc, argv[1])
                                               : libvlc_media_new_path(vlc, argv[1]);
    /* BOOK:parse */
    int status = 0;
    sem_init(&parsed, 0, 0);
    libvlc_event_attach(libvlc_media_event_manager(m), libvlc_MediaParsedChanged,
                        on_parsed, &status);
    /* asynchronous; parse_network allows remote media, 5000 = timeout in milliseconds */
    if (libvlc_media_parse_with_options(m, libvlc_media_parse_local | libvlc_media_parse_network,
                                        5000) < 0)
        return 1;
    sem_wait(&parsed);
    if (status != libvlc_media_parsed_status_done) {
        fprintf(stderr, "parsing: %s\n", status == libvlc_media_parsed_status_timeout
                                         ? "timeout" : "failed or skipped");
        return 1;
    }
    printf("duration: %lld ms\n", (long long)libvlc_media_get_duration(m));

    libvlc_media_track_t **t;
    unsigned n = libvlc_media_tracks_get(m, &t);
    for (unsigned i = 0; i < n; i++) {
        printf("track %d: %.4s, %s", t[i]->i_id, (const char *)&t[i]->i_codec,
               libvlc_media_get_codec_description(t[i]->i_type, t[i]->i_codec));
        if (t[i]->i_type == libvlc_track_video)
            printf(", %ux%u, %u/%u fps, profile %d level %d", t[i]->video->i_width,
                   t[i]->video->i_height, t[i]->video->i_frame_rate_num,
                   t[i]->video->i_frame_rate_den, t[i]->i_profile, t[i]->i_level);
        else if (t[i]->i_type == libvlc_track_audio)
            printf(", %u channels, %u Hz", t[i]->audio->i_channels, t[i]->audio->i_rate);
        printf("%s%s\n", t[i]->psz_language ? ", language " : "",
               t[i]->psz_language ? t[i]->psz_language : "");
    }
    libvlc_media_tracks_release(t, n);
    /* BOOK:end */
    for (int k = libvlc_meta_Title; k <= libvlc_meta_DiscTotal; k++) {
        char *v = libvlc_media_get_meta(m, k);      /* to be freed */
        if (v) printf("meta %d: %s\n", k, v);
        libvlc_free(v);
    }
    libvlc_media_release(m);
    libvlc_release(vlc);
    return 0;
}
