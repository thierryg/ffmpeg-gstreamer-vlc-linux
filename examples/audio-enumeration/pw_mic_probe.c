/* pw_mic_probe.c: which format does a capture node really give? Opens a pw_stream on a node,
 * waits for the negotiated format and one buffer, prints them. Samples are discarded.
 * Build: gcc -O2 -Wall -o pw_mic_probe pw_mic_probe.c
 *            $(pkg-config --cflags --libs libpipewire-0.3) -lm
 * Usage: ./pw_mic_probe [NODE_NAME]     default: the default source */
#include <math.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdio.h>

struct probe {
    struct pw_main_loop *loop;
    struct pw_stream *stream;
    struct spa_audio_info_raw fmt;
    int buffers;
};

static void on_state(void *d, enum pw_stream_state old, enum pw_stream_state st,
                     const char *error)
{
    printf("state: %s -> %s%s%s\n", pw_stream_state_as_string(old), pw_stream_state_as_string(st),
           error ? ": " : "", error ? error : "");
    if (st == PW_STREAM_STATE_ERROR)
        pw_main_loop_quit(((struct probe *)d)->loop);
}
static void on_param(void *d, uint32_t id, const struct spa_pod *param)
{
    struct probe *p = d;
    if (id == SPA_PARAM_Format && param && spa_format_audio_raw_parse(param, &p->fmt) >= 0)
        printf("format: %u channels, %u Hz, node %u\n", p->fmt.channels, p->fmt.rate,
               pw_stream_get_node_id(p->stream));
}
static void on_process(void *d)
{
    struct probe *p = d;
    struct pw_buffer *b = pw_stream_dequeue_buffer(p->stream);
    if (!b)
        return;
    struct spa_data *s = &b->buffer->datas[0];
    const float *f = SPA_PTROFF(s->data, s->chunk->offset, float);
    uint32_t n = s->chunk->size / sizeof(float);
    float peak = 0;
    for (uint32_t i = 0; s->data && i < n; i++)
        peak = fmaxf(peak, fabsf(f[i]));
    struct pw_time t;
    pw_stream_get_time_n(p->stream, &t, sizeof t);
    printf("buffer %d: %u samples, peak %.1f dBFS, delay %lld ticks of %u/%u s\n", p->buffers, n,
           peak > 0 ? 20 * log10f(peak) : -INFINITY, (long long)t.delay, t.rate.num,
           t.rate.denom);
    pw_stream_queue_buffer(p->stream, b);
    if (++p->buffers == 20)
        pw_main_loop_quit(p->loop);
}
static const struct pw_stream_events events = { PW_VERSION_STREAM_EVENTS,
    .state_changed = on_state, .param_changed = on_param, .process = on_process };

static void on_timeout(void *d, uint64_t expirations)
{
    printf("timeout: no data\n");
    pw_main_loop_quit(((struct probe *)d)->loop);
}

int main(int argc, char **argv)
{
    struct probe p = { 0 };
    uint8_t buf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof buf);
    pw_init(&argc, &argv);
    p.loop = pw_main_loop_new(NULL);
    struct pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio",
        PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Production", NULL);
    if (argc > 1)
        pw_properties_set(props, PW_KEY_TARGET_OBJECT, argv[1]);
    p.stream =
        pw_stream_new_simple(pw_main_loop_get_loop(p.loop), "mic-probe", props, &events, &p);
    /* Only the sample format is imposed: rate and channels stay those of the device */
    const struct spa_pod *params[] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat,
        &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32)) };
    pw_stream_connect(p.stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                      PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS, params, 1);
    struct timespec t = { .tv_sec = 5 };
    struct spa_source *timer = pw_loop_add_timer(pw_main_loop_get_loop(p.loop), on_timeout, &p);
    pw_loop_update_timer(pw_main_loop_get_loop(p.loop), timer, &t, NULL, false);
    pw_main_loop_run(p.loop);
    pw_stream_destroy(p.stream);
    pw_main_loop_destroy(p.loop);
    pw_deinit();
    return p.buffers == 0;
}
