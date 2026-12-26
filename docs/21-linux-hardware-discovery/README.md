# Linux Hardware Discovery

A camera is plugged in, but the application says "no camera". The hardware can be absent, seen without a driver, driven without a node, present without permission, or hidden by a sound or video server. Each case has its own command. This chapter gives a method to find the first broken link between a connector and an application.

## The four levels of discovery

Four different lists exist on the same machine. They answer four different questions, and they are often different.

| Level | Question | Source | Commands |
|---|---|---|---|
| 1. Hardware | Is something connected to the bus? | Bus enumeration, firmware tables | `lspci`, `lsusb`, `dmidecode`, `i2cdetect` |
| 2. Kernel | Did a driver bind to it and create a device? | sysfs, `/dev`, kernel log | `udevadm`, `lsmod`, `dmesg`, `/proc/asound` |
| 3. Media | What can the device do? | ioctls of ALSA, V4L2, DRM, Media Controller | `aplay -l`, `v4l2-ctl`, `media-ctl`, `vainfo` |
| 4. Application | What does the framework or the server offer to me? | PipeWire graph, libcamera, GStreamer providers | `wpctl`, `cam -l`, `gst-device-monitor-1.0` |

```mermaid
---
title: Map of the four levels, with the tool that reads each of them
---
flowchart LR
  subgraph L1[1. Hardware]
    PCI[PCIe devices]:::hw
    USB[USB devices]:::hw
    SOC[SoC blocks, I2C sensors]:::hw
  end
  subgraph L2[2. Kernel]
    DRV[Drivers bound in sysfs]:::kernel
    NOD["Nodes in /dev"]:::kernel
  end
  subgraph L3[3. Media interfaces]
    ALSA[ALSA cards and PCMs]:::kernel
    V4L[V4L2 and Media Controller]:::kernel
    DRM[DRM render nodes, connectors]:::kernel
  end
  subgraph L4[4. Applications]
    PW[PipeWire nodes]:::user
    CAM[libcamera cameras]:::user
    GST[GStreamer devices]:::user
  end
  PCI --> DRV
  USB --> DRV
  SOC --> DRV
  DRV --> NOD
  NOD --> ALSA
  NOD --> V4L
  NOD --> DRM
  ALSA --> PW
  V4L --> PW
  V4L --> CAM
  CAM --> PW
  PW --> GST
  ALSA --> GST
  V4L --> GST
```

### Why the lists differ

| Symptom | Level that works | Level that fails | Usual cause |
|---|---|---|---|
| The USB camera is in `lsusb`, no `/dev/video*` | 1 | 2 | `uvcvideo` not loaded or blocked, vendor class interface (`ff`), rejected descriptors: read `dmesg` |
| `/dev/video0` exists, "Permission denied" | 2 | 3 | The user is not in the group `video` and has no ACL: SSH session, service, container |
| `/dev/video0` answers, "Device or resource busy" at start | 3 | 4 | Another process streams: `fuser -v /dev/video0` |
| Two `/dev/video*` for one camera, one refuses to stream | 3 | 3 | The second node carries metadata, not pictures |
| `arecord -l` shows the microphone, the desktop does not | 3 | 4 | Card profile without input, profile `off`, or a jack detected as unplugged |
| `v4l2-ctl` sees many nodes, no application finds a camera | 3 | 4 | A complex camera (ISP): it needs libcamera and not V4L2 alone |
| `lspci` shows the GPU, no `renderD128` | 1 | 2 | No kernel driver, or blocked by `nomodeset` or Secure Boot |
| Everything works on the host, nothing in the container | 2 | 2 | The node, the group, or the udev database was not given to the container |

> [!TIP]
> Always go from level 1 to level 4 and stop at the first failure. Reinstalling an application (level 4) never repairs a missing driver (level 2).

## The device model of the kernel

### From the connector to the application

The kernel represents hardware with four kinds of objects. A **bus** knows how to list its devices. A **device** is a thing on that bus. A **driver** announces the identifiers that it supports. A **class** groups devices with the same function, whatever their bus.

```mermaid
---
title: From the hardware to the application
---
flowchart LR
  H[Hardware]:::hw --> B[Bus: PCI, USB, I2C, platform]:::kernel
  B --> D[Driver: probe]:::kernel
  D --> S[Subsystem: ALSA, V4L2, DRM]:::kernel
  S --> FS["sysfs: /sys/class/video4linux/video0"]:::kernel
  S --> N["Node: /dev/video0"]:::kernel
  FS --> U[udev: names, permissions, properties]:::user
  U --> N
  N --> L[Library: alsa-lib, libcamera, libva]:::user
  L --> A[Application]:::good
```

```mermaid
---
title: What happens between the insertion of a USB camera and the first ioctl
---
sequenceDiagram
  participant H as USB device
  participant C as USB core
  participant V as uvcvideo
  participant K as V4L2 core
  participant U as systemd-udevd
  participant A as Application
  H->>C: electrical connection, hub interrupt
  C->>H: reset, SET_ADDRESS, GET_DESCRIPTOR
  C->>C: create device 3-2.4 and its interfaces, uevent
  C->>V: match on class 0e, call probe
  V->>H: read the video descriptors
  V->>K: video_register_device
  K->>K: create the class device, devtmpfs creates the node
  K-->>U: uevent add (netlink)
  U->>U: rules: group video, ACL, by-id links
  U-->>A: udev event add
  A->>K: open, VIDIOC_QUERYCAP
```

Three details explain most surprises:

- The node exists **before** udev has set its permissions. A program that reacts to the kernel event, and not to the udev event, sometimes gets `EACCES`.
- Matching works by identifier. Each module contains its list (`modinfo -F alias uvcvideo`), and each device its `modalias` in sysfs. `udev` calls `modprobe` with that string: this is how a driver is loaded without any configuration.
- `probe` can fail, or return `EPROBE_DEFER` when a clock or a regulator is not ready yet. The device is then visible, without a driver.

```bash
cat /sys/bus/usb/devices/3-2.4:1.0/modalias       # what the device says
modprobe --resolve-alias $(cat /sys/bus/usb/devices/3-2.4:1.0/modalias)       # who answers
sudo cat /sys/kernel/debug/devices_deferred       # probes that wait for a resource
```

### The virtual file systems

| Path | Content | Stable? | Rights |
|---|---|---|---|
| `/sys/devices` | The real tree: one directory per device, inside its parent | Yes, ABI | Read: all |
| `/sys/bus/BUS/{devices,drivers}` | Links, by bus; `bind`, `unbind`, `new_id` | Yes | Write: root |
| `/sys/class/CLASS` | Links, by function | Yes | Read: all |
| `/sys/dev/char/MAJ:MIN` | From a device number to its device | Yes | Read: all |
| `/sys/module/NAME` | Loaded modules, `parameters/`, users | Yes | Read: all |
| `/proc/asound`, `/proc/interrupts`, `/proc/iomem` | Older text interfaces | Mostly | Some addresses are hidden without root |
| `/sys/kernel/debug` (debugfs) | Free format, for developers | **No** | Root |
| `/dev` (devtmpfs) | Nodes created by the kernel, adjusted by udev | Names: no | By node |

The class directories that matter for multimedia:

| Class | Contains | Nodes |
|---|---|---|
| `/sys/class/sound` | `card0`, `controlC0`, `pcmC0D0p`, `midiC1D0`, `seq`, `timer` | `/dev/snd/*` |
| `/sys/class/video4linux` | `video*`, `v4l-subdev*`, `vbi*`, `radio*`, `swradio*` | `/dev/video*` and others |
| `/sys/bus/media/devices` | `media0`: the Media Controller is a bus and not a class, so `/sys/class/media` does not exist | `/dev/media*` |
| `/sys/class/drm` | `card0`, `renderD128`, and one entry per connector: `card0-HDMI-A-1` | `/dev/dri/*` |
| `/sys/class/hwmon` | Temperatures, fans, voltages | None |
| `/sys/class/dma` | DMA engine channels, with their user (`in_use`) | None |
| `/sys/class/cec`, `/sys/class/hidraw` | HDMI-CEC adapters; buttons of headsets and conference devices | `/dev/cec*`, `/dev/hidraw*` |

One command shows the physical position of any node. Here is a webcam, seen from its class:

```console
$ readlink -f /sys/class/video4linux/video3
/sys/devices/pci0000:00/0000:00:14.0/usb3/3-2/3-2.4/3-2.4:1.0/video4linux/video3
$ readlink -f /sys/class/video4linux/video3/device/driver
/sys/bus/usb/drivers/uvcvideo
```

Read the path from left to right: PCI root, USB controller at 00:14.0, bus 3, port 2 (a hub), port 4 of the hub, configuration 1 interface 0, V4L2 device. The program `hw_chain` prints this chain for any node:

```c file=examples/hardware-discovery/hw_chain.c tag=chain
static int show(struct udev *u, const char *node)
{
    struct stat st;
    if (stat(node, &st) < 0 || !S_ISCHR(st.st_mode)) {
        fprintf(stderr, "%s: not a character device\n", node);
        return 1;
    }
    /* The major and minor numbers lead to /sys/dev/char/M:m, whatever the name of the node is */
    struct udev_device *d = udev_device_new_from_devnum(u, 'c', st.st_rdev);
    if (!d)
        return 1;
    printf("%s  subsystem=%s\n", node, udev_device_get_subsystem(d));
    print_access(node, &st);
    static const char *keys[] = { "ID_PATH", "ID_SERIAL", "ID_VENDOR_ID", "ID_MODEL_ID" };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        const char *v = udev_device_get_property_value(d, keys[i]);
        if (v)
            printf("  %s=%s\n", keys[i], v);
    }
    /* A parent is borrowed from its child: do not unreference it */
    for (struct udev_device *p = d; p; p = udev_device_get_parent(p)) {
        const char *sub = udev_device_get_subsystem(p), *drv = udev_device_get_driver(p);
        const char *name = udev_device_get_sysattr_value(p, "product");
        if (sub)
            printf("  %-12s %-26s driver=%-16s %s\n", sub, udev_device_get_sysname(p),
                   drv ? drv : "-", name ? name : "");
    }
    udev_device_unref(d);
    return 0;
}
```

```console
$ ./hw_chain /dev/snd/controlC0
/dev/snd/controlC0  subsystem=sound
  access: mode 0600, group root, extra ACL no, for this process: read and write
  ID_PATH=pci-0000:00:0a.0-usb-0:1:1.0
  ID_SERIAL=QEMU_QEMU_USB_Audio_SERIAL
  sound        controlC0                  driver=-
  sound        card0                      driver=-
  usb          1-1:1.0                    driver=snd-usb-audio
  usb          1-1                        driver=usb              QEMU USB Audio
  usb          usb1                       driver=usb              xHCI Host Controller
  pci          0000:00:0a.0               driver=xhci_hcd
```

## Buses and descriptions

Some buses can list their devices. Others cannot: somebody must tell the kernel what is connected.

```mermaid
---
title: How the kernel learns that a device exists
---
flowchart TB
  Q{Can the bus enumerate?}:::user
  Q -->|yes| E[Self-describing bus]:::good
  Q -->|no| F[Description by the firmware]:::sec
  E --> P[PCI and PCIe: configuration space]:::hw
  E --> U[USB: descriptors]:::hw
  E --> SW[SoundWire: device ID registers]:::hw
  F --> A[ACPI tables, on PC and servers]:::kernel
  F --> D[Device Tree, on ARM and RISC-V boards]:::kernel
  A --> PD[Platform, I2C and SPI devices]:::hw
  D --> PD
  PD --> X[Sensors, audio codecs, ISP, I2S controllers]:::hw
```

| Bus | Enumeration | Identifier | Typical multimedia device | Speed |
|---|---|---|---|---|
| PCI, PCIe | Yes | Vendor, device, subsystem, class | GPU, HDA controller, capture card | 1 GB/s per lane (Gen 3) and more |
| USB | Yes | Vendor, product, class | Webcam (UVC), microphone (UAC), capture | 12, 480, 5000 Mbit/s and more |
| I2C | No | Address on 7 bits, given by the firmware | Control of sensors and audio codecs | 0.1 to 1 Mbit/s |
| SPI | No | Chip select | Some codecs, displays, microcontrollers | Tens of Mbit/s |
| MIPI CSI-2 | No (data only) | — | Pixels from a camera sensor; control by I2C or I3C | 1.5 to 4.5 Gbit/s per lane |
| I2S, TDM, PDM | No (data only) | — | Samples between the SoC and an audio codec | A few Mbit/s |
| SoundWire | Yes | Manufacturer and part ID | Codecs, amplifiers, microphones of recent laptops | 12 to 24 Mbit/s per lane |
| Platform | No | Name or `compatible` string | Blocks inside the SoC: video codec, ISP, display | Internal |

A sensor on a board therefore uses two buses at once: I2C for the commands, and CSI-2 for the pixels. If the I2C address in the Device Tree is wrong, the probe fails, and the CSI-2 receiver waits for a sensor that does not come.

### ACPI and Device Tree

| | ACPI | Device Tree |
|---|---|---|
| Machines | PC, servers, some ARM servers | Embedded ARM, RISC-V |
| Form | Tables and bytecode (AML) in the firmware | Data (`.dtb`) given by the boot loader |
| Read it | `/sys/firmware/acpi/tables`, `acpidump`, `iasl -d` | `/proc/device-tree`, `dtc -I fs /proc/device-tree` |
| Match | `_HID`, `_CID` | `compatible = "sony,imx219"` |
| Changes by the user | SSDT overlay, rarely | Overlay (`dtoverlay=imx219` on Raspberry Pi) |
| Camera graph | `_DSD` ports, or tables in the driver (Intel IPU bridge) | `port` and `endpoint` nodes |

```bash
tr -d '\0' < /proc/device-tree/model; echo              # name of the board
ls /sys/bus/platform/devices | head                     # blocks of the SoC
for d in /sys/bus/i2c/devices/*-*; do echo "$d $(cat $d/name)"; done
ls -l /sys/bus/platform/drivers/rkisp1/ 2>/dev/null     # is the ISP driver bound?
```

These commands on real embedded boards were not tested for this book; a PC shows only its ACPI and platform devices.

### Resources: addresses, interrupts, DMA

A driver needs registers, one or several interrupts, and often DMA. Multimedia depends on all three: a camera without interrupts gives no frames, and DMA errors give corrupted ones.

| Resource | Where to read it | What to look for |
|---|---|---|
| Registers (BAR, MMIO) | `lspci -vv`, `/proc/iomem` (root for the addresses) | A BAR marked `[disabled]` or `unassigned` |
| Interrupts | `/proc/interrupts` | A counter that does not move during the capture; one CPU that serves all |
| DMA channels | `/sys/class/dma/*/in_use`, `/sys/kernel/debug/dmaengine/summary` | "channel not available" in the log |
| IOMMU | `/sys/kernel/iommu_groups/*/devices` | `DMAR` or `AMD-Vi` faults in `dmesg`; devices that share a group |
| Contiguous memory | `CmaTotal`, `CmaFree` in `/proc/meminfo` | `cma_alloc: alloc failed` on SoCs: increase `cma=` |
| NUMA node | `/sys/bus/pci/devices/*/numa_node` | A capture card far from the CPU that processes it |

The interrupt controller (APIC on PC, GIC on ARM) delivers interrupts. PCIe devices use MSI-X: a message in memory, one per queue. In `/proc/interrupts` of the test laptop, the line `178: ... nvidia` and the line `196: ... snd_hda_intel:card0` are the proof that both drivers registered a handler.

## PCI and PCIe

```bash
lspci -nnk                       # names, numeric IDs, drivers: the best first command
lspci -tv                        # topology
sudo lspci -vv -s 02:00.0        # everything about one device; without root, no capabilities
lspci -nn -d ::0300 -d ::0302    # GPUs only, by class (repeat the command for each class)
```

```console
$ lspci -nnk -s 1f.3
00:1f.3 Audio device [0403]: Intel Corporation Device [8086:51ca] (rev 01)
        Subsystem: Dell Device [1028:0c02]
        Kernel driver in use: snd_hda_intel
        Kernel modules: snd_hda_intel, snd_sof_pci_intel_tgl
```

This output contains four facts. `[0403]` is the class (HD Audio). `[8086:51ca]` identifies the chip. The **subsystem** `[1028:0c02]` identifies the laptop: audio quirks depend on it. And two modules support the chip, but only one is in use: with digital microphones the choice of the SOF driver would be the right one.

| Class | Device | Class | Device |
|---|---|---|---|
| `0300` | VGA controller | `0403` | HD Audio |
| `0302` | 3D controller (GPU without output) | `0480` | Other multimedia (capture cards, camera interface) |
| `0380` | Other display | `0c03` | USB controller |
| `0400` | Video device | `0c80` | Serial bus (I2C, SPI of the chipset) |
| `0401` | Audio device | `1200` | Processing accelerator (NPU) |

```console
$ lspci -vv -s 02:00.0
02:00.0 3D controller: NVIDIA Corporation Device 25bb (rev a1)
        Control: I/O+ Mem+ BusMaster+ ...
        Interrupt: pin A routed to IRQ 178
        IOMMU group: 17
        Region 0: Memory at 9e000000 (32-bit, non-prefetchable) [size=16M]
        Region 1: Memory at 6000000000 (64-bit, prefetchable) [size=4G]
        Region 3: Memory at 6100000000 (64-bit, prefetchable) [size=32M]
        Capabilities: <access denied>
        Kernel driver in use: nvidia
        Kernel modules: nvidiafb, nouveau, nvidia_drm, nvidia
```

| Line | Meaning for multimedia |
|---|---|
| `Mem+ BusMaster+` | The device may read and write the memory of the machine: necessary for DMA |
| `Region 1 ... [size=4G]` | BAR 1 opens the whole video memory to the CPU (Resizable BAR); 256M on older systems |
| `LnkCap`, `LnkSta` (root) | Maximum and current link. `Speed 2.5GT/s (downgraded)` is normal at idle and suspect under load |
| `MSI-X: Enable+` (root) | Interrupts by message |
| `IOMMU group: 17` | Isolation unit; a GPU given to a virtual machine takes its whole group |
| `Kernel driver in use` | Absent = no driver bound |

The same data is in sysfs, and it does not need root:

```bash
cd /sys/bus/pci/devices/0000:02:00.0
cat vendor device subsystem_device class numa_node current_link_speed current_link_width
cat resource | head -6                    # start, end and flags of the BARs
ls msi_irqs; readlink iommu_group driver; cat power/runtime_status
```

`setpci` reads and writes the configuration space directly. Reading is useful in scripts. `setpci -s 02:00.0 COMMAND.W` returned `0507` on the test machine: bits 0, 1, and 2 are I/O, memory, and bus master. The registers after byte 64, such as `CAP_EXP+0x12.W` (link status), need root.

> [!WARNING]
> **Writing** with `setpci` acts behind the back of the driver. A wrong value can freeze the machine or corrupt data by DMA. Never use a write command from a forum without the documentation of the chip.

## USB

### Tree, speed, and drivers

```bash
lsusb -t                         # topology, class, driver, speed: the best first command
lsusb -v -d 046d:082d            # descriptors of one device
usb-devices                      # sysfs in text form, with the drivers
sudo dmesg | grep -i usb         # insertion, errors, bandwidth
```

```console
$ lsusb -t
/:  Bus 003.Port 001: Dev 001, Class=root_hub, Driver=xhci_hcd/12p, 480M
    |__ Port 002: Dev 038, If 0, Class=Hub, Driver=hub/5p, 480M
        |__ Port 001: Dev 039, If 0, Class=Hub, Driver=hub/4p, 480M
            |__ Port 003: Dev 045, If 0, Class=Audio, Driver=snd-usb-audio, 12M
            |__ Port 003: Dev 045, If 3, Class=Human Interface Device, Driver=usbhid, 12M
        |__ Port 004: Dev 042, If 0, Class=Video, Driver=uvcvideo, 480M
        |__ Port 004: Dev 042, If 1, Class=Video, Driver=uvcvideo, 480M
        |__ Port 004: Dev 042, If 2, Class=Audio, Driver=snd-usb-audio, 480M
        |__ Port 004: Dev 042, If 3, Class=Audio, Driver=snd-usb-audio, 480M
        |__ Port 005: Dev 052, If 0, Class=Billboard, Driver=[none], 480M
```

One webcam (device 42) is four interfaces and two drivers. The camera part and the microphone part live separate lives: one can fail while the other works. The headset (device 45) has an audio part and a HID part, which carries its buttons. `Driver=[none]` is normal for a billboard, and it is a problem for a camera.

### Descriptors

```mermaid
---
title: Descriptors of a USB webcam with a microphone
---
flowchart TB
  D["Device 046d:082d, USB 2.0, 480 Mbit/s"]:::hw --> C[Configuration 1, 500 mA]:::hw
  C --> I0["Interface 0: video control, class 0e/01"]:::kernel
  C --> I1["Interface 1: video streaming, class 0e/02"]:::kernel
  C --> I2["Interface 2: audio control, class 01/01"]:::sec
  C --> I3["Interface 3: audio streaming, class 01/02"]:::sec
  I0 --> E3["Endpoint 0x83, interrupt: buttons, events"]:::user
  I1 --> A0[Alternate 0: no bandwidth reserved]:::user
  I1 --> AN["Alternates 1 to N: isochronous endpoint 0x81, growing packets"]:::good
  I3 --> B0[Alternate 0: silent]:::user
  I3 --> BN["Alternates 1 to 3: endpoint 0x82, 16, 24, 32 kHz"]:::good
```

A **configuration** contains **interfaces**. An interface has several **alternate settings**: the same function with another bandwidth. Alternate 0 has no data endpoint, so an idle camera costs nothing. When the capture starts, the driver selects the smallest alternate that is large enough. This choice is visible in `bAlternateSetting` in sysfs, and it is the origin of the famous "No space left on device" (`ENOSPC`): not the disk is full, but the USB schedule.

| Transfer type | Guarantee | Error handling | Used for |
|---|---|---|---|
| Control | Shared, small | Retry | Enumeration, brightness, volume |
| Isochronous | Reserved bandwidth and latency | **None**: a lost packet stays lost | Microphones, most USB 2 webcams |
| Bulk | None: takes what is free | Retry | Storage, USB 3 cameras and capture devices |
| Interrupt | Maximum latency | Retry | Buttons, status, jack detection |

| Bus speed | `speed` in sysfs | Usable for isochronous | Enough for |
|---|---|---|---|
| Full speed | 12 | 1023 bytes per ms: 8 Mbit/s | Microphones, headsets |
| High speed | 480 | 3 × 1024 bytes per 125 µs: 196 Mbit/s per endpoint | 720p YUYV at 10 fps, 1080p MJPEG or H.264 |
| SuperSpeed | 5000 | About 3 Gbit/s | 1080p60 uncompressed |

> [!IMPORTANT]
> A USB 3 camera on a USB 2 cable or hub works, but its list of formats changes: the camera removes the formats that do not fit. Check `speed` before you blame the driver.

### USB camera checklist

| Step | Command | Good answer |
|---|---|---|
| Identifiers | `lsusb -d 046d:` | The device is listed |
| Negotiated speed | `cat /sys/bus/usb/devices/3-2.4/speed` | 480 for USB 2, 5000 for USB 3 |
| Interfaces and drivers | `usb-devices`, `lsusb -t` | `uvcvideo` on the class `0e` interfaces |
| Alternate settings | `lsusb -v`: `bAlternateSetting`, `wMaxPacketSize` | Several values: isochronous. One with a bulk endpoint: bulk |
| Current alternate | `cat /sys/bus/usb/devices/3-2.4:1.1/bAlternateSetting` | 0 at rest, higher during the capture |
| Formats | `lsusb -v`: `guidFormat`, `v4l2-ctl --list-formats-ext` | YUYV, MJPG, H264 or HEVC |
| Sizes and rates | `wWidth`, `wHeight`, `dwFrameInterval` | Intervals in units of 100 ns: 333333 = 30 fps |
| Power | `bMaxPower`, `power/control` | 500 mA or less on USB 2; `on` if autosuspend creates trouble |
| Errors | `dmesg` | No `reset high-speed USB device` in a loop |

### Looking at the traffic

`usbtop` shows the bandwidth per device. `usbmon` gives each transfer (URB), and Wireshark decodes it, including the UVC and UAC requests. Both need root and the `usbmon` module.

```bash
sudo modprobe usbmon
sudo tshark -i usbmon3 -Y 'usb.device_address == 42' -T fields \
     -e frame.time_relative -e usb.transfer_type -e usb.endpoint_address -e usb.data_len
sudo cat /sys/kernel/debug/usb/usbmon/3u | grep ':042:'      # text form, without Wireshark
```

This is the start and the end of a playback on the emulated USB sound card of the test machine. `Co` is a control transfer to the device; `01 0b` is the request SET_INTERFACE. `Zo` is an isochronous transfer: 6 packets of 192 bytes, 1 ms each.

```console
13230756 S Co:1:002:0 s 01 0b 0001 0001 0000 0        <- interface 1, alternate 1: start
13293946 C Zo:1:002:1 0:1:487:0 6 0:0:192 0:192:192 0:384:192 ...
15360268 S Co:1:002:0 s 01 0b 0000 0001 0000 0        <- interface 1, alternate 0: stop
```

192 bytes per millisecond are 48 frames of 2 channels and 2 bytes: exactly 48 kHz. In sysfs, `bAlternateSetting` changed from 0 to 1 during the playback, and returned to 0.

> [!CAUTION]
> A `usbmon` capture contains everything that crosses the bus, including the keys typed on a USB keyboard and the images of the camera. Filter by device before you share a file.

## Buses for sensors and codecs

On a board, the control of a camera sensor or of an audio codec goes through I2C or SPI, and its reset and power lines are GPIOs. These tools answer the question "does the chip answer at all?".

| Tool | Package | Reads | Risk |
|---|---|---|---|
| `i2cdetect -l`, `-y N` | i2c-tools | Buses; addresses that acknowledge | Medium: a scan can disturb some chips |
| `i2cget`, `i2cdump`, `i2ctransfer` | i2c-tools | Registers with 8-bit or 16-bit addresses | Low to medium: some registers change when read |
| `i2cset` | i2c-tools | Writes one register | **High** |
| `spidev_test` | Kernel sources, `tools/spi` | Loopback test of an SPI port bound to `spidev` | Medium |
| `gpiodetect`, `gpioinfo`, `gpioget` | gpiod | Chips, lines, users, levels | Low |
| `gpioset` | gpiod | Drives a line: reset, power-down | **High** |
| `devmem ADDRESS` | busybox, devmem2 | Physical memory and registers | **Very high**, often blocked by `STRICT_DEVMEM` |
| `/sys/kernel/debug/regmap/*/registers` | debugfs | Registers through the driver | Low: the best method when it exists |

The following session uses `i2c-stub`, a module that simulates chips. In a real case the addresses come from the data sheet:

```console
# modprobe i2c-dev; modprobe i2c-stub chip_addr=0x36,0x10
# i2cdetect -l
i2c-1   smbus   SMBus stub driver   SMBus adapter
# i2cdetect -y 1
     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f
10: 10 -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
30: -- -- -- -- -- -- 36 -- -- -- -- -- -- -- -- --
# i2cget -y 1 0x36 0x00
0x56
```

Most camera sensors have 16-bit register addresses, which `i2cget` cannot send. Use a raw transfer: `i2ctransfer -y 1 w2@0x36 0x30 0x0a r2` writes the register address `0x300a`, then reads two bytes, which is the chip identifier on many OmniVision sensors. This needs a true I2C adapter; the stub refused it. The GPIO and SPI tools were not run, because the test kernel has no simulated controller.

`UU` in the scan means that a kernel driver owns the address: this is the good answer for a working sensor. A number means that a chip answers but that no driver uses it. `--` means no answer: check the power, the reset line, and the clock of the sensor.

> [!WARNING]
> Never scan or write the I2C buses of a laptop or a server for fun. The same buses carry batteries, voltage regulators, and memory EEPROMs. Use these tools on development boards, with the schematic.

## udev

### Queries and events

| Command | Use |
|---|---|
| `udevadm info /dev/video0` | Properties and links in the udev database |
| `udevadm info -a /dev/video0` | sysfs attributes of the device and of its parents: the material for the rules |
| `udevadm info -q property -n /dev/video0` | `KEY=VALUE` only, for scripts |
| `udevadm monitor --property --subsystem-match=sound` | Live events; also `video4linux`, `usb`, `media`, `drm` |
| `udevadm monitor --kernel --udev` | Both sources: the difference of the times is the duration of the rules |
| `udevadm trigger --action=change /dev/video0` | Run the rules again without unplugging |
| `udevadm settle` | Wait until the event queue is empty; for scripts and boot |
| `udevadm test /sys/class/video4linux/video0` | Which rules apply (`udevadm test` prints, and does not run the programs) |
| `sudo udevadm control --reload` | Read the changed rules |

```console
$ udevadm info -q property -n /dev/video3
DEVPATH=/devices/pci0000:00/0000:00:14.0/usb3/3-2/3-2.4/3-2.4:1.0/video4linux/video3
DEVNAME=/dev/video3
SUBSYSTEM=video4linux
ID_V4L_PRODUCT=HD Pro Webcam C920
ID_V4L_CAPABILITIES=:capture:
ID_VENDOR_ID=046d
ID_MODEL_ID=082d
ID_SERIAL=046d_HD_Pro_Webcam_C920_SERIAL
ID_USB_INTERFACES=:0e0100:0e0200:010100:010200:
ID_PATH=pci-0000:00:14.0-usb-0:2.4:1.0
DEVLINKS=/dev/v4l/by-path/pci-0000:00:14.0-usb-0:2.4:1.0-video-index0 /dev/v4l/by-id/usb-...
TAGS=:seat:uaccess:
```

`ID_V4L_CAPABILITIES=:capture:` tells a picture node from a metadata node without opening it. `ID_USB_INTERFACES` shows that this camera also has a microphone.

### Permissions

A node is usable in two cases: the process belongs to its group, or an access control list names the user. The second case is the normal one on a desktop. The tag `uaccess` asks `systemd-logind` to add an ACL for the user who sits in front of the screen, and to remove it when the session is no longer active.

```console
$ ls -l /dev/video3 /dev/dri/renderD128 /dev/snd/controlC0
crw-rw----+ 1 root video   81,   3 /dev/video3
crw-rw----+ 1 root render 226, 128 /dev/dri/renderD128
crw-rw----+ 1 root audio  116,  18 /dev/snd/controlC0
$ getfacl -p /dev/video3
user::rw-
user:user:rw-
group::rw-
mask::rw-
other::---
```

The `+` at the end of the mode announces the ACL.

| Situation | ACL by logind | What to do |
|---|---|---|
| Local graphical session | Yes | Nothing |
| SSH, `cron`, a system service | No | Group `video`, `render`, or `audio`; in a unit: `SupplementaryGroups=video render` |
| Container | No | `--device /dev/video0 --group-add $(stat -c %g /dev/video0)` |
| Flatpak or Snap | Hidden | Portal, or a declared permission |

| Group | Nodes | Remark |
|---|---|---|
| `video` | `/dev/video*`, `/dev/media*`, `/dev/dri/card*` | Gives access to the cameras at any time, even from another session |
| `render` | `/dev/dri/renderD*`, `/dev/kfd` | GPU computing and codecs, no control of the screen |
| `audio` | `/dev/snd/*` | Bypasses the sound server; can block it. Not necessary on a desktop |

`namei -l /dev/v4l/by-id/...` checks each directory of a path and follows the links: useful when the node is right and a parent directory is not. In a program, test the access and say *why* it failed:

```c file=examples/hardware-discovery/hw_chain.c tag=access
static void print_access(const char *node, const struct stat *st)
{
    struct group *g = getgrgid(st->st_gid);
    /* A non-trivial ACL is stored in an extended attribute: logind adds the user of the seat
     * there */
    ssize_t acl = getxattr(node, "system.posix_acl_access", NULL, 0);
    printf("  access: mode %04o, group %s, extra ACL %s, for this process: %s\n",
           st->st_mode & 07777, g ? g->gr_name : "?", acl > 0 ? "yes" : "no",
           access(node, R_OK | W_OK) == 0 ? "read and write" : strerror(errno));
}
```

### Rules

A rule file in `/etc/udev/rules.d` gives a stable name, a group, or a tag. The number in the file name matters: the ACL is applied by `73-seat-late.rules`, so a rule that adds `uaccess` must come before it.

```text
# /etc/udev/rules.d/70-studio.rules
# Stable name for one camera, chosen by its serial number, picture node only
SUBSYSTEM=="video4linux", ENV{ID_V4L_CAPABILITIES}=="*:capture:*", \
  ENV{ID_SERIAL}=="046d_HD_Pro_Webcam_C920_SERIAL", SYMLINK+="studio/camera-left"
# Fixed name of a sound card: usable as hw:CARD=Desk
SUBSYSTEM=="sound", KERNEL=="card*", ATTRS{idVendor}=="0b0e", ATTRS{idProduct}=="0306", \
  ATTR{id}="Desk"
# No USB autosuspend for this camera
ACTION=="add", SUBSYSTEM=="usb", ATTR{idVendor}=="046d", ATTR{idProduct}=="082d", \
  TEST=="power/control", ATTR{power/control}="on"
# HID buttons of a headset for the user of the seat
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="0b0e", TAG+="uaccess"
```

`==` compares, `=` sets, `+=` adds. `ATTRS` (with S) also searches the parents, but all the `ATTRS` of a rule must match the **same** parent. A rule must not start a long program: udev kills it. Use `TAG+="systemd", ENV{SYSTEMD_WANTS}+="record@%k.service"`.

### Stable identifiers

Numbers such as `card1` and `video3` follow the order of arrival. In the hotplug test of [Chapter 33](../33-device-hotplug/README.md), two sound cards swapped their numbers after one reconnection.

| Identifier | Survives reboot | Survives another port | Two identical devices | Use |
|---|---|---|---|---|
| `/dev/video0`, `hw:1` | No | No | — | Interactive use only |
| `/dev/v4l/by-path`, `ID_PATH` | Yes | No | Different | Fixed installation, one role per port |
| `/dev/v4l/by-id`, `ID_SERIAL` | Yes | Yes | Same, if the maker gives no serial number | A device that moves |
| ALSA card id (`hw:CARD=C920`) | Mostly | Yes | `C920`, `C920_1`: by order | Configuration files |
| PipeWire `node.name` | Yes | Contains the serial or the path | Different | Desktop applications |
| libcamera id | Yes | Depends on the port | Different | Camera applications |
| PCI address | Yes, until the hardware changes | — | Different | GPU selection |
| GPU UUID (NVIDIA) | Yes | Yes | Different | Servers with several GPUs |

## Complete inventories

| Tool | Sees | Root | Best use | Limits |
|---|---|---|---|---|
| `lspci`, `lsusb` | One bus | For details | Precise questions | Names come from a local database, sometimes old: the numbers are right |
| `lshw -short`, `-class multimedia` | All buses, memory, firmware | Recommended | Report in HTML, JSON, XML | Slow; misses SoC devices |
| `hwinfo --sound --usb --gfxcard` | All, with the proposed drivers | Recommended | Old or strange hardware | Some probes are invasive |
| `inxi -AGxx` | Summary with drivers and sound servers | No | Support forum; `-z` hides private data | A script: parsing it is fragile |
| `dmidecode -t bios -t baseboard` | SMBIOS tables | Yes | Exact model, firmware version | What the maker wrote, not a measurement |
| `lscpu`, `lsmem`, `numactl -H` | CPU, caches, memory, NUMA | No | Pinning, SIMD | NUMA has one node on a laptop |
| `lsblk`, `ethtool enp0s31f6` | Disks, network links | No, partly | Is the disk or the link the bottleneck? | — |
| `sensors` | hwmon: temperature, fans | No | Throttling during an encoding | Labels depend on the driver |
| `ipmitool sensor` | BMC of a server | Yes | Servers without screen | Absent from desktop machines |
| `fwupdmgr get-devices` | Firmware versions and updates | Partly | Docks, cameras, Thunderbolt | Only supported vendors |
| `lsmod`, `modinfo`, `modprobe -c` | Modules and options | No | Parameters such as `snd_hda_intel.model` | Built-in drivers are not in `lsmod` |

> [!NOTE]
> Reports contain serial numbers, MAC addresses, and host names. Remove them before you publish: `inxi -z`, `lshw -sanitize`.

### An inventory in one program

`sysfs_inventory.py` reads only sysfs. It opens no device, it starts no other command, and it does not need root. It is therefore safe on a machine that records.

```python file=examples/hardware-discovery/sysfs_inventory.py tag=chain
def chain(device):
    """All the parents of a device, from the node up to the root: this is the physical path."""
    out, d = [], Path(device).resolve()
    while d != SYS / "devices" and d != d.parent:
        if (d / "uevent").exists():
            out.append(
                {"name": d.name, "bus": link(d / "subsystem"), "driver": link(d / "driver")}
            )
        d = d.parent
    return out


def media_nodes():
    found = []
    for cls, pattern in (
        ("sound", "card*"),
        ("video4linux", "*"),
        ("media", "*"),
        ("drm", "card*"),
        ("drm", "renderD*"),
        ("hidraw", "*"),
        ("cec", "*"),
    ):
        # the Media Controller is registered as a bus and not as a class
        base = SYS / "bus/media/devices" if cls == "media" else SYS / "class" / cls
        for d in sorted(base.glob(pattern)):
            if cls == "drm" and "-" in d.name:  # card1-HDMI-A-1: a connector
                continue
            uevent = dict(
                l.split("=", 1) for l in (read(d / "uevent") or "").splitlines() if "=" in l
            )
            levels = chain(d)
            driver = next((x["driver"] for x in levels if x["driver"]), None)
            found.append(
                {
                    "class": cls,
                    "name": d.name,
                    "node": uevent.get("DEVNAME"),
                    "label": read(d / "name") or read(d / "id"),
                    "driver": driver,
                    "path": levels,
                }
            )
    return found


```

```python file=examples/hardware-discovery/sysfs_inventory.py tag=usb
def usb(show_serial):
    out = []
    for d in sorted((SYS / "bus/usb/devices").glob("*")):
        if ":" in d.name:  # an interface, handled below
            continue
        interfaces = []
        for i in sorted(d.glob(f"{d.name}:*")):
            eps = [
                {
                    "address": e.name[3:],
                    "type": read(e / "type"),
                    "max_packet": read(e / "wMaxPacketSize"),
                    "interval": read(e / "interval"),
                }
                for e in sorted(i.glob("ep_*"))
            ]
            interfaces.append(
                {
                    "name": i.name,
                    "class": USB_CLASSES.get(read(i / "bInterfaceClass")),
                    "subclass": read(i / "bInterfaceSubClass"),
                    "driver": link(i / "driver"),
                    "active_alt_setting": (read(i / "bAlternateSetting") or "").strip(),
                    "endpoints": eps,
                }
            )
        serial = read(d / "serial")
        out.append(
            {
                "port": d.name,
                "id": f"{read(d / 'idVendor')}:{read(d / 'idProduct')}",
                "product": read(d / "product"),
                "speed_mbit": read(d / "speed"),
                "usb": read(d / "version"),
                "max_power": read(d / "bMaxPower"),
                "serial": serial if show_serial or not serial else "(hidden)",
                "autosuspend": read(d / "power/control"),
                "interfaces": interfaces,
            }
        )
    return out


```

```console
$ ./sysfs_inventory.py
PCI
  0000:00:02.0 8086:a7a0 VGA controller       driver=i915 iommu=0 irqs=1 active
  0000:00:08.0 8086:a74f 0x0880               driver=NONE iommu=7 irqs=1 active
  0000:00:1f.3 8086:51ca HDA audio            driver=snd_hda_intel iommu=15 irqs=1 suspended
  0000:02:00.0 10de:25bb 3D controller        driver=nvidia iommu=17 irqs=1 active
USB
  3-2.1.1.4 0b0e:245e    12 Mbit/s  Jabra Link 370
      3-2.1.1.4:1.0 audio    driver=snd-usb-audio alt=0 endpoints=1
      3-2.1.1.4:1.1 audio    driver=snd-usb-audio alt=1 endpoints=1
      3-2.1.1.4:1.2 audio    driver=snd-usb-audio alt=0 endpoints=0
      3-2.1.1.4:1.3 HID      driver=usbhid alt=0 endpoints=1
```

The column `alt` gives live information: the interface 1.1 of the headset is on alternate 1, so a playback stream is open now. The `suspended` audio controller is not a fault: runtime power management stops it after some seconds of silence. This saves energy and causes a small "pop" on some machines (`snd_hda_intel.power_save=0` disables it).

In a script, count what has no driver:

```bash
./sysfs_inventory.py --json | jq -r '.pci[] | select(.driver == null) | .address + " " + .id'
```

LAB-HW-01 runs this program and compares its result with `lspci`.

## Who uses the device

```bash
fuser -v /dev/video0 /dev/snd/* 2>&1        # processes with an open node
sudo lsof /dev/video* /dev/snd/* /dev/dri/*  # the same, with the descriptors
cat /proc/asound/card0/pcm0p/sub0/status     # state and owner of one ALSA stream
cat /proc/asound/card0/pcm0p/sub0/hw_params  # format in use, "closed" at rest
```

Without root, `fuser` and `lsof` show only your own processes. With a sound server, the owner is always `pipewire` or `pulseaudio`: ask the server which application is behind ([Chapter 22](../22-audio-device-enumeration/README.md)).

## A method in ten commands

| # | Command | Question |
|---|---|---|
| 1 | `lspci -nnk`, `lsusb -t` | Is it on the bus, and with which driver? |
| 2 | `sudo dmesg --level=err,warn` | Did the probe or the firmware fail? |
| 3 | `modinfo -F alias DRIVER` | Does the driver know this identifier? |
| 4 | `ls -l /sys/class/{sound,video4linux,drm}` | Was a class device created? |
| 5 | `udevadm info FILE` | Which properties and links? |
| 6 | `ls -l FILE`, `getfacl FILE`, `id` | Am I allowed to open it? |
| 7 | `fuser -v FILE` | Is it free? |
| 8 | `arecord -l`, `v4l2-ctl -D -d FILE` | Does it answer to its media API? |
| 9 | `wpctl status`, `cam -l` | Does the server or the library publish it? |
| 10 | `gst-device-monitor-1.0` | Does the framework see it? |

## Summary

- Discovery has four levels: hardware, kernel, media, application. Find the first level where the device is missing.
- The chain is hardware, bus, driver, subsystem, sysfs, node, library, application. `readlink -f` on a class entry shows it in one line.
- PCI and USB describe themselves. I2C sensors, audio codecs, and SoC blocks exist only because ACPI or a Device Tree says so.
- A USB device is a set of interfaces with alternate settings. `ENOSPC` at the start of a camera means "no USB bandwidth".
- Wait for the udev event, not for the kernel event: only then are the permissions and the links ready.
- Numbers are not identities. Store a serial number, a physical path, or a server name.
- Read-only tools are safe on a running system. `setpci`, `i2cset`, `gpioset`, and `devmem` are not.
