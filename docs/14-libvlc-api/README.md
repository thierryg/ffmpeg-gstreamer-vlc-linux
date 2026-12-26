# The LibVLC API

LibVLC is the engine of VLC as a C library. In about 20 function calls, an application can open anything that VLC can open. This chapter describes the objects, the rules, and the functions of version 3, then the differences of version 4.

All programs are in `examples/vlc/`. `tests/vlc-api.sh` compiled and ran them with VLC 3.0.24.

## The objects

```mermaid
---
title: Main objects of LibVLC
---
classDiagram
  class libvlc_instance_t {
    options, modules, log
    +libvlc_new(argc, argv)
    +libvlc_log_set(cb)
  }
  class libvlc_media_t {
    MRL, options, tracks, metadata
    +new_path() new_location() new_callbacks()
    +parse_with_options()
  }
  class libvlc_media_player_t {
    one input, one playback state
    +play() set_pause() stop()
    +set_time() set_rate()
  }
  class libvlc_media_list_player_t {
    +play_item() next()
  }
  class libvlc_event_manager_t {
    +attach(type, cb)
  }
  class libvlc_renderer_discoverer_t {
    Chromecast devices
  }
  libvlc_instance_t --> libvlc_media_t : creates
  libvlc_instance_t --> libvlc_media_player_t : creates
  libvlc_instance_t --> libvlc_renderer_discoverer_t : creates
  libvlc_media_player_t --> libvlc_media_t : plays
  libvlc_media_list_player_t --> libvlc_media_player_t : drives
  libvlc_media_player_t --> libvlc_event_manager_t : owns
  libvlc_media_t --> libvlc_event_manager_t : owns
```

| Object | How many? | Remark |
|---|---|---|
| Instance | One for each process | It loads the modules; creation takes tens of milliseconds |
| Media | One for each source | Light. Can be parsed without playback |
| Media player | One for each simultaneous playback | Reuse it: `set_media()` then `play()` |
| Event manager | Belongs to its object | Never released by the application |

### Ownership

LibVLC objects have a reference count. The rules are simple and strict:

- Each `libvlc_*_new*()` needs one `libvlc_*_release()`.
- A media player keeps its own reference to its media. Release yours immediately after `new_from_media()` if you do not need it.
- `libvlc_media_player_get_media()` returns a **new** reference: release it.
- A returned `char *` belongs to you: free it with `libvlc_free()`. A `const char *` does not.
- Lists have their own release function: `libvlc_media_tracks_release()`, `libvlc_audio_output_list_release()`, and so on.
- Release in the reverse order: player, media, instance.

### Threads

```mermaid
---
title: Threads of LibVLC and the deadlock to avoid
---
sequenceDiagram
  participant A as Application thread
  participant L as LibVLC input thread
  A->>L: libvlc_media_player_play()
  L-->>A: returns immediately
  L->>L: opens, decodes
  L->>A: event callback, executed in the LibVLC thread
  Note over A,L: allowed: copy data, signal a condition, write to a queue
  A->>L: libvlc_media_player_stop(), from the application thread
  L-->>A: returns after the end of the threads
```

- The functions are thread-safe: call them from any thread of the application.
- **Never call LibVLC from an event callback.** `stop()` waits for the input thread; if the callback runs in this thread, it waits for itself.
- `play()` and `set_pause()` are asynchronous. `stop()` in version 3 is **blocking**, up to several seconds with a network stream. Do not call it from the thread of a user interface.
- Do not block in the video and audio callbacks: they run in the output threads.

## A complete player

Compile with `pkg-config --cflags --libs libvlc` (Debian: `libvlc-dev` and `vlc-plugin-base`).

```c file=examples/vlc/c/vlc_play.c tag=main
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
```

The callback only records what happened:

```c file=examples/vlc/c/vlc_play.c tag=events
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
```

```text
event MediaPlayerOpening
length 4000 ms
event MediaPlayerPlaying
event MediaPlayerBuffering
event MediaPlayerEndReached
read 445 kB, video decoded 201 displayed 67 lost 0, audio decoded 376 lost 0
```

> [!WARNING]
> The statistics of VLC 3 are indicative. This file has 100 pictures: "decoded" counts more than one event for each picture, and "displayed" is sampled. Use the video callbacks to count exactly.

### Options of the instance

`libvlc_new()` receives the same options as the `vlc` command. Useful ones for an embedded player: `--no-video-title-show`, `--quiet`, `--no-snapshot-preview`, `--no-stats`, `--no-osd`. An unknown option makes `libvlc_new()` return NULL, and `libvlc_errmsg()` can be empty: test your option list with `cvlc` first.

Media options use a colon: `libvlc_media_add_option(m, ":network-caching=200")`. Options considered unsafe, such as `:sout`, are accepted from the application but refused when they come from a playlist file.

| Variable | Use |
|---|---|
| `VLC_PLUGIN_PATH` | Additional directory of modules |
| `VLC_VERBOSE` | 0 to 2, without changing the program |

## States and events

```mermaid
---
title: States of a media player in LibVLC 3
---
stateDiagram-v2
  [*] --> NothingSpecial
  NothingSpecial --> Opening : play()
  Opening --> Playing : first data decoded
  Opening --> Error : no module accepts the media
  Playing --> Paused : set_pause(1)
  Paused --> Playing : set_pause(0)
  Playing --> Ended : end of the media
  Playing --> Stopped : stop()
  Paused --> Stopped : stop()
  Ended --> Stopped : stop()
  Stopped --> Opening : play()
```

> [!IMPORTANT]
> After `Ended`, `set_time()` and `play()` alone have no effect in version 3. Call `stop()` first, from the application thread, then `play()`.

| Event | Data in `ev->u` | Typical use |
|---|---|---|
| `MediaPlayerOpening`, `Playing`, `Paused`, `Stopped` | — | Buttons |
| `MediaPlayerBuffering` | `media_player_buffering.new_cache`, percent | Waiting indicator |
| `MediaPlayerEndReached` | — | Next item, through a queue |
| `MediaPlayerEncounteredError` | — | Message; the reason is only in the log |
| `MediaPlayerTimeChanged` | `new_time`, ms | About 4 times per second |
| `MediaPlayerLengthChanged` | `new_length`, ms | Slider |
| `MediaPlayerESAdded`, `ESSelected` | Type and identifier | Track menus |
| `MediaPlayerVout` | `new_count` | A video output exists: the size is known |
| `MediaPlayerAudioDevice` | `device` | The sound moved to another device |
| `MediaParsedChanged` | `new_status` | End of the analysis |
| `RendererDiscovererItemAdded` | `item` | Chromecast list |

The time event is not precise enough for an animation or a synchronization. Interpolate between two events with `libvlc_clock()`.

## Media

### Sources

| Function | Source |
|---|---|
| `libvlc_media_new_path()` | Local file. The path is **not** a URL |
| `libvlc_media_new_location()` | URL: `https://`, `srt://`, `v4l2://`. Must be percent-encoded |
| `libvlc_media_new_fd()` | Open file descriptor, for a sandbox or a socket |
| `libvlc_media_new_callbacks()` | Your `open`, `read`, `seek`, `close` functions: encrypted files, archives, memory |

```c file=examples/vlc/c/vlc_memory.c tag=memory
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
```

```c
libvlc_media_t *m = libvlc_media_new_callbacks(vlc, m_open, m_read, m_seek, NULL, &mem);
```

### Tracks and metadata

Parsing reads the headers without playback. It is asynchronous and needs a timeout.

```c file=examples/vlc/c/vlc_probe.c tag=parse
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
```

```text
duration: 4000 ms
track 0: h264, H264 - MPEG-4 AVC (part 10), 640x360, 25/1 fps, profile -1 level -1
track 1: mp4a, MPEG AAC Audio, 1 channels, 48000 Hz, language eng
meta 0: Test pattern
```

Profile and level are often −1: use `ffprobe` or libavformat when you need them. `libvlc_media_get_meta()` reads a title or an artist; `set_meta()` then `save_meta()` writes the tags of the file.

## Player control

| Group | Functions (`libvlc_` prefix) |
|---|---|
| State | `media_player_play`, `set_pause`, `stop`, `is_playing`, `get_state`, `is_seekable`, `can_pause` |
| Position | `media_player_get_time`, `set_time` (ms), `get_position`, `set_position` (0 to 1), `get_length`, `next_frame` |
| Speed | `media_player_get_rate`, `set_rate` |
| Titles, chapters | `media_player_get_full_title_descriptions`, `set_title`, `next_chapter`, `navigate` |
| Audio tracks | `audio_get_track_description`, `audio_set_track`, `audio_set_delay` (µs) |
| Subtitles | `video_get_spu_description`, `video_set_spu`, `media_player_add_slave` (external file) |
| Volume | `audio_set_volume` (0 to 100, more amplifies), `audio_set_mute` |
| Picture | `video_set_scale`, `video_set_aspect_ratio`, `video_set_crop_geometry`, `video_take_snapshot`, `video_set_deinterlace` |
| Adjustment | `video_set_adjust_int`, `video_set_adjust_float`: contrast, brightness, hue, saturation, gamma |
| Overlay | `video_set_marquee_string`, `video_set_logo_string` |
| 360° video | `video_new_viewpoint`, `video_update_viewpoint` |

A seek is approximate: VLC goes to a near key frame, then decodes. `:input-fast-seek` favors speed over precision.

### Video in a window

| Platform | Function |
|---|---|
| X11, and Xwayland | `libvlc_media_player_set_xwindow(mp, window_id)` |
| Native Wayland | Not in version 3. Force X11 for the toolkit (`QT_QPA_PLATFORM=xcb`, `GDK_BACKEND=x11`), or use callbacks |
| Windows, macOS | `set_hwnd`, `set_nsobject` |
| No window | `--vout=vdummy`, or the callbacks of the next section |

Set the window **before** `play()`. Otherwise VLC opens its own window.

## Frames and samples in memory

The callbacks deliver decoded pictures to the application: for a texture of a game engine, a computer-vision process, or a test.

```mermaid
---
title: Life of a frame with the memory callbacks
---
sequenceDiagram
  participant D as VLC decoder and converter
  participant A as Application
  D->>A: format(chroma, width, height)
  A-->>D: I420, pitches, lines, number of buffers
  loop each picture
    D->>A: lock()
    A-->>D: addresses of the planes
    D->>D: writes the pixels
    D->>A: unlock(): the picture is complete
    D->>D: waits for the presentation time
    D->>A: display(): show it now
  end
  D->>A: cleanup()
```

```c file=examples/vlc/c/vlc_frames.c tag=video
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
```

```c file=examples/vlc/c/vlc_frames.c tag=audio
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
```

```c file=examples/vlc/c/vlc_frames.c tag=setup
    libvlc_video_set_callbacks(mp, v_lock, v_unlock, v_display, &v);
    libvlc_video_set_format_callbacks(mp, v_format, v_cleanup);
    libvlc_audio_set_callbacks(mp, a_play, NULL, NULL, NULL, NULL, &a);
    libvlc_audio_set_format(mp, "S16N", 48000, 2);
```

```text
640x360, pitch 640: 100 frames displayed, mean luma of the last one 124.9
191488 audio frames, -21.1 dBFS RMS
```

> [!WARNING]
> **Stretched picture.** The width and height received by the format callback can be those of the decoder buffer, with its padding. In our test, a file of 640×360 announced 640×386, and VLC stretched the picture to this size. Obtain the visible size from the parsed tracks and write it in `*w` and `*h`, as in the example.

| Point | Rule |
|---|---|
| Pixel format | `I420`, `NV12`, `RV32` (B, G, R, x), `RGBA`. VLC converts with the CPU |
| Alignment | Pitch and lines: multiples of 32 |
| Speed | Pictures arrive at the presentation rate, not faster. For batch work, use libav* |
| Hardware decoding | Every picture returns to system memory: a copy for each frame |
| Tearing | With one buffer, use the picture only between `unlock` and the next `lock` |

`libvlc_audio_set_format_callbacks()` allows another format or channel count. A player with audio callbacks has no volume control unless you give a volume callback.

## Audio

```c file=examples/vlc/c/vlc_devices.c tag=audio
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
```

```text
audio output alsa     ALSA audio output
    device pipewire                           PipeWire Sound Server
    device default                            Default ALSA Output
audio output pulse    Pulseaudio audio output
```

- `libvlc_audio_output_set(mp, "alsa")` chooses the module, before `play()`.
- `libvlc_audio_output_device_set(mp, NULL, "hw:CARD=PCH")` chooses the device. With a `NULL` module, it changes the device of the **current** output, during playback.
- `libvlc_audio_output_device_enum(mp)` lists the devices of the current output. The `pulse` module answers only here, when a stream exists.
- `libvlc_media_player_set_role(mp, libvlc_role_Music)` helps the sound server to choose a policy.

```c file=examples/vlc/c/vlc_memory.c tag=equalizer
    unsigned preset = 5;
    printf("preset %u: %s\n", preset, libvlc_audio_equalizer_get_preset_name(preset));
    libvlc_equalizer_t *eq = libvlc_audio_equalizer_new_from_preset(preset);
    libvlc_audio_equalizer_set_amp_at_index(eq, 6.0f, 0);       /* +6 dB in the first band */
    printf("band 0: %.0f Hz, %+.1f dB\n", libvlc_audio_equalizer_get_band_frequency(0),
           libvlc_audio_equalizer_get_amp_at_index(eq, 0));
    libvlc_media_player_set_equalizer(mp, eq);                  /* the player copies the values */
    libvlc_audio_equalizer_release(eq);
```

```text
preset 5: Full bass and treble
band 0: 31 Hz, +6.0 dB
final state: Ended, 1073061 of 1073061 bytes read
```

## Discovery and renderers

| Service | Functions | Finds |
|---|---|---|
| Media discoverers | `libvlc_media_discoverer_list_get`, `_new`, `_start` | UPnP servers, SAP announcements, mDNS |
| Renderer discoverers | `libvlc_renderer_discoverer_list_get`, `_new`, `_start` | Chromecast |

The result of a media discoverer is a `libvlc_media_list_t` that changes: attach to `libvlc_MediaListItemAdded`. For a Chromecast, hold the item received by `RendererDiscovererItemAdded` and give it to `libvlc_media_player_set_renderer()` before `play()`. Discovery was not tested here: the laboratory has no such devices.

## Logging

`libvlc_log_set()` sends every message to a function, with its module, its level, and the source line. This is the way to obtain the *reason* of an error.

```c file=examples/vlc/c/vlc_log.c tag=callback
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
```

```text
{"mono":327964.334288,"level":0,"module":"avcodec","msg":"using ffmpeg Lavc61.19.101"}
{"mono":327964.334646,"level":0,"module":"avcodec","msg":"allowing 6 thread(s) for decoding"}
```

| Level | Constant | Value |
|---|---|--:|
| Debug | `LIBVLC_DEBUG` | 0 |
| Information | `LIBVLC_NOTICE` | 2 |
| Warning | `LIBVLC_WARNING` | 3 |
| Error | `LIBVLC_ERROR` | 4 |

- The callback runs in all the threads of LibVLC, at the same time. Protect shared data and return quickly.
- `libvlc_log_unset()` returns when no callback is running: call it before you free the callback data.
- `libvlc_log_set_file(vlc, FILE *)` is enough for a simple file.
- The JSON format above is ready for the log analyzer of [Chapter 36](../36-log-analysis/README.md); the monotonic time allows a correlation with the kernel log.

## The same program in five other languages

| Language | File | Binding | Event technique |
|---|---|---|---|
| C++23 | `cpp/vlc.hpp`, `cpp/player.cpp` | C API with RAII | Queue of `std::variant` |
| Python 3 | `python/vlc_player.py` | `python-vlc` (ctypes) | `queue.Queue` |
| Go | `go/main.go` | `libvlc-go` (cgo) | Buffered channel |
| Rust | `rust/src/main.rs` | FFI written by hand | `mpsc` channel |
| Node.js | `nodejs/player.mjs` | `koffi` (FFI) | Polling of the state |

They share one design: the callback puts a small value in a queue, and the application thread decides.

### C++23

```cpp file=examples/vlc/cpp/vlc.hpp tag=raii
template <auto Release>
struct Deleter { void operator()(auto *p) const noexcept { Release(p); } };
template <class T, auto Release>
using Handle = std::unique_ptr<T, Deleter<Release>>;

using Instance = Handle<libvlc_instance_t, libvlc_release>;
using Media    = Handle<libvlc_media_t, libvlc_media_release>;
using Player   = Handle<libvlc_media_player_t, libvlc_media_player_release>;

inline std::expected<Instance, std::string> make_instance(std::vector<const char *> args)
{
    if (auto *p = libvlc_new(static_cast<int>(args.size()), args.data()))
        return Instance{p};
    const char *e = libvlc_errmsg();
    return std::unexpected(e ? e : "libvlc_new failed: check the options and the plug-in path");
}
```

```cpp file=examples/vlc/cpp/vlc.hpp tag=queue
struct Playing {};
struct Ended {};
struct Failed {};
struct Time { std::chrono::milliseconds value; };
using Event = std::variant<Playing, Ended, Failed, Time>;

// LibVLC calls push() from its threads; the application calls pop() from its own thread,
// where every LibVLC function is allowed.
class EventQueue {
public:
    explicit EventQueue(libvlc_media_player_t *mp) : em_{libvlc_media_player_event_manager(mp)}
    {
        for (auto t : types) libvlc_event_attach(em_, t, &EventQueue::push, this);
    }
    ~EventQueue()                       // must run before the player is released
    {
        for (auto t : types) libvlc_event_detach(em_, t, &EventQueue::push, this);
    }
    EventQueue(const EventQueue &) = delete;
    EventQueue &operator=(const EventQueue &) = delete;

    std::optional<Event> pop(std::chrono::milliseconds timeout)
    {
        std::unique_lock lock{mutex_};
        if (!cond_.wait_for(lock, timeout, [this] { return !queue_.empty(); }))
            return std::nullopt;
        Event e = queue_.front();
        queue_.pop_front();
        return e;
    }

private:
    static constexpr libvlc_event_type_t types[] = {
        libvlc_MediaPlayerPlaying, libvlc_MediaPlayerEndReached,
        libvlc_MediaPlayerEncounteredError, libvlc_MediaPlayerTimeChanged};
    static void push(const libvlc_event_t *ev, void *self)
    {
        auto &q = *static_cast<EventQueue *>(self);
        Event e = Playing{};
        if (ev->type == libvlc_MediaPlayerEndReached) e = Ended{};
        if (ev->type == libvlc_MediaPlayerEncounteredError) e = Failed{};
        if (ev->type == libvlc_MediaPlayerTimeChanged)
            e = Time{std::chrono::milliseconds{ev->u.media_player_time_changed.new_time}};
        std::lock_guard lock{q.mutex_};
        q.queue_.push_back(e);
        q.cond_.notify_one();
    }
    libvlc_event_manager_t *em_;
    std::mutex mutex_;
    std::condition_variable cond_;
    std::deque<Event> queue_;
};
```

VideoLAN also publishes `libvlcpp`, a header-only C++11 wrapper with lambda callbacks.

### Python

```python file=examples/vlc/python/vlc_player.py tag=main
def main(path):
    inst = vlc.Instance("--quiet", "--vout=vdummy", "--aout=adummy")
    media = inst.media_new(path)

    events = queue.Queue()
    media.event_manager().event_attach(
        vlc.EventType.MediaParsedChanged, lambda ev: events.put("parsed"))
    media.parse_with_options(vlc.MediaParseFlag.local, 5000)
    events.get(timeout=6)
    print("duration", media.get_duration(), "ms")
    for t in media.tracks_get() or []:
        text = vlc.libvlc_media_get_codec_description(t.type, t.codec).decode()
        if t.type == vlc.TrackType.video:
            # The C structure has a union here. python-vlc 3.0.21203 declares three separate
            # pointers: the only valid one is in the first field, "audio".
            v = ctypes.cast(t.audio, ctypes.POINTER(vlc.VideoTrack)).contents
            text += f", {v.width}x{v.height}"
        elif t.type == vlc.TrackType.audio:
            text += f", {t.audio.contents.rate} Hz"
        print("track", t.id, text)

    player = inst.media_player_new()
    player.set_media(media)
    em = player.event_manager()
    for name in ("Playing", "EndReached", "EncounteredError"):
        # Callbacks run in a LibVLC thread: only put a value in the queue
        em.event_attach(getattr(vlc.EventType, "MediaPlayer" + name),
                        lambda ev, n: events.put(n), name)
    player.play()
    while (ev := events.get(timeout=30)) == "Playing":
        print("event", ev)
    print("event", ev)
    st = vlc.MediaStats()
    media.get_stats(st)
    print(f"decoded {st.decoded_video}, displayed {st.displayed_pictures},",
          f"lost {st.lost_pictures}")
    player.stop()
    player.release()
    media.release()
    inst.release()
    return ev != "EndReached"
```

> [!NOTE]
> `python-vlc` is generated from the C headers. In 3.0.21203, the union inside `libvlc_media_track_t` is declared as three separate pointers. Reading `t.video` fails with "NULL pointer access"; the cast in the example works.

### Go

```go file=examples/vlc/go/main.go tag=main
	check(vlc.Init("--quiet", "--vout=vdummy", "--aout=adummy"))
	defer vlc.Release()

	player, err := vlc.NewPlayer()
	check(err)
	defer func() { player.Stop(); player.Release() }()

	media, err := player.LoadMediaFromPath(os.Args[1])
	check(err)
	defer media.Release()

	manager, err := player.EventManager()
	check(err)
	// The callback runs in a LibVLC thread: send to a buffered channel, never block.
	events := make(chan vlc.Event, 16)
	var ids []vlc.EventID
	for _, e := range []vlc.Event{vlc.MediaPlayerPlaying, vlc.MediaPlayerEndReached,
		vlc.MediaPlayerEncounteredError} {
		id, err := manager.Attach(e, func(ev vlc.Event, _ interface{}) {
			select {
			case events <- ev:
			default:
			}
		}, nil)
		check(err)
		ids = append(ids, id)
	}
	defer manager.Detach(ids...)

	check(player.Play())
	for {
		select {
		case ev := <-events:
			switch ev {
			case vlc.MediaPlayerPlaying:
				n, _ := player.MediaLength()
				fmt.Printf("playing, %d ms\n", n)
			case vlc.MediaPlayerEndReached:
				st, err := media.Stats()
				check(err)
				fmt.Printf("end: decoded %d, displayed %d, lost %d\n", st.DecodedVideo,
					st.DisplayedPictures, st.LostPictures)
				return
			default:
				log.Print("playback error")
				return
			}
		case <-time.After(30 * time.Second):
			log.Print("timeout")
			return
		}
	}
```

### Rust

```rust file=examples/vlc/rust/src/main.rs tag=ffi
mod vlc {
    use std::ffi::{c_char, c_int, c_void, CString};
    use std::ptr::NonNull;
    use std::sync::mpsc::Sender;

    #[repr(C)] pub struct Inst { _p: [u8; 0] }              // opaque C types
    #[repr(C)] pub struct Media { _p: [u8; 0] }
    #[repr(C)] pub struct Mp { _p: [u8; 0] }
    #[repr(C)] pub struct Em { _p: [u8; 0] }
    #[repr(C)] pub struct RawEvent { pub kind: c_int }       // only the first field is read
    type Callback = extern "C" fn(*const RawEvent, *mut c_void);

    extern "C" {
        fn libvlc_new(argc: c_int, argv: *const *const c_char) -> *mut Inst;
        fn libvlc_release(i: *mut Inst);
        fn libvlc_media_new_path(i: *mut Inst, path: *const c_char) -> *mut Media;
        fn libvlc_media_release(m: *mut Media);
        fn libvlc_media_player_new_from_media(m: *mut Media) -> *mut Mp;
        fn libvlc_media_player_release(p: *mut Mp);
        fn libvlc_media_player_play(p: *mut Mp) -> c_int;
        fn libvlc_media_player_stop(p: *mut Mp);
        fn libvlc_media_player_get_length(p: *mut Mp) -> i64;
        fn libvlc_media_player_event_manager(p: *mut Mp) -> *mut Em;
        fn libvlc_event_attach(e: *mut Em, t: c_int, cb: Callback, d: *mut c_void) -> c_int;
        fn libvlc_event_detach(e: *mut Em, t: c_int, cb: Callback, d: *mut c_void);
    }

    #[derive(Debug, Clone, Copy, PartialEq)]
    pub enum Event { Playing, End, Error }
    const KINDS: [(c_int, Event); 3] =                       // values of enum libvlc_event_e
        [(0x104, Event::Playing), (0x109, Event::End), (0x10a, Event::Error)];

    extern "C" fn relay(ev: *const RawEvent, data: *mut c_void) {
        // SAFETY: data is the Box<Sender> of the Player, alive until the detach in drop()
        let (kind, tx) = unsafe { ((*ev).kind, &*(data as *const Sender<Event>)) };
        if let Some((_, e)) = KINDS.iter().find(|(k, _)| *k == kind) {
            let _ = tx.send(*e);
        }
    }

    pub struct Player { inst: NonNull<Inst>, mp: NonNull<Mp>, tx: *mut Sender<Event> }

    impl Player {
        pub fn open(path: &str, options: &[&str], tx: Sender<Event>) -> Option<Self> {
            let opts = options.iter().map(|o| CString::new(*o).ok()).collect::<Option<Vec<_>>>()?;
            let argv: Vec<_> = opts.iter().map(|o| o.as_ptr()).collect();
            let path = CString::new(path).ok()?;
            unsafe {
                let inst = NonNull::new(libvlc_new(argv.len() as c_int, argv.as_ptr()))?;
                let media = libvlc_media_new_path(inst.as_ptr(), path.as_ptr());
                let mp = NonNull::new(libvlc_media_player_new_from_media(media))?;
                libvlc_media_release(media);
                let tx = Box::into_raw(Box::new(tx));
                let em = libvlc_media_player_event_manager(mp.as_ptr());
                for (k, _) in KINDS { libvlc_event_attach(em, k, relay, tx.cast()); }
                Some(Self { inst, mp, tx })
            }
        }
        pub fn play(&self) -> bool { unsafe { libvlc_media_player_play(self.mp.as_ptr()) == 0 } }
        pub fn length_ms(&self) -> i64 {
            unsafe { libvlc_media_player_get_length(self.mp.as_ptr()) }
        }
    }

    impl Drop for Player {
        fn drop(&mut self) {
            unsafe {
                libvlc_media_player_stop(self.mp.as_ptr());
                let em = libvlc_media_player_event_manager(self.mp.as_ptr());
                for (k, _) in KINDS { libvlc_event_detach(em, k, relay, self.tx.cast()); }
                libvlc_media_player_release(self.mp.as_ptr());
                libvlc_release(self.inst.as_ptr());
                drop(Box::from_raw(self.tx));               // no callback can run any more
            }
        }
    }
}
```

### Node.js

```javascript file=examples/vlc/nodejs/player.mjs tag=ffi
const lib = koffi.load('libvlc.so.5');
koffi.pointer('Inst', koffi.opaque());          // opaque C types, with short names
koffi.pointer('Media', koffi.opaque());
koffi.pointer('Player', koffi.opaque());

const f = {
  version: lib.func('const char *libvlc_get_version()'),
  create: lib.func('Inst libvlc_new(int argc, const char **argv)'),
  release: lib.func('void libvlc_release(Inst)'),
  mediaPath: lib.func('Media libvlc_media_new_path(Inst, const char *path)'),
  mediaRelease: lib.func('void libvlc_media_release(Media)'),
  player: lib.func('Player libvlc_media_player_new_from_media(Media)'),
  playerRelease: lib.func('void libvlc_media_player_release(Player)'),
  play: lib.func('int libvlc_media_player_play(Player)'),
  stop: lib.func('void libvlc_media_player_stop(Player)'),
  state: lib.func('int libvlc_media_player_get_state(Player)'),
  time: lib.func('int64_t libvlc_media_player_get_time(Player)'),
  length: lib.func('int64_t libvlc_media_player_get_length(Player)'),
};
const STATES = ['idle', 'opening', 'buffering', 'playing', 'paused', 'stopped', 'ended', 'error'];
```

```javascript file=examples/vlc/nodejs/player.mjs tag=play
if (process.argv.length !== 3) { console.error('usage: player.mjs FILE'); process.exit(2); }
console.log('LibVLC', f.version());
const args = ['--quiet', '--vout=vdummy', '--aout=adummy'];
const vlc = f.create(args.length, args);
if (!vlc) throw new Error('libvlc_new failed');
const media = f.mediaPath(vlc, process.argv[2]);
const mp = f.player(media);
f.mediaRelease(media);
f.play(mp);

// The event loop polls the state. Event callbacks arrive in foreign threads: koffi can relay
// them, but polling at 10 Hz is simpler and enough for a user interface.
let last = -1;
const timer = setInterval(() => {
  const s = f.state(mp);
  if (s !== last) console.log(STATES[s], `${f.time(mp)} / ${f.length(mp)} ms`);
  last = s;
  if (s !== 6 && s !== 7) return;
  clearInterval(timer);
  f.stop.async(mp, () => {                      // stop() blocks: run it in a worker thread
    f.playerRelease(mp);
    f.release(vlc);
    process.exitCode = s === 6 ? 0 : 1;
  });
}, 100);
```

## LibVLC 4

VLC 4 is still in development. Its library is not compatible with version 3, neither for the source code nor for the binary interface. This table comes from the headers of the development branch in December 2026. They can still change, and nothing was tested here.

| Subject | Version 3 | Version 4 (development) |
|---|---|---|
| Creation of a media | `libvlc_media_new_path(inst, path)` | `libvlc_media_new_path(path)`, without instance |
| Events of the player | `libvlc_event_attach()`, one call for each type | A structure of callbacks, `libvlc_media_player_cbs`, given to `libvlc_media_player_new()` |
| Stop | `stop()`, blocking | `libvlc_media_player_stop_async()`, then `on_state_changed` |
| End | `EndReached` | `on_media_stopping`, with the reason |
| Playlist without gap | Media list player | `libvlc_media_player_set_next_media()` |
| Time | Milliseconds | Microseconds; `libvlc_media_player_watch_time()` for a smooth time |
| Tracks | Integer identifiers, one family of functions for each type | Track lists, string identifiers (`psz_id`) |
| Parsing | `libvlc_media_parse_with_options()` | Separate parser object, `libvlc_parser.h` |
| Step by step | `next_frame` | `next_frame` and `previous_frame` |
| GPU output | Memory callbacks only | `libvlc_video_set_output_callbacks()`: VLC draws in your OpenGL or Direct3D context, without a copy through the CPU |

Isolate LibVLC behind a small interface of your own, as in `vlc.hpp`: the change to version 4 will then touch one file.

## Summary

- One instance, one player for each playback, a light media for each source.
- Callbacks run in LibVLC threads: copy, signal, return. `stop()` is blocking.
- After the end, call `stop()` before `play()`.
- Parse before playback to know the visible size, and correct it in the format callback.
- The reason of a failure exists only in the log: always install a log callback.
