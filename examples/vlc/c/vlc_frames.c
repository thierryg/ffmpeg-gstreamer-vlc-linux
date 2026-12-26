/* vlc_frames.c: receive the decoded frames and the audio samples in memory.
 *   cc vlc_frames.c -o vlc_frames $(pkg-config --cflags --libs libvlc) -pthread -lm
 *   ./vlc_frames FILE [OUT.pgm] */
#define _GNU_SOURCE
#include <math.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vlc/vlc.h>

/* BOOK:video */
struct video {
    unsigned want_w, want_h;        /* visible size, from the track description */
    unsigned w, h, pitch, lines;
    uint8_t *buf[3];                /* I420: three planes */
    atomic_uint shown;
    double   luma;
    const char *save;
};

/* Called once per format: choose the pixel format and give the layout of the buffers. */
static unsigned v_format(void **opaque, char *chroma, unsigned *w, unsigned *h,
                         unsigned *pitches, unsigned *lines)
{
    struct video *v = *opaque;
    memcpy(chroma, "I420", 4);
    /* *w and *h can include the padding of the decoder (640x386 for a 640x360 file).
     * Write the visible size, otherwise the picture is stretched. */
    if (v->want_w) { *w = v->want_w; *h = v->want_h; }
    v->w = *w; v->h = *h;
    v->pitch = (*w + 63) & ~63u;    /* pitches and lines must be multiples of 32 */
    v->lines = (*h + 63) & ~63u;
    for (int i = 0; i < 3; i++) {
        pitches[i] = i ? v->pitch / 2 : v->pitch;
        lines[i]   = i ? v->lines / 2 : v->lines;
        v->buf[i] = aligned_alloc(64, ((size_t)pitches[i] * lines[i] + 63) & ~(size_t)63);
        if (!v->buf[i]) return 0;   /* 0 = failure */
    }
    return 1;                       /* number of picture buffers */
}
static void v_cleanup(void *opaque)
{
    struct video *v = opaque;
    for (int i = 0; i < 3; i++) free(v->buf[i]);
}
/* lock: the decoder asks where to write. unlock: it finished. display: time to show. */
static void *v_lock(void *opaque, void **planes)
{
    struct video *v = opaque;
    for (int i = 0; i < 3; i++) planes[i] = v->buf[i];
    return NULL;                    /* picture identifier: useful with several buffers */
}
static void v_unlock(void *opaque, void *id, void *const *planes)
{
    struct video *v = opaque;
    const uint8_t *y = planes[0];
    uint64_t sum = 0;
    for (unsigned r = 0; r < v->h; r++)
        for (unsigned c = 0; c < v->w; c++)
            sum += y[r * v->pitch + c];
    v->luma = (double)sum / v->w / v->h;
    (void)id;
}
static void v_display(void *opaque, void *id)
{
    struct video *v = opaque;
    if (atomic_fetch_add(&v->shown, 1) == 10 && v->save) {
        FILE *f = fopen(v->save, "wb");
        if (f) {
            fprintf(f, "P5\n%u %u\n255\n", v->w, v->h);
            for (unsigned r = 0; r < v->h; r++) fwrite(v->buf[0] + r * v->pitch, 1, v->w, f);
            fclose(f);
        }
    }
    (void)id;
}
/* BOOK:end */

/* BOOK:audio */
struct audio { double energy; uint64_t frames; };

static void a_play(void *opaque, const void *samples, unsigned count, int64_t pts)
{
    struct audio *a = opaque;
    const int16_t *s = samples;             /* S16N, stereo, interleaved: count frames */
    for (unsigned i = 0; i < count; i++) {
        double x = s[2 * i] / 32768.0;
        a->energy += x * x;
    }
    a->frames += count;
    (void)pts;                              /* when to play: compare with libvlc_clock() */
}
/* BOOK:end */

/* The visible size is known after parsing */
static void visible_size(libvlc_media_t *m, unsigned *w, unsigned *h)
{
    libvlc_media_track_t **t;
    libvlc_media_parse_with_options(m, libvlc_media_parse_local, 5000);
    while (!libvlc_media_get_parsed_status(m)) usleep(5000);
    unsigned n = libvlc_media_tracks_get(m, &t);
    for (unsigned i = 0; i < n; i++)
        if (t[i]->i_type == libvlc_track_video) {
            *w = t[i]->video->i_width;
            *h = t[i]->video->i_height;
        }
    if (n) libvlc_media_tracks_release(t, n);
}

static sem_t end;
static void on_end(const libvlc_event_t *ev, void *d) { (void)ev; (void)d; sem_post(&end); }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    const char *args[] = { "--quiet", "--no-video-title-show" };
    libvlc_instance_t *vlc = libvlc_new(2, args);
    if (!vlc) return 1;
    libvlc_media_t *m = libvlc_media_new_path(vlc, argv[1]);
    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(m);
    struct video v = { .save = argc > 2 ? argv[2] : NULL };
    visible_size(m, &v.want_w, &v.want_h);
    libvlc_media_release(m);
    struct audio a = { 0 };
    /* BOOK:setup */
    libvlc_video_set_callbacks(mp, v_lock, v_unlock, v_display, &v);
    libvlc_video_set_format_callbacks(mp, v_format, v_cleanup);
    libvlc_audio_set_callbacks(mp, a_play, NULL, NULL, NULL, NULL, &a);
    libvlc_audio_set_format(mp, "S16N", 48000, 2);
    /* BOOK:end */
    sem_init(&end, 0, 0);
    libvlc_event_manager_t *em = libvlc_media_player_event_manager(mp);
    libvlc_event_attach(em, libvlc_MediaPlayerEndReached, on_end, NULL);
    libvlc_event_attach(em, libvlc_MediaPlayerEncounteredError, on_end, NULL);
    libvlc_media_player_play(mp);
    sem_wait(&end);
    libvlc_media_player_stop(mp);
    printf("%ux%u, pitch %u: %u frames displayed, mean luma of the last one %.1f\n",
           v.w, v.h, v.pitch, atomic_load(&v.shown), v.luma);
    if (a.frames)
        printf("%llu audio frames, %.1f dBFS RMS\n", (unsigned long long)a.frames,
               10 * log10(a.energy / a.frames + 1e-12));
    libvlc_media_player_release(mp);
    libvlc_release(vlc);
    return v.shown ? 0 : 1;
}
