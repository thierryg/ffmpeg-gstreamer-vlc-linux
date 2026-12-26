# GStreamer from the Command Line

GStreamer builds a multimedia application from small parts, the **elements**, that you connect in a graph. `gst-launch-1.0` runs a graph from one line of text. It is the best tool to learn, to test an idea, and to isolate a problem before you write code.

FFmpeg and GStreamer solve many of the same problems with different ideas. `ffmpeg` converts files with a fixed structure: input, decode, filter, encode, output. GStreamer gives you the parts, a clock, and threads, and you decide the structure. It is made to live inside an application, to run for months, and to change while it runs.

| | `ffmpeg` | `gst-launch-1.0` |
|---|---|---|
| Unit | Options that apply to files and streams | Elements linked by `!` |
| Conversion of formats | Automatic | Only where you put a converter, or in `decodebin3`, `playbin3`, `encodebin` |
| Speed of execution | As fast as possible, `-re` for real time | A sink with `sync=true` follows the clock; a file sink runs as fast as possible |
| Change during the run | Very limited | Full, with the API |
| Intended for production | Yes | No: a tool for tests. Write a program, [chapter 11](../11-gstreamer-applications/README.md) |

## Vocabulary

![A pipeline with elements, pads, and the data that crosses them](../img/gst-elements.svg)

| Word | Meaning |
|---|---|
| Element | One function: read a file, decode H.264, scale, show |
| Pad | A connection point. A **source pad** produces data, a **sink pad** receives it |
| Caps | Capabilities: the description of a format, for example `video/x-raw,format=NV12,width=1280` |
| Bin | An element that contains others |
| Pipeline | The top bin. It owns the clock and the bus |
| Bus | The queue of messages from the elements to the application |
| Plug-in | A shared library that contains one or more elements |
| Factory | The description of an element in the registry, with a rank and a class |

## Installation and tools

```bash
sudo apt install gstreamer1.0-tools gstreamer1.0-plugins-{base,good,bad,ugly} gstreamer1.0-libav \
    gstreamer1.0-plugins-base-apps gstreamer1.0-alsa gstreamer1.0-pipewire gstreamer1.0-gl
```

| Tool | Role | Debian package |
|---|---|---|
| `gst-launch-1.0` | Run a pipeline | `gstreamer1.0-tools` |
| `gst-inspect-1.0` | Describe plug-ins and elements | `gstreamer1.0-tools` |
| `gst-typefind-1.0` | Recognize the type of a file from its content | `gstreamer1.0-tools` |
| `gst-stats-1.0` | Summarize a trace | `gstreamer1.0-tools` |
| `gst-discoverer-1.0` | Describe a media file or a stream, like `ffprobe` | `gstreamer1.0-plugins-base-apps` |
| `gst-device-monitor-1.0` | List cameras, microphones, and sound outputs | `gstreamer1.0-plugins-base-apps` |
| `gst-play-1.0` | A complete player for the terminal | `gstreamer1.0-plugins-base-apps` |

### The modules: base, good, bad, ugly, and the others

GStreamer divides its plug-ins into modules. The names come from the film *The Good, the Bad and the Ugly*. They answer two questions, **quality** and **right to distribute**, and say nothing about usefulness.

```mermaid
---
title: In which module does a plug-in go?
---
flowchart TB
  A{{"Complete: review, documentation, tests, maintainer?"}}:::sec
  A -->|no| BAD["gst-plugins-bad"]:::bad
  A -->|yes| B{{"License or patents a problem for distributors?"}}:::sec
  B -->|yes| UGLY["gst-plugins-ugly"]:::hw
  B -->|no| C{{"Reference example for a type of element?"}}:::sec
  C -->|yes| BASE["gst-plugins-base"]:::good
  C -->|no| GOOD["gst-plugins-good"]:::good
  BAD -.->|"work completed: promotion"| GOOD
```

| Module | Code quality | License and patents | API stability | Can a distribution ship it? |
|---|---|---|---|---|
| `gstreamer` (core) | Reference | LGPL | Stable in 1.x | Yes |
| `gst-plugins-base` | Reference, with tests and examples | LGPL | **Stable libraries** (`libgstvideo`, `libgstaudio`, `libgstapp`...) | Yes |
| `gst-plugins-good` | Good | LGPL, libraries compatible | Elements stable | Yes |
| `gst-plugins-ugly` | **Good** | GPL library, or known patents | Elements stable | Check first |
| `gst-plugins-bad` | From experimental to excellent | Mixed, mostly LGPL | **No promise**: libraries and elements can change | Check each one |
| `gst-libav` | Wrapper of FFmpeg | LGPL, but follows the FFmpeg build (maybe GPL) | Follows FFmpeg | Check the codecs |
| `gst-plugins-rs` | Good, in Rust | MPL 2.0, Apache/MIT, some LGPL | Own versions | Yes in general |

The laboratory (Debian 13, GStreamer 1.26, no GPU) counts with `classify.py`:

| Module | Plug-ins | Elements | Elements with a rank | Licenses of the plug-ins |
|---|---|---|---|---|
| `gstreamer` | 3 | 24 | 6 | LGPL |
| `gst-plugins-base` | 34 | 125 | 32 | LGPL |
| `gst-plugins-good` | 74 | 294 | 167 | LGPL (72), other (2) |
| `gst-plugins-ugly` | 10 | 14 | 11 | **GPL (6)**, LGPL (4) |
| `gst-plugins-bad` | 152 | 317 | 99 | LGPL (140), GPL (6), BSD (3), other (3) |
| `gst-libav` | 1 | 430 | 408 | LGPL (Debian uses GPL FFmpeg libraries) |
| `libcamera`, `libnice`, `pipewire` | 3 | 5 | 2 | LGPL, MIT. Plug-ins that live in another project |

```python file=examples/gstreamer/python/classify.py tag=modules
def modules():
    """{source module: [(plug-in, [element factories])]}: "source" is written by the build."""
    out = collections.defaultdict(list)
    for plugin in registry.get_plugin_list():
        features = registry.get_feature_list_by_plugin(plugin.get_name())
        elements = [f for f in features if isinstance(f, Gst.ElementFactory)]
        out[plugin.get_source()].append((plugin, elements))
    return out
```

#### What is inside

| Module | Subject | Plug-ins |
|---|---|---|
| **core** | Generic | `queue`, `queue2`, `multiqueue`, `tee`, `filesrc`, `filesink`, `fakesink`, `identity`, `capsfilter`, `valve`, `input-selector`, `typefind` |
| **base** | Conversion | `audioconvert`, `audioresample`, `videoconvertscale`, `videorate`, `audiomixer`, `compositor`, `volume` |
| | Automatic | `playback` (`playbin3`, `decodebin3`, `uridecodebin3`), `encoding` (`encodebin2`) |
| | Input, output | `app`, `tcp`, `gio`, `alsa`, `ximagesink`, `xvimagesink`, `opengl` |
| | Formats | `ogg`, `opus`, `vorbis`, `theora`, `subparse`, `rawparse`, `pango` (text) |
| **good** | Containers | `isomp4`, `matroska`, `avi`, `flv`, `wavparse`, `multifile` (`splitmuxsink`) |
| | Network | `rtp`, `rtpmanager`, `rtsp`, `udp`, `soup` (HTTP), `adaptivedemux2` (HLS, DASH input) |
| | Devices | `video4linux2`, `pulseaudio`, `jack`, `ximagesrc`, `oss4` |
| | Codecs | `vpx`, `flac`, `lame`, `mpg123`, `twolame`, `speex`, `wavpack`, `jpeg`, `png`, `amrnb` |
| | Effects, analysis | `audiofx`, `equalizer`, `level`, `spectrum`, `deinterlace`, `videocrop`, `replaygain` |
| **ugly** | Codecs | `x264`, `a52dec`, `mpeg2dec`, `dvdlpcmdec`, `sid` |
| | Containers, discs | `asf`, `realmedia`, `dvdread`, `dvdsub`, `cdio` |
| **bad** | Hardware | `va`, `nvcodec`, `qsv`, `v4l2codecs`, `vulkan`, `kms`, `msdk`, `uvch264`, `decklink` |
| | Network | `webrtc`, `dtls`, `srtp`, `sctp`, `srt`, `rist`, `rtmp2`, `hls`, `dash`, `shm`, `unixfd`, `avtp`, `curl` |
| | Formats | `videoparsersbad` (`h264parse`, `h265parse`), `mpegtsmux`, `mpegtsdemux`, `mxf`, `codectimestamper` |
| | Codecs | `x265`, `aom`, `svtav1`, `openh264`, `de265`, `faad`, `voaacenc`, `fdkaac`, `ldac`, `lc3`, `openjpeg` |
| | Audio, image | `webrtcdsp`, `audiobuffersplit`, `closedcaption`, `zbar`, `onnx`, `ladspa`, `lv2`, `camerabin` |
| **rs** | Network | `webrtcsink`, `whipclientsink`, `whepclientsrc`, `rtpbin2`, `ndi`, `quinn`, `awss3sink` |
| | Formats | `isofmp4mux`, `cmafmux`, `hlssink3`, `hlscmafsink` |
| | Robustness | `fallbacksrc`, `fallbackswitch`, `livesync`, `togglerecord`, `intersink` |
| | Text, speech | `transcriberbin`, `textwrap`, `tttojson`, `cea608overlay` |

> [!IMPORTANT]
> **"Bad" is not a judgment for the user.** Without `gst-plugins-bad`, there is no `h264parse`, no MPEG-TS, no SRT, no WebRTC, and no GPU encoder. It often lacks only a formality. The real risk is different: the development libraries of *bad* (`libgstwebrtc`, `libgstcodecparsers`, `libgstplay`) show `The ... library from gst-plugins-bad is unstable API` during compilation. Define `GST_USE_UNSTABLE_API` only if you accept to follow the changes.

#### The rank: which element wins

The module does not decide which decoder is used by `decodebin3`. The **rank** decides.

| Rank | Value | Use |
|---|---|---|
| none | 0 | Never automatic: you must write its name. Encoders of `va` and `qsv`, tests |
| marginal | 64 | Last solution |
| secondary | 128 | Normal alternative |
| primary | 256 | Default choice |
| above | 257 and more | Hardware decoders of `nvcodec` and `va` on many systems |

```bash
python3 examples/gstreamer/python/classify.py rank Decoder/Video | head        # the order
GST_PLUGIN_FEATURE_RANK=avdec_h264:NONE,vah264dec:MAX gst-play-1.0 video.mp4   # change it once
```

#### Packages

| Module | Debian, Ubuntu | Fedora | Arch |
|---|---|---|---|
| core and tools | `libgstreamer1.0-0`, `gstreamer1.0-tools` | `gstreamer1` | `gstreamer` |
| base | `gstreamer1.0-plugins-base`, + `-alsa`, `-gl`, `-x` | `gstreamer1-plugins-base` | `gst-plugins-base` |
| good | `gstreamer1.0-plugins-good`, + `-pulseaudio`, `-gtk3`, `-qt6` | `gstreamer1-plugins-good` | `gst-plugins-good` |
| ugly | `gstreamer1.0-plugins-ugly` | `gstreamer1-plugins-ugly-free`; `gstreamer1-plugins-ugly` (RPM Fusion) | `gst-plugins-ugly` |
| bad | `gstreamer1.0-plugins-bad` | `gstreamer1-plugins-bad-free`; `-freeworld` (RPM Fusion) | `gst-plugins-bad`, `gst-plugin-va` |
| libav | `gstreamer1.0-libav` | `gstreamer1-plugin-libav` | `gst-libav` |
| rs | Not in Debian 13 | `gstreamer1-plugins-rs` packages, depending on the release | `gst-plugins-rs` and separate packages |

Fedora divides *bad* and *ugly* a second time: the part "free" contains only what Fedora can distribute.

#### How plug-ins move

| Version | Change |
|---|---|
| 0.10 | The old single module `gst-plugins` is divided in four |
| 1.14 | `lame`, `mpg123`, `twolame` go from *ugly* to *good*: the MP3 patents expired |
| 1.20 | One Git repository for all modules. The packages stay separate |
| 1.24 | `gst-omx` is removed |
| 1.28 | `y4mdec` goes to *good*; `mpeg2dec` and the `librtmp` plug-in are deprecated; `cc708overlay` is replaced by an element in Rust |

A program should therefore check for an **element** (`gst_element_factory_find()`), never for a module or a package.

## Discover the elements

`gst-inspect-1.0` answers most questions without a web search. Always read the installed version: names and properties change.

| Command | Answer |
|---|---|
| `gst-inspect-1.0` | All plug-ins and features: 279 plug-ins and 1,432 features in the laboratory with the two GPUs |
| `gst-inspect-1.0 x264enc` | One element: rank, class, pads, caps, properties, signals |
| `gst-inspect-1.0 --plugin va` | One plug-in: file, version, license, and its elements |
| `gst-inspect-1.0 --types=Encoder/Video` | The elements whose class contains all the words. Also `Decoder/Audio`, `Codec/Hardware`, `Demuxer`, `Sink/Network` |
| `gst-inspect-1.0 --exists vah264enc` | Exit code 0 when the element exists: for scripts |
| `gst-inspect-1.0 --exists --atleast-version=1.26 va` | The same, with a minimum version |
| `gst-inspect-1.0 --uri-handlers` | The element that serves each URI scheme |
| `gst-inspect-1.0 --print-blacklist` | The plug-ins that could not be loaded. Look here first when an element "does not exist" |
| `gst-inspect-1.0 --print-plugin-auto-install-info x264` | What the plug-in provides, in the form that package managers use |
| `gst-inspect-1.0 --print-all` | Everything: search it with `grep` |

The output for one element has always the same structure. The parts to read are the **pad templates**, which say what can be connected, and the **properties**.

```text
$ gst-inspect-1.0 x264enc
Pad Templates:
  SINK template: 'sink'
    Availability: Always
    Capabilities:
      video/x-raw
              framerate: [ 0/1, 2147483647/1 ]
                  width: [ 1, 2147483647 ]
                 format: { (string)Y444, (string)Y42B, (string)I420, (string)YV12, ...
  SRC template: 'src'
    Capabilities:
      video/x-h264
          stream-format: { (string)avc, (string)byte-stream }
              alignment: au
                profile: { (string)high-4:4:4, (string)high-4:2:2, (string)high-10, ...
Element Properties:
  bframes             : Number of B-frames between I and P
                        flags: readable, writable
                        Unsigned Integer. Range: 0 - 16 Default: 0
```

| Notation | Meaning |
|---|---|
| `[ 1, 4096 ]` | A range |
| `{ I420, NV12 }` | A list: one of these values |
| `Availability: Always` | The pad exists from the creation of the element |
| `Availability: Sometimes` | The pad appears when the data are known, like in a demultiplexer |
| `Availability: On request` | You ask for the pad, like in `tee` or a multiplexer |
| `changeable in ... PLAYING state` | The property can change while the pipeline runs |

### The registry

GStreamer does not open 279 libraries at each start. It keeps a cache, the **registry**, in `~/.cache/gstreamer-1.0/registry.x86_64.bin`. A plug-in that crashes or that misses a library is put on a **blacklist**, and stays there until its file changes.

```mermaid
---
title: How an element name becomes an object
---
flowchart LR
  A["Plug-in directories, GST_PLUGIN_PATH"]:::hw --> B[gst-plugin-scanner: separate process]:::user
  B -->|loads correctly| C["Registry: factories, ranks, caps"]:::good
  B -->|crash or missing library| D[Blacklist]:::bad
  C --> E["gst_element_factory_make(x264enc)"]:::user
  E --> F[The library is loaded now]:::user --> G[Element]:::good
```

| Variable | Use |
|---|---|
| `GST_PLUGIN_PATH` | More directories, for your own plug-ins |
| `GST_PLUGIN_SYSTEM_PATH` | Replaces the system directories |
| `GST_REGISTRY` | Another cache file. Use a temporary one when you test a plug-in |
| `GST_REGISTRY_UPDATE=no` | No scan at the start: faster, for a fixed appliance |
| `GST_PLUGIN_FEATURE_RANK` | Changes ranks: `vah264dec:NONE,avdec_h264:MAX` |

> [!TIP]
> When something is strange after an update, delete the registry: `rm -r ~/.cache/gstreamer-1.0`. It is built again at the next start. This also empties the blacklist. Hardware plug-ins register only the elements that the driver declares, so the content depends on the machine.

## The syntax of a pipeline

```bash
gst-launch-1.0 videotestsrc num-buffers=300 pattern=ball \
    ! video/x-raw,width=1280,height=720,framerate=30/1 \
    ! videoconvert ! autovideosink
```

| Syntax | Meaning |
|---|---|
| `element property=value` | Creates an element and sets properties |
| `a ! b` | Links a source pad of `a` to a sink pad of `b` |
| `! video/x-raw,width=1280 !` | A **caps filter**: only this format can pass. It selects, it never converts |
| `name=t` then `t.` | Gives a name, then continues from this element |
| `d.video_0 ! ...` | Continues from one particular pad |
| `a ! m.sink_1` | Links to one particular pad |
| `sink_1::xpos=640` | A property of a pad, for `compositor` and `audiomixer` |
| `( ... )` or `bin.( ... )` | A bin |
| `a :. b` | Links all the pads that can be linked |

Quote for the shell what the shell would interpret: `"video/x-raw(memory:VAMemory)"`, the URI with `&` or `?`, and lists in braces. Fractions are written `30/1`. A type can be forced: `width=(int)1280`.

```mermaid
---
title: A pipeline with two inputs and one output file
---
flowchart LR
  V[videotestsrc]:::hw --> VE[x264enc]:::user --> VP[h264parse]:::user --> VQ[queue]:::kernel --> M[mp4mux name=mux]:::good
  A[audiotestsrc]:::hw --> AC[audioconvert]:::user --> AE[avenc_aac]:::user --> AQ[queue]:::kernel --> M
  M --> F[filesink]:::good
```

```bash
gst-launch-1.0 -e \
    videotestsrc num-buffers=90 ! video/x-raw,format=I420,framerate=30/1 ! x264enc ! h264parse \
        ! queue ! mux. \
    audiotestsrc num-buffers=140 ! audioconvert ! avenc_aac ! queue ! mux. \
    mp4mux name=mux ! filesink location=out.mp4
```

| Option of `gst-launch-1.0` | Effect |
|---|---|
| `-v` | Prints the negotiated caps of each pad, and property changes. The most useful option |
| `-e` | Ctrl-C sends an end of stream first. **Necessary to record MP4**: without it, the index is never written and the file is unusable |
| `-m` | Prints all the bus messages, for example those of `level` |
| `-t` | Prints the tags |
| `-q` | Quiet |
| `-X PROPERTY` | With `-v`, hides a property |

## Threads: where to put a queue

An element works in the thread that pushes the buffer to it. In `a ! b ! c`, one thread does all the work, one buffer after the other. A `queue` ends the thread of the elements before it, and creates a new one for the elements after it.

```mermaid
---
title: One queue adds one thread
---
flowchart LR
  subgraph T1[Thread 1]
    S[filesrc]:::hw --> D[demuxer]:::user
  end
  subgraph T2[Thread 2]
    Q1[queue]:::kernel --> V1[video decoder]:::user --> V2[video sink]:::good
  end
  subgraph T3[Thread 3]
    Q2[queue]:::kernel --> A1[audio decoder]:::user --> A2[audio sink]:::good
  end
  D --> Q1
  D --> Q2
```

Two rules avoid most of the blocked pipelines:

1. **One queue on each branch after a `tee` or a demultiplexer.** A sink waits for its first buffer before the pipeline can start. Without queues, the first sink blocks the thread that should feed the second one.
2. **One queue before each input of a multiplexer or a mixer.** They wait for data on all their inputs.

| Element | Inputs | Use | Particular behavior |
|---|---|---|---|
| `queue` | 1 | A new thread, a small buffer | Limits: 200 buffers, 10 MB, 1 s; the first one that is reached blocks |
| `queue leaky=downstream` | 1 | Live display: drop old frames | Never blocks the producer |
| `queue2` | 1 | Network download, buffering messages, storage in a file | Emits `BUFFERING` messages |
| `multiqueue` | N | Several streams of one demultiplexer | Grows when another stream is empty, so that streams do not block each other |
| `downloadbuffer` | 1 | Progressive download that allows seeks | Complete file on the disk |
| `appsink max-buffers=N drop=true` | 1 | The queue is in the sink | [Chapter 10](../10-gstreamer-api/README.md) |

A 4K NV12 frame has 12 MB: with the default limit of 10 MB, a `queue` contains **one** frame. Set the limits: `queue max-size-bytes=0 max-size-buffers=5 max-size-time=0`.

## Converters and caps

GStreamer never converts silently between two elements. If the caps have no common part, the link fails.

```text
$ gst-launch-1.0 videotestsrc ! audioconvert ! fakesink
WARNING: erroneous pipeline: could not link videotestsrc0 to audioconvert0
```

| Need | Element |
|---|---|
| Pixel format | `videoconvert` |
| Pixel format and size in one step | `videoconvertscale` |
| Frame rate | `videorate`: duplicates and drops frames |
| Sample format and channels | `audioconvert` |
| Sample rate | `audioresample` |
| Stream format of H.264: `avc` or `byte-stream` | `h264parse` (`h265parse`, `av1parse`, `aacparse`) |
| Interlaced to progressive | `deinterlace` |
| Any raw format, with the best available hardware | `autovideoconvert` |

Put the converters even if they seem useless. When input and output formats are equal, they work in **passthrough**: they do not touch the data and cost nothing.

> [!WARNING]
> Always fix the pixel format before an encoder. In the laboratory, `videotestsrc ! x264enc` negotiated `Y444`: the file was H.264 **High 4:4:4**, which no hardware decoder and no browser can play. The pipeline gave no error. Write `video/x-raw,format=I420`, and check with `-v`.

The method when a pipeline fails to negotiate is in [LAB-DBG-02](../../labs/LAB-DBG-02/README.md).

## Automatic elements

Some bins build a graph for you. They look for factories in the registry, by **class**, **caps**, and **rank**. This is **autoplugging**.

```mermaid
---
title: Autoplugging in decodebin3
---
flowchart TB
  A[Bytes from a source]:::hw --> B["typefind: video/x-matroska"]:::user
  B --> C["Factories: class Demuxer, caps accepted, highest rank"]:::user
  C --> D["matroskademux: pad video/x-h264"]:::user
  D --> E["Parser: h264parse"]:::user
  E --> F{"Decoders for this profile, by rank"}:::net
  F -->|"257"| G["vah264dec, nvh264dec"]:::good
  F -->|"256"| H[avdec_h264]:::kernel
  G -->|refuses the caps or does not open| H
```

| Rank | Value | Meaning |
|---|---|---|
| `NONE` | 0 | Never chosen automatically. All VA-API and Quick Sync **encoders** have this rank |
| `MARGINAL` | 64 | Only if nothing else exists |
| `SECONDARY` | 128 | A correct alternative |
| `PRIMARY` | 256 | The normal choice |
| Above | 257... | The hardware decoders of `va` and `nvcodec` in version 1.26 |

| | `playbin3` | `uridecodebin3` | `decodebin3` | `parsebin` |
|---|---|---|---|---|
| Input | A URI | A URI | Bytes on a sink pad | Bytes on a sink pad |
| Output | Screen and speakers | Raw audio and video pads | Raw audio and video pads | Encoded, parsed streams |
| Network buffering | Yes | Yes | No | No |
| Subtitles, volume, visualization | Yes | No | No | No |
| Playlist without silence | Yes | Yes | No | No |
| Selection of tracks | Stream collection | Stream collection | Stream collection | All the streams |
| Typical use | A player | A transcoder, an analysis program | After a custom source | Change of container |

The versions without a 3 (`playbin`, `decodebin`, `uridecodebin`) remain for compatibility: they decode all the tracks of a file, even those that you do not use. Start new work with the version 3.

```bash
gst-launch-1.0 playbin3 uri=https://example.org/movie.mp4
gst-launch-1.0 playbin3 uri=file:///tmp/a.mp4 video-sink="videoconvert ! fakesink" flags=0x02
gst-play-1.0 --no-interactive a.mp4 b.mp4       # a player with keyboard commands
```

`flags` selects the parts: `0x01` video, `0x02` audio, `0x04` text, `0x100` buffering, and others, visible with `gst-inspect-1.0 playbin3`.

## Recipes: files

These commands are in [`tests/gst-cli.sh`](../../tests/gst-cli.sh), which runs them and checks their outputs.

| Task | Pipeline |
|---|---|
| Container change, one stream | `filesrc location=a.h264.mp4 ! qtdemux ! h264parse ! matroskamux ! filesink location=b.mkv` |
| MP3 from a video | `filesrc location=a.mp4 ! decodebin3 ! audioconvert ! lamemp3enc target=bitrate bitrate=192 ! id3v2mux ! filesink location=a.mp3` |
| One picture | `filesrc location=a.mp4 ! decodebin3 ! videoconvert ! jpegenc snapshot=true ! filesink location=a.jpg` |
| One picture per second | `... ! decodebin3 ! videorate ! video/x-raw,framerate=1/1 ! videoconvert ! pngenc ! multifilesink location=f-%03d.png` |
| Video from pictures | `multifilesrc location=f-%03d.png caps=image/png,framerate=1/1 ! pngdec ! videoconvert ! video/x-raw,format=I420 ! x264enc ! h264parse ! mp4mux ! filesink location=a.mp4` |
| WebM | `... ! vp9enc deadline=1 ! webmmux ! filesink location=a.webm` |
| AV1 | `... ! video/x-raw,format=I420_10LE ! svtav1enc preset=10 ! av1parse ! matroskamux ! filesink location=a.mkv` |
| Text and clock on the picture | `... ! timeoverlay ! clockoverlay halignment=right ! textoverlay text="Camera 1" valignment=bottom ! ...` |
| Subtitles burned in | `textoverlay name=o ! ... filesrc location=s.srt ! subparse ! o.` with the video linked to `o.` first |
| Rotation, crop, no color | `... ! videocrop top=60 bottom=60 ! videoflip video-direction=90r ! videobalance saturation=0 ! ...` |
| Speech cleaning | `... ! audiocheblimit mode=high-pass cutoff=80 ! audiodynamic threshold=0.3 ratio=0.5 ! ...` |
| Audio level in the terminal | `gst-launch-1.0 -m audiotestsrc ! level interval=100000000 ! fakesink` |

Copy two streams without a new encoding:

```bash
gst-launch-1.0 filesrc location=a.mp4 ! qtdemux name=d \
    d.video_0 ! queue ! h264parse ! mux. \
    d.audio_0 ! queue ! aacparse  ! mux. \
    matroskamux name=mux ! filesink location=b.mkv
```

Transcode with automatic decoding:

```bash
gst-launch-1.0 uridecodebin3 uri=file:///tmp/a.mp4 name=d \
    d. ! videoconvertscale ! video/x-raw,width=320,height=180 ! queue \
       ! x264enc ! h264parse ! mux. \
    d. ! queue max-size-time=4000000000 max-size-buffers=0 ! audioconvert ! audioresample \
       ! opusenc ! mux. \
    matroskamux name=mux ! filesink location=b.mkv
```

> [!IMPORTANT]
> The long audio queue is not decoration. `x264enc` keeps about 40 frames for its analysis before it gives the first one: 1.3 s of video. During this time the audio must wait somewhere. With the default queue of 1 s, this pipeline **blocked** in the laboratory. Use a queue longer than the delay of the encoder, or `tune=zerolatency`.

Cut a recording in files of two seconds, each one playable:

```bash
gst-launch-1.0 -e videotestsrc num-buffers=180 ! video/x-raw,format=I420,framerate=30/1 \
    ! x264enc key-int-max=30 ! h264parse \
    ! splitmuxsink muxer-factory=matroskamux async-finalize=true location=seg-%02d.mkv \
      max-size-time=2000000000
```

`splitmuxsink` cuts only on key frames, so the key frame distance must divide the duration. With version 1.26.2 and without `async-finalize=true`, about one run in four never ended in our tests, although all the files were complete.

## Recipes: devices and screens

```bash
gst-device-monitor-1.0 Video/Source                     # cameras, with their caps
gst-device-monitor-1.0 -f Audio/Sink                    # and follow the changes
gst-launch-1.0 v4l2src device=/dev/video0 ! videoconvert ! autovideosink
gst-launch-1.0 v4l2src ! image/jpeg,width=1920,height=1080 ! jpegdec ! videoconvert \
    ! autovideosink
gst-launch-1.0 -e pipewiresrc ! audioconvert ! opusenc ! oggmux ! filesink location=mic.ogg
```

`gst-device-monitor-1.0` prints for each device its name, its class, its caps, its properties, and a `gst-launch-1.0` line that uses it. [Chapter 23](../23-video-device-enumeration/README.md) explains the cameras. The capture commands were run with the virtual camera of the kernel, `vivid`, not with a real camera.

| Video sink | Memory it accepts | Use |
|---|---|---|
| `autovideosink` | That of the chosen sink | Tests: takes the sink with the highest rank |
| `waylandsink` | System, DMA-BUF | Wayland; the compositor can use a hardware plane |
| `glimagesink` | System, GLMemory, DMA-BUF | X11 and Wayland, with OpenGL |
| `gtk4paintablesink` | System, GLMemory, DMA-BUF | Inside a GTK 4 application (Rust plug-in) |
| `vulkansink` | System, VulkanImage | Vulkan |
| `xvimagesink`, `ximagesink` | System | Old X11 paths |
| `kmssink` | System, DMA-BUF | No compositor: kiosk, embedded |
| `fakesink`, `fakevideosink` | All | Tests; `fakevideosink` synchronizes like a real one |
| `fpsdisplaysink` | That of its internal sink | Shows the frame rate and the drops |

| Audio sink | Use |
|---|---|
| `autoaudiosink` | Tests |
| `pipewiresink` | PipeWire directly |
| `pulsesink` | PulseAudio or `pipewire-pulse`: the most tested choice |
| `alsasink device=hw:0` | Direct access to the card, exclusive |
| `jackaudiosink` | JACK graph |

## Recipes: network

The transports are explained in [chapter 39](../39-transport-protocols/README.md), adaptive streaming in [chapter 40](../40-adaptive-streaming/README.md), and the latency of each element in [chapter 41](../41-low-latency-streaming/README.md).

```bash
# RTP over UDP: the receiver must know the caps, because RTP does not carry them
gst-launch-1.0 udpsrc port=5611 \
      caps="application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96" \
    ! rtpjitterbuffer latency=50 ! rtph264depay ! h264parse ! avdec_h264 ! videoconvert \
    ! autovideosink &
gst-launch-1.0 videotestsrc is-live=true ! video/x-raw,format=I420 \
    ! x264enc tune=zerolatency key-int-max=30 ! rtph264pay config-interval=1 pt=96 \
    ! udpsink host=127.0.0.1 port=5611

# SRT: MPEG-TS in an encrypted, retransmitted transport
gst-launch-1.0 srtsrc uri="srt://:5612?mode=listener" ! tsdemux ! h264parse ! avdec_h264 \
    ! fakesink &
gst-launch-1.0 videotestsrc is-live=true ! video/x-raw,format=I420 \
    ! x264enc tune=zerolatency key-int-max=30 ! mpegtsmux alignment=7 \
    ! srtsink uri=srt://127.0.0.1:5612

# HLS: segments and a playlist for any web server
gst-launch-1.0 videotestsrc num-buffers=180 ! video/x-raw,format=I420,framerate=30/1 \
    ! x264enc key-int-max=60 ! h264parse \
    ! hlssink2 location=s%05d.ts playlist-location=live.m3u8 target-duration=2
```

| Output | Elements | Typical latency |
|---|---|---|
| RTP on a local network | `rtph264pay ! udpsink` | Below 100 ms |
| RTSP client, publish to a server | `rtspclientsink` | 0.1 to 1 s |
| WebRTC | `webrtcbin`, `webrtcsink`, `whipclientsink` | 0.1 to 0.5 s |
| SRT | `mpegtsmux alignment=7 ! srtsink` | The configured latency, 120 ms or more |
| RTMP | `flvmux streamable=true ! rtmp2sink` | 1 to 5 s |
| HLS | `hlssink2`, `hlscmafsink` | 6 to 30 s |
| DASH | `dashsink` | 6 to 30 s |

`alignment=7` puts seven packets of 188 bytes in one datagram: 1,316 bytes, the size that SRT and UDP receivers expect.

## Exchange with other programs

```bash
# to FFmpeg, through a pipe with a format that describes itself
gst-launch-1.0 -q videotestsrc num-buffers=30 ! video/x-raw,format=I420 ! y4menc ! fdsink fd=1 \
    | ffmpeg -i - out.mkv
# between two GStreamer processes, shared memory
gst-launch-1.0 videotestsrc is-live=true \
    ! video/x-raw,format=I420,width=320,height=240,framerate=30/1 \
    ! shmsink socket-path=/tmp/s wait-for-connection=true
gst-launch-1.0 shmsrc socket-path=/tmp/s is-live=true \
    ! video/x-raw,format=I420,width=320,height=240,framerate=30/1 ! videoconvert ! autovideosink
```

Use `-q` with `fdsink fd=1`, or the messages of `gst-launch-1.0` enter the data. `unixfdsink` (1.24) is better than `shmsink`: it carries the caps, the time stamps, and DMA-BUF descriptors. [Chapter 18](../18-interoperability/README.md) measures these methods.

## See what happens

### Logging

GStreamer has its own log, sorted by **category** and **level**. It is compiled in the distribution packages: you need only an environment variable.

| Level | Name | Content |
|---|---|---|
| 1 | `ERROR` | Fatal for the element |
| 2 | `WARNING` | Suspicious. A good value for production |
| 3 | `FIXME` | A case that is not implemented |
| 4 | `INFO` | Rare events: caps, states, chosen elements |
| 5 | `DEBUG` | Decisions |
| 6 | `LOG` | At each buffer |
| 7 | `TRACE` | Very frequent internal events |
| 9 | `MEMDUMP` | The content of buffers |

| Variable | Effect |
|---|---|
| `GST_DEBUG=3` | One level for all categories |
| `GST_DEBUG=2,x264enc:5,GST_CAPS:4` | A default, then one level per category |
| `GST_DEBUG='*sink*:5'` | A pattern on the names |
| `GST_DEBUG_FILE=/tmp/g-%p-%r.log` | Writes in a file; `%p` is the process ID and `%r` a random number |
| `GST_DEBUG_NO_COLOR=1` | No color codes: necessary for `grep` |
| `GST_DEBUG_COLOR_MODE=off` | `on`, `off`, `auto`, `disable`, or `unix` |
| `GST_DEBUG_OPTIONS` | Options of the log functions |

```text
0:00:00.026192324   659 0x76e624000b70 INFO   x264enc
    gstx264enc.c:2474:gst_x264_enc_set_format:<x264enc0>
    downstream has ANY caps, outputting byte-stream
```

The columns are: the time since the start, the process, the thread, the level, the category, the source file, line and function, the object, and the message. The **thread** and the **object** are the best filters.

| Question | `GST_DEBUG` |
|---|---|
| Why does the negotiation fail? | `GST_CAPS:4,GST_PADS:4,basetransform:4,*src*:4` |
| Which decoder was chosen, and why? | `decodebin3:5,GST_ELEMENT_FACTORY:4` |
| Which state is blocked? | `GST_STATES:4` |
| Which buffers pass? | `GST_SCHEDULING:6`, or `identity silent=false` with `-v` |
| Are buffers recycled or allocated? | `GST_BUFFER_POOL:5,bufferpool:5,GST_ALLOCATOR:4` |
| Which events cross the graph? | `GST_EVENT:5` |
| Is the sink late? | `basesink:5` |
| Why is the audio broken? | `audiobasesink:5,audiodecoder:5,ringbuffer:5` |
| Which messages leave the elements? | `GST_BUS:5` |

The cost is high. In [LAB-DBG-09](../../labs/LAB-DBG-09/README.md), three seconds of video produce 432 lines at level 4 and 40,091 lines at level 5. A level 5 for all categories changes the timing of a live pipeline and can hide the problem. Select categories.

### Graphs

The best picture of a pipeline is drawn by GStreamer itself, in the DOT language of Graphviz.

```bash
export GST_DEBUG_DUMP_DOT_DIR=/tmp/dots; mkdir -p /tmp/dots
gst-launch-1.0 videotestsrc num-buffers=5 ! x264enc ! fakesink
dot -Tsvg /tmp/dots/*PAUSED_PLAYING.dot -o graph.svg
```

![The graph of a small pipeline in the PLAYING state, drawn with dot](../img/gst-dot-simple.png)

`gst-launch-1.0` writes one file for each change of state, and one when an error arrives.

| File name | Use |
|---|---|
| `...NULL_READY.dot` | The elements exist, no caps yet |
| `...READY_PAUSED.dot` | Preroll done: the caps are negotiated |
| `...PAUSED_PLAYING.dot` | The normal picture. Start here |
| `...PLAYING_PAUSED.dot`, `...PAUSED_READY.dot` | The end |
| `...error.dot`, `...warning.dot` | The state at the moment of the problem |

| Sign | Meaning |
|---|---|
| Nested boxes | Bins: you see what `decodebin3` contains |
| Text on an arrow | The negotiated caps. When the two ends agree, the text appears once |
| `[>]`, `[=]`, `[-]`, `[0]` | The state: playing, paused, ready, null |
| Properties in a box | Only those that differ from the default |
| `[T]` near a pad | A streaming thread starts here |
| `[b]` on a pad | The pad is blocked |

| Graphviz program | Layout | For a pipeline |
|---|---|---|
| `dot` | Layers, one direction | The right one: the data flow is visible |
| `neato`, `fdp`, `sfdp` | Springs | Only to see groups in very large graphs |
| `circo`, `twopi` | Circles | No |

Two variables ask GStreamer to write the graph from the point of view of an application: `GST_DEBUG_DUMP_DOT_DIR` for the directory, and calls to `GST_DEBUG_BIN_TO_DOT_FILE()` in the code, [chapter 10](../10-gstreamer-api/README.md). Since version 1.26, the web tool `gst-dots-viewer` (Rust plug-ins) shows the graphs of a running program. The complete work, with the comparison of a good and a bad graph, is [LAB-DBG-01](../../labs/LAB-DBG-01/README.md). More views are in [chapter 31](../31-pipeline-visualization/README.md).

### Tracers

Tracers are hooks in the core. They measure without a change of the pipeline.

```bash
GST_TRACERS="stats;rusage" GST_DEBUG=GST_TRACER:7 GST_DEBUG_FILE=trace.log \
    gst-launch-1.0 videotestsrc num-buffers=60 ! x264enc tune=zerolatency ! fakesink
gst-stats-1.0 trace.log
```

```text
Number of Threads: 2           Number of Buffers passed: 120
Time: 0:00:00.300817952        Avg CPU load: 6.0 %
Element Statistics:
  GstVideoTestSrc:videotestsrc0 : buffers in/out   -/ 60 bytes in/out         -/ 13824000
  GstX264Enc:x264enc0           : buffers in/out  60/ 60 bytes in/out  13824000/   368335
  GstFakeSink:fakesink0         : buffers in/out  60/  - bytes in/out    368335/        -
```

| Tracer | Measures |
|---|---|
| `stats` | Buffers, events, messages, bytes |
| `rusage` | CPU load by thread and for the process |
| `latency(flags=pipeline+element+reported)` | The time between the source and the sink, and in each element |
| `leaks` | Objects that were not freed at the end |
| `factories` | The factories that were used: to build a minimal package |
| `dots` | Graphs, on request of `gst-dots-viewer` |
| `buffer-lateness`, `queue_levels` | From the Rust plug-ins, with graphs |

> [!WARNING]
> With the packages of Debian 13 (GStreamer 1.26.2), the `latency` tracer blocks all pipelines at the first event: we saw a deadlock in `gst_object_get_parent()`. It was corrected in version 1.26.3. With 1.26.2, measure with pad probes, as in `inspect_run.c` of [chapter 11](../11-gstreamer-applications/README.md).

### Elements for diagnosis

| Element | Use |
|---|---|
| `identity silent=false` with `-v` | Prints each buffer: size, time stamps, flags |
| `identity drop-probability=0.05` | Simulates losses |
| `identity sleep-time=20000` | Simulates a slow element, in microseconds |
| `identity sync=true`, `clocksync` | Reads a file at real speed: the equivalent of `ffmpeg -re` |
| `fakesink dump=true` | Prints the bytes |
| `watchdog timeout=1000` | An error when no data come during one second |
| `errorignore` | Continues after an error of the elements that follow |
| `videotestsrc`, `audiotestsrc` | Known signals: no doubt about the input |
| `netsim` | Loss and delay on a packet stream |

### gst-discoverer

```text
$ gst-discoverer-1.0 -v a.mp4
Properties:
  Duration: 0:00:03.008000000
  Seekable: yes
  Live: no
  container #0: video/quicktime, variant=(string)iso
    video #1: video/x-h264, stream-format=(string)avc, profile=(string)high ...
      Width: 640
      Height: 360
      Frame rate: 30/1
      Bitrate: 2097152
    audio #2: audio/mpeg, mpegversion=(int)4, profile=(string)lc, rate=(int)48000, channels=(int)1
```

| Option | Effect |
|---|---|
| `-v` | All the details |
| `-t 20` | Time limit in seconds |
| `-c` | The table of contents |
| `-a` | Asynchronous mode, for several files |

It gives the caps that GStreamer uses: copy them in a caps filter. `ffprobe` gives more details about frames and packets.

## Frequent errors

| Message or symptom | Cause | Correction |
|---|---|---|
| `no element "x"` | Plug-in not installed, or on the blacklist | `gst-inspect-1.0 -b`, install the set |
| `could not link a to b` | The templates have no common caps | Add a converter or a parser |
| `streaming stopped, reason not-negotiated (-4)` | The real format is refused at run time | `-v`, then the last caps: [LAB-DBG-02](../../labs/LAB-DBG-02/README.md) |
| `reason not-linked (-1)` | A demultiplexer has no linked output | Link the stream, or add `fakesink` |
| The pipeline does nothing after `PREROLLING` | A branch without a queue, or an encoder with a long delay | `queue` on each branch, `tune=zerolatency` |
| The MP4 file cannot be read | Interrupted without end of stream | `-e`, or `mp4mux fragment-duration=1000` |
| `Internal data stream error` | A generic message: the source only repeats the news | Read the **first** error, not the last |
| Time stamps begin at 1000 hours | `x264enc` moves them, so that no DTS is negative | Normal: the segment compensates it |
| The video is late, "A lot of buffers are being dropped" | The computer is too slow | Hardware, lower size, `sync=false` for a test |

## Summary

- A pipeline is a graph of elements, linked by pads, with formats described by caps.
- `gst-inspect-1.0` is the reference: templates, properties, classes, blacklist.
- A caps filter selects a format. Only a converter converts. Fix `format=I420` before an encoder.
- Put a queue on each branch after a `tee` or a demultiplexer, and longer than the delay of the encoder.
- Automatic bins choose by class, caps, and rank; `GST_PLUGIN_FEATURE_RANK` changes the choice.
- Use `-e` to record, `-v` to see the caps, `GST_DEBUG` with categories, and DOT graphs to see the reality.
