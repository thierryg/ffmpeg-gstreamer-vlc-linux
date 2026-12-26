/* vlc_play.c: play a media without a window, follow the events, print the statistics.
 *   cc vlc_play.c -o vlc_play $(pkg-config --cflags --libs libvlc) -pthread
 *   ./vlc_play FILE_OR_URL [:media-option...]
 * Exit status: 0 = the end was reached, 1 = error. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <vlc/vlc.h>

/* BOOK:events */
struct wait {
    pthread_mutex_t lock;
    pthread_cond_t  cond;
    int             done;       /* 1 = end, -1 = error */
};

/* Runs in a thread of LibVLC. Rule: copy what you need, signal, return.
 * Calling libvlc_media_player_stop() here would wait for this very thread: deadlock. */
static void on_event(const libvlc_event_t *ev, void *opaque)
{
    struct wait *w = opaque;
    int done = 0;

    switch (ev->type) {
    case libvlc_MediaPlayerBuffering:
        if (ev->u.media_player_buffering.new_cache < 100.f)
            return;
        break;
    case libvlc_MediaPlayerLengthChanged:
        printf("length %lld ms\n", (long long)ev->u.media_player_length_changed.new_length);
        return;
    case libvlc_MediaPlayerEndReached:       done = 1;  break;
    case libvlc_MediaPlayerEncounteredError: done = -1; break;
    default: break;
    }
    printf("event %s\n", libvlc_event_type_name(ev->type));
    if (done) {
        pthread_mutex_lock(&w->lock);
        w->done = done;
        pthread_cond_signal(&w->cond);
        pthread_mutex_unlock(&w->lock);
    }
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE_OR_URL [:option...]\n", argv[0]);
        return 2;
    }
    /* BOOK:main */
    const char *args[] = { "--no-video-title-show", "--quiet", "--vout=vdummy", "--aout=adummy" };
    libvlc_instance_t *vlc = libvlc_new(sizeof args / sizeof *args, args);
    if (!vlc) {
        fprintf(stderr, "libvlc_new: %s\n", libvlc_errmsg() ? libvlc_errmsg() : "bad option");
        return 1;
    }
    libvlc_set_user_agent(vlc, "Encyclopedia example", "example/1.0");

    libvlc_media_t *m = strstr(argv[1], "://") ? libvlc_media_new_location(vlc, argv[1])
                                               : libvlc_media_new_path(vlc, argv[1]);
    for (int i = 2; i < argc; i++)
        libvlc_media_add_option(m, argv[i]);

    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(m);

    struct wait w = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0 };
    libvlc_event_manager_t *em = libvlc_media_player_event_manager(mp);
    static const libvlc_event_type_t types[] = {
        libvlc_MediaPlayerOpening, libvlc_MediaPlayerBuffering, libvlc_MediaPlayerPlaying,
        libvlc_MediaPlayerLengthChanged, libvlc_MediaPlayerEndReached,
        libvlc_MediaPlayerEncounteredError };
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        libvlc_event_attach(em, types[i], on_event, &w);

    if (libvlc_media_player_play(mp) < 0)
        w.done = -1;
    pthread_mutex_lock(&w.lock);
    while (!w.done)
        pthread_cond_wait(&w.cond, &w.lock);
    pthread_mutex_unlock(&w.lock);

    libvlc_media_stats_t st;
    if (libvlc_media_get_stats(m, &st))
        printf("read %d kB, video decoded %d displayed %d lost %d, audio decoded %d lost %d\n",
               st.i_read_bytes / 1024, st.i_decoded_video, st.i_displayed_pictures,
               st.i_lost_pictures, st.i_decoded_audio, st.i_lost_abuffers);

    libvlc_media_player_stop(mp);           /* blocks until the threads of the player ended */
    libvlc_media_player_release(mp);
    libvlc_media_release(m);                /* the player had its own reference */
    libvlc_release(vlc);
    return w.done == 1 ? 0 : 1;
    /* BOOK:end */
}
