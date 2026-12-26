# Command Reference and Tool Inventory

This appendix lists the tools for audio, video, hardware discovery, and diagnosis on Linux: what each tool does, which package contains it, whether it needs root, one useful command, and the chapter that explains it.

## How to use this appendix

The tables come from one data file, `tools/toolcheck/tools.json`. The program next to it compares the list with your machine. It starts no tool of the list and does not need root.

```bash
python3 tools/toolcheck/toolcheck.py                    # what is installed, by category
python3 tools/toolcheck/toolcheck.py --missing          # install command for this distribution
python3 tools/toolcheck/toolcheck.py --search latency   # which tool measures a latency?
python3 tools/toolcheck/toolcheck.py --family fedora --category MIDI -v
```

| Mark | Meaning |
|---|---|
| † | Needs root, or a capability such as `CAP_PERFMON` |
| ‡ | Works as a normal user, but root shows more |
| Ch. | Chapter or appendix that explains the tool |
| library, module | Not a program: use it from code, or load it in the kernel |

The Debian package names were compared with the package index of Debian 13. Ubuntu uses the same names in most cases. Packages move between releases: `apt-file search bin/NAME`, `dnf provides '*/bin/NAME'`, and `pacman -F NAME` give the current answer.

> [!WARNING]
> Some of these commands change the hardware state: `media-ctl -l`, `i2cset`, `v4l2-ctl --set-*`, `modprobe -r`, writing to `/sys` or debugfs. Read before you write, and never scan the I²C bus of a machine with `i2cdetect` without knowing what is connected.

## Names that cause confusion

Many lists of tools circulate on the web. These entries are often repeated and need a correction.

| Often written | In reality |
|---|---|
| `soxplay` | The player of SoX is called `play`; the recorder is `rec` |
| `libcamera-hello`, `libcamera-vid`, … | Renamed `rpicam-hello`, `rpicam-vid`, …; the generic tool of libcamera is `cam` |
| `pipewire-media-session` | Replaced by WirePlumber |
| `pacmd` | Speaks only to the original PulseAudio daemon. With PipeWire, use `pactl` |
| `qv4l2-qt6` | Not a separate tool: `qv4l2` is built with Qt 6 |
| `nvidia-encode` | Not a program. Use the samples of the Video Codec SDK, or FFmpeg |
| `intel_gpu_dump` | Obsolete: read the error state or the device core dump of `i915` and `xe` |
| `gst-perf` | Not part of GStreamer. Use the tracers and `gst-stats-1.0` |
| `regmap`, `ftrace` | Kernel frameworks, used through debugfs and tracefs |
| `devmem` | An applet of BusyBox; many kernels block access to `/dev/mem` |
| `lsusb -v`, `lspci -nnk`, `aplay -L` | Options of a tool, not separate tools |
| `rtpdump`, `rtpplay` | Part of rtptools, which left Debian. `tshark` replaces them in most cases |
| `rtpbreak`, `baudline`, `aseqview`, `mplayer` | Old programs with little or no maintenance |
| OpenMAX IL | Obsolete on Linux: V4L2 M2M replaces it |

Not packaged in Debian 13: `amdgpu_top`, `kmsprint`, `sysdig`, `ydotool`, Carla, RNNoise, and the `vimc` module, which the Debian kernel configuration leaves out.

## The inventory

<!-- toolcheck -->

### Hardware inventory

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `lspci` | PCI and PCIe devices, IDs, drivers | `pciutils` | `lspci -nnk` | [21](../21-linux-hardware-discovery/README.md) |
| `setpci` † | Read and write PCI configuration registers | `pciutils` | `setpci -s 00:02.0 VENDOR_ID` | [21](../21-linux-hardware-discovery/README.md) |
| `lsusb` | USB devices, topology, descriptors | `usbutils` | `lsusb -tv` | [21](../21-linux-hardware-discovery/README.md) |
| `usb-devices` | USB summary: speed, interfaces, drivers | `usbutils` | `usb-devices` | [21](../21-linux-hardware-discovery/README.md) |
| `lshw` ‡ | Complete inventory | `lshw` | `lshw -short` | [21](../21-linux-hardware-discovery/README.md) |
| `hwinfo` ‡ | Detailed probing | `hwinfo` | `hwinfo --short` | [21](../21-linux-hardware-discovery/README.md) |
| `inxi` | Readable synthesis | `inxi` | `inxi -AGCb` | [21](../21-linux-hardware-discovery/README.md) |
| `dmidecode` † | SMBIOS/DMI tables: model, BIOS, memory | `dmidecode` | `dmidecode -t system` | [21](../21-linux-hardware-discovery/README.md) |
| `udevadm` | Properties and events of devices | `udev` | `udevadm info -q property -n /dev/video0` | [21](../21-linux-hardware-discovery/README.md) |
| `lsmod` | Loaded kernel modules | `kmod` | `lsmod` | [21](../21-linux-hardware-discovery/README.md) |
| `modinfo` | Description, parameters, aliases of a module | `kmod` | `modinfo uvcvideo` | [21](../21-linux-hardware-discovery/README.md) |
| `dmesg` ‡ | Kernel ring buffer | `util-linux` | `dmesg -Tw` | [30](../30-logging-and-tracing/README.md) |
| `journalctl` ‡ | systemd journal; kernel with -k | `systemd` | `journalctl -kf` | [30](../30-logging-and-tracing/README.md) |
| `lsblk` | Block devices | `util-linux` | `lsblk -o NAME,MODEL,SIZE` | [21](../21-linux-hardware-discovery/README.md) |
| `lscpu` | CPU model, features, caches | `util-linux` | `lscpu` | [24](../24-hardware-acceleration-discovery/README.md) |
| `numactl` | NUMA topology and binding | `numactl` | `numactl --hardware` | [21](../21-linux-hardware-discovery/README.md) |
| `sensors` | Temperatures, fans, voltages | `lm-sensors` | `sensors` | [21](../21-linux-hardware-discovery/README.md) |
| `ls` | Device nodes and their permissions | `coreutils` | `ls -l /dev/snd /dev/dri` | [21](../21-linux-hardware-discovery/README.md) |
| `find` | Exploration of sysfs | `findutils` | `find /sys/class/video4linux/ -maxdepth 1` | [21](../21-linux-hardware-discovery/README.md) |

### ALSA

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `aplay` | Playback; -l cards, -L PCM names | `alsa-utils` | `aplay -l` | [22](../22-audio-device-enumeration/README.md) |
| `arecord` | Capture; -l cards, -L PCM names | `alsa-utils` | `arecord --dump-hw-params -D hw:0 -d 1 /dev/null` | [22](../22-audio-device-enumeration/README.md) |
| `alsamixer` | Mixer in the terminal | `alsa-utils` | `alsamixer -c 0` | [22](../22-audio-device-enumeration/README.md) |
| `amixer` | Controls from scripts | `alsa-utils` | `amixer -c 0 contents` | [22](../22-audio-device-enumeration/README.md) |
| `alsactl` | State of controls, monitoring | `alsa-utils` | `alsactl monitor` | [22](../22-audio-device-enumeration/README.md) |
| `speaker-test` | Test of each loudspeaker | `alsa-utils` | `speaker-test -c 2 -t wav -l 1` | [22](../22-audio-device-enumeration/README.md) |
| `iecset` | IEC958 (S/PDIF) channel status | `alsa-utils` | `iecset -c 0` | [22](../22-audio-device-enumeration/README.md) |
| `alsabat` | Automatic playback and capture test | `alsa-utils` | `alsabat -D hw:Loopback,0 -C hw:Loopback,1` | [19](../19-companion-tools/README.md) |
| `alsaucm` | Use Case Manager profiles | `alsa-utils` | `alsaucm listcards` | [22](../22-audio-device-enumeration/README.md) |
| `alsatplg` | Compile DSP topology files | `alsa-utils` | `alsatplg -c topo.conf -o topo.bin` | [22](../22-audio-device-enumeration/README.md) |

### PipeWire

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `pipewire` | Media server | `pipewire` | `systemctl --user status pipewire` | [4](../04-linux-multimedia-stack/README.md) |
| `pipewire-pulse` | PulseAudio protocol server | `pipewire-pulse` | `systemctl --user status pipewire-pulse` | [4](../04-linux-multimedia-stack/README.md) |
| `wpctl` | Status, default devices, volumes | `wireplumber` | `wpctl status` | [22](../22-audio-device-enumeration/README.md) |
| `pw-cli` | Inspect and create objects | `pipewire-bin` | `pw-cli ls Node` | [22](../22-audio-device-enumeration/README.md) |
| `pw-dump` | Whole graph in JSON | `pipewire-bin` | `pw-dump > graph.json` | [22](../22-audio-device-enumeration/README.md) |
| `pw-mon` | Events of the registry | `pipewire-bin` | `pw-mon` | [29](../29-multimedia-introspection/README.md) |
| `pw-top` | Load, quantum, errors per node | `pipewire-bin` | `pw-top -b -n 2` | [32](../32-performance-benchmarking/README.md) |
| `pw-metadata` | Settings: rate, quantum, defaults | `pipewire-bin` | `pw-metadata -n settings` | [29](../29-multimedia-introspection/README.md) |
| `pw-link` | List and connect ports | `pipewire-bin` | `pw-link -l` | [29](../29-multimedia-introspection/README.md) |
| `pw-loopback` | Virtual device or loop | `pipewire-bin` | `pw-loopback --help` | [19](../19-companion-tools/README.md) |
| `pw-cat` | Play and record | `pipewire-bin` | `pw-cat -p file.wav` | [22](../22-audio-device-enumeration/README.md) |
| `pw-play` | Alias of pw-cat: play | `pipewire-bin` | `pw-play file.wav` | [22](../22-audio-device-enumeration/README.md) |
| `pw-record` | Alias of pw-cat: record | `pipewire-bin` | `pw-record --target NODE out.wav` | [22](../22-audio-device-enumeration/README.md) |
| `pipewire-media-session` | Old session manager (*obsolete; replaced by WirePlumber*) | – | `wpctl status` | [4](../04-linux-multimedia-stack/README.md) |

### PulseAudio

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `pactl` | Administration; also with PipeWire | `pulseaudio-utils` | `pactl list short sources` | [22](../22-audio-device-enumeration/README.md) |
| `pacmd` | Console of the PulseAudio daemon (*works only with the real daemon, not with pipewire-pulse*) | `pulseaudio-utils` | `pacmd list-sinks` | [29](../29-multimedia-introspection/README.md) |
| `pavucontrol` | Graphical mixer and routing | `pavucontrol` | `pavucontrol` | [22](../22-audio-device-enumeration/README.md) |
| `paplay` | Playback | `pulseaudio-utils` | `paplay file.wav` | [22](../22-audio-device-enumeration/README.md) |
| `parecord` | Capture to a file | `pulseaudio-utils` | `parecord -d NAME.monitor out.wav` | [22](../22-audio-device-enumeration/README.md) |
| `parec` | Capture to standard output | `pulseaudio-utils` | `parec --format=s16le > raw.pcm` | [22](../22-audio-device-enumeration/README.md) |
| `pacat` | Raw playback | `pulseaudio-utils` | `pacat --rate=48000 raw.pcm` | [22](../22-audio-device-enumeration/README.md) |
| `pamon` | Capture of a monitor source | `pulseaudio-utils` | `pamon -d NAME.monitor > raw.pcm` | [22](../22-audio-device-enumeration/README.md) |
| `pax11publish` | Server address in X11 properties | `pulseaudio-utils` | `pax11publish -d` | [22](../22-audio-device-enumeration/README.md) |

### V4L2 and Media Controller

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `v4l2-ctl` | Everything about a video node | `v4l-utils` | `v4l2-ctl -d 0 --list-formats-ext` | [23](../23-video-device-enumeration/README.md) |
| `v4l2-compliance` | Conformance test of a driver | `v4l-utils` | `v4l2-compliance -d /dev/video0` | [23](../23-video-device-enumeration/README.md) |
| `v4l2-sysfs-path` | Nodes that belong to the same device | `v4l-utils` | `v4l2-sysfs-path` | [23](../23-video-device-enumeration/README.md) |
| `v4l2-dbg` † | Registers of a driver | `v4l-utils` | `v4l2-dbg -d 0 --log-status` | [29](../29-multimedia-introspection/README.md) |
| `media-ctl` | Graph of entities, links, formats | `v4l-utils` | `media-ctl -p` | [23](../23-video-device-enumeration/README.md) |
| `yavta` | Raw capture with buffer time stamps | `yavta` | `yavta -c10 -n4 /dev/video0` | [23](../23-video-device-enumeration/README.md) |
| `qv4l2` | Graphical control and test | `qv4l2` | `qv4l2 -d /dev/video0` | [23](../23-video-device-enumeration/README.md) |
| `qv4l2-qt6` | Not a separate program (*not packaged; qv4l2 itself is built with Qt 6*) | – | `qv4l2` | [23](../23-video-device-enumeration/README.md) |
| `qvidcap` | Viewer for raw formats and TCP streams | `qvidcap` | `qvidcap -d /dev/video0` | [23](../23-video-device-enumeration/README.md) |
| `v4l2loopback-ctl` † | Add, name, and set virtual cameras | `v4l2loopback-utils` | `v4l2loopback-ctl list` | [19](../19-companion-tools/README.md) |
| `guvcview` | Camera viewer with all controls | `guvcview` | `guvcview -d /dev/video0` | [19](../19-companion-tools/README.md) |
| `cec-ctl` | HDMI-CEC messages | `v4l-utils` | `cec-ctl -d /dev/cec0 -S` | [23](../23-video-device-enumeration/README.md) |
| `edid-decode` | Decode the EDID of a display | `edid-decode` | `edid-decode < /sys/class/drm/card0-HDMI-A-1/edid` | [23](../23-video-device-enumeration/README.md) |
| `usbtop` † | USB bandwidth per device (*needs the usbmon module*) | `usbtop` | `usbtop` | [21](../21-linux-hardware-discovery/README.md) |
| `wireshark` ‡ | Graphical analysis: USB, RTP, SRT | `wireshark` | `wireshark` | [17](../17-streaming-protocols/README.md) |

### Embedded cameras and buses

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `cam` | libcamera: list, controls, capture | `libcamera-tools` | `cam -l` | [23](../23-video-device-enumeration/README.md) |
| `qcam` | libcamera viewer | `libcamera-tools` | `qcam` | [23](../23-video-device-enumeration/README.md) |
| `lc-compliance` | libcamera conformance test | `libcamera-tools` | `lc-compliance --help` | [23](../23-video-device-enumeration/README.md) |
| `libcamera-hello` | Raspberry Pi preview, old name (*other name; renamed rpicam-hello; package rpicam-apps of Raspberry Pi OS*) | – | `rpicam-hello --list-cameras` | [23](../23-video-device-enumeration/README.md) |
| `libcamera-still` | Raspberry Pi photo, old name (*other name; renamed rpicam-still*) | – | `rpicam-still -o a.jpg` | [23](../23-video-device-enumeration/README.md) |
| `libcamera-vid` | Raspberry Pi video, old name (*other name; renamed rpicam-vid*) | – | `rpicam-vid -t 5000 -o a.h264` | [23](../23-video-device-enumeration/README.md) |
| `libcamera-raw` | Raspberry Pi Bayer data, old name (*other name; renamed rpicam-raw*) | – | `rpicam-raw -t 2000 -o a.raw` | [23](../23-video-device-enumeration/README.md) |
| `i2cdetect` † | Buses and addresses | `i2c-tools` | `i2cdetect -l` | [21](../21-linux-hardware-discovery/README.md) |
| `i2cdump` † | All registers of a chip | `i2c-tools` | `i2cdump -y 1 0x36` | [21](../21-linux-hardware-discovery/README.md) |
| `i2cget` † | Read one register | `i2c-tools` | `i2cget -y 1 0x36 0x00` | [21](../21-linux-hardware-discovery/README.md) |
| `i2cset` † | Write one register | `i2c-tools` | `i2cset -y 1 0x36 0x10 0x01` | [21](../21-linux-hardware-discovery/README.md) |
| `i2ctransfer` † | Transfers with 16-bit addresses | `i2c-tools` | `i2ctransfer -y 1 w2@0x36 0x30 0x0a r2` | [21](../21-linux-hardware-discovery/README.md) |
| `spidev_test` † | SPI loopback test (*not packaged; source in tools/spi of the kernel tree*) | – | `spidev_test -D /dev/spidev0.0 -v` | [21](../21-linux-hardware-discovery/README.md) |
| `gpiodetect` ‡ | GPIO controllers | `gpiod` | `gpiodetect` | [21](../21-linux-hardware-discovery/README.md) |
| `gpioinfo` ‡ | GPIO lines and users | `gpiod` | `gpioinfo` | [21](../21-linux-hardware-discovery/README.md) |
| `gpioget` ‡ | Read a line | `gpiod` | `gpioget -c 0 17` | [21](../21-linux-hardware-discovery/README.md) |
| `gpioset` ‡ | Drive a line | `gpiod` | `gpioset -c 0 17=1` | [21](../21-linux-hardware-discovery/README.md) |
| `devmem` † | Physical memory access (*applet of BusyBox; needs CONFIG_DEVMEM, can crash the machine*) | `busybox` | `busybox devmem 0xfe200000` | [21](../21-linux-hardware-discovery/README.md) |
| `regmap` † | Not a program (*not packaged; a kernel framework, read through debugfs*) | – | `cat /sys/kernel/debug/regmap/*/registers` | [21](../21-linux-hardware-discovery/README.md) |

### FFmpeg and GStreamer

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `ffmpeg` | Capture, convert, encode, stream | `ffmpeg` | `ffmpeg -hide_banner -devices` | [5](../05-ffmpeg-cli/README.md) |
| `ffprobe` | Inspection of streams, packets, frames | `ffmpeg` | `ffprobe -v error -show_streams -of json in.mp4` | [5](../05-ffmpeg-cli/README.md) |
| `ffplay` | Test player | `ffmpeg` | `ffplay -stats in.mp4` | [5](../05-ffmpeg-cli/README.md) |
| `gst-launch-1.0` | Run a pipeline | `gstreamer1.0-tools` | `gst-launch-1.0 -v videotestsrc num-buffers=9 ! fakesink` | [9](../09-gstreamer-cli/README.md) |
| `gst-inspect-1.0` | Plug-ins, elements, properties, caps | `gstreamer1.0-tools` | `gst-inspect-1.0 v4l2src` | [9](../09-gstreamer-cli/README.md) |
| `gst-device-monitor-1.0` | Devices seen by GStreamer | `gstreamer1.0-plugins-base-apps` | `gst-device-monitor-1.0 Video/Source` | [9](../09-gstreamer-cli/README.md) |
| `gst-discoverer-1.0` | Streams of a file or URI | `gstreamer1.0-plugins-base-apps` | `gst-discoverer-1.0 -v in.mp4` | [9](../09-gstreamer-cli/README.md) |
| `gst-play-1.0` | Player for tests | `gstreamer1.0-plugins-base-apps` | `gst-play-1.0 in.mp4` | [9](../09-gstreamer-cli/README.md) |
| `gst-typefind-1.0` | Media type of a file | `gstreamer1.0-tools` | `gst-typefind-1.0 in.mp4` | [9](../09-gstreamer-cli/README.md) |
| `gst-stats-1.0` | Statistics from a tracer log | `gstreamer1.0-tools` | `gst-stats-1.0 trace.log` | [32](../32-performance-benchmarking/README.md) |
| `gst-perf` | Not part of GStreamer (*not packaged; old external project; use tracers and gst-stats-1.0*) | – | `gst-stats-1.0 trace.log` | [32](../32-performance-benchmarking/README.md) |

### Players and frameworks

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `vlc` | Player, transcoder, streamer | `vlc` | `cvlc --play-and-exit in.mp4` | [13](../13-vlc-cli/README.md) |
| `mpv` | Player on libav*, good for diagnosis | `mpv` | `mpv --hwdec=auto-safe in.mkv` | [19](../19-companion-tools/README.md) |
| `mplayer` | Old player (*obsolete; little maintenance; use mpv*) | `mplayer` | `mplayer in.avi` | [19](../19-companion-tools/README.md) |
| `obs` | Capture, composition, streaming | `obs-studio` | `obs --startvirtualcam` | [19](../19-companion-tools/README.md) |

### GPU and acceleration

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `glxinfo` | OpenGL through GLX | `mesa-utils` | `glxinfo -B` | [24](../24-hardware-acceleration-discovery/README.md) |
| `eglinfo` | EGL platforms and drivers | `mesa-utils` | `eglinfo -B` | [24](../24-hardware-acceleration-discovery/README.md) |
| `vulkaninfo` | Devices, extensions, video queues | `vulkan-tools` | `vulkaninfo --summary` | [24](../24-hardware-acceleration-discovery/README.md) |
| `clinfo` | OpenCL platforms | `clinfo` | `clinfo -l` | [24](../24-hardware-acceleration-discovery/README.md) |
| `drm_info` | DRM properties, planes, formats | `drm-info` | `drm_info` | [23](../23-video-device-enumeration/README.md) |
| `modetest` ‡ | KMS connectors, modes, test pattern | `libdrm-tests` | `modetest -c` | [23](../23-video-device-enumeration/README.md) |
| `kmsprint` ‡ | KMS state (kms++) (*not packaged; build kms++ from source; use drm_info or modetest*) | – | `kmsprint -m` | [23](../23-video-device-enumeration/README.md) |
| `vainfo` | VA-API profiles and entry points | `vainfo` | `vainfo --display drm --device /dev/dri/renderD128` | [24](../24-hardware-acceleration-discovery/README.md) |
| `vdpauinfo` | VDPAU capabilities | `vdpauinfo` | `vdpauinfo` | [24](../24-hardware-acceleration-discovery/README.md) |
| `nvtop` | Monitor for all GPU vendors | `nvtop` | `nvtop` | [32](../32-performance-benchmarking/README.md) |
| `nvidia-smi` | State, engines, processes (*non-free; on Fedora from RPM Fusion*) | `nvidia-smi` | `nvidia-smi dmon -s u` | [24](../24-hardware-acceleration-discovery/README.md) |
| `nsys` ‡ | Nsight Systems: timeline profiler (*contrib/non-free*) | `nsight-systems` | `nsys profile ./app` | [32](../32-performance-benchmarking/README.md) |
| `ncu` ‡ | Nsight Compute: CUDA kernels (*contrib/non-free*) | `nsight-compute` | `ncu ./app` | [32](../32-performance-benchmarking/README.md) |
| `nvidia-encode` | Not a program (*not packaged; the samples AppEncCuda... of the Video Codec SDK, or FFmpeg*) | – | `ffmpeg -h encoder=h264_nvenc` | [25](../25-ffmpeg-hardware-acceleration/README.md) |
| `radeontop` ‡ | AMD GPU activity | `radeontop` | `radeontop -d - -l 1` | [32](../32-performance-benchmarking/README.md) |
| `amdgpu_top` | AMD GPU, with codec engines (*not packaged; packages on the project page*) | – | `amdgpu_top --smi` | [32](../32-performance-benchmarking/README.md) |
| `rocminfo` | ROCm agents | `rocminfo` | `rocminfo` | [24](../24-hardware-acceleration-discovery/README.md) |
| `rocm-smi` | AMD monitoring (*replaced by amd-smi in new ROCm versions*) | `rocm-smi` | `rocm-smi` | [24](../24-hardware-acceleration-discovery/README.md) |
| `intel_gpu_top` † | Intel engines: render, video, enhance | `intel-gpu-tools` | `intel_gpu_top -J -s 1000` | [32](../32-performance-benchmarking/README.md) |
| `intel_gpu_frequency` † | Read or set the GPU frequency | `intel-gpu-tools` | `intel_gpu_frequency -g` | [32](../32-performance-benchmarking/README.md) |
| `intel_gpu_dump` † | Old hang decoder (*obsolete; replaced by the devcoredump of i915 and xe*) | – | `cat /sys/class/drm/card0/error` | [24](../24-hardware-acceleration-discovery/README.md) |
| `sycl-ls` | SYCL devices (*not packaged; comes with Intel oneAPI*) | – | `sycl-ls` | [24](../24-hardware-acceleration-discovery/README.md) |
| `xpu-smi` ‡ | Intel data center and Arc GPUs (*not packaged; packages from Intel*) | – | `xpu-smi discovery` | [24](../24-hardware-acceleration-discovery/README.md) |

### JACK

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `jackd` | JACK server | `jackd2` | `jackd -d dummy -r 48000 -p 256` | [4](../04-linux-multimedia-stack/README.md) |
| `jack_control` | Server control by D-Bus | `jackd2` | `jack_control status` | [4](../04-linux-multimedia-stack/README.md) |
| `jack_lsp` | Ports, connections, latency | `jack-example-tools` | `jack_lsp -c -l` | [22](../22-audio-device-enumeration/README.md) |
| `jack_connect` | Connect two ports | `jack-example-tools` | `jack_connect system:capture_1 system:playback_1` | [22](../22-audio-device-enumeration/README.md) |
| `jack_disconnect` | Disconnect two ports | `jack-example-tools` | `jack_disconnect A B` | [22](../22-audio-device-enumeration/README.md) |
| `jack_load` | Load a client inside the server | `jack-example-tools` | `jack_load netmanager` | [22](../22-audio-device-enumeration/README.md) |
| `jack_unload` | Remove an internal client | `jack-example-tools` | `jack_unload netmanager` | [22](../22-audio-device-enumeration/README.md) |
| `jack_iodelay` | Round-trip latency | `jack-example-tools` | `jack_iodelay` | [32](../32-performance-benchmarking/README.md) |
| `jack_simple_client` | Test tone | `jack-example-tools` | `jack_simple_client` | [29](../29-multimedia-introspection/README.md) |
| `jack_samplerate` | Rate of the server | `jack-example-tools` | `jack_samplerate` | [22](../22-audio-device-enumeration/README.md) |
| `qjackctl` | Graphical control and patchbay | `qjackctl` | `qjackctl` | [22](../22-audio-device-enumeration/README.md) |
| `qpwgraph` | Graphical PipeWire patchbay | `qpwgraph` | `qpwgraph` | [31](../31-pipeline-visualization/README.md) |

### Audio processing and analysis

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `sox` | Convert, process, measure | `sox` | `sox in.wav out.flac rate -v 48000` | [19](../19-companion-tools/README.md) |
| `soxi` | Header of audio files | `sox` | `soxi in.wav` | [19](../19-companion-tools/README.md) |
| `soxplay` | Not a program (*other name; the player of SoX is called play*) | – | `play in.wav` | [19](../19-companion-tools/README.md) |
| `ecasound` | Multitrack processing by text | `ecasound` | `ecasound -i in.wav -o out.wav -eq:1000,100` | [19](../19-companion-tools/README.md) |
| `aubio` | Pitch, onset, tempo | `aubio-tools` | `aubio tempo in.wav` | [19](../19-companion-tools/README.md) |
| `sndfile-info` | Header and peaks | `sndfile-programs` | `sndfile-info in.wav` | [19](../19-companion-tools/README.md) |
| `sndfile-convert` | Format conversion | `sndfile-programs` | `sndfile-convert -pcm24 in.wav out.flac` | [19](../19-companion-tools/README.md) |
| `sndfile-play` | Playback | `sndfile-programs` | `sndfile-play in.wav` | [19](../19-companion-tools/README.md) |
| `rubberband` | Time stretching, pitch shifting | `rubberband-cli` | `rubberband -t 1.25 -p 0 in.wav out.wav` | [19](../19-companion-tools/README.md) |
| `speexdsp` | Library: echo, noise, resampling | `libspeexdsp-dev` | `pkg-config --modversion speexdsp` | [19](../19-companion-tools/README.md) |
| `rnnoise` | Library: neural noise reduction (*not in Debian; the arnndn filter implements it*) | – | `ffmpeg -i in.wav -af arnndn=m=std.rnnn out.wav` | [19](../19-companion-tools/README.md) |
| `webrtc-audio-processing` | Library: echo, noise, gain control | `libwebrtc-audio-processing-dev` | `gst-inspect-1.0 webrtcdsp` | [19](../19-companion-tools/README.md) |
| `libsamplerate` | Library: resampling | `libsamplerate0-dev` | `sndfile-resample -to 48000 -c 0 in.wav out.wav` | [19](../19-companion-tools/README.md) |
| `lsp-plugins` | Professional LV2/LADSPA/CLAP effects | `lsp-plugins` | `lv2ls` | [19](../19-companion-tools/README.md) |
| `baudline` | Time-frequency display (*obsolete; proprietary, not updated since 2010*) | – | `sonic-visualiser in.wav` | [19](../19-companion-tools/README.md) |
| `audacity` | Editor and analysis | `audacity` | `audacity in.wav` | [19](../19-companion-tools/README.md) |
| `sonic-visualiser` | Layers of spectral analysis | `sonic-visualiser` | `sonic-visualiser in.wav` | [19](../19-companion-tools/README.md) |
| `praat` | Phonetic analysis, scripts | `praat` | `praat --run script.praat` | [19](../19-companion-tools/README.md) |
| `spek` | Spectrogram of a file | `spek` | `spek in.flac` | [19](../19-companion-tools/README.md) |
| `friture` | Real-time spectrum and levels (*not packaged; Flatpak or PyPI*) | – | `pip install friture` | [19](../19-companion-tools/README.md) |
| `ardour` | Digital audio workstation | `ardour` | `ardour` | [19](../19-companion-tools/README.md) |
| `reaper` | Digital audio workstation (*not packaged; proprietary, from reaper.fm*) | – | `reaper` | [19](../19-companion-tools/README.md) |
| `qtractor` | Audio and MIDI sequencer | `qtractor` | `qtractor` | [19](../19-companion-tools/README.md) |
| `carla` | Plug-in host (*not packaged; Flatpak or KXStudio*) | – | `carla` | [19](../19-companion-tools/README.md) |

### MIDI

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `aconnect` | Sequencer ports and connections | `alsa-utils` | `aconnect -l` | [22](../22-audio-device-enumeration/README.md) |
| `aconnectgui` | Graphical aconnect | `aconnectgui` | `aconnectgui` | [19](../19-companion-tools/README.md) |
| `aseqdump` | Print events | `alsa-utils` | `aseqdump -p 14:0` | [19](../19-companion-tools/README.md) |
| `aseqnet` | Sequencer over TCP | `alsa-utils` | `aseqnet -s 9999` | [19](../19-companion-tools/README.md) |
| `aseqview` | Old graphical viewer (*obsolete; use aseqdump*) | – | `aseqdump -p 14:0` | [19](../19-companion-tools/README.md) |
| `amidi` | Raw MIDI ports, SysEx | `alsa-utils` | `amidi -l` | [19](../19-companion-tools/README.md) |
| `fluidsynth` | SoundFont synthesizer | `fluidsynth` | `fluidsynth -ni -F out.wav font.sf2 song.mid` | [19](../19-companion-tools/README.md) |
| `timidity` | Synthesizer, MIDI to WAV | `timidity` | `timidity song.mid -Ow -o out.wav` | [19](../19-companion-tools/README.md) |
| `midicsv` | MIDI to CSV and back | `midicsv` | `midicsv song.mid` | [19](../19-companion-tools/README.md) |
| `midish` | Sequencer in the terminal | `midish` | `midish` | [19](../19-companion-tools/README.md) |

### Virtual and test devices

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `v4l2loopback` † | Module: virtual cameras | `v4l2loopback-dkms` | `modprobe v4l2loopback exclusive_caps=1` | [19](../19-companion-tools/README.md) |
| `akvcam` † | Module: virtual cameras by configuration file (*build with DKMS from the Webcamoid project*) | – | `modprobe akvcam` | [19](../19-companion-tools/README.md) |
| `pyvirtualcam` | Python: write frames to a virtual camera | – | `pip install pyvirtualcam` | [19](../19-companion-tools/README.md) |
| `vivid` † | Module: capture, output, codec-like test devices | `linux-image-amd64` | `modprobe vivid n_devs=2` | [23](../23-video-device-enumeration/README.md) |
| `vimc` † | Module: sensor and ISP pipeline (*not built by Debian; the laboratory image compiles it*) | – | `modprobe vimc` | [23](../23-video-device-enumeration/README.md) |
| `snd-aloop` † | Module: ALSA loop | `linux-image-amd64` | `modprobe snd-aloop` | [19](../19-companion-tools/README.md) |
| `snd-dummy` † | Module: card without hardware | `linux-image-amd64` | `modprobe snd-dummy` | [19](../19-companion-tools/README.md) |
| `module-null-sink` | Virtual output, PulseAudio protocol | `pipewire-pulse` | `pactl load-module module-null-sink sink_name=v` | [19](../19-companion-tools/README.md) |
| `module-loopback` | Source to sink loop | `pipewire-pulse` | `pactl load-module module-loopback` | [19](../19-companion-tools/README.md) |

### Desktop capture and display

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `wf-recorder` | Video, wlroots compositors | `wf-recorder` | `wf-recorder -f out.mp4` | [19](../19-companion-tools/README.md) |
| `grim` | Screenshot, wlroots | `grim` | `grim shot.png` | [19](../19-companion-tools/README.md) |
| `slurp` | Region selection | `slurp` | `slurp` | [19](../19-companion-tools/README.md) |
| `kooha` | GNOME recorder, portal | `kooha` | `kooha` | [19](../19-companion-tools/README.md) |
| `gpu-screen-recorder` ‡ | Recording encoded on the GPU (*not packaged; Flatpak*) | – | `gpu-screen-recorder -w screen -f 60 -o out.mp4` | [19](../19-companion-tools/README.md) |
| `simplescreenrecorder` | X11 recorder | `simplescreenrecorder` | `simplescreenrecorder` | [19](../19-companion-tools/README.md) |
| `vokoscreenNG` | Recorder | `vokoscreen-ng` | `vokoscreenNG` | [19](../19-companion-tools/README.md) |
| `gnome-screenshot` | GNOME screenshot (*GNOME Shell now has its own tool*) | `gnome-screenshot` | `gnome-screenshot -f a.png` | [19](../19-companion-tools/README.md) |
| `spectacle` | KDE screenshot and video | `kde-spectacle` | `spectacle -b -n -o a.png` | [19](../19-companion-tools/README.md) |
| `xrandr` | X11 outputs and modes | `x11-xserver-utils` | `xrandr --verbose` | [23](../23-video-device-enumeration/README.md) |
| `xwininfo` | Geometry of a window | `x11-utils` | `xwininfo -root` | [19](../19-companion-tools/README.md) |
| `xprop` | Properties of a window | `x11-utils` | `xprop WM_CLASS` | [19](../19-companion-tools/README.md) |
| `xwd` | Raw X11 capture | `x11-apps` | `xwd -root -out a.xwd` | [19](../19-companion-tools/README.md) |
| `xinput` | X11 input devices | `xinput` | `xinput list` | [19](../19-companion-tools/README.md) |
| `wayland-info` | Protocols of the compositor | `wayland-utils` | `wayland-info` | [23](../23-video-device-enumeration/README.md) |
| `wlr-randr` | Outputs, wlroots | `wlr-randr` | `wlr-randr` | [23](../23-video-device-enumeration/README.md) |
| `ydotool` † | Input simulation through uinput (*not packaged; not in Debian 13*) | – | `ydotool type hello` | [19](../19-companion-tools/README.md) |
| `libei` | Input emulation library for Wayland | `libei-dev` | `pkg-config --modversion libei-1.0` | [19](../19-companion-tools/README.md) |
| `xdg-desktop-portal` | Permission dialogs, ScreenCast | `xdg-desktop-portal` | `busctl --user tree org.freedesktop.portal.Desktop` | [19](../19-companion-tools/README.md) |
| `busctl` | D-Bus inspection | `systemd` | `busctl --user list` | [19](../19-companion-tools/README.md) |
| `systemctl` | Services | `systemd` | `systemctl --user status pipewire` | [30](../30-logging-and-tracing/README.md) |

### Network

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `tcpdump` † | Packet capture | `tcpdump` | `tcpdump -i any -w a.pcap udp port 5004` | [17](../17-streaming-protocols/README.md) |
| `tshark` ‡ | Analysis in the terminal | `tshark` | `tshark -r a.pcap -q -z rtp,streams` | [42](../42-real-time-communication/README.md) |
| `ss` | Sockets, queues, TCP state | `iproute2` | `ss -uampn` | [39](../39-transport-protocols/README.md) |
| `ip` | Interfaces, routes, multicast | `iproute2` | `ip -s link; ip maddr` | [39](../39-transport-protocols/README.md) |
| `ethtool` ‡ | Driver, offload, ring, time stamping | `ethtool` | `ethtool -T eth0` | [39](../39-transport-protocols/README.md) |
| `iperf3` | Throughput, UDP loss and jitter | `iperf3` | `iperf3 -u -b 20M -c HOST` | [39](../39-transport-protocols/README.md) |
| `nload` | Throughput per interface | `nload` | `nload eth0` | [39](../39-transport-protocols/README.md) |
| `iftop` † | Throughput per flow | `iftop` | `iftop -i eth0` | [39](../39-transport-protocols/README.md) |
| `bmon` | Interface graphs | `bmon` | `bmon` | [39](../39-transport-protocols/README.md) |
| `mtr` | Loss and delay per hop | `mtr-tiny` | `mtr -rwc 50 HOST` | [39](../39-transport-protocols/README.md) |
| `conntrack` † | NAT and firewall states | `conntrack` | `conntrack -L -p udp` | [42](../42-real-time-communication/README.md) |
| `tc` † | Queue disciplines, netem | `iproute2` | `tc qdisc show` | [19](../19-companion-tools/README.md) |
| `rtpbreak` † | Old RTP detection (*obsolete; not updated since 2008*) | – | `tshark -r a.pcap -q -z rtp,streams` | [42](../42-real-time-communication/README.md) |
| `rtpdump` | Record RTP packets (*not packaged; rtptools left Debian; build from source*) | – | `tshark -r a.pcap -Y rtp` | [42](../42-real-time-communication/README.md) |
| `rtpplay` | Replay RTP packets (*not packaged; rtptools left Debian; build from source*) | – | `udpreplay a.pcap` | [42](../42-real-time-communication/README.md) |
| `sngrep` ‡ | SIP dialogs in the terminal | `sngrep` | `sngrep -I a.pcap` | [42](../42-real-time-communication/README.md) |
| `sipp` | SIP load generator | `sip-tester` | `sipp -sn uac 127.0.0.1` | [42](../42-real-time-communication/README.md) |
| `pjsua` | Test client of PJSIP (*not packaged; build PJSIP*) | – | `pjsua --null-audio sip:x@host` | [42](../42-real-time-communication/README.md) |
| `baresip` | Modular SIP client | `baresip` | `baresip -f conf` | [42](../42-real-time-communication/README.md) |
| `rtpengine` † | Media proxy, transcoding, SRTP | `rtpengine` | `rtpengine --help` | [42](../42-real-time-communication/README.md) |
| `turnserver` | coturn: STUN and TURN | `coturn` | `turnserver -a -u user:key -r realm` | [42](../42-real-time-communication/README.md) |
| `janus` | WebRTC gateway and SFU (*not packaged; build from source or container*) | – | `janus --help` | [42](../42-real-time-communication/README.md) |
| `mediasoup` | SFU library for Node.js and Rust | – | `npm install mediasoup` | [42](../42-real-time-communication/README.md) |
| `livekit-server` | SFU with SDKs (*not packaged; one binary from the project*) | – | `livekit-server --dev` | [42](../42-real-time-communication/README.md) |
| `pion` | WebRTC library for Go | `golang-github-pion-webrtc.v3-dev` | `go get github.com/pion/webrtc/v4` | [42](../42-real-time-communication/README.md) |
| `libdatachannel` | WebRTC library in C++ (*build from source on Debian*) | – | `https://github.com/paullouisageneau/libdatachannel` | [19](../19-companion-tools/README.md) |
| `aiortc` | WebRTC for Python | `python3-aiortc` | `python3 -c "import aiortc"` | [42](../42-real-time-communication/README.md) |
| `webrtc-internals` | Page of Chromium (*Firefox: about:webrtc*) | `chromium` | `chrome://webrtc-internals` | [42](../42-real-time-communication/README.md) |

### Debugging and tracing

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `strace` | System calls | `strace` | `strace -f -e trace=openat,ioctl,mmap,poll -T ./app` | [30](../30-logging-and-tracing/README.md) |
| `ltrace` | Library calls | `ltrace` | `ltrace -e snd_pcm_open ./app` | [30](../30-logging-and-tracing/README.md) |
| `gdb` | Debugger | `gdb` | `gdb -p PID -batch -ex "thread apply all bt"` | [30](../30-logging-and-tracing/README.md) |
| `perf` ‡ | CPU profile, tracepoints (*Ubuntu: linux-tools-$(uname -r)*) | `linux-perf` | `perf record -g ./app` | [30](../30-logging-and-tracing/README.md) |
| `ftrace` † | Kernel tracer, in tracefs (*part of the kernel, no package*) | – | `cat /sys/kernel/tracing/available_tracers` | [30](../30-logging-and-tracing/README.md) |
| `trace-cmd` † | Front end of ftrace | `trace-cmd` | `trace-cmd record -e v4l2 -e vb2 sleep 5` | [30](../30-logging-and-tracing/README.md) |
| `bpftrace` † | eBPF scripts | `bpftrace` | `bpftrace -l 'tracepoint:v4l2:*'` | [30](../30-logging-and-tracing/README.md) |
| `bpftool` † | eBPF programs and maps | `bpftool` | `bpftool prog list` | [30](../30-logging-and-tracing/README.md) |
| `bpfcc-tools` † | Collection of BCC tools (*suffix -bpfcc on Debian*) | `bpfcc-tools` | `runqlat-bpfcc 5 1` | [30](../30-logging-and-tracing/README.md) |
| `sysdig` † | System activity (*not packaged; packages from the project*) | – | `sysdig evt.type=ioctl` | [30](../30-logging-and-tracing/README.md) |
| `lsof` ‡ | Open files | `lsof` | `lsof /dev/video0` | [29](../29-multimedia-introspection/README.md) |
| `fuser` ‡ | Processes that use a device | `psmisc` | `fuser -v /dev/snd/*` | [29](../29-multimedia-introspection/README.md) |
| `pidstat` | CPU, faults, switches per thread | `sysstat` | `pidstat -t -p PID 1` | [32](../32-performance-benchmarking/README.md) |
| `htop` | Processes and threads | `htop` | `htop -H -p PID` | [32](../32-performance-benchmarking/README.md) |
| `iotop` † | Disk activity per process | `iotop-c` | `iotop -obn 3` | [32](../32-performance-benchmarking/README.md) |

### Performance, latency, stress

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `cyclictest` † | Wake-up latency | `rt-tests` | `cyclictest -m -p 80 -i 1000 -l 10000` | [32](../32-performance-benchmarking/README.md) |
| `oslat` † | Latency of a busy loop | `rt-tests` | `oslat -D 10s` | [32](../32-performance-benchmarking/README.md) |
| `rt-tests` † | The suite: cyclictest, hackbench... | `rt-tests` | `hackbench` | [32](../32-performance-benchmarking/README.md) |
| `rtla` † | Kernel latency analysis | `rtla` | `rtla timerlat top -d 10s` | [32](../32-performance-benchmarking/README.md) |
| `stress-ng` | CPU, memory, I/O load | `stress-ng` | `stress-ng --cpu 4 -t 30s --metrics-brief` | [19](../19-companion-tools/README.md) |
| `usbip` † | USB devices over IP | `usbip` | `usbip list -l` | [19](../19-companion-tools/README.md) |

### Codec programs

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `flac` | FLAC encoder, decoder | `flac` | `flac -8 in.wav` | [A](../a-format-reference/README.md) |
| `lame` | MP3 encoder | `lame` | `lame -V2 in.wav` | [A](../a-format-reference/README.md) |
| `opusenc` | Opus encoder | `opus-tools` | `opusenc --bitrate 96 in.wav out.opus` | [A](../a-format-reference/README.md) |
| `opusdec` | Opus decoder | `opus-tools` | `opusdec in.opus out.wav` | [A](../a-format-reference/README.md) |
| `oggenc` | Vorbis encoder | `vorbis-tools` | `oggenc -q 5 in.wav` | [A](../a-format-reference/README.md) |
| `oggdec` | Vorbis decoder | `vorbis-tools` | `oggdec in.ogg` | [A](../a-format-reference/README.md) |
| `speexenc` | Speex encoder (*Speex is replaced by Opus*) | `speex` | `speexenc -w in.wav out.spx` | [A](../a-format-reference/README.md) |
| `speexdec` | Speex decoder | `speex` | `speexdec in.spx out.wav` | [A](../a-format-reference/README.md) |
| `x264` | H.264 encoder | `x264` | `x264 --crf 21 -o out.264 in.y4m` | [19](../19-companion-tools/README.md) |
| `SvtAv1EncApp` | AV1 encoder | `svt-av1` | `SvtAv1EncApp -i in.y4m --preset 6 -b out.ivf` | [19](../19-companion-tools/README.md) |
| `aomenc` | AV1 reference encoder | `aom-tools` | `aomenc --help` | [A](../a-format-reference/README.md) |
| `vpxenc` | VP8 and VP9 encoder | `vpx-tools` | `vpxenc --codec=vp9 -o out.webm in.y4m` | [A](../a-format-reference/README.md) |
| `mediainfo` | Readable summary of a file | `mediainfo` | `mediainfo in.mp4` | [19](../19-companion-tools/README.md) |
| `mkvmerge` | Matroska multiplexer | `mkvtoolnix` | `mkvmerge -J in.mkv` | [19](../19-companion-tools/README.md) |

### Development libraries

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `alsa-lib` | C: ALSA | `libasound2-dev` | `pkg-config --modversion alsa` | [22](../22-audio-device-enumeration/README.md) |
| `libpipewire` | C: PipeWire | `libpipewire-0.3-dev` | `pkg-config --modversion libpipewire-0.3` | [22](../22-audio-device-enumeration/README.md) |
| `libpulse` | C: PulseAudio | `libpulse-dev` | `pkg-config --modversion libpulse` | [22](../22-audio-device-enumeration/README.md) |
| `libjack` | C: JACK | `libjack-jackd2-dev` | `pkg-config --modversion jack` | [22](../22-audio-device-enumeration/README.md) |
| `GStreamer (C)` | C: pipelines | `libgstreamer1.0-dev` | `pkg-config --modversion gstreamer-1.0` | [10](../10-gstreamer-api/README.md) |
| `libav*` | C: FFmpeg libraries | `libavcodec-dev` | `pkg-config --modversion libavcodec` | [7](../07-ffmpeg-api/README.md) |
| `libv4l2` | C: format emulation for V4L2 | `libv4l-dev` | `pkg-config --modversion libv4l2` | [23](../23-video-device-enumeration/README.md) |
| `libcamera` | C++: cameras | `libcamera-dev` | `pkg-config --modversion libcamera` | [23](../23-video-device-enumeration/README.md) |
| `OpenCV` | C++, Python: vision | `libopencv-dev` | `pkg-config --modversion opencv4` | [19](../19-companion-tools/README.md) |
| `SDL` | C: audio, video, input | `libsdl3-dev` | `pkg-config --modversion sdl3` | [19](../19-companion-tools/README.md) |
| `libmpv` | C: embedded player | `libmpv-dev` | `pkg-config --modversion mpv` | [19](../19-companion-tools/README.md) |
| `libVLC` | C: embedded player | `libvlc-dev` | `pkg-config --modversion libvlc` | [14](../14-libvlc-api/README.md) |
| `Qt Multimedia` | C++: audio and video in Qt | `qt6-multimedia-dev` | `QT_MEDIA_BACKEND=ffmpeg ./app` | [19](../19-companion-tools/README.md) |
| `Live555` | C++: RTSP (*not in Debian 13; build from source*) | – | `live555MediaServer` | [19](../19-companion-tools/README.md) |
| `PortAudio` | C: portable audio | `portaudio19-dev` | `pkg-config --modversion portaudio-2.0` | [19](../19-companion-tools/README.md) |
| `miniaudio` | C: single-header audio | `libminiaudio-dev` | `#include <miniaudio.h>` | [19](../19-companion-tools/README.md) |
| `RtAudio` | C++: portable audio | `librtaudio-dev` | `pkg-config --modversion rtaudio` | [19](../19-companion-tools/README.md) |
| `RtMidi` | C++: portable MIDI | `librtmidi-dev` | `pkg-config --modversion rtmidi` | [19](../19-companion-tools/README.md) |
| `libdrm` | C: DRM/KMS | `libdrm-dev` | `pkg-config --modversion libdrm` | [23](../23-video-device-enumeration/README.md) |
| `libva` | C: VA-API | `libva-dev` | `pkg-config --modversion libva` | [24](../24-hardware-acceleration-discovery/README.md) |
| `libvpl` | C: Intel oneVPL | `libvpl-dev` | `pkg-config --modversion vpl` | [24](../24-hardware-acceleration-discovery/README.md) |
| `EGL` | C: contexts and image import | `libegl-dev` | `pkg-config --modversion egl` | [28](../28-zero-copy-and-memory-management/README.md) |
| `GBM` | C: GPU buffer allocation | `libgbm-dev` | `pkg-config --modversion gbm` | [28](../28-zero-copy-and-memory-management/README.md) |
| `Vulkan` | C: graphics, compute, video | `libvulkan-dev` | `pkg-config --modversion vulkan` | [24](../24-hardware-acceleration-discovery/README.md) |
| `CUDA` | C++: NVIDIA compute (*non-free*) | `nvidia-cuda-toolkit` | `nvcc --version` | [24](../24-hardware-acceleration-discovery/README.md) |
| `OpenMAX IL` | C: old embedded codec API (*obsolete; use V4L2 M2M; removed from GStreamer 1.24*) | – | `gst-inspect-1.0 v4l2codecs` | [24](../24-hardware-acceleration-discovery/README.md) |

### Python packages

| Tool | Function | Debian package | Useful command | Ch. |
|---|---|---|---|:-:|
| `PyGObject` | GStreamer and GObject | `python3-gi` | `python3 -c "import gi"` | [16](../16-language-bindings/README.md) |
| `PyAV` | FFmpeg libraries; module av | `python3-av` | `python3 -c "import av"` | [16](../16-language-bindings/README.md) |
| `ffmpeg-python` | Builds ffmpeg command lines (*no release since 2019*) | – | `pip install ffmpeg-python` | [16](../16-language-bindings/README.md) |
| `opencv-python` | OpenCV | `python3-opencv` | `python3 -c "import cv2"` | [19](../19-companion-tools/README.md) |
| `sounddevice` | PortAudio with NumPy | – | `pip install sounddevice` | [19](../19-companion-tools/README.md) |
| `soundfile` | libsndfile | `python3-soundfile` | `python3 -c "import soundfile"` | [19](../19-companion-tools/README.md) |
| `PyAudio` | PortAudio | `python3-pyaudio` | `python3 -c "import pyaudio"` | [19](../19-companion-tools/README.md) |
| `python-v4l2` | V4L2 ctypes; many forks (*obsolete; use linuxpy*) | – | `pip install linuxpy` | [16](../16-language-bindings/README.md) |
| `mediapipe` | Vision models by Google | – | `pip install mediapipe` | [19](../19-companion-tools/README.md) |

<!-- /toolcheck -->

## Indispensable tools by domain

Start with these. They answer most questions, and all of them are free software.

| Domain | First tools | Question answered |
|---|---|---|
| Hardware | `lspci -nnk`, `lsusb -t`, `udevadm info` | Is the device visible, and which driver owns it? |
| Kernel | `dmesg`, `journalctl -k`, `modinfo` | Did the driver start? Which error did it report? |
| Cameras | `v4l2-ctl --all`, `media-ctl -p`, `v4l2-compliance` | Which formats and controls exist? Is the driver correct? |
| Sound cards | `aplay -l`, `/proc/asound`, `alsamixer` | Is the PCM present, open, and not muted? |
| Sound server | `wpctl status`, `pw-top`, `pw-dump` | Which stream goes where, at which rate? |
| GPU | `vainfo`, `nvidia-smi`, `vulkaninfo --summary`, `drm_info` | Which codecs are accelerated? |
| Files | `ffprobe`, `mediainfo` | What does the file really contain? |
| Pipelines | `gst-inspect-1.0`, `GST_DEBUG`, `ffmpeg -loglevel debug` | What was negotiated? |
| Network | `tcpdump`, `tshark`, `ss`, `tc` | Are packets lost, late, or blocked? |
| Performance | `perf`, `intel_gpu_top`, `nvtop`, `trace-cmd` | Where does the time go? |
| Crash | `gdb`, `coredumpctl`, `strace`, `valgrind` | Which call failed? |

## Install the tools

### Debian and Ubuntu

```bash
sudo apt install ffmpeg mediainfo mkvtoolnix mpv vlc sox v4l-utils alsa-utils \
    pipewire-bin wireplumber gstreamer1.0-tools gstreamer1.0-plugins-{base,good,bad,ugly} \
    gstreamer1.0-libav gstreamer1.0-vaapi \
    pciutils usbutils hwinfo lshw inxi vainfo vdpauinfo vulkan-tools clinfo drm-info \
    strace gdb valgrind linux-perf trace-cmd bpftrace tcpdump tshark iperf3 mtr-tiny
```

On Ubuntu, `perf` is in `linux-tools-generic`.

### Fedora

Fedora ships `ffmpeg-free`, without the patented codecs. The complete FFmpeg and some GStreamer plug-ins are in RPM Fusion.

```bash
sudo dnf install ffmpeg-free mediainfo mkvtoolnix mpv sox v4l-utils alsa-utils \
    pipewire-utils wireplumber gstreamer1-plugins-{base-tools,good,bad-free} \
    pciutils usbutils hwinfo lshw inxi libva-utils vdpauinfo \
    vulkan-tools clinfo drm_info strace gdb valgrind \
    perf trace-cmd bpftrace tcpdump wireshark-cli iperf3 mtr
F=https://mirrors.rpmfusion.org/free/fedora
sudo dnf install $F/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
sudo dnf swap ffmpeg-free ffmpeg --allowerasing          # the complete version
```

### Arch Linux

```bash
sudo pacman -S ffmpeg mediainfo mkvtoolnix-cli mpv vlc sox v4l-utils alsa-utils \
    pipewire wireplumber gstreamer gst-plugins-{base,good,bad,ugly} gst-libav \
    pciutils usbutils hwinfo lshw inxi libva-utils vdpauinfo \
    vulkan-tools clinfo drm_info strace gdb valgrind \
    perf trace-cmd bpftrace tcpdump wireshark-cli iperf3 mtr
```

The prefix `aur:` in the tables names a package of the Arch User Repository. Read its `PKGBUILD` before you build it. The Fedora and Arch commands were checked against the package lists, not run.

## The diagnostic architecture

A multimedia problem belongs to one of four levels. Each level has its own tools, and each level can be correct only if the level below it is correct.

```mermaid
---
title: Four levels of discovery, and the tools of each level
---
flowchart TB
  A1["4 - Application: ffmpeg, gst-launch-1.0, VLC, browser"]:::user
  M1["3 - Media: PipeWire, libcamera, VA-API, NVDEC, Vulkan"]:::user
  K1["2 - Kernel: V4L2, Media Controller, ALSA, DRM, DMA-BUF"]:::kernel
  H1["1 - Hardware: PCIe, USB, I2C, CSI-2, HDMI"]:::hw
  A2["strace, gdb, GST_DEBUG, -loglevel"]:::sec
  M2["pw-top, cam, vainfo, vulkaninfo"]:::sec
  K2["v4l2-ctl, media-ctl, aplay, drm_info, ftrace"]:::sec
  H2["lspci, lsusb, udevadm, edid-decode"]:::sec
  A1 --> M1
  M1 --> K1
  K1 --> H1
  A2 -.-> A1
  M2 -.-> M1
  K2 -.-> K1
  H2 -.-> H1
```

| Level | Question | First command | If it fails |
|---|---|---|---|
| 1. Hardware | Does the bus see the device? | `lspci -nnk`, `lsusb -t` | Cable, power, BIOS setting, defective device |
| 2. Kernel | Is a driver bound, and is there a node in `/dev`? | `dmesg`, `v4l2-ctl --list-devices` | Missing module or firmware, permissions |
| 3. Media | Does the library list the device or codec? | `wpctl status`, `vainfo`, `cam -l` | Missing user-space driver, container without the device |
| 4. Application | Does the program negotiate the wanted format? | `GST_DEBUG=3`, `ffmpeg -v verbose` | Wrong caps, option, or plug-in |

Go from the bottom to the top when a device is missing, and from the top to the bottom when it works badly. [Chapter 21](../21-linux-hardware-discovery/README.md) develops the first two levels, [Chapter 38](../38-troubleshooting/README.md) gives the decision trees.

<!-- area-commands -->

## Commands by task

The inventory shows one command for each tool. These tables start from the task.

### Acceleration

| Task | Command |
|---|---|
| GPUs and drivers | `lspci -nnk -d ::0300; lspci -nnk -d ::0302` |
| VA-API capabilities | `vainfo --display drm --device /dev/dri/renderD128` |
| NVIDIA engine load | `nvidia-smi dmon -s u` |
| Intel engine load | `sudo intel_gpu_top -d drm:/dev/dri/card1` |
| All GPUs | `nvtop` |
| Verify hardware decoding | `ffmpeg -v verbose -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -f null -` |
| Zero-copy transcode, VA-API | `ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -c:v h264_vaapi -b:v 5M out.mp4` |
| Zero-copy transcode, NVIDIA | `ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -c:v h264_nvenc -b:v 5M out.mp4` |
| Time and memory of a command | `ffmpeg -benchmark -i in.mp4 -f null -` |
| Shared buffers | `sudo cat /sys/kernel/debug/dma_buf/bufinfo` |
| Scheduling latency | `sudo cyclictest -q -m -p 80 -i 1000 -t 1 -D 10` |
| Capability matrix | `python3 tools/capability-detector/capdetect.py -o out` |

### Hardware discovery

| Command | Purpose |
|---|---|
| `lspci -nnk` | PCI devices with IDs, driver, and candidate modules |
| `lsusb -t` | USB tree with class, driver, and speed |
| `readlink -f /sys/class/video4linux/video0` | Physical path of a node |
| `udevadm info -q property -n /dev/video0` | udev properties: serial, path, capabilities |
| `udevadm monitor --property --subsystem-match=sound` | Live device events |
| `getfacl -p /dev/video0` | Real permissions of a node |
| `fuser -v /dev/video* /dev/snd/*` | Processes that use a device |
| `cat /proc/asound/cards /proc/asound/card*/stream0` | Sound cards and the formats of USB cards |
| `aplay -l; arecord -l` | ALSA hardware devices |
| `amixer -c 0 contents` | Controls and jacks of a card |
| `wpctl status` | Devices, sinks, sources, and streams of PipeWire |
| `pw-dump` with `jq` | Any information about the PipeWire graph |
| `pactl -f json list sources` | Sources with the PulseAudio protocol |
| `v4l2-ctl --list-devices` | V4L2 nodes grouped by device |
| `v4l2-ctl -d 0 --list-formats-ext` | Formats, sizes, and rates |
| `v4l2-ctl -d 0 --list-ctrls-menus` | Controls |
| `media-ctl -d /dev/media0 -p` | Topology of a camera |
| `cam -l` | libcamera cameras |
| `gst-device-monitor-1.0 -i` | Devices of all the GStreamer providers |
| `echo 1-1 > /sys/bus/usb/drivers/usb/unbind` | Simulate a USB removal (root) |
| `strace -f -y -e trace=openat,ioctl APP` | Failed operations on the devices |

### FFmpeg

| Task | Command |
|---|---|
| Remux | `ffmpeg -i in.mp4 -map 0 -c copy out.mkv` |
| Compatible MP4 | `ffmpeg -i in.mov -c:v libx264 -crf 21 -preset slow -pix_fmt yuv420p -c:a aac -movflags +faststart out.mp4` |
| Exact cut | `ffmpeg -ss 3 -i in.mp4 -t 2 -c:v libx264 -crf 20 -c:a aac out.mp4` |
| Join equal files | `ffmpeg -f concat -safe 0 -i list.txt -c copy out.mp4` |
| One picture | `ffmpeg -ss 12.5 -i in.mp4 -frames:v 1 -update 1 shot.png` |
| Extract the sound | `ffmpeg -i in.mp4 -vn -c:a copy out.m4a` |
| Describe in JSON | `ffprobe -v error -show_format -show_streams -of json in.mp4` |
| Count frames | `ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 in.mp4` |
| Check a file | `ffmpeg -v error -i in.mp4 -f null -` |
| Compare content | `ffmpeg -v error -i in.mp4 -map 0:v -f streamhash -hash md5 -` |
| Options of a component | `ffmpeg -h encoder=libx264` |
| Draw the process | `ffmpeg -i in.mp4 -print_graphs_file g.html -print_graphs_format mermaidhtml out.mkv` |
| VA-API transcoding | `ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720 -c:v h264_vaapi -b:v 4M out.mp4` |
| NVIDIA transcoding | `ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v h264_nvenc -b:v 4M out.mp4` |

### VLC and integration

| Task | Command |
|---|---|
| Play and leave | `cvlc --play-and-exit FILE` |
| List of the modules, options of one | `vlc --list`, `vlc -p avcodec --advanced` |
| Change the container | `cvlc in.mp4 --sout '#std{access=file,mux=ts,dst=out.ts}' vlc://quit` |
| Serve over HTTP | `cvlc in.mp4 --sout '#std{access=http,mux=ts,dst=:8080/live}'` |
| RTSP server (UDP) | `cvlc in.mp4 --sout '#rtp{sdp=rtsp://:8554/live}'` |
| One snapshot each 25 frames | `cvlc in.mp4 --vout=vdummy --aout=adummy --video-filter=scene --scene-ratio=25 --scene-path=DIR vlc://quit` |
| Low network latency | `vlc --network-caching=200 URL` |
| Remote control | `cvlc -I oldrc --rc-fake-tty --rc-host 127.0.0.1:4212 FILE` |
| Hardware decoding without display | `cvlc --avcodec-hw=vaapi_drm --vout=yuv --yuv-file=/dev/null FILE` |
| Is the GPU used? | `cvlc -vv FILE`, then search for `for hardware decoding` |
| Play an RTP stream with its SDP | `ffplay -protocol_whitelist file,udp,rtp -i cam.sdp` |
| RTSP over TCP | `ffplay -rtsp_transport tcp rtsp://HOST/PATH` |
| SRT listener, 200 ms | `ffmpeg -re -i in.mp4 -c copy -f mpegts 'srt://:9000?mode=listener&latency=200000'` |
| WHIP (FFmpeg 8+) | `ffmpeg -re -i in.mp4 -c:v libx264 -tune zerolatency -c:a libopus -f whip URL` |
| GStreamer to FFmpeg | `gst-launch-1.0 -q ... ! y4menc ! fdsink fd=1`, piped to `ffmpeg -i - out.mkv` |

<!-- /area-commands -->

## Documentation pointers

| Subject | Where |
|---|---|
| Linux media subsystem, V4L2, Media Controller | [docs.kernel.org/userspace-api/media](https://docs.kernel.org/userspace-api/media/index.html) |
| Kernel sound subsystem | [docs.kernel.org/sound](https://docs.kernel.org/sound/index.html) |
| DRM and KMS, DMA-BUF | [docs.kernel.org/gpu](https://docs.kernel.org/gpu/index.html), [driver-api/dma-buf](https://docs.kernel.org/driver-api/dma-buf.html) |
| Kernel tracing | [docs.kernel.org/trace](https://docs.kernel.org/trace/index.html) |
| ALSA library | [alsa-project.org/alsa-doc/alsa-lib](https://www.alsa-project.org/alsa-doc/alsa-lib/) |
| PipeWire, WirePlumber | [docs.pipewire.org](https://docs.pipewire.org/), [WirePlumber documentation](https://pipewire.pages.freedesktop.org/wireplumber/) |
| libcamera | [libcamera.org](https://libcamera.org/) |
| GStreamer | [gstreamer.freedesktop.org/documentation](https://gstreamer.freedesktop.org/documentation/) |
| FFmpeg | [ffmpeg.org/documentation.html](https://ffmpeg.org/documentation.html) |
| VLC and LibVLC | [videolan.org/developers](https://www.videolan.org/developers/) |
| VA-API | [intel.github.io/libva](https://intel.github.io/libva/) |
| Vulkan Video | [Vulkan specification](https://registry.khronos.org/vulkan/) |
| WebRTC | [W3C WebRTC](https://www.w3.org/TR/webrtc/), [webrtc-stats](https://www.w3.org/TR/webrtc-stats/) |

On the machine itself, `man`, `gst-inspect-1.0 ELEMENT`, `ffmpeg -h full`, and `v4l2-ctl --help-all` describe the version that you really have.

## Summary

- `toolcheck.py` compares this inventory with your machine and prints the install command.
- Work by level: hardware, kernel, media services, application.
- A tool that a web page recommends may be obsolete, renamed, or only an option of another tool: check the table of corrections first.
