# Language Bindings

FFmpeg, GStreamer, and VLC are C libraries. Any language can use them, but the quality of the bridge varies from excellent to abandoned. This chapter explains the four techniques, lists the bindings that exist for each language with their state in December 2026, and gives a recommendation for each case.

> [!NOTE]
> **How the state was checked.** Versions and dates come from the package registries (crates.io, PyPI, npm, NuGet, Maven Central, RubyGems, pub.dev, Hex, Hackage, CPAN) and from the public pages of GitHub, on December 26, 2026. The programs of the directories `examples/ffmpeg/`, `examples/gstreamer/`, and `examples/vlc/` were compiled and run in C, C++, Go, Rust, Python, and Node.js. The other languages were **not** tested.

Marks in the tables: **A** = active (publication or commit in 2026), **S** = slow (last activity in 2024 or 2025), **D** = dormant or archived.

## Four techniques

```mermaid
---
title: Ways to use a C library from another language
---
flowchart TB
  L[Your language]:::user
  L --> P["Subprocess: ffmpeg, gst-launch-1.0, cvlc"]:::good
  L --> F["Dynamic FFI: ctypes, koffi, JNA, LuaJIT"]:::kernel
  L --> C["Compiled binding: cgo, bindgen, N-API, JNI, Cython"]:::kernel
  L --> G["GObject introspection: PyGObject, GJS, GirCore"]:::sec
  P --> LIB[C libraries]:::hw
  F --> LIB
  C --> LIB
  G --> LIB
```

| Technique | Crash isolation | Overhead | Access to frames | Build effort | Main risk |
|---|---|---|---|---|---|
| Subprocess | **Yes** | Start of a process, about 50 ms; pipe copies | Through a pipe | None | Parsing of text, escaping of arguments |
| Dynamic FFI | No | High for each call, none for the data | Yes | None at build time | Wrong structure layout: silent corruption |
| Compiled binding | No | Low | Yes | Compiler and headers | Tied to one major version of the library |
| Introspection | No | Medium | Yes | None (`.typelib` files) | GStreamer only; not all functions are annotated |

### Subprocess: the best first choice for conversions

```mermaid
---
title: A well-controlled ffmpeg subprocess
---
sequenceDiagram
  participant A as Application
  participant F as ffmpeg process
  A->>F: argument list, never a shell string
  A->>F: stdin closed, -nostdin
  F-->>A: -progress pipe:1, key=value lines
  F-->>A: stderr, kept for the error report
  A->>F: SIGINT on cancel, SIGKILL after 10 s
  F-->>A: exit status 0 = success
```

- Pass an **array of arguments**. A shell string is an injection vulnerability.
- Read `stdout` and `stderr` at the same time. If one pipe is full, the process stops: this is the most frequent deadlock.
- Use `-progress pipe:1 -nostats`, not the human status line.
- Use `ffprobe -of json` for the information.
- Limit untrusted files: `-protocol_whitelist file,pipe`, memory and CPU limits, a sandbox ([Chapter 20](../20-quality-security-deployment/README.md)).

### FFI and compiled bindings: four subjects to check

| Subject | Question |
|---|---|
| **Version** | The structures of FFmpeg change with each major version. Which versions does the binding support? |
| **Memory** | Who releases an `AVFrame` or a `GstBuffer`: the garbage collector, a destructor, or you? |
| **Threads** | Can a callback arrive from a foreign thread? Go and Rust accept it; Python needs the GIL; Node.js needs a thread-safe function |
| **Blocking** | Does a long call stop the scheduler? Use a worker thread in Node.js; in Python, check that the binding releases the GIL |

### Callbacks from foreign threads

```mermaid
---
title: The same design in all languages
---
flowchart LR
  T["Streaming or VLC thread"]:::hw --> CB["C callback: copy, or take a reference"]:::kernel
  CB --> Q["Queue: channel, asyncio, N-API thread-safe function"]:::good
  Q --> E["Event loop or application thread"]:::user
```

| Language | Queue | Remark |
|---|---|---|
| Go | Channel, `select` with `default` to drop | Never pass a Go pointer to C for a long time; use `cgo.Handle` |
| Rust | `mpsc`, `crossbeam` | The type must be `Send`; a panic must not cross the C frontier |
| Python | `queue.Queue`, `loop.call_soon_threadsafe` | Keep a reference to the callback object, or it is collected |
| Node.js | `napi_threadsafe_function`; in `koffi`, registered callbacks | A direct call from another thread stops the process |
| Java | `ExecutorService` | Attach the thread to the JVM; JNA and JavaCPP do it |

## FFmpeg

| Language | Binding | Type | Version | State | Remark |
|---|---|---|---|:-:|---|
| C++ | Direct use of the C API with RAII | — | — | A | Recommended; `extern "C"` around the headers |
| Go | `asticode/go-astiav` | cgo | 0.43.0 | A | Complete: codecs, filters, hardware |
| Go | `u2takey/ffmpeg-go` | Subprocess | 0.5.0 (2023) | S | Popular, builds command lines |
| Rust | `ffmpeg-next`, `ffmpeg-sys-next` | bindgen | 9.1.x | A | Most used. Follows the FFmpeg versions |
| Rust | `rsmpeg`, `rusty_ffmpeg` | bindgen | 0.18 (2025), 0.17 | S | FFmpeg 8 |
| Rust | `video-rs`, `ac-ffmpeg` | bindgen | 0.13.0; 0.19.0 (2025) | A; S | High level reading and writing; small safe API |
| Rust | `ez-ffmpeg` | bindgen | 0.20.2 | A | High level, similar to the command line |
| Rust | `ffmpeg-sidecar` | Subprocess | 2.7.1 | A | Frames through a pipe |
| Python | `PyAV` (`av`) | Cython | 19.1.0 | A | **Reference** for Python; wheels include FFmpeg |
| Python | `torchcodec`, `decord2` | C++ | 1.0.0, 3.4.0 | A | Decoding to tensors |
| Python | `typed-ffmpeg` | Subprocess | 4.6.2 | A | Successor in style of `ffmpeg-python` |
| Python | `ffmpeg-python` | Subprocess | 0.2.0 (2019) | D | Still copied in many tutorials |
| Python | `imageio-ffmpeg`, `ffmpegio` | Subprocess | 0.8.2, 0.12.0 | A | Simple reading and writing of frames |
| Node.js | `node-av` | N-API | 7.1.0 | A | Complete, TypeScript, hardware |
| Node.js | `@mmomtchev/ffmpeg` | N-API (avcpp) | 2.0.1 | A | Streams of Node.js |
| Node.js | `beamcoder` | N-API | 0.7.1 (2022) | D | Good design, old FFmpeg |
| Node.js | `fluent-ffmpeg` | Subprocess | 2.1.3 (2024) | D | Archived. Do not use in a new project; call `spawn` |
| Browser | `@ffmpeg/ffmpeg`, `libav.js` | WebAssembly | 0.13.0, 6.11.9 | A | No GPU, slower. See also WebCodecs |
| Java, Kotlin | JavaCPP Presets `ffmpeg`, JavaCV | JNI | FFmpeg 7.1 presets | A | Complete and close to the C API |
| Java | `jaffree`, `net.bramp.ffmpeg` | Subprocess | 2024.08.29; 0.8.0 (2023) | S | Command builders; progress events |
| Android, iOS | `ffmpeg-kit` | JNI, Obj-C | — | D | Archived. Forks exist, such as `ffmpeg_kit_flutter_new` |
| C# | `FFmpeg.AutoGen` | P/Invoke | 9.0.1.1 | A | Complete and unsafe API |
| C# | `Sdcb.FFmpeg` | P/Invoke | 7.0.0 | A | Safer objects |
| C# | `FFMpegCore`, `Xabe.FFmpeg` | Subprocess | 6.0.0, 6.1.1 | A | Easy conversions; check the license of Xabe |
| C# | `FFMediaToolkit`, `FlyleafLib` | P/Invoke | 4.8.1, 3.12.11 | A | Frames as bitmaps; a complete player |
| Swift | Module map on the C API; `KSPlayer` as a player | Direct | — | A | AVFoundation first on Apple systems |
| PHP | `php-ffmpeg/php-ffmpeg` | Subprocess | 1.5.0 | A | Can also use `FFI` since PHP 7.4 |
| Ruby | `streamio-ffmpeg` | Subprocess | 3.0.2 (2016) | D | Prefer `Open3.capture3` |
| Perl | `FFmpeg::Command` | Subprocess | 2013 | D | Prefer `IPC::Run` |
| Haskell | `ffmpeg-light` | FFI | 0.14.1 | S | Frames as `JuicyPixels` images |
| Julia | `VideoIO.jl`, `FFMPEG.jl` | FFI, subprocess | — | A | Arrays of frames |
| Zig | `@cImport`; package `allyourcodebase/ffmpeg` | Direct | — | A | Builds FFmpeg with the Zig build system |
| Elixir | `xav`, Membrane plugins, `ffmpex` | NIF, subprocess | 0.12.0 | A | See Membrane below |
| Dart, Flutter | `media_kit` (libmpv), `fvp` | FFI | 1.2.6, 0.41.0 | A | Players |
| D, Nim, Lua | ImportC, `c2nim`, LuaJIT FFI | Direct | — | — | No widely maintained package found |

> [!WARNING]
> A binding for one major version of FFmpeg does not work with another one: `libavcodec.so.61` is FFmpeg 7, `.62` is FFmpeg 8. Fix the versions of the binding and of the library together, in the same container image or lock file.

## GStreamer

GStreamer is described by **GObject introspection**: a `.gir` file lists every class, signal, and ownership rule. Generators read it, thus bindings are numerous and more regular than for FFmpeg.

```mermaid
---
title: One description, many bindings
---
flowchart LR
  H["C headers with annotations: transfer full, nullable"]:::hw --> GIR["Gst-1.0.gir, XML"]:::kernel
  GIR --> TL["Gst-1.0.typelib, binary"]:::kernel
  GIR --> RS["gir generator: gstreamer-rs"]:::user
  GIR --> GO["gotk4 generator"]:::user
  GIR --> CS["GirCore, .NET"]:::user
  TL --> PY[PyGObject]:::good
  TL --> JS["GJS, node-gtk"]:::good
  TL --> LUA["lgi for Lua, gobject-introspection for Ruby"]:::good
```

| Language | Binding | Type | Version | State | Remark |
|---|---|---|---|:-:|---|
| C++ | Direct use of the C API | — | — | A | Qt: `qml6glsink`. `gstreamermm` and `qt-gstreamer` are unmaintained |
| C++ | `peel` | Headers only | — | A | New bindings from the introspection data, named by the 1.28 release notes |
| Rust | `gstreamer` (gstreamer-rs) | Generated, official | 0.25.4 | A | **Best binding**, also to write plugins |
| Python | `PyGObject` (`gi.repository.Gst`) | Introspection, official overrides | 3.58.2 | A | Debian: `python3-gi`, `gir1.2-gst-plugins-base-1.0` |
| Python | `gstreamer-python` | Wheels of the project | 1.28.10 | A | Installs GStreamer itself with `pip` |
| Go | `go-gst/go-gst` | cgo | 0.0.4 | A | Applications and simple plugins |
| Go | `gotk4-gstreamer` | Generated | 2024 | S | With the gotk4 family |
| C# | `gstreamer-sharp` | Generated | In the GStreamer repository | S | The old separate repository stopped in 2020 |
| C# | `GirCore.Gst-1.0` | Introspection | 0.9.0-preview.2 | A | Same family as GTK 4 for .NET |
| Java, Kotlin | `gst1-java-core` | JNA | 1.4.0 (2021) | S | Repository active in 2025 |
| Android | Tutorials and JNI of GStreamer | JNI | — | A | Prebuilt binaries by the project |
| Node.js | `node-gtk` | Introspection | 4.1.1 | A | Needs a GLib loop with the Node.js loop |
| Node.js | `gst-kit` | N-API | 0.3.1 | A | Pipelines, `appsink`, `appsrc` |
| Node.js | `gstreamer-superficial` | N-API | 1.7.4 (2022) | D | Minimal |
| GJS | Built-in introspection; types `@girs/gst-1.0` | Introspection | 5.6.0 | A | GNOME applications |
| Vala | `gstreamer-1.0.vapi` | Direct | With Vala | A | As fast as C |
| Ruby | `gstreamer` gem | Introspection | 4.4.0 | A | Ruby/GNOME project |
| Perl | `Glib::Object::Introspection`; `GStreamer1` | Introspection | 0.052; 0.003 (2014) | S | |
| Lua | `lgi` | Introspection | — | S | |
| Haskell | `gi-gst` (haskell-gi) | Generated | 1.0.31 | A | |
| Zig | `zig-gobject` | Generated | — | A | |
| D | `gid`, `GtkD` | Generated | — | A | GtkD is slower |
| Swift, PHP, Julia, Elixir | None found that is widely maintained | — | — | — | C interoperability, or a subprocess |

## LibVLC

| Language | Binding | Type | Version | State | Remark |
|---|---|---|---|:-:|---|
| C++ | `libvlcpp` | Headers only, VideoLAN | — | A | C++11 |
| C# | `LibVLCSharp` | P/Invoke, VideoLAN | 3.10.2 | A | **Best binding**: WPF, Avalonia, MAUI, Unity |
| Java, Kotlin | `vlcj` | JNA | — | A | Desktop. GPL or commercial license |
| Android | `libvlc-all` | JNI, VideoLAN | 4.0.0-eap20 | S | Used by VLC for Android |
| Python | `python-vlc` | ctypes, generated | 3.0.21203 | A | See the note on tracks in [Chapter 14](../14-libvlc-api/README.md) |
| Go | `adrg/libvlc-go` | cgo | 3.1.6 | A | Also for version 2 |
| Rust | `vlc-rs`, `libvlc-sys` | FFI | 0.3.0 (2018) | D | Write the 15 functions that you need, as in our example |
| Swift, Objective-C | `VLCKit` | Framework, VideoLAN | — | A | iOS, tvOS, macOS |
| Dart, Flutter | `flutter_vlc_player`; `dart_vlc` | Plugin | 7.4.4; 0.4.0 (2022) | S; D | `media_kit` is more active, but uses libmpv |
| Node.js | `WebChimera.js` | N-API | — | D | Archived. Use `koffi`, or a subprocess with rc or HTTP |
| Ruby | `vlc-client` | Socket, rc interface | 0.0.7 (2017) | D | |
| PHP, Perl, Lua, Julia, Haskell | None found that is maintained | — | — | — | HTTP interface of `vlc` |

## Devices and media services

| Library | C++ | Python | Go | Rust | Node.js |
|---|---|---|---|---|---|
| PipeWire | C API | `pipewire_python` (subprocess, 2023) | Subprocess | `pipewire` 0.10.1 | `pipewire` 2.10.0, `node-pipewire` 1.1.0 |
| ALSA | `alsa-lib` | `pyalsaaudio` 0.11.0 | cgo | `alsa` 0.12.2, `cpal` 0.18.2 | `speaker`, `alsa-monitor` |
| V4L2 | `ioctl` | `linuxpy` 0.25.0 | `go4vl` 0.8.3 | `v4l2r` 0.0.9, `v4l` (2023) | `koffi`; `v4l2camera` (2016) |
| libcamera | **Native C++** | `picamera2` 0.3.39, bindings in the source tree | cgo with a C shim | `libcamera` 0.8.0 | Subprocess, or GStreamer |
| WebRTC | `libwebrtc`, `libdatachannel` | `aiortc` | `pion/webrtc` 4.2.30 | `webrtc-rs`, `gst-plugin-webrtc` | `mediasoup` 3.40, `werift` 0.29.4 |
| RTSP | `gst-rtsp-server` | PyGObject | `gortsplib` 4.16.3 | `gstreamer-rtsp-server` | — |

| Audio devices, portable | `RtAudio`, `miniaudio` | `sounddevice` 0.5.6, `PyAudio` (2023) | `oto`, `malgo` | `cpal`, `rodio` 0.23.0 | `audify` 1.10.1, `naudiodon` (2021) |
| JACK | C API | `JACK-Client` 0.5.7 | cgo | `jack` | — |
| Virtual camera | `write()` to v4l2loopback | `pyvirtualcam` 0.15.0 | `go4vl` | `v4l2r` | Subprocess |

When a language has no binding for a device, GStreamer is the general solution: `v4l2src`, `libcamerasrc`, `alsasrc`, and `pipewiresrc` give all devices behind one API.

Three frameworks deserve attention although they are not bindings: **Membrane** (Elixir, media pipelines with supervision), **Pion** (Go, WebRTC without C code), and **WebCodecs** (browsers, direct access to the hardware codecs).

## The examples of this book by language

| Language | FFmpeg | GStreamer | LibVLC | Device and hotplug |
|---|---|---|---|---|
| C | `examples/ffmpeg/c`: 9 programs | `examples/gstreamer/c`: 12 programs and a plug-in | `examples/vlc/c`, `module` | `audio-enumeration`, `video-enumeration`, `hotplug` |
| C++23 | RAII wrapper, scene detector | RAII wrapper, thumbnails | RAII player | libcamera, `hotplug_gst.cpp` |
| Go | `go-astiav` | `go-gst` | `libvlc-go` | Netlink events |
| Rust | `ffmpeg-next` | `gstreamer-rs`, a plug-in | Hand-written FFI | ALSA events |
| Python 3 | PyAV | PyGObject, a plug-in | `python-vlc` | Recovery of a pipeline |
| Node.js | `node-av` and a pipe | `node-gtk`, an HTTP snapshot server | `koffi` | PipeWire events |

[Chapter 37](../37-application-debugging/README.md) adds one diagnostic program per language, and [Chapter 39](../39-transport-protocols/README.md) the network programs.

## Selection by language

| Language | Convert files | Process frames | Live pipeline | Player |
|---|---|---|---|---|
| C, C++ | Subprocess or libav* | libav* | GStreamer | LibVLC |
| Python | `subprocess` | PyAV | PyGObject | `python-vlc` |
| Go | `os/exec` | `go-astiav` | `go-gst`, Pion | `libvlc-go` |
| Rust | `ffmpeg-sidecar` | `ffmpeg-next`, `rsmpeg` | `gstreamer-rs` | GStreamer `playbin3` |
| Node.js | `child_process.spawn` | `node-av` | Subprocess, `mediasoup` | Subprocess |
| Java, Kotlin | `ProcessBuilder` | JavaCV | `gst1-java-core` | `vlcj` |
| C# | `FFMpegCore` | `FFmpeg.AutoGen` | `gstreamer-sharp` | `LibVLCSharp` |
| PHP, Ruby, Perl | Subprocess | — | Separate service | — |
| Swift | AVFoundation, subprocess | VideoToolbox, libav* | GStreamer in C | `VLCKit` |

```mermaid
---
title: Choose the technique
---
flowchart TB
  A{"Do you need each frame in your code?"}:::sec
  A -->|no| B["Subprocess"]:::good
  A -->|yes| C{"More than about 1 GB/s, or latency below 20 ms?"}:::sec
  C -->|no| D["Subprocess with a raw pipe, or a binding"]:::good
  C -->|yes| E{"Is there an active binding?"}:::sec
  E -->|yes| F["Binding in the process"]:::good
  E -->|no| G["Small C library with 5 to 10 functions, called by FFI"]:::kernel
```

The last case deserves an explanation. A **C shim** hides the large structures of the library: your language sees only opaque pointers and simple integers. It is more robust than an FFI declaration of `AVCodecContext`, because the C compiler verifies the layout at each update.

```c
/* The whole surface seen by the other language */
typedef struct dec dec;
dec *dec_open(const char *url, int *width, int *height);
int  dec_read_i420(dec *d, uint8_t *dst, size_t size, int64_t *pts_us);   /* 1, 0 = end, < 0 */
void dec_close(dec *d);
```

### Before you adopt a binding

1. Date of the last commit, not only the number of stars.
2. Supported major versions, and the delay after a new FFmpeg release.
3. Does the package include binaries? Then check their configuration: license (GPL, `nonfree`), missing encoders, security updates.
4. Run your pipeline for one hour with a memory measurement: a forgotten reference is visible only over time.
5. Kill the network and unplug the device: does the error reach your language, or does the process stop?

## Summary

- A subprocess with an argument array is the most robust solution for conversions, in all languages.
- FFmpeg: PyAV, go-astiav, ffmpeg-next, node-av, JavaCPP, FFmpeg.AutoGen.
- GStreamer: gstreamer-rs and PyGObject are official; other languages use introspection.
- LibVLC: LibVLCSharp, vlcj, VLCKit, libvlcpp, python-vlc, libvlc-go.
- Popular does not mean maintained: `fluent-ffmpeg`, `ffmpeg-python`, `ffmpeg-kit`, and `vlc-rs` are dormant or archived.
- In all languages, a callback puts data in a queue and returns.
