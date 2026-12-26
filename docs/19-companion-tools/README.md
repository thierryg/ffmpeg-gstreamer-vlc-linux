# Companion Tools

The three frameworks do most of the work. The tools of this chapter inspect, repair, package, edit, record, measure, and publish. They are grouped by task, with the command that makes each of them useful.

## The map

```mermaid
---
title: Tools by stage of the work
---
flowchart LR
  A[Capture: OBS, wf-recorder, arecord, v4l2-ctl]:::hw --> B[Inspect: MediaInfo, ffprobe, ExifTool]:::user
  B --> C[Edit: Kdenlive, Shotcut, Blender, Audacity]:::user
  C --> D[Encode: HandBrake, x264, SVT-AV1, opusenc]:::user
  D --> E[Package: MKVToolNix, GPAC, Shaka Packager]:::good
  E --> F[Publish: MediaMTX, nginx-rtmp, Icecast]:::net
  F --> G[Play: mpv, VLC, ffplay]:::user
  D --> H[Measure: VMAF, ebur128]:::sec
```

## Inspect

| Tool | Answers | Command |
|---|---|---|
| `ffprobe` | Streams, packets, frames, in JSON | `ffprobe -v error -show_streams -of json file.mp4` |
| `mediainfo` | Readable summary, encoder settings, HDR, delays | `mediainfo --Output=JSON file.mkv` |
| `gst-discoverer-1.0` | What GStreamer sees: caps, topology | `gst-discoverer-1.0 -v file.mp4` |
| `exiftool` | All metadata, GPS, camera model | `exiftool -G1 -a -s file.mp4` |
| `mkvinfo` | EBML structure of Matroska | `mkvinfo -t file.mkv` |
| `MP4Box -info`, `mp4dump` | Box structure of MP4 (GPAC, Bento4) | `mp4dump --verbosity 1 file.mp4` |
| `qctools`, `mediaconch` | Archive control, conformance | Graphical and command line |
| `wireshark` / `tshark` | RTP, RTSP, SRT on the wire | `tshark -r cap.pcap -q -z rtp,streams` |

```bash
# Three independent opinions on the same file. When they differ, look at the container first.
ffprobe -v error -show_entries stream=codec_name,profile,level,pix_fmt,r_frame_rate \
        -of compact demo.mp4
mediainfo --Inform='Video;%Format% %Format_Profile% %BitDepth% bit, %FrameRate% fps' demo.mp4
gst-discoverer-1.0 demo.mp4 | grep -E 'video|audio|Duration'
```

> [!WARNING]
> Phone recordings contain the GPS position. Remove the metadata before you publish: `ffmpeg -i in.mp4 -map 0 -map_metadata -1 -c copy out.mp4`, then verify with `exiftool`.

## Package and repair

### MKVToolNix

`mkvmerge` multiplexes without encoding, `mkvextract` extracts, `mkvpropedit` edits the header in place, without rewriting a file of 40 GB.

```bash
mkvmerge -o movie.mkv video.mp4 --language 0:fr --track-name 0:"Français" audio-fr.opus \
         --language 0:en --default-track-flag 0:no subs-en.srt
mkvmerge -J movie.mkv | jq -r '.tracks[] | "\(.id) \(.type) \(.codec)"'
mkvpropedit movie.mkv --edit track:a1 --set flag-default=1 --set name="Stereo"
mkvextract movie.mkv tracks 1:audio.opus
mkvmerge -o part.mkv --split parts:00:01:00-00:02:30 movie.mkv     # cuts at key frames
```

### GPAC, Bento4, and Shaka Packager

These tools prepare MP4 files for adaptive streaming and encryption.

```bash
MP4Box -add video.h264:fps=25 -add audio.aac -new out.mp4                  # GPAC: raw streams to MP4
MP4Box -dash 4000 -rap -profile live -out manifest.mpd v720.mp4 v360.mp4 a.mp4
packager in=v720.mp4,stream=video,output=v.mp4 in=v720.mp4,stream=audio,output=a.mp4 \
         --mpd_output manifest.mpd --hls_master_playlist_output master.m3u8    # Shaka: DASH + HLS
```

### Damaged files

| Damage | First attempt |
|---|---|
| Wrong duration, broken index | `ffmpeg -i in.mp4 -map 0 -c copy out.mkv` |
| MP4 without `moov` (interrupted recording) | `untrunc good-sample.mp4 broken.mp4`, with an intact file from the same device |
| Corrupted packets in the middle | `ffmpeg -fflags +discardcorrupt -err_detect ignore_err -i in.ts -c copy out.ts` |
| Wrong time stamps | `ffmpeg -fflags +genpts+igndts -i in.avi -c copy out.mkv` |
| Audio late by a constant value | `ffmpeg -i in.mp4 -itsoffset 0.150 -i in.mp4 -map 1:v -map 0:a -c copy out.mp4` (delays the video) |

## Encode

The reference encoders have their own programs. They are useful to test an encoder without the framework around it.

```bash
ffmpeg -v error -i in.mp4 -pix_fmt yuv420p -f yuv4mpegpipe - \
    | x264 --demuxer y4m --crf 21 --preset slow -o v.264 -
ffmpeg -v error -i in.mp4 -pix_fmt yuv420p10le -strict -1 -f yuv4mpegpipe - \
    | SvtAv1EncApp -i stdin --preset 5 --crf 30 -b v.ivf
opusenc --bitrate 128 in.wav out.opus
flac -8 --verify in.wav && flac -t in.flac          # encode, decode, compare
```

| Tool | Role |
|---|---|
| HandBrake (`HandBrakeCLI`) | Presets for devices: `HandBrakeCLI -i in.mkv -o out.mp4 --preset "Fast 1080p30"` |
| `ab-av1` | Searches the CRF that gives a wanted VMAF: `ab-av1 auto-encode -i in.mkv --min-vmaf 95` |
| Av1an | Splits by scene and encodes the parts in parallel |
| VapourSynth | Python scripts for restoration and filtering, output in Y4M |
| `gifski`, `cwebp`, `avifenc` | Animated GIF, WebP, AVIF |

## Play

### mpv

`mpv` uses the FFmpeg libraries and exposes everything: it is the best player for diagnosis.

```bash
mpv --hwdec=auto-safe --msg-level=vd=v,vo=v file.mkv      # says which decoder is really used
mpv --vo=null --ao=null --untimed --hwdec=no file.mkv     # decode benchmark
mpv --profile=low-latency srt://server:9000               # live monitoring
mpv --input-ipc-server=/tmp/mpv.sock file.mkv &           # remote control with JSON
echo '{"command":["get_property","hwdec-current"]}' | socat - /tmp/mpv.sock
```

During playback, `i` shows the statistics: codec, hardware decoder, frame drops, A/V difference, display rate. `I` keeps them on the screen.

| Player | Engine | Remark |
|---|---|---|
| `ffplay` | libav* + SDL | Test of a filter chain or an input |
| `mpv`, Celluloid, Haruna | libav* | Diagnosis, scripting (Lua, JavaScript), libmpv API |
| VLC | Its own engine | Many protocols and discs |
| Showtime, Totem | GStreamer | GNOME |
| Kodi | libav* | Television, DRM/KMS output |

## Capture and record

| Tool | Session | Command |
|---|---|---|
| OBS Studio | X11, Wayland (portal) | Scenes, streaming, virtual camera, WebSocket API |
| `wf-recorder` | wlroots compositors | `wf-recorder --codec h264_vaapi -d /dev/dri/renderD128 -f out.mp4` |
| `gpu-screen-recorder` | X11 and Wayland | Encodes on the GPU, replay buffer |
| `ffmpeg -f x11grab` | X11 | `ffmpeg -f x11grab -framerate 30 -i $DISPLAY out.mkv` |
| `grim`, `scrot`, `spectacle` | Screenshot | `grim -g "$(slurp)" shot.png` (wlroots) |
| `arecord`, `pw-record`, `sox` | Audio | `pw-record --target NODE out.wav` |
| `v4l2-ctl`, `cam` | Camera | `cam -c1 --capture=10 --file=frame-#.bin` |
| `guvcview`, `cheese`, `qv4l2` | Camera with controls | Graphical |
| `scrcpy` | Android phone | `scrcpy --video-source=camera --v4l2-sink=/dev/video2` |

## Edit

| Tool | Domain | Engine |
|---|---|---|
| Kdenlive, Shotcut, Flowblade | Video editing | MLT, with FFmpeg codecs and frei0r effects |
| Pitivi | Video editing | GStreamer Editing Services |
| Blender | 3D, compositing, sequencer | FFmpeg |
| DaVinci Resolve | Professional editing and color | Proprietary; the free Linux version does not import H.264 or AAC |
| Natron | Node-based compositing | OpenFX |
| LosslessCut | Cutting without encoding | `ffmpeg -c copy` |
| Audacity / Tenacity, Ardour, Reaper | Audio editing, multitrack | JACK and PipeWire |
| Subtitle Edit, Aegisub | Subtitles | libass |

MLT also has a command line: `melt a.mp4 out=99 b.mp4 -mix 25 -mixer luma -consumer avformat:out.mp4 vcodec=libx264` joins two clips with a transition.

### SoX

`sox` converts and processes audio with a chain of effects, in memory-saving streams.

```bash
sox in.wav -r 48000 -b 24 out.wav rate -v dither -s        # very good resampler, noise shaping
sox in.wav out.wav highpass 80 compand 0.01,0.2 6:-40,-20,-12 -3 norm -1
sox in.wav -n stat; sox in.wav -n spectrogram -o spec.png
sox -n -r 48000 -c 2 sweep.wav synth 10 sine 20-20000 gain -6
```

## Publish

| Server | Protocols | Remark |
|---|---|---|
| MediaMTX | RTSP, RTMP, SRT, WebRTC, HLS, with conversion between them | One binary, no transcoding; ideal for tests |
| nginx + rtmp module | RTMP to HLS and DASH | Simple, old |
| SRS, Ant Media, Red5 | RTMP, SRT, WebRTC, clusters | |
| Janus, mediasoup, LiveKit | WebRTC SFU | Conferences |
| Icecast + Liquidsoap | Audio radio | Liquidsoap programs the schedule |
| Owncast, PeerTube, Jellyfin | Complete platforms | Use `ffmpeg` internally |
| Snapcast | Synchronized audio in several rooms | |

```bash
./mediamtx &                                                         # then, from anywhere:
ffmpeg -re -i demo.mp4 -c copy -f rtsp rtsp://localhost:8554/live     # publish once
ffplay rtsp://localhost:8554/live                                    # read with any protocol
```

[Chapter 17](../17-streaming-protocols/README.md) details the protocols.

## Download and automate

- `yt-dlp` extracts media from web sites and calls `ffmpeg` to multiplex. Respect the terms of the site and the copyright.
- `streamlink` sends a live stream to a player: `streamlink --player mpv URL best`.
- `rclone`, `inotifywait`, and systemd path units start conversions when a file arrives.

```bash
# A small conversion service: each new file in "in" becomes an H.264 file in "out"
inotifywait -m -e close_write --format '%f' in | while IFS= read -r f; do
    ffmpeg -nostdin -v error -i "in/$f" -c:v libx264 -crf 21 -pix_fmt yuv420p -c:a aac \
           -movflags +faststart "out/${f%.*}.mp4" || echo "failed: $f" >&2
done
```

> [!TIP]
> `ffmpeg` reads the keyboard. In a loop that reads a list from standard input, it consumes the rest of the list. `-nostdin` avoids this classic error.

## Computer vision and machine learning

| Library | Video input | Hardware decoding |
|---|---|---|
| OpenCV `VideoCapture` | FFmpeg, GStreamer, V4L2 back ends | `CAP_PROP_HW_ACCELERATION` |
| PyTorch TorchCodec | libav* | NVDEC |
| NVIDIA DeepStream | GStreamer plug-ins | NVDEC, zero-copy |
| Intel DL Streamer | GStreamer plug-ins | VA-API |
| MediaPipe | OpenCV or its own graph | GPU |
| Whisper | `whisper` filter of FFmpeg 8+, `whisper.cpp` | CUDA, Vulkan |

```python
import cv2
# GStreamer gives OpenCV access to any source; drop=true keeps only the newest frame
cap = cv2.VideoCapture("videotestsrc num-buffers=30 ! videoconvert ! video/x-raw,format=BGR"
                       " ! appsink max-buffers=1 drop=true", cv2.CAP_GSTREAMER)
```

`cv2.getBuildInformation()` tells whether GStreamer is compiled in. The `opencv-python` wheels of PyPI do not include it; the packages of Debian and Ubuntu do.

## Audio processing and analysis

### Command-line analysis

Four small packages answer most questions about a sound file without a graphical program: `sox`, `sndfile-programs`, `aubio-tools`, and `rubberband-cli`.

```bash
soxi a4.wav                          # header: rate, channels, precision, duration
sox a4.wav -n remix 1 stat           # peak, RMS, rough frequency of the first channel
sndfile-info a4.wav                  # what libsndfile reads, with the maximum of the signal
aubio pitch a4.wav                   # time and fundamental frequency, line by line
aubio onset beat.wav                 # one line for each attack
rubberband -t 1.5 -p 12 a4.wav up.wav   # 1.5 times longer, one octave higher, independently
ecasound -i:a4.wav -efl:1000 -o:out.wav # effect chain; also records and plays with JACK
```

The laboratory runs these commands on synthetic files: a plucked note A4, and 16 beeps.

```text
aubio pitch a4.wav    0.314667   440.099457
aubio onset beat.wav  16 lines
rubberband            4.500000 s; aubio pitch: 880.044861
```

> [!WARNING]
> Two traps of these tools. The rough frequency of `sox stat` is wrong on a stereo file, because it compares samples of different channels: 1000 Hz becomes 706 Hz. `remix 1` avoids it. And `ecasound` 2.9 refuses WAV files with the extensible header, which `sox` writes for 24 and 32 bits: create the input with `-b 16`.

| Tool | Domain | Use it for |
|---|---|---|
| Sonic Visualiser | Graphical analysis | Spectrograms with layers of annotations, Vamp analysis plug-ins |
| Praat | Speech | Formants, pitch, intensity, scripts |
| Spek | Spectrogram | Finds a "lossless" file made from an MP3: nothing above 16 to 20 kHz |
| Friture | Live analysis | Spectrum, octave levels, delay between two channels |
| Audacity | Editor | Measurements and corrections by hand |
| Ardour, Qtractor, REAPER | Workstations | Multitrack recording with JACK or PipeWire |
| Carla | Plug-in host | Runs LADSPA, LV2, and VST plug-ins outside a workstation |

### Voice processing: the three problems

Every voice application needs the same three functions. They are often confused.

```mermaid
---
title: Voice processing of a call
---
flowchart LR
  MIC[Microphone]:::hw --> AEC["AEC: subtract the echo"]:::good
  FAR["Far voice, sent to the loudspeaker"]:::net --> AEC
  FAR --> SPK[Loudspeaker]:::hw
  SPK -.->|acoustic echo| MIC
  AEC --> NS["NS: reduce the noise"]:::good
  NS --> AGC["AGC: adjust the level"]:::good
  AGC --> ENC[Encoder]:::user
```

- **AEC** (acoustic echo cancellation) removes the voice of the other person. It needs a second signal, the *reference*: what the loudspeaker plays, with a stable delay.
- **NS** (noise suppression) removes the fan and the street. It needs only the microphone.
- **AGC** (automatic gain control) keeps a constant level. It must come last, otherwise it disturbs the echo canceller.

| Implementation | AEC | NS | AGC | How to use it |
|---|---|---|---|---|
| webrtc-audio-processing | Yes | Yes | Yes | GStreamer `webrtcdsp`, PipeWire `module-echo-cancel`, C++ API |
| SpeexDSP | Yes | Yes | Yes | C API; ALSA plug-in; small, for embedded systems |
| RNNoise | No | Yes, neural network | No | C API; FFmpeg `arnndn` with a model file |
| FFmpeg `afftdn`, `anlmdn` | No | Yes | No | Filters, for files |
| FFmpeg `speechnorm`, `dynaudnorm` | No | No | Yes | Filters |

```bash
# NS alone: webrtcdsp works on S16LE at 8, 16, 32, or 48 kHz
gst-launch-1.0 filesrc location=noisy.wav ! wavparse ! audioconvert ! audioresample \
    ! audio/x-raw,format=S16LE,rate=48000,channels=1 \
    ! webrtcdsp echo-cancel=false gain-control=false noise-suppression-level=very-high \
    ! wavenc ! filesink location=clean.wav
ffmpeg -i noisy.wav -af afftdn=nr=20:nf=-35 clean2.wav

# AEC in a pipeline: the probe sees what is played, the DSP element filters the microphone
#   ... far voice  ! webrtcechoprobe name=p ! pulsesink
#   pulsesrc ! ... ! webrtcdsp probe=p ! opusenc ! ...
```

Measured in the laboratory, on white noise at −35 dBFS with a 440 Hz tone, and on a synthetic echo delayed by 40 ms:

| Signal | Before | `afftdn` | `webrtcdsp` |
|---|--:|--:|--:|
| Noise alone | −34.8 dBFS | −48.3 dBFS | −54.9 dBFS |
| Tone and noise | −15.0 dBFS | −15.0 dBFS | −15.9 dBFS |
| Echo, after 6 s | −39.6 dBFS | — | −52.2 dBFS |

`webrtcdsp` is built for voice: it also attenuates a constant tone, as it does with a hum. In one run the tone lost 3 dB. Never use it on music. `arnndn` was not tested here: it needs a model file, which FFmpeg does not include.

For a complete desktop, PipeWire creates an echo-cancelled microphone that every application can choose:

```bash
pactl load-module module-echo-cancel aec_method=webrtc source_name=clean_mic
```

### Resampling and plug-ins

| Library | Function | Seen from FFmpeg or GStreamer |
|---|---|---|
| libswresample | Resampling and mixing of FFmpeg | `aresample` |
| libsoxr | Very high quality resampling | `aresample=resampler=soxr` |
| libsamplerate | Resampling with a variable ratio | Used by JACK clients, ALSA plug-in |
| SpeexDSP resampler | Low cost, low delay | PipeWire has its own; ALSA plug-in |
| Rubber Band | Time stretching and pitch shifting | `rubberband` filter, `pitch` uses SoundTouch |
| LADSPA, LV2 | Standards for effect plug-ins | `ladspa`, `lv2` filters; GStreamer `ladspa` plug-in |
| LSP Plugins, Calf | Equalizers, compressors, limiters | As LV2, in Ardour, Carla, or PipeWire `filter-chain` |

LADSPA is simple: floats in, floats out, and numeric controls. LV2 adds MIDI, graphical interfaces, and state. The PipeWire module `filter-chain` loads both, and gives a system-wide equalizer without a separate program.

### Test a sound card with alsabat

`alsabat` plays a tone, records it, and looks for the tone in the spectrum. It is the smallest automatic test of a card: connect the output to the input with a cable. On the virtual loopback card it needs no cable.

```bash
sudo modprobe snd-aloop
alsabat -P plughw:Loopback,0 -C plughw:Loopback,1 -r 48000 -c 2 -F 997
```

```text
Channel 2 - Checking for target frequency 997.00 Hz
Amplitude: 31126.9; Percentage: [94]
Detected peak at 996.83 Hz of 37.47 dB
 PASS: Peak detected at target frequency
Return value is 0
```

## MIDI

MIDI carries notes, not sound: a note is three bytes. The kernel exposes a MIDI port twice, as a raw device (`amidi`) and as a client of the **ALSA sequencer** (`aconnect`), which routes time-stamped events between programs. PipeWire and JACK carry the same events inside the audio graph.

| Tool | Role | Command |
|---|---|---|
| `aconnect` | List and connect sequencer ports | `aconnect -l`; `aconnect 20:0 128:0` |
| `aseqdump` | Show the events of a port | `aseqdump -p 20:0` |
| `amidi` | Raw bytes, SysEx, firmware dumps | `amidi -p hw:1,0 -S '90 3C 64'` |
| `aplaymidi`, `arecordmidi` | Play and record a MIDI file | `aplaymidi -p 128:0 song.mid` |
| `aseqnet` | Sequencer over TCP | `aseqnet HOST` |
| `fluidsynth` | Synthesizer with SoundFonts | `fluidsynth -ni -F out.wav -r 48000 font.sf2 song.mid` |
| `timidity` | Player and WAV converter | `timidity song.mid -Ow -o out.wav` |
| `midicsv`, `csvmidi` | MIDI to text and back | `midicsv song.mid` |

The laboratory uses the virtual card `snd-virmidi`. A note sent with `amidi` arrives at `aseqdump`:

```text
$ aseqdump -p 16:0
Source  Event                  Ch  Data
 16:0   Note on                 0, note 60, velocity 100
 16:0   Note off                0, note 60, velocity 0
```

`midicsv` makes a file readable, so that `grep`, `awk`, or `git diff` can work with it:

```text
0, 0, Header, 0, 1, 96
1, 0, Tempo, 500000
1, 0, Note_on_c, 0, 60, 100
1, 96, Note_off_c, 0, 60, 0
```

The header says 96 ticks for each quarter note, and the tempo is 500,000 µs for a quarter note: tick 96 is therefore at 0.5 s. `fluidsynth` renders this file, and `aubio` finds 262 Hz, the frequency of note 60.

> [!NOTE]
> The size of a MIDI file says nothing about its duration in seconds, and the result depends on the SoundFont. To archive music, keep the MIDI file **and** a rendered FLAC file.

## Desktop capture on X11 and Wayland

On X11, every client can read the whole screen. On Wayland, no client can: the compositor owns the pixels, and a program must ask for them. This is why old recorders show a black image.

```mermaid
---
title: Screen capture through the desktop portal
---
sequenceDiagram
  participant A as Application
  participant P as xdg-desktop-portal
  participant C as Compositor
  participant W as PipeWire
  A->>P: CreateSession, SelectSources (D-Bus)
  A->>P: Start
  P->>C: Show the selection dialog
  C-->>P: The user chooses a window
  P-->>A: PipeWire node number
  A->>P: OpenPipeWireRemote
  P-->>A: File descriptor
  C->>W: Frames, DMA-BUF when possible
  W->>A: Frames
```

| Method | Works on | Permission | Tools |
|---|---|---|---|
| X11 `XShm`, `XComposite` | X11, and only X11 windows under XWayland | None | `ffmpeg -f x11grab`, `ximagesrc`, `xwd`, SimpleScreenRecorder |
| Portal and PipeWire | GNOME, KDE, wlroots, and X11 in GNOME | Dialog, or a saved token | OBS, Kooha, browsers, `pipewiresrc` |
| `wlr-screencopy` protocols | Sway, Hyprland, and other wlroots compositors | None by default | `wf-recorder`, `grim` |
| KMS (`kmsgrab`) | Every session, and the console | `CAP_SYS_ADMIN` | `ffmpeg -f kmsgrab`, `gpu-screen-recorder` |

```bash
wf-recorder -g "$(slurp)" -f region.mp4                    # select a region with the mouse
grim -g "$(slurp)" - | wl-copy                             # screenshot to the clipboard
xwininfo -name 'Terminal' | grep -E 'Width|Height|Absolute' # geometry for x11grab
xprop | grep -E 'WM_CLASS|_NET_WM_PID'                     # which program owns this window?
```

### Look at the portal with D-Bus

The portal is a D-Bus service. `busctl` reads it without a program and explains most failures of screen sharing:

```bash
busctl --user get-property org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop \
       org.freedesktop.portal.ScreenCast AvailableSourceTypes
busctl --user monitor org.freedesktop.portal.Desktop        # follow a session live
systemctl --user status xdg-desktop-portal                  # is a back end running?
```

The first command printed `u 3` on a GNOME session. It is a set of bits: 1 is a monitor, 2 is a window, 4 is a virtual monitor. If the property does not exist, the back end of the desktop (`xdg-desktop-portal-gnome`, `-kde`, `-wlr`) is missing.

Input follows the same model. `xdotool` works only on X11, `ydotool` writes to `/dev/uinput` and needs a permission, and **libei** with the RemoteDesktop portal is the supported way on Wayland.

The recorders of this section need a graphical session. They were not run in the laboratory, except the D-Bus reading.

## Virtual cameras and virtual audio devices

A virtual device lets you test without hardware, and connects programs that were not designed to work together.

```mermaid
---
title: Which virtual device for which need
---
flowchart TB
  Q{What do you need?}:::user
  Q -->|Give frames to a video call| L[v4l2loopback]:::kernel
  Q -->|Test a V4L2 program| V[vivid]:::kernel
  Q -->|Test Media Controller code| M[vimc]:::kernel
  Q -->|Test codec code| C[vicodec]:::kernel
  Q -->|Join two ALSA programs| A[snd-aloop]:::kernel
  Q -->|A silent sound card| D[snd-dummy]:::kernel
  Q -->|Mix or record a desktop| N[Null sink, pw-loopback]:::good
```

| Device | In the kernel tree | Debian 13 | Producer | Consumer |
|---|---|---|---|---|
| `v4l2loopback` | No, DKMS | `v4l2loopback-dkms` | Any V4L2 output client | Any V4L2 capture client |
| `akvcam` | No, DKMS | Not packaged | Webcamoid | Any V4L2 capture client |
| `vivid` | Yes | In the kernel package | Test pattern, controls, errors | Capture, output, HDMI simulation |
| `vimc` | Yes | Not built | Simulated sensor and ISP | Media Controller programs |
| `snd-aloop` | Yes | In the kernel package | PCM device 0 | PCM device 1, same subdevice |
| `snd-dummy` | Yes | In the kernel package | Discards | Silence |

### A virtual camera with v4l2loopback

```bash
sudo modprobe v4l2loopback devices=1 video_nr=42 card_label="Lab Camera" exclusive_caps=1
ffmpeg -re -f lavfi -i testsrc2=size=640x360:rate=30 -pix_fmt yuv420p -f v4l2 /dev/video42 &
v4l2-ctl -d 42 -D | sed -n '/Device Caps/,$p'
ffmpeg -f v4l2 -i /dev/video42 -frames:v 30 out.mkv
gst-launch-1.0 videotestsrc ! video/x-raw,format=YUY2 ! v4l2sink device=/dev/video42    # or this
```

`exclusive_caps=1` changes what the device says about itself. Chrome and other WebRTC programs need it, because they refuse a device that is an output and a capture device at the same time. The real output of the laboratory shows the change:

```text
Before a producer writes          After
Device Caps : 0x05200002          Device Caps : 0x05200001
    Video Output                      Video Capture
    Read/Write                        Read/Write
    Streaming                         Streaming
```

Consequence: start the producer **first**. A program that opens the camera too early reports "not a video capture device".

In Python, `pyvirtualcam` hides these details: `with pyvirtualcam.Camera(640, 360, 30) as cam: cam.send(frame)`. OBS uses the same module for its virtual camera.

### Virtual audio in PipeWire

A **null sink** is an output without hardware. Its *monitor* is an input that contains everything that was played. `pw-loopback` creates a pair of streams that copies the sound from one place to another.

```bash
pactl load-module module-null-sink sink_name=mix sink_properties=device.description=Mix
pw-loopback --capture-props='media.class=Audio/Sink node.name=voice' \
            --playback-props='target.object=mix' &
pw-play --target voice t.wav &
parecord -d mix.monitor --file-format=wav rec.wav
```

```text
$ pw-link -l
mix:playback_FL
  |<- output.pw-loopback-28:output_FL
voice:playback_FL
  |<- pw-play:output_FL
```

The tone of 1000 Hz sent to `voice` was recorded from `mix.monitor` at 998 Hz. Typical uses: record a call and the microphone on different tracks, send only one application to OBS, or give a silent server an output device.

### snd-aloop: the ALSA cable

`snd-aloop` joins two programs that speak only ALSA. What is played on `hw:Loopback,0,N` can be recorded on `hw:Loopback,1,N`. The first program that opens a side fixes the format for the other side: a second program with another rate gets an error, so use `plughw`. PipeWire does not need this module.

## Simulation and fault injection

A test that only works on a good day proves little. These tools create the bad day on demand.

| Fault | Tool | Command | Root |
|---|---|---|---|
| Loss, delay, jitter, reordering | `tc` with `netem` | `tc qdisc add dev eth0 root netem delay 40ms 10ms loss 2%` | Yes |
| Limited bandwidth | `tc` with `tbf` or `cake` | `tc qdisc add dev eth0 root cake bandwidth 3mbit` | Yes |
| CPU, memory, or disk pressure | `stress-ng` | `stress-ng --cpu 4 --vm 1 --vm-bytes 1G -t 60s --metrics-brief` | No |
| Limited CPU for one program | `systemd-run` | `systemd-run --user --scope -p CPUQuota=50% ffmpeg …` | No |
| Camera errors | `vivid` controls | `v4l2-ctl -d 0 -c percentage_of_dropped_buffers=10` | No |
| Missing device | `sysfs` | Write to `unbind` of the driver, then `bind` | Yes |
| Many SIP calls | SIPp | `sipp -sn uac HOST -r 10 -m 100` | No |
| USB device on another machine | `usbip` | `usbip attach -r HOST -b 1-2` | Yes |
| Failing memory allocation | Kernel fault injection | `/sys/kernel/debug/failslab` | Yes |

[Chapter 39](../39-transport-protocols/README.md) builds a network laboratory with `netem`, [Chapter 42](../42-real-time-communication/README.md) puts a WebRTC call and SIPp on it, and [Chapter 33](../33-device-hotplug/README.md) covers the disconnection of devices.

### USB over IP

`usbip` exports a USB device to another machine. It helps to attach a camera to a virtual machine or to a test server. Isochronous devices such as webcams suffer from network jitter: use it on a local network, for functional tests only. There is no encryption and no authentication.

```bash
# On the machine with the device, then on the machine that uses it
sudo modprobe usbip-host && sudo usbipd -D && sudo usbip bind -b 1-2
sudo modprobe vhci-hcd && sudo usbip attach -r HOST -b 1-2
```

`usbip` was not tested in the laboratory.

## Other frameworks and libraries

FFmpeg, GStreamer, and LibVLC are not always the right dependency. A tool that only plays a sound does not need them.

| Library | Language | Domain | License | Choose it when |
|---|---|---|---|---|
| libmpv | C | Player with a complete user interface | GPL or LGPL build | You want mpv inside a window, with little code |
| OpenCV | C++, Python | Computer vision | Apache 2.0 | The frames go to an algorithm |
| SDL 2 and 3 | C | Window, GPU, sound, input | zlib | Game or player with its own rendering |
| Qt Multimedia | C++, QML | Playback and camera in a Qt program | LGPL, GPL, commercial | The application is already in Qt; FFmpeg is its default engine |
| PortAudio | C | Audio input and output | MIT | Portable, stable, many bindings |
| miniaudio | C, one file | Audio input, output, decoding, mixing | Public domain or MIT-0 | No dependency at all |
| RtAudio, RtMidi | C++ | Low-latency audio, MIDI | MIT style | Music programs in C++ |
| libsndfile | C | WAV, FLAC, Ogg, MP3 files | LGPL | Reading and writing files only |
| Live555 | C++ | RTSP and RTP server and client | LGPL | Embedded RTSP; used by VLC |
| libdatachannel | C++, C | WebRTC transport and data channels | MPL 2.0 | WebRTC without the large Google library |

### A player with libmpv

libmpv has two ideas: **properties** and **events**. The program sets options, sends the command `loadfile`, and waits for events.

```c file=examples/companion/mpv_probe.c tag=events
	for (;;) {					/* every notification arrives here */
		mpv_event *e = mpv_wait_event(m, 10);
		if (e->event_id == MPV_EVENT_NONE || e->event_id == MPV_EVENT_SHUTDOWN)
			break;
		if (e->event_id == MPV_EVENT_PLAYBACK_RESTART) {	/* first frame shown */
			static const char *const p[] = {
				"video-codec", "width", "height", "container-fps", "hwdec-current",
				"video-params/pixelformat", "audio-codec-name", "duration"};
			for (size_t i = 0; i < sizeof(p) / sizeof(*p); i++)
				show(m, p[i]);
			rc = 0;
		}
		if (e->event_id == MPV_EVENT_END_FILE) {
			mpv_event_end_file *f = e->data;
			printf("end: %s\n", mpv_error_string(f->error));	/* 0 is "success" */
			break;
		}
	}
```

```text
video-codec            H.264 / AVC / MPEG-4 AVC / MPEG-4 part 10
width                  640
height                 360
container-fps          30.000000
hwdec-current          no
video-params/pixelformat yuv420p
audio-codec-name       aac
duration               2.000000
end: success
```

`PLAYBACK_RESTART` is the correct moment to read the properties: the first frame is decoded, and `hwdec-current` tells the truth about the acceleration.

### Portable audio with miniaudio

The program includes one header and loads ALSA, PulseAudio, or JACK at run time. The callback runs in a real-time thread: no lock, no memory allocation, no file access.

```c file=examples/companion/portable_audio.c tag=play
	ma_waveform wave;
	ma_waveform_config wc = ma_waveform_config_init(ma_format_f32, 2, 48000,
							ma_waveform_type_sine, 0.1, 440);
	ma_waveform_init(&wc, &wave);
	ma_device_config dc = ma_device_config_init(ma_device_type_playback);
	dc.playback.format = ma_format_f32;
	dc.playback.channels = 2;
	dc.sampleRate = 48000;
	dc.dataCallback = callback;
	dc.pUserData = &wave;
	ma_device dev;
	if (ma_device_init(&ctx, &dc, &dev) || ma_device_start(&dev))
		return fprintf(stderr, "no playback device\n"), 1;
```

In the virtual machine, a recording on the other side of `snd-aloop` gave 439 Hz and the amplitude 0.099976, for a request of 440 Hz and 0.1.

### OpenCV between two GStreamer pipelines

OpenCV reads from an `appsink` and writes to an `appsrc`. The hardware decoder, the network, and the encoder stay in GStreamer.

```python file=examples/companion/cv_gst.py tag=loop
cap = cv2.VideoCapture(SRC, cv2.CAP_GSTREAMER)
out = cv2.VideoWriter(OUT, cv2.CAP_GSTREAMER, 0, 30.0, (640, 360))
n = found = 0
while True:
    ok, img = cap.read()
    if not ok:
        break
    gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
    shapes, _ = cv2.findContours(cv2.threshold(gray, 128, 255, cv2.THRESH_BINARY)[1],
                                 cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    for x, y, w, h in map(cv2.boundingRect, shapes):
        cv2.rectangle(img, (x, y), (x + w, y + h), (0, 0, 255), 2)
        found += 1
    out.write(img)
    n += 1
out.release()
```

```text
OpenCV 4.10.0: 90 frames, ball found 90 times
```

> [!TIP]
> OpenCV images are BGR in system memory. If the pipeline decodes on a GPU, this conversion often costs more than the decoding. For a high frame rate, keep the frames on the GPU ([Chapter 28](../28-zero-copy-and-memory-management/README.md)) and give the algorithm a reduced image.

### Run the examples

```bash
docker build -t multimedia-lab-tools -f docker/Dockerfile.tools docker    # more packages
export IMAGE=multimedia-lab-tools
tests/run.sh tests/companion.sh tests/companion-virtual.sh                  # container
tests/run.sh tests/companion-audio.vm.sh tests/companion-video.vm.sh        # virtual machine
```

## Summary

- `mediainfo` and `ffprobe` for a first look, `mkvtoolnix` for repackaging, `mpv` for a diagnosis of playback.
- The reference encoders are separate programs: compare them with Y4M pipes.
- MediaMTX is the fastest way to obtain a multi-protocol test server.
- AEC needs a reference signal, NS does not, and AGC comes last.
- On Wayland, screen capture goes through the portal and PipeWire. `busctl` shows whether the portal works.
- `v4l2loopback`, `vivid`, `snd-aloop`, and null sinks replace hardware in automatic tests. Start the producer first.
- For a small need, choose a small library: miniaudio for sound, libmpv for a player.
