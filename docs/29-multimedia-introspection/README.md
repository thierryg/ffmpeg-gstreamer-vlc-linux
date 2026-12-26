# Multimedia Introspection

Before you change a parameter, ask the system what it sees. This chapter is a reference of the commands that answer, layer by layer: what each one does, the options that matter, how to read the output, and one use in a real problem.

None of these commands changes the system, except where the text says so. Most of them do not need root.

## Which command for which question

```mermaid
---
title: From a question to a command
---
flowchart TB
  Q[Something does not work]:::bad --> A{"Does the kernel see the hardware?"}
  A -->|check| A1["lsusb -t, lspci -nnk, dmesg"]:::hw
  A --> B{"Does a driver own it?"}
  B -->|check| B1["lspci -k, lsmod, journalctl -k"]:::kernel
  B --> C{"Can this user open the node?"}
  C -->|check| C1["ls -l, getfacl, fuser"]:::sec
  C --> D{"What can the device do?"}
  D -->|check| D1["v4l2-ctl, aplay, vainfo"]:::kernel
  D --> E{"Does the framework expose it?"}
  E -->|check| E1["gst-inspect-1.0, ffmpeg -encoders, vlc --list"]:::user
```

Go down in this order. A framework cannot use a device that the user cannot open, and nobody can open a device that has no driver.

| Level | Source of truth | Typical error if the level is broken |
|---|---|---|
| Hardware | the bus: PCI, USB, I2C | the device is absent from every list |
| Kernel | driver bound, node in `/dev` | `No such file or directory`, `No such device` |
| Permissions | mode, ACL, sandbox | `Permission denied` |
| Media interface | ALSA, V4L2, DRM, VA-API | `Invalid argument`, `Device or resource busy` |
| Framework | plug-ins and codecs compiled in | `no element`, `Unknown encoder` |

## System

### Identity of the machine

| Command | Useful options | What it gives |
|---|---|---|
| `uname` | `-r` release, `-m` architecture, `-a` all | version of the running kernel |
| `hostnamectl` | `--json=short` | model, firmware version, kernel, virtualization |
| `lsb_release` | `-a`, `-cs` code name | distribution; not always installed |
| `cat /etc/os-release` | variables `ID`, `VERSION_ID` | distribution; always present, easy to parse |
| `lscpu` | `-e` one line per CPU, `-J` JSON | cores, caches, instruction sets |

```bash
uname -r; . /etc/os-release; echo "$ID $VERSION_ID"
lscpu | grep -E 'Model name|^CPU\(s\)|Flags' | cut -c1-90
```

*Reading.* Compare `uname -r` with the installed kernels. After an upgrade without a reboot, `/lib/modules/$(uname -r)` can be absent, and no new module loads: a USB camera plugged at that moment gets no driver.

*Example.* An encoder is five times slower in a virtual machine. `lscpu` shows neither `avx2` nor `avx512`: the hypervisor hides them. Set the CPU model to `host`.

### Devices on the buses

| Command | Useful options | What it gives |
|---|---|---|
| `lspci` | `-nn` numbers, `-k` driver, `-vv` details, `-s` one device | PCI functions, bound driver, link speed |
| `lsusb` | `-t` tree and speed, `-v` descriptors, `-d ID` one device | USB devices, driver of each interface |
| `lshw` | `-short`, `-c multimedia -c display`, `-json`, `-sanitize` | inventory by class; complete only as root |
| `hwinfo` | `--sound`, `--usb`, `--gfxcard`, `--short` | probes hardware; suggests modules |
| `inxi` | `-F` full, `-A` audio, `-G` graphics, `-z` hides identities | summary for a forum or a ticket |

```text
$ lspci -nnk -d ::0300
00:02.0 VGA compatible controller [0300]: Intel Corporation Device [8086:a7a0] (rev 04)
        Kernel driver in use: i915
        Kernel modules: i915, xe
```

*Reading.* The name is only "Device": the local list of names is older than the chip (`update-pciids`). It is not a fault. `Kernel driver in use` is the fact. `Kernel modules` lists the candidates. If the first line is absent and the second is present, a driver exists but did not bind: read the kernel log. If both are absent, the kernel has no driver for this identifier.

*Example.* A capture card drops frames at 1080p60. `lspci -vv` shows `LnkSta: Speed 2.5GT/s, Width x1 (downgraded)`: the card sits in a slot that is too slow. Move the card.

[Chapter 21](../21-linux-hardware-discovery/README.md) explains the buses.

### Drivers and modules

| Command | Useful options | What it gives |
|---|---|---|
| `lsmod` | none | loaded modules, users of each one |
| `modinfo MODULE` | `-F firmware`, `-F parm`, `-F alias`, `-n` file | version, parameters, firmware files, devices |
| `modprobe` | `-n -v` dry run, `-c` configuration, `-r` remove | loads a module (root); the dry run is safe |
| `systool` | `-m MODULE -v`, `-c CLASS`, `-b BUS` | sysfs in readable form (package `sysfsutils`) |
| `udevadm` | `info -a -n NODE`, `monitor -k -u -p`, `test PATH` | properties, events, rules that apply |

```text
$ modinfo -F parm uvcvideo
clock:Video buffers timestamp clock
hwtimestamps:Use hardware timestamps (uint)
nodrop:Don't drop incomplete frames (uint)
quirks:Forced device quirks (uint)
trace:Trace level bitmask (uint)
timeout:Streaming control requests timeout (uint)
```

*Reading.* `modprobe -n -v` prints the `insmod` lines that it would execute, and nothing if the module is already loaded. The built-in drivers do not appear in `lsmod`: search in `/lib/modules/$(uname -r)/modules.builtin`. The current values of the parameters are in `/sys/module/MODULE/parameters/`.

*Example.* `modprobe -n -v` prints `install /bin/false`: a file in `/etc/modprobe.d` blocks the module. `modprobe -c | grep MODULE` finds the line.

### Files and nodes

| Command | Use in this context |
|---|---|
| `ls -l /dev/video* /dev/snd /dev/dri` | mode, owner, group; `+` means that an ACL exists |
| `stat -c '%A %U:%G %t:%T %n' FILE` | the same, with major and minor numbers in hexadecimal |
| `getfacl NODE` | the users that systemd-logind added for the active seat |
| `readlink -f /dev/v4l/by-id/*` | from the stable name to the node of today |
| `readlink /sys/class/video4linux/video0/device/driver` | from a node to its driver |
| `find /sys/devices -name 'video[0-9]*'` | from the device tree to the nodes |
| `fuser -v /dev/video0` | which process has the node open |
| `lsof /dev/snd/*` | the same, with file descriptors and names |

```text
$ ls -l /dev/video0
crw-rw----+ 1 root video 81, 0 /dev/video0
$ getfacl -p /dev/video0 | grep user
user::rw-
user:USER:rw-
```

*Reading.* `fuser` and `lsof` show only the processes of the current user, unless you are root. PipeWire holds ALSA nodes open on behalf of all the applications: use `pw-top` to find the real client.

*Example.* A service cannot open the camera, but your shell can. The ACL gives access to the user of the graphical session only. Add the user of the service to the group `video`.

### The kernel log

| Command | Effect |
|---|---|
| `dmesg -T` | wall-clock time; wrong after a suspend |
| `dmesg -w` | waits for new messages |
| `dmesg --level=err,warn` | severity |
| `journalctl -k` | kernel messages from the journal |
| `journalctl -b`, `-b -1` | this boot, the previous boot |
| `journalctl -b -p warning` | severity `warning` and above |
| `journalctl -f` | follows |
| `journalctl -k -g snd` | regular expression |

Many distributions set `kernel.dmesg_restrict=1`: `dmesg` then needs root. The members of the groups `adm` or `systemd-journal` read the same messages with `journalctl -k`. [Chapter 30](../30-logging-and-tracing/README.md) covers logs in detail.

## Kernel and drivers

```mermaid
---
title: From the discovery of a device to its node
---
sequenceDiagram
  participant B as Bus
  participant K as Driver core
  participant U as udev
  participant D as Driver module
  participant F as /lib/firmware
  B->>K: new device with an identifier
  K->>U: uevent with MODALIAS
  U->>D: modprobe of the alias
  K->>D: match, then probe()
  D->>D: map registers, request interrupt, clocks
  D->>F: request_firmware()
  F-->>D: file, or error -2
  alt success
    D->>K: register the PCM, video, or DRM device
    K->>U: uevent for the node, rules and ACL
  else failure
    D-->>K: negative error, no node
  end
```

| Step | Where to look | Sign of a failure |
|---|---|---|
| Driver initialization | `dmesg`, `/sys/module/NAME` | module absent, `Unknown symbol`, signature refused |
| Binding | `/sys/bus/BUS/devices/X/driver` | the link is absent |
| Probe | `dmesg`, `/sys/kernel/debug/devices_deferred` | `probe of X failed with error -N` |
| Firmware loading | `dmesg`, `modinfo -F firmware` | `Direct firmware load for X failed with error -2` |
| Resources | `/proc/iomem`, `/proc/interrupts` | `can't reserve`, `failed to request irq`, error -16 |

The number after "error" is an `errno`. The frequent ones:

| Error | Name | Usual meaning in a probe |
|---|---|---|
| -2 | `ENOENT` | firmware file absent |
| -5 | `EIO` | the device does not answer on its bus |
| -12 | `ENOMEM` | no contiguous memory: see CMA in [chapter 28](../28-zero-copy-and-memory-management/README.md) |
| -16 | `EBUSY` | another driver owns the resource |
| -19 | `ENODEV` | the device is not the expected one |
| -110 | `ETIMEDOUT` | the firmware or the device is stuck |
| -517 | `EPROBE_DEFER` | not a failure: a clock, regulator, or sensor is not ready yet |

The sysfs directories answer without any tool:

| Path | Content |
|---|---|
| `/sys/module/NAME/parameters/` | current parameters |
| `/sys/bus/usb/devices/3-2:1.0/` | one USB interface: `bInterfaceClass`, `driver` |
| `/sys/class/video4linux`, `sound`, `drm` | nodes by function, whatever the bus |
| `/sys/kernel/debug/dri/N/` | DRM state: clients, engines, planes (root) |
| `/sys/kernel/debug/dma_buf/bufinfo` | every shared buffer (root) |
| `/sys/kernel/debug/usb/devices` | USB bandwidth and alternate settings (root) |

`debugfs` is not a stable interface. Read it to understand; do not build a product on it.

### bpftool, busctl, and systemctl

| Command | Question |
|---|---|
| `bpftool prog show`, `bpftool btf list` | which eBPF programs run; does the kernel have type data (root) |
| `systemctl --user status pipewire wireplumber` | does the sound service of this session run |
| `journalctl --user -u pipewire -u wireplumber -b` | its messages |
| `systemctl --user status xdg-desktop-portal` | the portal that gives cameras and screens to sandboxes |
| `busctl --user tree org.freedesktop.portal.Desktop` | which portals exist |
| `busctl tree org.bluez` | Bluetooth headsets known by BlueZ |

*Example.* The screen capture of a browser stays black under Wayland. `busctl --user introspect org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop` has no `ScreenCast` interface: the portal backend of the desktop is not installed.

## Audio

```mermaid
---
title: Which layer each audio tool talks to
---
flowchart LR
  T1["pw-top, pw-dump, pw-link, wpctl"]:::user --> PW["PipeWire graph"]:::user
  T2["pactl"]:::user --> PP["pipewire-pulse"]:::user --> PW
  T3["jack_lsp, jack_iodelay"]:::user --> PJ["libjack of PipeWire"]:::user --> PW
  T4["aplay, arecord, amixer"]:::user --> AL["alsa-lib"]:::user
  AL -->|"PCM named default"| PW
  AL -->|"PCM named hw:N"| KA["ALSA, kernel"]:::kernel
  PW --> KA --> HW["Sound card"]:::hw
  T5["cat /proc/asound"]:::user --> KA
```

A test with `aplay` and the PCM `default` tests PipeWire too. A test with `hw:N,M` tests only the driver, but fails with "Device or resource busy" when PipeWire uses the card.

| Command | Useful options | What it gives |
|---|---|---|
| `aplay -l`, `arecord -l` | `-L` for names of the configuration | hardware PCM devices |
| `aplay --dump-hw-params -D hw:C,D` | with `/dev/zero` as input | formats, rates, periods of the hardware |
| `amixer -c N` | `contents`, `scontents`, `sget NAME` | controls; `sset` changes them |
| `alsamixer -c N` | keys `F3` playback, `F4` capture, `M` mute | the same, interactive |
| `alsactl` | `monitor`, `store`, `restore` | events of the controls; saved levels |
| `alsa-info.sh` | `--no-upload --stdout` | complete report for a bug tracker; `alsa-info` in Debian |

```text
$ grep -E 'Status|Format|Channels|Rates' /proc/asound/card3/stream0
  Status: Stop
    Format: S16_LE
    Channels: 2
    Rates: 16000
    Format: S16_LE
    Channels: 2
    Rates: 24000
    Format: S16_LE
    Channels: 2
    Rates: 32000
```

*Reading.* A USB webcam: each alternate setting has one rate. These are the limits of the hardware, without conversion. A program that opens `hw:3,0` at 48 kHz fails with `Invalid argument`; `plughw:3,0` converts.

`alsa-info.sh` sends its report to a public site if you confirm. Use `--no-upload` and read the file first.

*Caution.* `arecord` opens the microphone. For an enumeration, prefer `/proc/asound/cardN/streamM`, as above: it describes a USB device without opening it.

### PipeWire and PulseAudio

| Command | What it gives |
|---|---|
| `wpctl status` | devices, sinks, sources, streams, defaults (`*`) |
| `wpctl inspect ID` | all the properties of an object |
| `pw-cli ls Node`, `pw-cli info ID` | raw objects and their parameters |
| `pw-dump` | everything, as JSON |
| `pw-mon` | changes, as they occur |
| `pw-link -l`, `-o`, `-i` | links and ports |
| `pw-top` | quantum, rate, load, and errors of each node |
| `pactl list short sinks`, `pactl info` | PulseAudio view; works with both servers |
| `pacmd` | PulseAudio only; not available with PipeWire |

```text
$ pw-top -b -n 2 | tail -3
S   ID  QUANT   RATE    WAIT    BUSY   W/Q   B/Q  ERR FORMAT           NAME
R   49   2048  48000 126.0us  10.5us  0.00  0.00    0     F32P 2 48000 lab
R   42   4800  48000  19.0us  21.0us  0.00  0.00    0    S16LE 2 48000  + pw-play
R   51  88200  44100  17.2us  72.6us  0.00  0.00    0    S16LE 2 44100  + parec
```

*Reading.* The first line of a group is the driver, which gives the rhythm. `QUANT` divided by `RATE` is the cycle: 2048 / 48000 = 42.7 ms. `BUSY` is the processing time; `B/Q` its part of the cycle. `ERR` counts the xruns. Here `parec` runs at 44.1 kHz: its stream is resampled.

*Example.* The sound crackles when a video starts. `ERR` increases on one node only: the effect chain of this node uses 70 % of the cycle (`B/Q` 0.70). Increase the quantum, or simplify the chain.

### JACK

| Command | What it gives |
|---|---|
| `jack_lsp -c -p` | ports, connections, properties |
| `jack_iodelay` | round-trip latency through a cable between output and input |
| `jack_metro -b 120` | a metronome: checks an output |
| `jack_simple_client` | a sine generator, source code included |

They are in the package `jack-example-tools`. With PipeWire, start them with `pw-jack`.

## Video

```mermaid
---
title: Which interface each video tool opens
---
flowchart LR
  A["v4l2-ctl, yavta, qv4l2"]:::user --> V["/dev/videoN"]:::kernel
  B["media-ctl"]:::user --> M["/dev/mediaN"]:::kernel
  C["cam, qcam"]:::user --> L["libcamera"]:::user --> M
  L --> V
  L --> SD["/dev/v4l-subdevN"]:::kernel
  D["modetest, drm_info, kmsprint"]:::user --> K["/dev/dri/cardN"]:::kernel
  E["vainfo, vulkaninfo"]:::user --> R["/dev/dri/renderDN"]:::kernel
  F["xrandr, wlr-randr, wayland-info"]:::user --> W["X server or compositor"]:::user --> K
```

| Command | Useful options | What it gives |
|---|---|---|
| `v4l2-ctl` | `--list-devices`, `-D`, `--list-formats-ext`, `-l` controls, `-V` format | capabilities, formats, controls |
| `media-ctl` | `-d /dev/media0 -p`, `--print-dot` | entities, pads, links, formats on pads |
| `yavta` | `-l`, `--enum-formats`, `-c10 -n4 -f YUYV` | small capture tool; accepts the raw formats of sensors |
| `qv4l2`, `qvidcap` | `-d NODE` | the same in a window; test of all the controls |
| `cam` | `-l`, `-c1 -I` properties, `-C10` capture | cameras of libcamera |
| `qcam` | `-c1` | preview with libcamera |
| `modetest` | `-M i915 -c -p` | DRM connectors, planes, formats |
| `drm_info` | `-j` | all the DRM properties, readable |
| `kmsprint` | `-m` modes | active outputs, one line each |
| `xrandr` | `--props` | X11 outputs |
| `wlr-randr` | none | outputs of a wlroots compositor |
| `wayland-info` | none | Wayland protocols, DMA-BUF formats |

```text
$ v4l2-ctl -d /dev/video2 --list-formats-ext
        [N]: 'MJPG' (Motion-JPEG, compressed)
                Size: Discrete WxH
                        Interval: Discrete 0.033s (30.000 fps)
        [N]: 'YUYV' (YUYV 4:2:2)
                Size: Discrete WxH
                        Interval: Discrete 0.200s (5.000 fps)
```

*Reading.* This is the layout of the output; the values depend on the camera. The same size can exist in both formats, but at 30 or at 5 frames per second. A program that only asks for "1920x1080" can receive YUYV at 5 fps.

*Example.* `v4l2-ctl -d /dev/video3 -D` shows `Device Caps: Metadata Capture`: this node of the camera never gives pictures. Use the other node.

*Caution.* `cam -l`, `v4l2-ctl -D`, and `media-ctl -p` do not start the sensor. `yavta -c`, `cam -C`, `qv4l2`, and `qcam` do.

## GStreamer

| Command | Useful options | What it gives |
|---|---|---|
| `gst-inspect-1.0` | `ELEMENT`, `PLUGIN`, `--exists`, `-b` blocked plug-ins, `-u URI` | pads, caps, properties, rank |
| `gst-device-monitor-1.0` | `-f` follow, `Video/Source`, `Audio/Source` | devices, caps, the element to use |
| `gst-discoverer-1.0` | `-v`, `-c` caps | container and streams of a file or URI |
| `gst-launch-1.0` | `-v` caps, `-m` bus messages, `-e` EOS on Ctrl+C | runs a pipeline |
| `gst-stats-1.0` | file of the `stats` tracer | buffers, bytes, CPU by element |
| `GST_DEBUG` | `2`, `2,v4l2src:5`, `GST_CAPS:4` | log by category |
| `GST_DEBUG_DUMP_DOT_DIR` | a directory | graph at each change of state |

```text
$ gst-inspect-1.0 vah264enc | head -5
Factory Details:
  Rank                     none (0)
  Long-name                VA-API H.264 Encoder in Intel(R) Gen Graphics
  Klass                    Codec/Encoder/Video/Hardware
```

*Reading.* `Rank` decides in the automatic selection: `none` is never chosen. This encoder works, but `encodebin` ignores it until you raise its rank with `GST_PLUGIN_FEATURE_RANK=vah264enc:MAX`. `Klass` contains `Hardware` for the hardware elements. The caps with the feature `memory:VAMemory` accept buffers in GPU memory.

*Example.* `gst-inspect-1.0 vah264enc` answers `No such element or plugin`. `gst-inspect-1.0 -b` lists the plug-ins that crashed at the scan. After the correction, delete `~/.cache/gstreamer-1.0/registry.*.bin`: the registry remembers the failure.

In Debian, `gst-discoverer-1.0` and `gst-device-monitor-1.0` are in the package `gstreamer1.0-plugins-base-apps`, not in `gstreamer1.0-tools`.

### Tracers

Tracers are plug-ins that observe a pipeline. `GST_TRACERS` selects them; the records go to the category `GST_TRACER` at level 7.

```bash
GST_TRACERS="stats;rusage" GST_DEBUG=GST_TRACER:7 GST_DEBUG_FILE=t.log \
    gst-launch-1.0 -q videotestsrc num-buffers=50 ! x264enc ! fakesink
gst-stats-1.0 t.log
```

```text
Number of Buffers passed: 100
Avg CPU load: 12.5 %
Element Statistics:
  GstVideoTestSrc:videotestsrc0  buffers in/out   -/   50  bytes in/out        -/  11520000
  GstX264Enc:x264enc0            buffers in/out  50/   50  bytes in/out 11520000/    297788
```

| Tracer | Answers |
|---|---|
| `stats` | how many buffers, events, queries on each pad |
| `rusage` | CPU time by thread |
| `latency` | delay from source to sink; `latency(flags=element)` by element |
| `leaks` | objects that still exist at the end |
| `log` | every call, very verbose |
| `factories` | which plug-ins and elements a program used |
| `dots` | graphs on request (1.26) |

> **Observed in the laboratory.** With GStreamer 1.26.2 of Debian 13, the `latency` tracer blocks every pipeline, even `videotestsrc ! fakesink`. GDB shows the streaming thread waiting for a lock in `gst_object_get_parent()`, called by the tracer itself. It works with 1.20. Protect such commands with `timeout`.

## FFmpeg

| Command | What it gives |
|---|---|
| `ffmpeg -version` | version, configuration, library versions |
| `ffmpeg -buildconf` | options of the build, one per line |
| `ffmpeg -hwaccels` | hardware methods *compiled in*; it does not test them |
| `ffmpeg -encoders`, `-decoders`, `-filters` | components compiled in |
| `ffmpeg -h encoder=h264_vaapi` | options, pixel formats, hardware devices |
| `ffprobe -show_streams -show_format -of json` | description of a file |
| `ffprobe -show_packets`, `-show_frames` | each packet, each picture, with time stamps |

```text
$ ffprobe -v error -show_entries stream=codec_name,profile,pix_fmt,width,height,sample_rate \
      -of compact a.mp4
stream|codec_name=h264|profile=High|width=320|height=240|pix_fmt=yuv420p
stream|codec_name=aac|profile=LC|sample_rate=44100
```

*Reading.* `-hwaccels` prints `cuda` on a machine without NVIDIA card. Only a real encoding proves that a hardware codec works; see [chapter 24](../24-hardware-acceleration-discovery/README.md).

*Example.* `Unknown encoder 'libfdk_aac'`: `ffmpeg -buildconf` has no `--enable-libfdk-aac`. The license of this library prevents its distribution in binary form. Use the encoder `aac`, or compile.

## VLC

| Command | What it gives |
|---|---|
| `vlc --version` | version and compiler |
| `vlc --list` | modules, one line each (506 lines in the laboratory image) |
| `vlc --list-verbose` | the same, with capabilities and scores |
| `vlc -p MODULE --advanced` | options of one module |
| `vlc -vv FILE` | debug messages: selection of each module |
| `vlc -vvv` | the same level as `-vv` in version 3: two is the maximum |
| `--file-logging --logfile=F --log-verbose=2` | messages to a file |
| `libvlc_log_set()` | messages to your application |

```text
$ cvlc -vv --no-color --play-and-exit x.ts 2>&1 | grep -E 'using .* module' | cut -c20-90
main stream debug: using access module "filesystem"
main stream debug: using stream_filter module "cache_read"
main demux debug: using demux module "ts"
```

*Reading.* The score of a module decides, as the rank does in GStreamer. The line `looking for ... module matching "any": 26 candidates` precedes each selection.

*Example.* No picture under Wayland. The log shows `no vout display modules matched`: the package `vlc-plugin-video-output` is not installed.

## The same question in three frameworks

| Question | FFmpeg | GStreamer | VLC |
|---|---|---|---|
| Version | `ffmpeg -version` | `gst-inspect-1.0 --version` | `vlc --version` |
| All components | `-encoders`, `-filters`, `-formats` | `gst-inspect-1.0` | `vlc --list` |
| One component | `-h encoder=NAME` | `gst-inspect-1.0 NAME` | `vlc -p NAME` |
| Describe a file | `ffprobe` | `gst-discoverer-1.0` | window "Codec Information" |
| Devices | `-sources`, `-sinks`, `-list_devices` | `gst-device-monitor-1.0` | none; discovery API |
| Graph | `-print_graphs` (8 and later) | DOT files | none |
| Verbose | `-v debug` | `GST_DEBUG=5` | `-vv` |

## Tests

`tests/trace-kernel.vm.sh`, `tests/tools-viz.sh`, and the laboratories below execute the commands for V4L2, ALSA, PipeWire, Media Controller, GStreamer, FFmpeg, and VLC in the container or in the virtual machine. The graphical tools (`qv4l2`, `qvidcap`, `qcam`, `alsamixer`), the JACK clients, `systool`, `bpftool`, and the compositor tools (`wlr-randr`, `wayland-info`) are described from their documentation and were not run for this chapter.

- LAB-DBG-04: PipeWire graphs. LAB-DBG-05: V4L2 ioctls. LAB-DBG-12: automatic hardware report.

## Summary

- Go from the hardware to the framework: bus, driver, permission, media interface, plug-in.
- "Driver in use" and "module available" are two facts. So are "compiled in" and "usable".
- `errno` numbers in the kernel log give the kind of failure: -2 firmware, -16 busy, -110 timeout, -517 not ready yet.
- `fuser` and `pw-top` together find who uses a device.
- Enumeration does not need to open a camera or a microphone. Prefer the commands that do not.
