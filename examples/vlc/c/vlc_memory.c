/* vlc_memory.c: play a file from memory with an equalizer. LibVLC never sees a file name.
 *   cc vlc_memory.c -o vlc_memory $(pkg-config --cflags --libs libvlc)
 *   ./vlc_memory FILE */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vlc/vlc.h>

/* BOOK:memory */
struct mem { const uint8_t *p; size_t size, pos; };

/* LibVLC calls these functions in its input thread */
static int m_open(void *opaque, void **data, uint64_t *size)
{
    struct mem *m = opaque;
    m->pos = 0; *data = m; *size = m->size;
    return 0;
}
static ssize_t m_read(void *data, unsigned char *buf, size_t len)
{
    struct mem *m = data;
    if (len > m->size - m->pos) len = m->size - m->pos;
    memcpy(buf, m->p + m->pos, len);
    m->pos += len;
    return (ssize_t)len;                            /* 0 = end, -1 = error */
}
static int m_seek(void *data, uint64_t offset)
{
    struct mem *m = data;
    if (offset > m->size) return -1;
    m->pos = offset;
    return 0;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    struct mem mem = { .size = ftell(f) };
    rewind(f);
    uint8_t *buf = malloc(mem.size);
    if (!buf || fread(buf, 1, mem.size, f) != mem.size) return 1;
    fclose(f);
    mem.p = buf;

    const char *args[] = { "--quiet", "--vout=vdummy", "--aout=adummy" };
    libvlc_instance_t *vlc = libvlc_new(3, args);
    if (!vlc) return 1;
    libvlc_media_t *m = libvlc_media_new_callbacks(vlc, m_open, m_read, m_seek, NULL, &mem);
    libvlc_media_player_t *mp = libvlc_media_player_new_from_media(m);
    libvlc_media_release(m);

    /* BOOK:equalizer */
    unsigned preset = 5;
    printf("preset %u: %s\n", preset, libvlc_audio_equalizer_get_preset_name(preset));
    libvlc_equalizer_t *eq = libvlc_audio_equalizer_new_from_preset(preset);
    libvlc_audio_equalizer_set_amp_at_index(eq, 6.0f, 0);       /* +6 dB in the first band */
    printf("band 0: %.0f Hz, %+.1f dB\n", libvlc_audio_equalizer_get_band_frequency(0),
           libvlc_audio_equalizer_get_amp_at_index(eq, 0));
    libvlc_media_player_set_equalizer(mp, eq);                  /* the player copies the values */
    libvlc_audio_equalizer_release(eq);
    /* BOOK:end */

    libvlc_media_player_play(mp);
    libvlc_state_t st;
    int i = 0;
    do {
        usleep(100000);
        st = libvlc_media_player_get_state(mp);
    } while (st != libvlc_Ended && st != libvlc_Error && ++i < 200);
    printf("final state: %s, %zu of %zu bytes read\n", st == libvlc_Ended ? "Ended" : "Error",
           mem.pos, mem.size);
    libvlc_media_player_stop(mp);
    libvlc_media_player_release(mp);
    libvlc_release(vlc);
    free(buf);
    return st != libvlc_Ended;
}
