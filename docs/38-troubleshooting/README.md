# Troubleshooting

This chapter has 36 problems, each in the same form: nine fields, from the symptom to the prevention. The commands are explained in [chapter 29](../29-multimedia-introspection/README.md) and [chapter 30](../30-logging-and-tracing/README.md).

## Method

1. *Reproduce* with the shortest command. Replace the source by `testsrc2` or `videotestsrc`, and the output by `null` or `fakesink`. The half that still fails contains the problem.
2. *Go down* one layer: from the application to the framework tool, then to `v4l2-ctl`, `aplay`, or `vainfo`.
3. *Read the first error*, not the last.
4. *Change one thing*, and predict the result before you run the command.
5. *Verify* that the correction is the reason: remove it, and the problem must return.

The commands of the scenarios are read-only, except in the field "Corrective actions". Commands marked "(root)" need privileges.

## From the message to the scenario

| Message or sign | Scenario |
|---|---|
| `Permission denied` | 35, 10 |
| `Device or resource busy` | 36 |
| `No such device` | 30, 10 |
| `No space left on device`, with a camera | 12 |
| `Inappropriate ioctl for device` | wrong node: 9 |
| `Direct firmware load ... failed with error -2` | 32 |
| `probe ... failed with error` | 31 |
| `underrun!!!`, `EPIPE` in ALSA | 8 |
| `not-negotiated`, `could not link` | 34, 22 |
| `Cannot load libcuda.so.1` | 17 |
| `No VA display found` | 16 |
| `Error while opening encoder` | 18, 33 |
| `hwaccel initialisation returned error` | 20 |
| `No free surfaces` | 24 |
| `A lot of buffers are being dropped` | 26 |
| `max delay reached`, `RTP: missed` | 29 |
| `Non-monotonic DTS` | 27 |

## Audio capture and playback

```mermaid
---
title: No sound, or no microphone
---
flowchart TB
  A{"Card in /proc/asound/cards?"} -->|no| A1["1, 31, 32: hardware, driver, firmware"]:::bad
  A -->|yes| B{"PCM in aplay -l or arecord -l?"}
  B -->|no| B1["3: codec, topology"]:::bad
  B -->|yes| C{"Node in wpctl status?"}
  C -->|no| C1["2, 4, 5: profile, session manager"]:::bad
  C -->|yes| D{"Link in pw-link -l?"}
  D -->|no| D1["6: routing"]:::bad
  D -->|yes| E{"ERR increases in pw-top?"}
  E -->|yes| E1["8: xruns"]:::bad
  E -->|no| F["7: signal, clocks, or volume"]:::good
```

### Scenario 1: Microphone not detected

| Field | Content |
|---|---|
| **Symptoms** | No capture device in `arecord -l`, nothing in the sound settings. |
| **Possible causes** | Cable or port; codec without driver; digital microphone behind the DSP (SOF) without firmware; disabled in the BIOS. |
| **Diagnostic commands** | `lsusb`, `lspci -nnk -d ::0403`, `cat /proc/asound/cards`, `journalctl -k -b -g snd` |
| **Expected output** | `Kernel driver in use: snd_hda_intel` or `sof-audio-pci-*`; one `card N` line. |
| **Interpretation** | Absent from the bus: hardware or BIOS. On the bus without driver: module. Card present, no capture: see scenario 3. |
| **Root-cause investigation** | Laptops with internal digital microphones need SOF firmware: search `sof` and `firmware` in the log. |
| **Corrective actions** | Install `firmware-sof-signed`; enable the device in the BIOS; try another port. |
| **Verification** | `arecord -l` shows the device after a reboot. |
| **Prevention** | Keep an `mmdiag audio-only` report of the working system. |

### Scenario 2: USB microphone detected but unavailable

| Field | Content |
|---|---|
| **Symptoms** | `lsusb` shows it, applications do not. |
| **Possible causes** | `snd-usb-audio` not bound; interface claimed by a program through libusb; profile `off`; USB power. |
| **Diagnostic commands** | `lsusb -t`, `cat /proc/asound/card*/stream0`, `wpctl status`, `pactl list cards short` |
| **Expected output** | `Driver=snd-usb-audio`; a `Capture:` section with formats. |
| **Interpretation** | `Driver=[none]` or `usbfs`: the kernel does not own it. Stream present but no source: profile or session manager. |
| **Root-cause investigation** | `udevadm monitor -k -u` while you plug it: do the `sound` events arrive? |
| **Corrective actions** | Stop the program that claims it; `pactl set-card-profile CARD PROFILE`; use a powered hub. |
| **Verification** | The source appears in `wpctl status`. |
| **Prevention** | Avoid passive hubs; do not blacklist `snd-usb-audio` globally. |

### Scenario 3: Audio card present but no ALSA PCM

| Field | Content |
|---|---|
| **Symptoms** | `/proc/asound/cards` lists the card, `aplay -l` or `arecord -l` does not. |
| **Possible causes** | Card with controls only; codec not detected on the HDA link; missing topology file (SOF); HDMI without monitor. |
| **Diagnostic commands** | `cat /proc/asound/pcm`, `ls /proc/asound/card0`, `journalctl -k -b -g hda` |
| **Expected output** | `00-00: ALC257 Analog : playback 1 : capture 1` |
| **Interpretation** | No `pcm` line: the driver registered a card but no stream. |
| **Root-cause investigation** | `no codecs found` means that the link does not answer; `failed to load topology` names a file. |
| **Corrective actions** | Install the topology and the UCM files (`alsa-ucm-conf`); update the kernel; test the parameter `model=` or `dsp_driver=`. |
| **Verification** | `aplay -l`, then a short test tone at low volume. |
| **Prevention** | Test new hardware with a live system before you buy it in quantity. |

### Scenario 4: PipeWire does not expose a microphone

| Field | Content |
|---|---|
| **Symptoms** | `arecord -l` lists it, `wpctl status` has no source. |
| **Possible causes** | Profile without input; device already open by another program; WirePlumber stopped; node disabled by a rule; suspended session. |
| **Diagnostic commands** | `wpctl status`, `pw-dump`, `pactl list cards`, `systemctl --user status wireplumber`, `fuser -v /dev/snd/*` |
| **Expected output** | The device with an active profile that contains `input`. |
| **Interpretation** | Device but no node: profile. No device: WirePlumber did not open the card. |
| **Root-cause investigation** | `journalctl --user -u wireplumber -b`; read the rules in `~/.config/wireplumber`. |
| **Corrective actions** | `wpctl set-profile ID N`; close the program that uses `hw:`; `systemctl --user restart wireplumber`. |
| **Verification** | `wpctl status` shows the source; its meter moves in the sound settings. |
| **Prevention** | Do not open `hw:` devices in applications of the desktop. |

### Scenario 5: Bluetooth headset not available

| Field | Content |
|---|---|
| **Symptoms** | Paired but no sound, or music without microphone. |
| **Possible causes** | Profile A2DP has no microphone; codec plug-in absent; headset connected to another device; radio blocked. |
| **Diagnostic commands** | `bluetoothctl info MAC`, `rfkill list`, `pactl list cards`, `journalctl -b -u bluetooth` |
| **Expected output** | `Connected: yes`; card `bluez_card.*` with profiles `a2dp-sink` and `headset-head-unit`. |
| **Interpretation** | Connected without a `bluez_card`: the audio service has no Bluetooth support. |
| **Root-cause investigation** | `Protocol not available` in the log of `bluetoothd`: no program registered the audio endpoints. |
| **Corrective actions** | Install `libspa-0.2-bluetooth`; restart WirePlumber; choose the profile `headset-head-unit` for calls. |
| **Verification** | `wpctl status` lists the sink and, in headset mode, the source. |
| **Prevention** | For calls, prefer LE Audio or a USB dongle: HFP has a low quality and a high latency. |

### Scenario 6: Wrong audio routing

| Field | Content |
|---|---|
| **Symptoms** | The sound comes from the wrong output, or the application records the wrong source. |
| **Possible causes** | Default device changed at hotplug; stream with a saved target; monitor of a sink selected as a source. |
| **Diagnostic commands** | `wpctl status`, `pw-link -l`, `pw-metadata`, `pactl list sink-inputs` |
| **Expected output** | `*` before the default device; links from the stream to the expected node. |
| **Interpretation** | The link tells the truth, not the settings window. |
| **Root-cause investigation** | Compare `target.object` of the stream with the default; look at the priorities `priority.session`. |
| **Corrective actions** | `wpctl set-default ID`; move the stream with `pactl move-sink-input`; delete the state in `~/.local/state/wireplumber`. |
| **Verification** | `mmviz.py pipewire` shows the expected path. |
| **Prevention** | Select devices by `node.name`, never by number. |

### Scenario 7: Audio crackling

| Field | Content |
|---|---|
| **Symptoms** | Clicks at irregular intervals, without error message. |
| **Possible causes** | Small quantum; CPU frequency changes; two clocks without resampling; clipping; USB errors. |
| **Diagnostic commands** | `pw-top`, `journalctl -k -b -g usb`, `cat /proc/interrupts`, `perf sched latency` |
| **Expected output** | `ERR` stays constant; `B/Q` below 0.5. |
| **Interpretation** | `ERR` increases: xruns, see 8. `ERR` constant: look at the signal: level, resampling, cable. |
| **Root-cause investigation** | Record the monitor of the sink: if the file is clean, the problem is after PipeWire. |
| **Corrective actions** | Increase `clock.min-quantum`; use one clock; reduce the gain. |
| **Verification** | Ten minutes with load and a constant `ERR`. |
| **Prevention** | Give a real-time priority through `rtkit` or `pam_limits`; leave a margin of 50 % of the cycle. |

### Scenario 8: Audio underruns

| Field | Content |
|---|---|
| **Symptoms** | `underrun!!!`, `XRUN`, `EPIPE`, regular holes in the sound. |
| **Possible causes** | Producer too slow; thread without priority; long interrupt; virtual machine; blocking call in the audio callback. |
| **Diagnostic commands** | `cat /proc/asound/card*/pcm*p/sub0/status`, `sched-delay.bt`, `alsa-pcm.bt`, `pw-top` |
| **Expected output** | State `RUNNING`; `avail` far from the buffer size. |
| **Interpretation** | Maximum scheduling delay above the buffer duration: scheduler. Below: the application is slow. |
| **Root-cause investigation** | `sched-delay.bt` names the program that was running at that moment. |
| **Corrective actions** | Larger buffer; `SCHED_FIFO` or `rtkit`; no lock, no allocation, no file access in the callback. |
| **Verification** | No new xrun during one hour under the usual load. |
| **Prevention** | Monitor the number of xruns as a metric. |

## Cameras and capture

```mermaid
---
title: No picture from a camera
---
flowchart TB
  A{"In lsusb, or on the I2C bus?"} -->|no| A1["9: cable, port, shutter"]:::bad
  A -->|yes| B{"In v4l2-ctl --list-devices?"}
  B -->|no| B1["9, 13: driver, or libcamera only"]:::bad
  B -->|yes| C{"Does open work for this user?"}
  C -->|no| C1["10, 35, 36: access"]:::bad
  C -->|yes| D{"Does v4l2-ctl --stream-mmap work?"}
  D -->|"ENOSPC"| D1["12: bandwidth"]:::bad
  D -->|"EPIPE or timeout"| D2["13, 14: graph, sensor"]:::bad
  D -->|yes| E["11: format asked by the application"]:::good
```

### Scenario 9: Camera not detected

| Field | Content |
|---|---|
| **Symptoms** | No `/dev/video*`, or no new node after the connection. |
| **Possible causes** | Cable, USB port, privacy shutter or key; MIPI camera that needs libcamera; driver absent. |
| **Diagnostic commands** | `lsusb`, `v4l2-ctl --list-devices`, `cam -l`, `journalctl -k -b -g uvc` |
| **Expected output** | `uvcvideo: Found UVC 1.00 device`, or a camera in `cam -l`. |
| **Interpretation** | Absent from `lsusb`: hardware. Present in `cam -l` only: MIPI camera, the application must use libcamera or PipeWire. |
| **Root-cause investigation** | `/sys/kernel/debug/devices_deferred` for an embedded sensor; ACPI for a laptop. |
| **Corrective actions** | Another port; install the driver or `libcamera-ipa`; use `libcamerasrc` or `pipewiresrc`. |
| **Verification** | `v4l2-ctl --list-devices` or `cam -l` lists it. |
| **Prevention** | Check the support of the sensor before the purchase of a laptop with IPU6. |

### Scenario 10: V4L2 device inaccessible

| Field | Content |
|---|---|
| **Symptoms** | The node exists, `open()` fails. |
| **Possible causes** | Permission; exclusive driver; sandbox; node of a removed device. |
| **Diagnostic commands** | `ls -l /dev/video*`, `getfacl /dev/video0`, `fuser -v /dev/video0`, `strace -e openat COMMAND` |
| **Expected output** | `user:USER:rw-` in the ACL. |
| **Interpretation** | `EACCES`: permission. `EBUSY`: other program. `ENODEV`: device removed. |
| **Root-cause investigation** | In a container, compare the group number of the host with `id` in the container. |
| **Corrective actions** | `usermod -aG video USER` for a service; `--device` and `--group-add` for Docker; the portal for Flatpak. |
| **Verification** | `v4l2-ctl -d /dev/video0 -D` answers as this user. |
| **Prevention** | Write a udev rule with `TAG+="uaccess"`, not `MODE="0666"`. |

### Scenario 11: Camera only gives unexpected formats

| Field | Content |
|---|---|
| **Symptoms** | Size, format, or rate different from the request. |
| **Possible causes** | The driver adapts the request; first format of the list used; wrong node; mode shared with another client. |
| **Diagnostic commands** | `v4l2-ctl --list-formats-ext`, `v4l2-ctl -V -P`, `strace -e trace=ioctl` |
| **Expected output** | The triple format, size, rate exists in the list. |
| **Interpretation** | `S_FMT` returns success with other values: this is normal in V4L2. |
| **Root-cause investigation** | Look at the answer of `S_FMT` and `S_PARM`, after `=>` in strace. |
| **Corrective actions** | Request the three values: `-input_format mjpeg -video_size -framerate`, or a complete caps filter. |
| **Verification** | `v4l2-ctl --stream-mmap` prints the expected rate. |
| **Prevention** | In code, read the structure again after `VIDIOC_S_FMT`. |

### Scenario 12: Camera bandwidth insufficient

| Field | Content |
|---|---|
| **Symptoms** | `No space left on device` at the start; the second camera fails; low rate. |
| **Possible causes** | Raw format on USB 2; two cameras on one controller; hub; camera reserves the maximum. |
| **Diagnostic commands** | `lsusb -t`, `v4l2-ctl --list-formats-ext`, `cat /sys/kernel/debug/usb/devices` (root) |
| **Expected output** | `5000M` for a USB 3 camera; the sum of the rates below the bus. |
| **Interpretation** | 1280x720 YUYV at 30 fps = 442 Mbit/s: more than USB 2 can carry (about 350). |
| **Root-cause investigation** | `ENOSPC` from `VIDIOC_STREAMON`: the isochronous reservation is refused. |
| **Corrective actions** | MJPEG or H.264; smaller size; another controller, not another port of the same hub. |
| **Verification** | All the cameras stream together during ten minutes. |
| **Prevention** | Compute the raw rate before you choose the hardware: width × height × bits × rate. |

### Scenario 13: Media Controller graph incomplete

| Field | Content |
|---|---|
| **Symptoms** | No path from the sensor to the video node; sensor absent. |
| **Possible causes** | Sensor driver not loaded; probe deferred; link disabled; wrong Device Tree endpoint. |
| **Diagnostic commands** | `media-ctl -p`, `cat /sys/kernel/debug/devices_deferred`, `mmviz.py media` |
| **Expected output** | Entities from the sensor to `/dev/video*`, links `[ENABLED]`. |
| **Interpretation** | Sensor absent: its probe did not succeed. All entities but no solid path: configuration. |
| **Root-cause investigation** | `probe deferral`: look for the clock, regulator, or I2C address that is missing. |
| **Corrective actions** | `media-ctl -l` to enable a link; correct the overlay; or let libcamera configure the graph. |
| **Verification** | `media-ctl -p` shows a continuous path, with equal formats at both ends. |
| **Prevention** | Save the graph of the working board in the repository of the product. |

### Scenario 14: Camera capture fails

| Field | Content |
|---|---|
| **Symptoms** | The program starts, then no picture: `select timeout`, `EPIPE`, `EIO`. |
| **Possible causes** | Formats of the pads differ; sensor without power; damaged cable; no signal on HDMI. |
| **Diagnostic commands** | `v4l2-ctl --stream-mmap --stream-count=10`, `v4l2-ctl --query-dv-timings`, `v4l2-latency.bt`, `dmesg` |
| **Expected output** | `<<<<` characters and a rate. |
| **Interpretation** | Works with `v4l2-ctl`: the fault is in the application. Fails too: driver or hardware. |
| **Root-cause investigation** | `EPIPE` from `STREAMON`: compare the formats on each link. No `vb2_buf_done` event: the hardware gives nothing. |
| **Corrective actions** | Set the same format on all the pads; set the DV timings; replace the cable; `quirks=` of uvcvideo. |
| **Verification** | 100 pictures without error. |
| **Prevention** | Handle a timeout of `poll()` in the application, and restart the stream. |

## GPU and codecs

```mermaid
---
title: The video is processed in software
---
flowchart TB
  A{"Is there a render node?"} -->|no| A1["15: driver of the GPU"]:::bad
  A -->|yes| B{"vainfo or nvidia-smi answers?"}
  B -->|no| B1["16, 17: library, permission"]:::bad
  B -->|yes| C{"Is the profile in the list?"}
  C -->|no| C1["33: change the format, or accept software"]:::bad
  C -->|yes| D{"Does a synthetic encode work?"}
  D -->|no| D1["18: versions, sessions"]:::bad
  D -->|yes| E["19, 20, 21: choice made by the framework"]:::good
```

### Scenario 15: GPU driver not loaded

| Field | Content |
|---|---|
| **Symptoms** | No `/dev/dri/renderD*`, `llvmpipe` in `glxinfo -B`. |
| **Possible causes** | Module blacklisted; kernel too old for the chip; Secure Boot refuses an unsigned module; DKMS failed. |
| **Diagnostic commands** | `lspci -nnk -d ::0300`, `ls -l /dev/dri`, `dkms status`, `mokutil --sb-state`, `journalctl -k -b` |
| **Expected output** | `Kernel driver in use: i915`, `amdgpu`, `xe`, or `nvidia`. |
| **Interpretation** | Candidates but no driver in use: the load failed. No candidate: kernel too old. |
| **Root-cause investigation** | `Key was rejected by service`: signature. `Unknown symbol`: module built for another kernel. |
| **Corrective actions** | Enroll the key (MOK); rebuild with DKMS; install a newer kernel and firmware. |
| **Verification** | `ls /dev/dri` and `vulkaninfo --summary`. |
| **Prevention** | Install the kernel headers with each kernel; keep the previous kernel in the boot menu. |

### Scenario 16: VA-API unavailable

| Field | Content |
|---|---|
| **Symptoms** | `vaInitialize failed`, `No VA display found`, `unknown libva error`. |
| **Possible causes** | Driver package absent; wrong `LIBVA_DRIVER_NAME`; wrong render node; permission; NVIDIA card. |
| **Diagnostic commands** | `vainfo --display drm --device /dev/dri/renderD128`, `env`, `ls -l /dev/dri`, `id` |
| **Expected output** | `Driver version: Intel iHD driver` and a list of profiles. |
| **Interpretation** | `va_openDriver() returns -1`: the file named one line before is absent. `Permission denied`: group `render`. |
| **Root-cause investigation** | Test each `renderD*`: with two GPUs, 128 is not always the one you expect. |
| **Corrective actions** | Install `intel-media-va-driver` or `mesa-va-drivers`; unset the variable; `usermod -aG render USER`. |
| **Verification** | An encoding with `h264_vaapi`, not only `vainfo`. |
| **Prevention** | Select the node by its PCI path: `/dev/dri/by-path/`. |

### Scenario 17: NVIDIA hardware decoding unavailable

| Field | Content |
|---|---|
| **Symptoms** | `Cannot load libnvcuvid.so.1`, `Cannot load libcuda.so.1`, `no CUDA-capable device`. |
| **Possible causes** | Driver absent; module and library versions different; container without NVIDIA runtime; `libnvidia-decode` absent. |
| **Diagnostic commands** | `nvidia-smi`, `cat /proc/driver/nvidia/version`, `ldconfig -p`, `ffmpeg -hwaccel cuda ...` |
| **Expected output** | `nvidia-smi` shows the driver version, equal to that of the module. |
| **Interpretation** | `Driver/library version mismatch`: updated without reboot. Library absent: package or container. |
| **Root-cause investigation** | In a container, look for `NVIDIA_DRIVER_CAPABILITIES`: it must contain `video`. |
| **Corrective actions** | Reboot or reload the modules; install the decode package; `--gpus all -e NVIDIA_DRIVER_CAPABILITIES=all`. |
| **Verification** | `nvidia-smi dmon -s u`: the column `dec` moves. |
| **Prevention** | Block automatic updates of the driver on servers. |

### Scenario 18: Hardware encoder unavailable

| Field | Content |
|---|---|
| **Symptoms** | `No capable devices found`, `minimum required Nvidia driver`, `No usable encoding profile found`. |
| **Possible causes** | Codec absent from the chip; session limit; FFmpeg built with newer headers than the driver; low-power entry point. |
| **Diagnostic commands** | `mmdiag acceleration-only`, `ffmpeg -h encoder=NAME`, `vainfo`, `nvidia-smi` |
| **Expected output** | `VAEntrypointEncSlice` or `EncSliceLP` for the profile. |
| **Interpretation** | "Compiled in" is not "available": only a test encoding decides. |
| **Root-cause investigation** | Real case: headers 13.1 with driver 580 gave `Required: 13.1 Found: 13.0`; a build with headers 13.0 works. |
| **Corrective actions** | Use a codec of this generation; align headers and driver; `-low_power 1`; fewer sessions. |
| **Verification** | One second of `testsrc2` encoded without error. |
| **Prevention** | Test at the installation, and keep a software fallback that writes a warning. |

### Scenario 19: GStreamer chooses a software decoder

| Field | Content |
|---|---|
| **Symptoms** | `avdec_h264` in the graph, high CPU load. |
| **Possible causes** | Plug-in absent; rank too low; caps not accepted (profile, 4:4:4, 10 bits); GPU not accessible. |
| **Diagnostic commands** | `gst-inspect-1.0 vah264dec`, `GST_DEBUG=decodebin*:5,GST_ELEMENT_FACTORY:4`, DOT graph |
| **Expected output** | `vah264dec` or `nvh264dec` in the graph. |
| **Interpretation** | Element absent: driver or permission at the scan. Present but unused: rank or caps. |
| **Root-cause investigation** | Force the element: the negotiation error then tells the reason. |
| **Corrective actions** | `GST_PLUGIN_FEATURE_RANK=vah264dec:MAX`; delete the registry cache; install the plug-in. |
| **Verification** | The graph contains the element, and the video engine works (`intel_gpu_top`). |
| **Prevention** | Log the name of the chosen decoder at the start of the application. |

### Scenario 20: FFmpeg falls back to software decoding

| Field | Content |
|---|---|
| **Symptoms** | The command works with `-hwaccel`, but the CPU is busy. |
| **Possible causes** | `-hwaccel` is a request: FFmpeg continues in software if it fails; unsupported profile; wrong device. |
| **Diagnostic commands** | `ffmpeg -v verbose -hwaccel vaapi -i F -f null -` |
| **Expected output** | `Using auto hwaccel type vaapi`; format `vaapi` at the filters. |
| **Interpretation** | `Failed setup for format vaapi: hwaccel initialisation returned error`: the fallback occurred here. |
| **Root-cause investigation** | Compare the profile (`ffprobe`) with the list of `vainfo`. |
| **Corrective actions** | Add `-hwaccel_output_format vaapi`: a filter then fails clearly if the picture is not on the GPU; name the decoder (`h264_cuvid`). |
| **Verification** | `utime` of `-benchmark` falls; the engine `Video` works. |
| **Prevention** | In scripts, search `hwaccel` in the log and stop on a failure. |

### Scenario 21: VLC does not use hardware acceleration

| Field | Content |
|---|---|
| **Symptoms** | High CPU load, `avcodec` alone in the log. |
| **Possible causes** | Option `--avcodec-hw` disabled; plug-in absent; video output not compatible; codec not supported. |
| **Diagnostic commands** | `vlc -vv FILE`, then search `hw` and `vaapi`; `vlc --list` |
| **Expected output** | `Using ... for hardware decoding`. |
| **Interpretation** | `no hw decoder modules matched`: plug-in or driver. A video filter forces a copy to the CPU. |
| **Root-cause investigation** | Test with `--avcodec-hw=vaapi --vout=gl`; under Wayland, compare with X11. |
| **Corrective actions** | Install `vlc-plugin-base` and the VA driver; remove the filters; VLC 3 has no NVDEC in most distributions. |
| **Verification** | The log line, and `intel_gpu_top`. |
| **Prevention** | See [chapter 27](../27-vlc-hardware-acceleration/README.md) for the matrix of versions. |

## Memory and performance

```mermaid
---
title: Slow, jerky, or late
---
flowchart TB
  A{"Is the interval regular at the source?"} -->|no| A1["12, 14: camera, USB"]:::bad
  A -->|yes| B{"Is the speed below 1x?"}
  B -->|yes| C{"memcpy or sws_scale in perf?"}
  C -->|yes| C1["22, 23, 25: hidden copies"]:::bad
  C -->|no| C2["26: codec or preset too slow"]:::bad
  B -->|no| D{"Does the delay grow with time?"}
  D -->|yes| D1["27: clocks"]:::bad
  D -->|no| D2["28: buffers"]:::bad
```

### Scenario 22: DMA-BUF negotiation fails

| Field | Content |
|---|---|
| **Symptoms** | `not-negotiated`, black or striped picture, green lines. |
| **Possible causes** | Modifier not accepted; drm-format absent; different GPU; stride or alignment. |
| **Diagnostic commands** | `GST_DEBUG=2,GST_CAPS:5,*dmabuf*:6`, `drm_info`, `wayland-info`, `vulkaninfo` |
| **Expected output** | A common `format:modifier` pair on both sides. |
| **Interpretation** | No common pair: negotiation error. Stripes: import with the wrong modifier or pitch. |
| **Root-cause investigation** | Force `LINEAR` (modifier 0): if the picture is correct, the tiling is the cause. |
| **Corrective actions** | Insert `vapostproc` or `glupload`; choose a common modifier; use one GPU. |
| **Verification** | The caps contain `memory:DMABuf` and the picture is correct. |
| **Prevention** | Always transmit the modifier with the file descriptor; see [chapter 28](../28-zero-copy-and-memory-management/README.md). |

### Scenario 23: Zero-copy pipeline copies frames

| Field | Content |
|---|---|
| **Symptoms** | The caps say DMABuf, the CPU or memory bandwidth is high. |
| **Possible causes** | Element that maps the buffer; pool too small; overlay or caption on the CPU; `swiotlb`. |
| **Diagnostic commands** | `perf record -g`, `perf report`, `cat /sys/kernel/debug/dma_buf/bufinfo`, `perf trace -s` |
| **Expected output** | No `memcpy` near the top of the report. |
| **Interpretation** | `memcpy` in `gst_video_frame_copy` or `sws_scale`: the stack names the element. |
| **Root-cause investigation** | Remove the elements one by one, and measure the CPU time per frame. |
| **Corrective actions** | Replace the CPU filter by a GPU filter; increase `extra-buffers`; use `dmabuf` for `io-mode`. |
| **Verification** | CPU time per frame constant when the resolution doubles. |
| **Prevention** | Measure the copies in the integration tests, not only the picture. |

### Scenario 24: GPU memory exhaustion

| Field | Content |
|---|---|
| **Symptoms** | `CUDA_ERROR_OUT_OF_MEMORY`, `VA_STATUS_ERROR_ALLOCATION_FAILED`, `No free surfaces`. |
| **Possible causes** | Too many sessions; frames never released; pool too small for the look-ahead; 4K textures. |
| **Diagnostic commands** | `nvidia-smi`, `cat /proc/PID/fdinfo/*`, `ffmpeg -extra_hw_frames N` |
| **Expected output** | Memory constant after the start. |
| **Interpretation** | Constant growth: leak. Failure at the start: too many sessions or too large pictures. |
| **Root-cause investigation** | `GST_TRACERS=leaks`; count `av_frame_unref`. `No free surfaces` is a pool, not the global memory. |
| **Corrective actions** | Release the frames; `-extra_hw_frames 16`; fewer B-frames and shorter look-ahead; limit the sessions. |
| **Verification** | 24 hours with a flat curve. |
| **Prevention** | Set a limit of sessions per GPU, with a queue. |

### Scenario 25: High CPU usage during hardware decoding

| Field | Content |
|---|---|
| **Symptoms** | The engine works, but one core or more is busy. |
| **Possible causes** | Copy from the GPU; color conversion on the CPU; software display; busy loop; audio or network. |
| **Diagnostic commands** | `top -H -p PID`, `perf top -p PID`, `ffmpeg -benchmark` |
| **Expected output** | The names of the threads and functions. |
| **Interpretation** | `sws_scale`, `memcpy`: copy. `poll` returning at once: loop. Another thread: not the decoder. |
| **Root-cause investigation** | Send the output to `null` or `fakesink`: if the CPU falls, the display is the cause. |
| **Corrective actions** | Keep the frames on the GPU (`scale_vaapi`, `vapostproc`, `glimagesink`); correct the loop. |
| **Verification** | CPU time per frame below the software decoder by a factor of five or more. |
| **Prevention** | State a CPU budget per stream, and test it. |

### Scenario 26: Video frame drops

| Field | Content |
|---|---|
| **Symptoms** | Jerky picture, `drop=` increases, `A lot of buffers are being dropped`. |
| **Possible causes** | Encoder too slow; late thread; source loses frames; wrong time stamps; display at another rate. |
| **Diagnostic commands** | `ffmpeg -stats`, `v4l2-latency.bt`, `GST_DEBUG=basesink:5`, `fpsdisplaysink` |
| **Expected output** | `speed=1x`, `drop=0`; regular interval at the source. |
| **Interpretation** | Interval irregular at the source: camera or USB. Regular: search downstream. |
| **Root-cause investigation** | Set `sync=false`: if the drops disappear, it is a clock or time stamp problem, not the speed. |
| **Corrective actions** | Faster preset; hardware encoder; queue with `leaky=downstream` for live; lower rate. |
| **Verification** | The count of frames at the output equals the input during ten minutes. |
| **Prevention** | Keep `speed` above 1.5x in the tests. |

### Scenario 27: Audio and video synchronization drift

| Field | Content |
|---|---|
| **Symptoms** | In time at the start, one second late after one hour. |
| **Possible causes** | Two clocks: camera and sound card; variable rate treated as constant; lost audio samples. |
| **Diagnostic commands** | `ffprobe -show_packets`, `ffmpeg -debug_ts`, difference of the PTS at the start and at the end |
| **Expected output** | The difference audio − video stays constant. |
| **Interpretation** | Linear growth: clocks, for example 100 ppm = 0.36 s per hour. Steps: losses. |
| **Root-cause investigation** | Compare the number of samples with the elapsed time: true rate of the card. |
| **Corrective actions** | `-af aresample=async=1`; GStreamer `audiorate`, `slave-method=resample`; use the hardware time stamps. |
| **Verification** | A clap at the start and after one hour: difference below 40 ms. |
| **Prevention** | Never compute a time stamp from a frame counter in live capture. |

## Streaming

### Scenario 28: Excessive streaming latency

| Field | Content |
|---|---|
| **Symptoms** | Several seconds between the camera and the viewer. |
| **Possible causes** | Player buffer; long segments; look-ahead and B-frames; TCP with loss; queues without limit. |
| **Diagnostic commands** | Measurement with a clock in the picture; `ffprobe -show_frames`; statistics of SRT or WebRTC |
| **Expected output** | The sum of the parts equals the total. |
| **Interpretation** | The largest part first: with HLS, it is the player, about three segments. |
| **Root-cause investigation** | Measure at each stage: capture, encoder, network, buffer, display. |
| **Corrective actions** | `-tune zerolatency`; LL-HLS, SRT, or WebRTC; `latency=` of `rtspsrc`; `leaky` queues. |
| **Verification** | The same measurement after each change. |
| **Prevention** | Write a latency budget at the design; see [chapter 41](../41-low-latency-streaming/README.md). |

### Scenario 29: RTSP instability

| Field | Content |
|---|---|
| **Symptoms** | Freezes, gray blocks, disconnection after 60 seconds. |
| **Possible causes** | UDP loss; NAT or firewall; no keep-alive; small receive buffer; camera with too many clients. |
| **Diagnostic commands** | `ffprobe -rtsp_transport tcp URL`, `nstat -az UdpRcvbufErrors`, `tshark -z rtp,streams` |
| **Expected output** | 0 % loss; `UdpRcvbufErrors` constant. |
| **Interpretation** | Correct with TCP and not with UDP: loss or firewall. Counter that increases: the receiver reads too slowly. |
| **Root-cause investigation** | A cut at a fixed interval is a timeout of the session or of the NAT. |
| **Corrective actions** | `rtsp_transport=tcp`; `net.core.rmem_max` and `buffer_size`; reconnection in the application; one relay for many viewers. |
| **Verification** | 24 hours without a restart. |
| **Prevention** | Cameras on their own VLAN; a relay such as MediaMTX. |

## Devices, drivers, and access

### Scenario 30: Device disconnected during capture

| Field | Content |
|---|---|
| **Symptoms** | `No such device`, the pipeline stops or blocks. |
| **Possible causes** | Cable, power saving, hub, firmware crash of the device, driver removed. |
| **Diagnostic commands** | `journalctl -k -f`, `udevadm monitor`, `cat /sys/bus/usb/devices/*/power/control`, `mmlog.py -f disconnection` |
| **Expected output** | No `USB disconnect` line. |
| **Interpretation** | Disconnect then new number at once: power or cable. Error -71 or -110 before: electrical problem. |
| **Root-cause investigation** | Correlate with the load: a disconnection when a second device starts means the power supply. |
| **Corrective actions** | Short cable; powered hub; `power/control=on`; open the device again after the event `add`. |
| **Verification** | The application continues after you unplug and plug it. |
| **Prevention** | Implement hotplug: [chapter 33](../33-device-hotplug/README.md). |

### Scenario 31: Driver initialization failure

| Field | Content |
|---|---|
| **Symptoms** | `probe of X failed with error -N`. |
| **Possible causes** | See the table of errors in [chapter 29](../29-multimedia-introspection/README.md); wrong parameter; resource conflict. |
| **Diagnostic commands** | `journalctl -k -b -p warning`, `cat /proc/iomem`, `modinfo -F parm MODULE` |
| **Expected output** | `initialized` or no error from the driver. |
| **Interpretation** | -517 repeated at the end of the boot: a dependency never arrives. |
| **Root-cause investigation** | Activate Dynamic Debug for the module, then bind again: `echo DEVICE > /sys/bus/.../bind` (root). |
| **Corrective actions** | Correct the dependency, the parameter, or the Device Tree; update the kernel. |
| **Verification** | The link `driver` exists in sysfs, and the node in `/dev`. |
| **Prevention** | Compare the kernel log after each update. |

### Scenario 32: Firmware loading failure

| Field | Content |
|---|---|
| **Symptoms** | `Direct firmware load for X failed with error -2`. |
| **Possible causes** | Package absent; initramfs without the file; kernel newer than the firmware. |
| **Diagnostic commands** | `journalctl -k -b -g firmware`, `modinfo -F firmware MODULE`, `ls /lib/firmware` |
| **Expected output** | `Loaded firmware`, or `Finished loading DMC firmware`. |
| **Interpretation** | -2: file absent. Another error: file present but refused (version, signature). |
| **Root-cause investigation** | Some drivers try several names: only the last failure matters. An optional file gives a warning without effect. |
| **Corrective actions** | Install `linux-firmware` or the package of the vendor; `update-initramfs -u`; reboot. |
| **Verification** | No message at the next boot, and the function works. |
| **Prevention** | Update kernel and firmware together. |

### Scenario 33: Unsupported codec profile

| Field | Content |
|---|---|
| **Symptoms** | `Error setting profile`, `No support for codec h264 profile 122`. |
| **Possible causes** | 10 bits or 4:2:2 in H.264; level too high; AV1 on an old chip. |
| **Diagnostic commands** | `ffprobe -show_streams`, `vainfo`, `mmdiag` section 8 |
| **Expected output** | The profile of the file in the list of the decoder. |
| **Interpretation** | Hardware decoders for H.264 have 8 bits 4:2:0 only. The software decoder accepts more. |
| **Root-cause investigation** | Real case: `high profile doesn't support a bit depth of 10`: the input was `yuv420p10le`. |
| **Corrective actions** | `-pix_fmt yuv420p -profile:v high`; HEVC Main10 for 10 bits; software decoding. |
| **Verification** | `ffprobe` shows the desired profile; playback on the weakest target. |
| **Prevention** | Fix profile, level, and pixel format explicitly in each encoding command. |

### Scenario 34: Unsupported pixel format

| Field | Content |
|---|---|
| **Symptoms** | `Impossible to convert between the formats`, `not-negotiated`. |
| **Possible causes** | Software frame sent to a hardware filter, or the opposite; packed format; missing `videoconvert`. |
| **Diagnostic commands** | `ffmpeg -v verbose`, `ffmpeg -h encoder=NAME`, `gst-inspect-1.0 ELEMENT`, graph |
| **Expected output** | One common format on each link. |
| **Interpretation** | The message names the two filters: the conversion is missing between them. |
| **Root-cause investigation** | `-print_graphs` or the DOT graph shows the last link that has a format. |
| **Corrective actions** | `format=nv12,hwupload` before the GPU, `hwdownload,format=nv12` after; `videoconvert` in GStreamer. |
| **Verification** | The graph has no inserted conversion except yours. |
| **Prevention** | Write the format in each caps filter of a product. |

### Scenario 35: Permission denied on device nodes

| Field | Content |
|---|---|
| **Symptoms** | `EACCES` on `/dev/video*`, `/dev/snd/*`, `/dev/dri/*`. |
| **Possible causes** | User outside the group; session without a seat (SSH, service); container; SELinux or AppArmor. |
| **Diagnostic commands** | `id`, `getfacl NODE`, `loginctl session-status`, `journalctl -b -g denied` |
| **Expected output** | The user or one of its groups with `rw`. |
| **Interpretation** | Works on the desktop and not by SSH: the ACL of the seat. |
| **Root-cause investigation** | In a container the *number* of the group matters, not its name. |
| **Corrective actions** | Groups `video`, `render`, `audio`; new login; `--group-add $(stat -c %g NODE)`; profile of the sandbox. |
| **Verification** | `test -r NODE -a -w NODE` as the user of the service. |
| **Prevention** | One system user per service, with only the necessary groups. Never `chmod 666`. |

### Scenario 36: Conflicting applications use the same device

| Field | Content |
|---|---|
| **Symptoms** | `Device or resource busy`. |
| **Possible causes** | V4L2 gives the buffers to one program; ALSA `hw:` is exclusive; an old process remains. |
| **Diagnostic commands** | `fuser -v /dev/video0 /dev/snd/*`, `lsof`, `wpctl status` |
| **Expected output** | Only `pipewire` or `wireplumber` on `/dev/snd`. |
| **Interpretation** | `S_FMT` or `REQBUFS` returns `EBUSY`: another program has allocated the buffers. |
| **Root-cause investigation** | `fuser` as a normal user hides the processes of the others: ask root. |
| **Corrective actions** | Stop the other program; share through PipeWire, or a `tee`; `v4l2loopback` for a duplicate. |
| **Verification** | Both applications work together. |
| **Prevention** | Access devices through PipeWire on a desktop. |

## What was reproduced

| Kind of evidence | Scenarios |
|---|---|
| Failure provoked in the container or in the virtual machine, message captured | 8, 11, 16, 17, 26, 29, 30, 32, 33, 34, 36 |
| Observed on the test laptop or in its containers | 18 (versions of NVENC), 35 (nodes in a container) |
| Written from the documentation, the source code, and public reports | the others |

Bluetooth, MIPI cameras, AMD GPUs, and embedded boards were not available. For these, verify each step on your machine.

## Summary

- Cut the pipeline in two, and test each half with a synthetic source or a null output.
- Descend one layer at a time: application, framework, media interface, driver, bus.
- `errno` tells the family of the problem: access, bus, memory, format, removal.
- "Compiled in", "exposed", and "tested" are three different things for a codec.
- A correction without a verification is a coincidence. A verification without a prevention is a future incident.
