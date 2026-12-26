# VLC on the Command Line

VLC is known as a desktop player. It is also a converter, a small streaming server, and a remote-controlled playback engine for kiosks and test benches. All of this is available from the shell, because the graphical interface is only one of its modules.

The commands of this chapter were run with VLC 3.0.24 by `tests/vlc-cli.sh`, without a screen or a sound card, except where noted.

## One program, many names

| Command | Meaning |
|---|---|
| `vlc` | Main program, with the Qt interface when it is installed |
| `cvlc` | `vlc -I dummy`: no interface. Use it in scripts |
| `nvlc` | `vlc -I ncurses`: interface in the terminal |
| `rvlc` | `vlc -I rc`: commands typed on standard input |
| `svlc`, `qvlc` | Skins and Qt interfaces |

```mermaid
---
title: What a VLC command line builds
---
flowchart LR
  A["MRL: file, URL, device"]:::hw --> I[Input: access, demux]:::kernel
  I --> P[Playback: decoders, filters, vout, aout]:::user
  I --> S["Stream output: --sout chain"]:::good
  C[Interfaces: dummy, rc, http, dbus, Qt]:::sec --> I
  S --> F[File]:::net
  S --> N[Network]:::net
  P --> D[Screen, speaker]:::hw
```

### Syntax rules

```bash
vlc [global options] MRL [:item option ...] [MRL ...]
```

- `--option` is **global**: it applies to all items.
- `:option` after an MRL applies to **this item only**: `vlc a.mp4 :start-time=30 b.mp4`.
- A Boolean option has a negative form: `--loop` and `--no-loop`.
- An unknown option **stops VLC**. This differs from LibVLC, where an unknown option makes `libvlc_new()` return NULL.
- `vlc://quit` and `vlc://pause:5` are special items of the playlist.

> [!TIP]
> In a script, always finish the playlist with `vlc://quit` or use `--play-and-exit`. Otherwise `cvlc` stays idle forever after the last item.

### Media resource locators

An MRL is `[access][/demux]://path[#title:chapter[-title:chapter]]`.

| MRL | Source |
|---|---|
| `file:///data/a.mkv`, `a.mkv` | File |
| `http://host/a.ts`, `https://host/live.m3u8` | HTTP, HLS, DASH |
| `rtp://@:5004`, `udp://@239.1.1.1:5555` | Receive RTP or UDP; `@` introduces the local address |
| `rtsp://host:554/stream` | RTSP client (see the warning in [Section 13.4](#stream-output)) |
| `srt://host:9000` | SRT caller; `--mode=1` listens |
| `v4l2:///dev/video0` | Camera, with `:v4l2-width=1280 :v4l2-chroma=MJPG` |
| `alsa://hw:1,0`, `pulse://` | Sound capture |
| `screen://` | X11 screen, with `:screen-fps=30` |
| `dvd:///dev/sr0#1:3`, `bluray://`, `cdda://` | Discs: title 1, chapter 3 |
| `dvb-t://frequency=562000000:bandwidth=8` | Digital television |
| `fd://3` | File descriptor inherited from the parent |

A camera and a microphone are two inputs. `:input-slave` joins them: `vlc v4l2:///dev/video0 :input-slave=pulse://`.

## Discover the modules and the options

VLC 3.0.24 of Debian 13 lists 506 modules. The help is generated from the modules themselves, therefore it is always correct for the installed version.

```bash
vlc --list                               # names and descriptions
vlc --list-verbose                       # + shortcuts and scores
vlc -p avcodec --advanced                # options of one module
vlc -p stream_out_transcode --advanced
vlc -H --advanced | less                 # everything
```

```text
  avcodec                FFmpeg audio/video decoder
   s ffmpeg
   c video decoder (70)
  avcodec                FFmpeg audio/video decoder
   s ffmpeghw
   c video decoder (10001)
```

`c` is the **capability** and its **score**. For each task, VLC tries the modules of this capability from the highest score to the lowest, until one accepts. [Chapter 15](../15-vlc-programming/README.md) explains the mechanism and adds a module.

| Option | Selects |
|---|---|
| `--vout` | Video output: `gl`, `gles2`, `xcb_x11`, `xcb_xv`, `wl_shm`, `vdummy`, `yuv` |
| `--aout` | Audio output: `pulse`, `alsa`, `jack`, `afile`, `adummy` |
| `--codec` | Preferred decoders, for example `--codec=dav1d,any` |
| `--avcodec-hw` | Hardware decoding: `any`, `vaapi`, `vaapi_drm`, `vdpau_avcodec`, `none` |
| `--demux` | Forces a demultiplexer |
| `--video-filter`, `--audio-filter` | Filters, separated by colons |
| `--sub-source` | Overlays: `marq`, `logo`, `mosaic` |
| `-I`, `--extraintf` | Main and additional interfaces |

> [!NOTE]
> `--vout=dummy` is ambiguous: "dummy" is also a shortcut of other modules. The exact names of the silent outputs are `vdummy` and `adummy`.

### Configuration files

| Path | Content |
|---|---|
| `~/.config/vlc/vlcrc` | Preferences, written by the graphical interface or `--save-config` |
| `~/.config/vlc/vlc-qt-interface.conf` | Windows and recent items |
| `~/.local/share/vlc/ml.xspf` | Playlist library |
| `/usr/lib/<arch>/vlc/plugins/plugins.dat` | Cache of the modules (`vlc-cache-gen DIR`) |

Useful options: `--config FILE`, `--ignore-config`, `--reset-config`, `--reset-plugins-cache`. When a problem disappears with `--ignore-config`, an old preference is the cause.

## Playback

```bash
cvlc --play-and-exit song.flac                        # play, then leave
cvlc --start-time=60 --stop-time=90 movie.mkv vlc://quit
vlc --rate=1.5 --audio-track=1 --sub-track=0 movie.mkv     # tracks are counted from 0
vlc --sub-file=movie.fr.srt --audio-desync=-120 movie.mkv  # audio 120 ms earlier
vlc --network-caching=200 rtp://@:5004                # smaller buffer, lower latency
vlc --video-filter=adjust --brightness=1.2 --saturation=0.8 movie.mkv
vlc --fullscreen --loop --no-video-title-show --no-osd /srv/kiosk/   # kiosk
```

| Caching option | Default | Applies to |
|---|--:|---|
| `--file-caching` | 300 ms | Files |
| `--live-caching` | 300 ms | Cameras, sound cards |
| `--network-caching` | 1000 ms | Network streams |
| `--sout-mux-caching` | 1500 ms | Multiplexers of the stream output |

These values are the largest part of the latency of VLC. `--clock-jitter=0 --clock-synchro=0` reduces it further, at the price of visible irregularities.

### Snapshots and thumbnails

The `scene` filter saves one picture out of N. It works without a display.

```bash
cvlc in.mp4 --vout=vdummy --aout=adummy --video-filter=scene --scene-format=png \
     --scene-ratio=25 --scene-path=/tmp/shots --scene-prefix=f- vlc://quit
```

Result for 6 seconds at 25 frames/s: `f-00001.png f-00026.png f-00051.png` and so on. It runs at normal speed; for thousands of files, `ffmpeg -vf fps=1` is much faster.

### Compare VLC, mpv, and ffplay

| | VLC | mpv | ffplay |
|---|---|---|---|
| Purpose | Player and server for all users | Player for diagnosis and scripting | Test program of FFmpeg |
| Decoders | FFmpeg plus its own modules | FFmpeg | FFmpeg |
| Discs, DVB, SAP, UPnP | Yes | DVD, Blu-ray, basic DVB | No |
| Sending: files, network | Yes (`--sout`) | File only (`--o`, encoding mode) | No |
| Remote control | rc, HTTP, D-Bus, telnet | JSON over a Unix socket | Keyboard only |
| Shows the hardware decoder in use | `-vv` log | `hwdec-current` property, key `i` | No |
| Embedding | LibVLC | libmpv | No |
| Lowest latency settings | `--network-caching` | `--profile=low-latency` | `-fflags nobuffer -flags low_delay` |
| Use it for | Unknown media, users, streaming tests | Checking a decoder or an output | Checking a filter or an FFmpeg input |

## Stream output

`--sout` replaces the playback by a **chain** of modules. It starts with `#`; the modules are separated by colons and take options in braces.

```mermaid
---
title: A stream output chain with two branches
---
flowchart LR
  IN[Input: packets]:::hw --> D[duplicate]:::good
  D -->|branch 1| S1["std: access=file, mux=ts"]:::net
  D -->|branch 2| T[transcode: decode, filter, encode]:::user --> S2["std: access=http, mux=ts"]:::net
```

| Module | Role | Main options |
|---|---|---|
| `std` (`standard`) | Multiplex and write | `access`, `mux`, `dst` |
| `transcode` | Decode, filter, encode | `vcodec`, `venc`, `vb`, `scale`, `width`, `fps`, `vfilter`, `sfilter`, `acodec`, `aenc`, `ab`, `channels`, `samplerate` |
| `duplicate` | Copy to several branches | `dst`, `select` |
| `rtp` | RTP packets, SDP, RTSP server | `dst`, `port`, `mux`, `sdp`, `name` |
| `display` | Local playback during streaming | `delay` |
| `es` | One file per elementary stream | `access-video`, `dst-video` |
| `chromecast` | Send to a Chromecast | `ip` |
| `smem` | Give the stream to an application in memory | LibVLC only |
| `gather`, `bridge-in`, `bridge-out` | Keep a stream open between items, mix inputs | `id` |

### Convert and extract

```bash
# Change the container, without encoding
cvlc in.mp4 --sout '#std{access=file,mux=ts,dst=out.ts}' vlc://quit

# WebM at half size. A shell variable keeps a long chain readable.
T='transcode{vcodec=VP80,vb=800,scale=0.5,acodec=vorb,ab=128,channels=2}'
cvlc in.mp4 --sout "#$T:std{access=file,mux=webm,dst=out.webm}" vlc://quit

# H.264 with options for the encoder module
T='transcode{vcodec=h264,venc=x264{preset=veryfast,profile=main,keyint=50},vb=1000,acodec=mp4a}'
cvlc in.mp4 --sout "#$T:std{access=file,mux=mp4,dst=out.mp4}" vlc://quit

# Only the sound, 16 kHz mono, for speech recognition
T='transcode{acodec=s16l,samplerate=16000,channels=1}'
cvlc in.mp4 --no-sout-video --sout "#$T:std{access=file,mux=wav,dst=out.wav}" vlc://quit

# Two outputs: a copy, and an MP3
A='std{access=file,mux=ts,dst=a.ts}'
B='transcode{vcodec=none,acodec=mp3,ab=128}:std{access=file,mux=raw,dst=b.mp3}'
cvlc in.mp4 --sout "#duplicate{dst=$A,dst=\"$B\"}" vlc://quit
```

| `mux` | Containers | `vcodec` | Codec | `acodec` | Codec |
|---|---|---|---|---|---|
| `ts` | MPEG-TS | `h264` | H.264 (x264) | `mp4a` | AAC |
| `mp4`, `mov` | MP4 | `hevc` | HEVC (x265) | `mp3` | MP3 |
| `mkv`, `webm` | Matroska | `VP80`, `VP90` | VP8, VP9 | `opus`, `vorb` | Opus, Vorbis |
| `ogg` | Ogg | `av01` | AV1 (AOM) | `flac` | FLAC |
| `wav`, `raw` | WAV, no container | `mp2v`, `MJPG` | MPEG-2, Motion JPEG | `s16l`, `a52` | PCM, AC-3 |

> [!WARNING]
> Quote the whole chain: `#` and `{` mean something to the shell. Inside the chain, use double quotes around a value that contains a colon or a comma. Without them, only the first element of `sfilter=marq{...}:logo{...}` was applied in our tests, without an error message.

### Overlays in the encoded picture

```bash
O='marq{marquee=ENCYCLOPEDIA,position=9,size=24}:logo{file=logo.png,position=6}'
T="transcode{vcodec=h264,vb=1500,acodec=none,sfilter=\"$O\"}"
cvlc in.mp4 --sout "#$T:std{access=file,mux=mp4,dst=out.mp4}" vlc://quit
```

Positions are the sum of 1 (left), 2 (right), 4 (top), and 8 (bottom); 0 is the center. `marquee=%H:%M:%S` prints the time.

![Left: text and logo from the chain above. Right: the luma-bar filter written in Chapter 15](../img/vlc-filters.png)

### Send to the network

```bash
# HTTP: any number of clients, starts at the next key frame
cvlc in.mp4 --loop --sout '#std{access=http,mux=ts,dst=:8080/live}'

# RTP with MPEG-TS, for one receiver or a multicast group
cvlc in.mp4 --sout '#rtp{dst=239.1.1.1,port=5004,mux=ts,ttl=1,sap,name=Demo}'

# RTSP server
cvlc in.mp4 --sout '#rtp{sdp=rtsp://:8554/live}'

# HLS: segments and playlist written on disk for a web server
T='transcode{vcodec=h264,vb=1500,venc=x264{keyint=50},acodec=mp4a}'
H='livehttp{seglen=4,numsegs=5,delsegs=true,index=/srv/www/live.m3u8,index-url=live-####.ts}'
cvlc in.mp4 --sout "#$T:std{access=$H,mux=ts{use-key-frames},dst=/srv/www/live-####.ts}"

# RIST, for lossy links
cvlc in.mp4 --sout '#std{access=rist,mux=ts,dst=192.0.2.10:6000}'
```

With `delsegs=true`, VLC deletes old segments and also the last ones when it stops. Add `nodelsegs` to keep a recording.

> [!IMPORTANT]
> Three limits found during the tests with the Debian 13 package:
> - The **RTSP server** of VLC 3 serves only UDP. A client that asks for TCP receives `461 Unsupported transport`.
> - The package has no `live555` module, therefore `vlc rtsp://...` as a **client** fails. Use `ffplay` or GStreamer.
> - The **SRT output** connected to `ffmpeg` and to `srtsrc`, but no data arrived. SRT as an *input* worked. Send SRT with `ffmpeg` or `srtsink`.

`ffmpeg` and GStreamer are better choices for a production server: they report errors with an exit status, and their encoder options are complete. `--sout` remains excellent for a five-minute test from a machine where only VLC is installed.

### VLM: a small broadcast scheduler

VLM manages several streams in one process, from a file or through the telnet and HTTP interfaces.

```text
new cam1 broadcast enabled loop
setup cam1 input in.mp4
setup cam1 output #std{access=http,mux=ts,dst=:8081/cam1}
control cam1 play

new night schedule enabled
setup night date 2027/01/15-23:00:00 repeat -1 period 1/00:00:00
setup night append control cam1 stop
```

```bash
cvlc --vlm-conf demo.vlm
```

VLM is absent from VLC 4. For a new project, use systemd timers and one process per stream.

## Remote control

```mermaid
---
title: Remote interfaces of VLC
---
flowchart LR
  SH[Shell script]:::user --> RC["rc: text over TCP or a Unix socket"]:::good
  WEB[Browser, home automation]:::user --> HT["http: JSON and XML"]:::good
  DE[Desktop keys, playerctl]:::user --> DB["dbus: MPRIS 2"]:::good
  RC --> P[Playlist and input]:::kernel
  HT --> P
  DB --> P
```

| Interface | Start | Protection | Use |
|---|---|---|---|
| rc | `--extraintf oldrc --rc-host 127.0.0.1:4212` | None: local address only | Scripts |
| rc on a Unix socket | `--extraintf oldrc --rc-unix /run/user/1000/vlc.sock` | File permissions | Scripts, safer |
| http | `--extraintf http --http-password secret` | Basic authentication, no TLS | Web page, applications |
| telnet | `--extraintf telnet --telnet-password secret` | Password in clear | VLM |
| dbus | `--control dbus` (default) | Session bus | Desktop, `playerctl` |

### The rc interface

```bash
cvlc -I oldrc --rc-fake-tty --rc-host 127.0.0.1:4212 in.mp4 &
exec 3<>/dev/tcp/127.0.0.1/4212          # bash; or: nc 127.0.0.1 4212
echo "seek 4" >&3; echo "get_time" >&3; timeout 1 cat <&3
```

```text
> get_length
6
> seek 4
seek: returned 0 (no error)
status change: ( time: 4s )
> get_time
4
> pause
pause: returned 0 (no error)
status change: ( pause state: 3 ): Pause
```

> [!NOTE]
> Without a terminal (service, `cron`, `ssh` without `-t`), the module refuses to start unless `--rc-fake-tty` is present. The connection is then refused and VLC gives no visible reason.

Main commands: `add`, `enqueue`, `playlist`, `play`, `stop`, `next`, `goto`, `seek`, `pause`, `faster`, `slower`, `normal`, `info`, `stats`, `volume`, `atrack`, `vtrack`, `strack`, `adev`, `snapshot`, `key`, `logout`, `quit`.

### The HTTP interface

```bash
cvlc --extraintf http --http-host 127.0.0.1 --http-port 8080 --http-password secret in.mp4 &
U=http://127.0.0.1:8080/requests
curl -s -u :secret $U/status.json | jq '{state,time,length,volume}'
curl -s -u :secret "$U/status.json?command=pl_pause"
curl -s -u :secret "$U/status.json?command=seek&val=50%25"
curl -s -u :secret "$U/status.json?command=in_enqueue&input=file:///data/b.mp4"
curl -s -u :secret $U/playlist.json
```

The user name is empty. A request without the password receives 401.

> [!CAUTION]
> The HTTP interface can open any file that the user can read and can start a stream output. Never expose it to a network without a reverse proxy that provides TLS and real authentication.

### D-Bus and MPRIS

```bash
playerctl -p vlc play-pause            # generic tool
O="gdbus call --session -d org.mpris.MediaPlayer2.vlc -o /org/mpris/MediaPlayer2 -m"
$O org.mpris.MediaPlayer2.Player.PlayPause
$O org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2.Player PlaybackStatus
```

## Logs

| Need | Option |
|---|---|
| More messages | `-v` (errors and warnings), `-vv` (debug) |
| Silence | `-q` |
| File | `--file-logging --logfile=/tmp/vlc.log` |
| systemd journal, syslog | `--logger=sd_journal`, `--syslog` |
| No color codes | `--no-color` |
| Statistics | `--stats`, then `stats` in the rc interface |

A line of the debug log has four parts: object address, module, object type, level.

```text
[000058e004c0ed90] avcodec decoder debug: trying format vaapi
[000058e04c082670] main generic debug: using hw decoder module "vaapi_drm"
```

VLC 3 cannot filter by module on the command line. Filter with `grep`, or write a callback with LibVLC ([Chapter 14](../14-libvlc-api/README.md)).

```bash
cvlc -vv --no-color in.mkv vlc://quit 2>&1 | ts -m '%.s' | grep -E 'using .* module|error|late'
```

`using ... module` lines give the complete list of the modules in use: this is the best summary of what VLC does. `ts` (package `moreutils`) adds the monotonic time, the clock of `dmesg` and of `journalctl -o short-monotonic`. The logs of the kernel and of VLC can then be merged with `sort`.

| Message | Meaning |
|---|---|
| `no suitable ... module` | No module accepted: missing package, or an unsupported format |
| `picture is too late to be displayed` | The machine is too slow, or `--*-caching` is too small |
| `ES_OUT_SET_(GROUP_)PCR is called too late` | Network jitter larger than the cache; VLC increases the delay |
| `buffer deadlock prevented` | A stream of the file has no data for a long time |
| `for hardware decoding` | A hardware decoder is active ([Chapter 27](../27-vlc-hardware-acceleration/README.md)) |

## Summary

- `cvlc ... vlc://quit` for scripts; `:option` for one item, `--option` for all.
- `vlc --list-verbose` and `vlc -p MODULE --advanced` are the exact documentation of your version.
- A `--sout` chain remuxes, converts, duplicates, and serves streams. Quote nested values.
- rc for scripts, HTTP for web pages, D-Bus for the desktop. None of them is safe on an open network.
- For the latency, look first at the caching options.
