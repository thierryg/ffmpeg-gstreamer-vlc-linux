/* vlc_log.c: structured log of LibVLC: monotonic time, level, module, one JSON object per line.
 *   cc vlc_log.c -o vlc_log $(pkg-config --cflags --libs libvlc) -pthread
 *   [VLC_HW=vaapi] [VLC_VOUT=vdummy] ./vlc_log FILE [MODULE_SUBSTRING] [LEVEL 0-4] */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vlc/vlc.h>

/* BOOK:callback */
struct filter { const char *module; int level; int hw; char decoder[256]; };

static void log_cb(void *data, int level, const libvlc_log_t *ctx, const char *fmt, va_list ap)
{
    struct filter *f = data;
    const char *module, *file; unsigned line;
    char msg[1024], esc[2048], *e = esc;
    struct timespec ts;

    libvlc_log_get_context(ctx, &module, &file, &line);
    vsnprintf(msg, sizeof msg, fmt, ap);
    /* Evidence of hardware decoding, for the application itself */
    if (module && !strncmp(module, "avcodec", 7) && strstr(msg, "for hardware decoding")) {
        f->hw = 1;
        snprintf(f->decoder, sizeof f->decoder, "%.255s", msg);
    }
    if (level < f->level || (f->module && (!module || !strstr(module, f->module))))
        return;
    for (const char *p = msg; *p && e < esc + sizeof esc - 7; p++) {
        if (*p == '"' || *p == '\\') { *e++ = '\\'; *e++ = *p; }
        else if ((unsigned char)*p < 32) e += sprintf(e, "\\u%04x", (unsigned char)*p);
        else *e++ = *p;
    }
    *e = 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);        /* same clock as dmesg and journald */
    flockfile(stdout);                          /* the callback runs in many threads */
    printf("{\"mono\":%ld.%06ld,\"level\":%d,\"module\":\"%s\",\"msg\":\"%s\"}\n",
           (long)ts.tv_sec, ts.tv_nsec / 1000, level, module ? module : "", esc);
    funlockfile(stdout);
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    struct filter f = { argc > 2 && *argv[2] ? argv[2] : NULL, argc > 3 ? atoi(argv[3]) : 0, 0, "" };
    const char *opt = getenv("VLC_HW"), *vo = getenv("VLC_VOUT");
    char hw[64], vout[64];
    snprintf(hw, sizeof hw, ":avcodec-hw=%s", opt ? opt : "any");
    snprintf(vout, sizeof vout, "--vout=%s", vo ? vo : "vdummy");
    const char *args[] = { vout, "--yuv-file=/dev/null", "--aout=adummy", "--no-video-title-show" };
    libvlc_instance_t *vlc = libvlc_new(4, args);
    if (!vlc) return 1;
    libvlc_log_set(vlc, log_cb, &f);
    libvlc_media_t *m = libvlc_media_new_path(vlc, argv[1]);
    /* BOOK:hw */
    /* LibVLC 3: the media player hides the instance option --avcodec-hw. Use a media option. */
    libvlc_media_add_option(m, hw);             /* ":avcodec-hw=vaapi_drm" */
    /* BOOK:end */
    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(m);
    libvlc_media_release(m);
    libvlc_media_player_play(mp);
    for (int i = 0; i < 100; i++) {             /* 10 s at most */
        usleep(100000);
        libvlc_state_t s = libvlc_media_player_get_state(mp);
        if (s == libvlc_Ended || s == libvlc_Error) break;
    }
    libvlc_media_player_stop(mp);
    libvlc_media_player_release(mp);
    libvlc_log_unset(vlc);                      /* returns when no callback is running */
    fprintf(stderr, "hardware decoding: %s%s\n", f.hw ? "yes, " : "no", f.decoder);
    libvlc_release(vlc);
    return 0;
}
