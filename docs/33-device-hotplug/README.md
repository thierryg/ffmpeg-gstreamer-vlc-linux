# Device Hotplug

A USB plug moves by one millimeter during a recording. What happens next depends on the application: it crashes, it waits forever, it records silence, or it continues with a gap of one second. This chapter shows where the events come from, how to recognize the same device when it returns, and how to build pipelines that recover alone.

## Where the events come from

```mermaid
---
title: Sources of hotplug events, from the kernel to the frameworks
---
flowchart LR
  HW[Plug, cable, radio link]:::hw --> K[Kernel driver]:::kernel
  K -->|netlink, group 1| KE[Kernel uevent]:::kernel
  KE --> UD[systemd-udevd: rules]:::sec
  UD -->|netlink, group 2| UE[udev event]:::good
  K -->|control device| AC[ALSA control events: jack, volume]:::kernel
  K -->|error of an open file| ER["ENODEV, POLLHUP"]:::bad
  UE --> WP[WirePlumber]:::user
  AC --> WP
  WP --> PR[PipeWire registry events]:::good
  PR --> PS[PulseAudio subscription]:::user
  UE --> LC[libcamera: cameraAdded]:::user
  UE --> GM[GstDeviceMonitor]:::user
  PR --> GM
  BZ[BlueZ on D-Bus]:::user --> WP
```

| Source | Announces | Does not announce | Delay after the plug | Rights |
|---|---|---|---|---|
| Kernel uevent (netlink) | Every kernel object | Permissions ready | Lowest | None |
| udev | The same, after the rules, with properties | Jacks, volumes | Some ms more | None |
| ALSA control | Jacks, volumes, end of the card | New cards | Low | Group or ACL |
| PipeWire registry | Nodes, devices, links, streams | A card with the profile `off` has no node | 0.1 to 1 s | Session |
| PulseAudio subscription | Sinks, sources, cards, defaults | Details: ask for them | Same | Session |
| libcamera | Complete cameras | Nodes that no pipeline handler supports | Waits for all the parts | Group or ACL |
| GStreamer device monitor | Devices of all its providers | Depends on the providers | Same as its source | — |
| Error on the open file | The end of **your** device | Its return | Immediate | — |

> [!IMPORTANT]
> Use two sources, not one. The error of the stream says that the device has gone, faster than any event. The event says that it has come back. A program that has only one of them is slow or blind.

| Subsystem | Removal seen by the owner of the stream | Return |
|---|---|---|
| ALSA PCM | `snd_pcm_writei` returns `-ENODEV`; `poll` gives `POLLERR` | udev `sound`, `SOUND_INITIALIZED=1` |
| ALSA control | `snd_ctl_read` returns `-ENODEV` | Same |
| V4L2 | `VIDIOC_DQBUF` returns `ENODEV`; `poll` gives `POLLERR` or `POLLHUP` | udev `video4linux` |
| PipeWire stream | State `paused` or `unconnected`; the server may move it to another device | Registry `global` |
| libcamera | `Camera::disconnected`; the requests come back as cancelled | `cameraAdded` |
| DRM connector | udev `change` with `HOTPLUG=1`: the device itself stays | Same event |
| DRM device (eGPU) | ioctls return `ENODEV`; GPU contexts are lost | udev `drm` |
| Bluetooth | The PipeWire node disappears | BlueZ `Connected`, then a new node |
| Network interface | netlink route messages; sockets give timeouts | Same: reconnect the protocol |

## Six scenarios

### 1. Insertion of a USB microphone

```mermaid
---
title: USB microphone insertion
---
sequenceDiagram
  participant U as USB core
  participant S as snd-usb-audio
  participant D as udevd
  participant W as WirePlumber
  participant A as Application
  U->>S: probe of the audio control interface
  S->>S: create card 1, controls, PCM capture
  S-->>D: add card1, add controlC1, add pcmC1D0c
  D->>D: ID_SERIAL, ID_PATH, group audio, ACL
  D->>D: controlC1 is ready, trigger change on card1
  D-->>W: change card1, SOUND_INITIALIZED=1
  W->>W: create the device, choose a profile
  W-->>A: registry: device, then node Audio/Source
  W-->>A: metadata: default.audio.source, if it changes
  A->>W: connect a stream to the node
```

A single microphone creates a burst of events: in LAB-DBG-13, two cards that leave and return produced 22 raw messages, and only 4 were useful. For ALSA, react to the `change` event of `cardN` with `SOUND_INITIALIZED`, and not to the `add`: at that time the PCM devices do not have their rights yet.

### 2. Insertion of a USB camera

```mermaid
---
title: USB camera insertion
---
sequenceDiagram
  participant U as USB core
  participant V as uvcvideo
  participant D as udevd
  participant L as libcamera
  participant W as WirePlumber
  participant A as Application
  U->>V: probe of the video control interface
  V-->>D: add media0, add video0, add video1
  D->>D: v4l_id reads the capabilities
  D->>D: links by-id and by-path, ACL
  D-->>L: add media0 and video0
  L->>L: match a pipeline handler
  L-->>A: cameraAdded, for a direct libcamera program
  D-->>W: add video0
  W->>W: hide the duplicate of V4L2 or libcamera
  W-->>A: registry: node Video/Source
```

The metadata node `video1` arrives at almost the same time as `video0`. Filter on `ID_V4L_CAPABILITIES`, or the program opens the wrong one, once in two times.

### 3. Removal during a recording

```mermaid
---
title: Microphone removed during a recording
---
sequenceDiagram
  participant K as Kernel
  participant P as PipeWire
  participant W as WirePlumber
  participant R as Recorder
  participant F as File
  R->>F: write blocks
  K->>P: ALSA read returns ENODEV
  K-->>W: udev remove card1
  P-->>R: stream paused, link removed
  W->>W: choose another default source
  alt node.dont-move is not set
    W->>P: link the recorder to the new source
    P-->>R: streaming again, from another microphone
  else fixed target
    P-->>R: state unconnected or error
    R->>F: write silence, or close the file properly
  end
```

For a meeting, continuing with the microphone of the laptop is right. For a measurement or for evidence, it is wrong: set `node.dont-reconnect=true` or `node.dont-move=true`, and mark the gap. In both cases, finalize the file. An MP4 without its index is lost; Matroska and fragmented MP4 survive.

### 4. Replacement of an audio device

```mermaid
---
title: The user replaces a headset during a call
---
sequenceDiagram
  participant A as Call application
  participant W as WirePlumber
  participant P as PipeWire
  P-->>W: headset A leaves
  W->>P: default = speakers, move the stream
  Note over A: The echo canceller must restart: the path has changed
  P-->>W: headset B arrives
  W->>W: priority, or choice stored by the user
  W->>P: default = headset B, move the stream
  P-->>A: param_changed: other rate, latency, or channels
  A->>A: accept the new format, reset the canceller
```

The stream stays the same object, but its format and its latency can change. An application that reads the format only once plays at the wrong speed, or has an echo.

### 5. Disconnection of a camera during streaming

```mermaid
---
title: Camera disconnected during streaming
---
sequenceDiagram
  participant K as uvcvideo
  participant S as v4l2src
  participant B as Bus
  participant A as Application
  participant D as udevd
  K->>K: cancel the USB transfers, wake up poll
  K-->>S: DQBUF returns ENODEV
  S->>B: ERROR: Could not read from resource
  S->>S: EOS or error flow to the rest
  B-->>A: message error
  A->>S: state NULL: close the descriptor
  K-->>D: remove video0
  D-->>A: udev remove
  Note over K: The number 0 is free only when all descriptors are closed
```

If the application keeps the descriptor, the kernel cannot free the minor number. The camera then returns as `/dev/video1`. This is the usual origin of "the number changes at each reconnection".

### 6. Automatic recovery of a pipeline

```mermaid
---
title: Automatic recovery
---
sequenceDiagram
  participant A as Supervisor
  participant P as Pipeline
  participant U as udev
  participant T as Timer
  P-->>A: error
  A->>P: state NULL, release everything
  A->>T: retry in 0.1 s
  T-->>A: camera absent, wait
  U-->>A: add, ID_PATH is the expected one
  A->>A: wait for the end of the rules
  A->>P: build a new pipeline on the new node
  P-->>A: first buffer
  A->>A: log the gap, reset the retry delay
```

```mermaid
---
title: States of a supervisor
---
stateDiagram-v2
  [*] --> Searching
  Searching --> Starting : device found
  Searching --> Waiting : absent
  Waiting --> Starting : udev add
  Starting --> Running : first buffer
  Starting --> Backoff : error
  Running --> Waiting : removed
  Running --> Backoff : error, device present
  Running --> Backoff : no buffer for 3 s
  Backoff --> Searching : 0.1 s to 5 s
  Running --> [*] : stop
```

Three triggers lead out of the state "Running", and each covers a case that the others miss: the removal, an error without a removal (USB reset), and the silence of a camera that has stopped without any error.

## Recognizing the same device

| Identity | Same port, same device | Other port | Second identical device | Where |
|---|---|---|---|---|
| Kernel number | May change | Changes | Other | `card1`, `video0` |
| Physical path | Equal | Changes | Other | `ID_PATH`, `/dev/v4l/by-path` |
| Serial | Equal | Equal | Other, if the maker did his work | `ID_SERIAL_SHORT`, `/dev/v4l/by-id` |
| Vendor and product | Equal | Equal | **Equal** | `ID_VENDOR_ID`, `ID_MODEL_ID` |
| PipeWire `node.name` | Equal | Depends: with a serial, equal | Other (suffix) | `pw-dump` |
| Bluetooth address | Equal | — | Other | `api.bluez5.address` |

Many cheap devices have an empty serial number, or the same one for all units, such as `0001`. A robust application stores several properties and compares them in order: serial, then path, then vendor and product if only one device matches.

In the test, after one reconnection, the two sound cards had exchanged their numbers:

```console
before:  0 [Audio   ]: USB-Audio - QEMU    after:  0 [Loopback]: Loopback - Loopback
         1 [Loopback]: Loopback - Loopback         1 [Audio   ]: USB-Audio - QEMU USB Audio
```

A program that kept `hw:0` now plays into another device, without any error. `hw:CARD=Audio` was still right.

| Permission problem after a reconnection | Cause | Solution |
|---|---|---|
| `EACCES` for some milliseconds | Reaction to the kernel event | Listen to the group `udev` |
| `EACCES` always, only for a service | ACL only for the user of the seat | `SupplementaryGroups=video` |
| `ENOENT` in a container | The node was given at the start | `--device-cgroup-rule 'c 81:* rmw'` and a bind mount of `/dev`, or a restart |
| A `chmod` made by hand has disappeared | The node was created again | A udev rule |

## Programs in six languages

| Language | Program | Source of the events | Dependencies | Best for |
|---|---|---|---|---|
| C | `hotplug_udev.c` | libudev | libudev, alsa-lib | Services, embedded |
| C++ | `hotplug_gst.cpp` | `GstDeviceMonitor` | GStreamer | Applications with GStreamer |
| Go | `hotplug_netlink.go` | Kernel uevents | None | Static binaries, agents |
| Rust | `hotplug_alsa.rs` | ALSA control | alsa-lib | Jacks, volumes |
| Python | `hotplug_recover.py` | udev and GStreamer bus | pyudev, PyGObject | Recovery of a pipeline |
| Node.js | `hotplug_pipewire.mjs` | PipeWire registry | `pw-dump` | Desktop tools, Electron |

### C: libudev

The order of the operations is important: first listen, then enumerate. In the other order, a device that arrives between the two is lost.

```c file=examples/hotplug/hotplug_udev.c tag=main
int main(int argc, char **argv)
{
    static const char *subsystems[] = { "sound", "video4linux", "media", "drm" };
    struct udev *u = udev_new();
    struct udev_monitor *mon = udev_monitor_new_from_netlink(u, "udev"); /* after the rules */
    struct udev_enumerate *en = udev_enumerate_new(u);
    if (!mon || !en)
        return 1;
    for (int i = 0; i < 4; i++) {
        udev_monitor_filter_add_match_subsystem_devtype(mon, subsystems[i], NULL);
        udev_enumerate_add_match_subsystem(en, subsystems[i]);
    }
    /* Listen first, enumerate second. Otherwise a device can appear between the two. */
    udev_monitor_enable_receiving(mon);
    udev_enumerate_scan_devices(en);
    struct udev_list_entry *e;
    udev_list_entry_foreach(e, udev_enumerate_get_list_entry(en)) {
        struct udev_device *d = udev_device_new_from_syspath(u, udev_list_entry_get_name(e));
        if (d)
            handle(d, "list");
        udev_device_unref(d);
    }
    udev_enumerate_unref(en);
    printf("ready\n");
    fflush(stdout);

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigprocmask(SIG_BLOCK, &mask, NULL);
    struct itimerspec t = { .it_value.tv_sec = argc > 1 ? atoi(argv[1]) : 0 };
    struct pollfd p[3] = { { udev_monitor_get_fd(mon), POLLIN, 0 },
                           { signalfd(-1, &mask, SFD_CLOEXEC), POLLIN, 0 },
                           { timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC), POLLIN, 0 } };
    timerfd_settime(p[2].fd, 0, &t, NULL);
    while (poll(p, 3, -1) > 0 && !(p[1].revents | p[2].revents)) {
        struct udev_device *d = udev_monitor_receive_device(mon);
        if (d) {
            handle(d, udev_device_get_action(d));
            udev_device_unref(d);
        }
    }
    udev_monitor_unref(mon);
    udev_unref(u);
    return 0;
}
```

The filter keeps one event per device:

```c file=examples/hotplug/hotplug_udev.c tag=filter
/* One physical device creates many events (card, control, PCM, sequencer). Keep the useful one:
 * for sound, the "change" event with SOUND_INITIALIZED, sent when all the nodes are ready. */
static int interesting(struct udev_device *d, const char *action)
{
    const char *sub = udev_device_get_subsystem(d), *name = udev_device_get_sysname(d);
    if (!strcmp(sub, "video4linux"))
        return !strncmp(name, "video", 5);
    if (!strcmp(sub, "sound"))
        return !strncmp(name, "card", 4) && (strcmp(action, "remove") == 0 ||
               udev_device_get_property_value(d, "SOUND_INITIALIZED"));
    if (!strcmp(sub, "drm")) /* a cable was connected or removed */
        return udev_device_get_property_value(d, "HOTPLUG") || !strcmp(action, "list");
    return !strcmp(sub, "media");
}

static void handle(struct udev_device *d, const char *action)
{
    if (!interesting(d, action))
        return;
    print_device(d, action);
    const char *name = udev_device_get_sysname(d);
    if (strcmp(action, "remove") && !strncmp(name, "card", 4) &&
        !strcmp(udev_device_get_subsystem(d), "sound"))
        printf("        %s\n", has_capture(atoi(name + 4)) ? "microphone or line input available"
                                                          : "playback only");
    fflush(stdout);
}
```

And the identity comes from the properties:

```c file=examples/hotplug/hotplug_udev.c tag=identity
/* The names card1 and video3 follow the order of arrival. These properties survive. */
static void print_device(struct udev_device *d, const char *action)
{
    const char *serial = udev_device_get_property_value(d, "ID_SERIAL");
    const char *path = udev_device_get_property_value(d, "ID_PATH");
    const char *node = udev_device_get_devnode(d);
    printf("%-7s %-12s %-20s id=%s port=%s\n", action, udev_device_get_subsystem(d),
           node ? node : udev_device_get_sysname(d), serial ? serial : "-", path ? path : "-");
}

/* A sound card with at least one capture PCM is a possible microphone */
static int has_capture(int card)
{
    char name[16];
    snd_ctl_t *ctl;
    snd_pcm_info_t *info;
    int dev = -1, found = 0;
    snprintf(name, sizeof name, "hw:%d", card);
    if (snd_ctl_open(&ctl, name, SND_CTL_NONBLOCK) < 0)
        return 0;
    snd_pcm_info_alloca(&info);
    while (!found && snd_ctl_pcm_next_device(ctl, &dev) == 0 && dev >= 0) {
        snd_pcm_info_set_device(info, dev);
        snd_pcm_info_set_stream(info, SND_PCM_STREAM_CAPTURE);
        found = snd_ctl_pcm_info(ctl, info) == 0;
    }
    snd_ctl_close(ctl);
    return found;
}
```

```console
$ ./hotplug_udev
list    sound        card0     id=QEMU_QEMU_USB_Audio_SERIAL port=pci-0000:00:0a.0-usb-0:1:1.0
        playback only
ready
remove  sound        card0     id=QEMU_QEMU_USB_Audio_SERIAL port=pci-0000:00:0a.0-usb-0:1:1.0
change  sound        card1     id=QEMU_QEMU_USB_Audio_SERIAL port=pci-0000:00:0a.0-usb-0:1:1.0
        playback only
```

### C++: GstDeviceMonitor

The monitor gives a `GstDevice`, and the device creates the right source element, already configured. The application does not need to know if it is ALSA, PipeWire, or V4L2.

```cpp file=examples/hotplug/hotplug_gst.cpp tag=monitor
int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    std::unique_ptr<GstDeviceMonitor, Deleter<gst_object_unref>> mon{ gst_device_monitor_new() };
    gst_device_monitor_add_filter(mon.get(), "Video/Source", nullptr);
    gst_device_monitor_add_filter(mon.get(), "Audio/Source", nullptr);
    gst_device_monitor_add_filter(mon.get(), "Audio/Sink", nullptr);
    // A provider can hide another one: libcamera and PipeWire hide V4L2. A virtual camera
    // that they do not publish is then invisible, unless all the providers are requested.
    gst_device_monitor_set_show_all_devices(mon.get(), g_getenv("SHOW_ALL") != nullptr);
    std::unique_ptr<GstBus, Deleter<gst_object_unref>> bus{ gst_device_monitor_get_bus(
        mon.get()) };
    if (!gst_device_monitor_start(mon.get()))
        return std::println("no device provider could start"), 1;
    GList *list = gst_device_monitor_get_devices(mon.get());
    for (GList *l = list; l; l = l->next)
        show("list", GST_DEVICE(l->data));
    g_list_free_full(list, gst_object_unref);
    std::println("ready");
    std::fflush(stdout);

    const gint64 end =
        argc > 1 ? g_get_monotonic_time() + std::atoi(argv[1]) * G_USEC_PER_SEC : G_MAXINT64;
    while (g_get_monotonic_time() < end) {
        Message msg{ gst_bus_timed_pop(bus.get(), 200 * GST_MSECOND) };
        if (!msg)
            continue;
        GstDevice *raw = nullptr;
        if (GST_MESSAGE_TYPE(msg.get()) == GST_MESSAGE_DEVICE_ADDED) {
            gst_message_parse_device_added(msg.get(), &raw);
            Object dev{ raw };
            show("added", raw);
            // The device creates the right source element, already configured
            GstElement *src = gst_device_create_element(raw, nullptr);
            if (src) {
                std::println("         element: {}",
                             GST_OBJECT_NAME(gst_element_get_factory(src)));
                gst_object_unref(gst_object_ref_sink(src));
            }
        } else if (GST_MESSAGE_TYPE(msg.get()) == GST_MESSAGE_DEVICE_REMOVED) {
            gst_message_parse_device_removed(msg.get(), &raw);
            Object dev{ raw };
            show("removed", raw);
        }
    }
    gst_device_monitor_stop(mon.get());
}
```

```cpp file=examples/hotplug/hotplug_gst.cpp tag=raii
template <auto Free> struct Deleter { void operator()(auto *p) const { Free(p); } };
using Object = std::unique_ptr<GstDevice, Deleter<gst_object_unref>>;
using Props = std::unique_ptr<GstStructure, Deleter<gst_structure_free>>;
using Caps = std::unique_ptr<GstCaps, Deleter<gst_caps_unref>>;
using Text = std::unique_ptr<gchar, Deleter<g_free>>;
using Message = std::unique_ptr<GstMessage, Deleter<gst_message_unref>>;

static void show(const char *what, GstDevice *raw)
{
    Text name{ gst_device_get_display_name(raw) }, klass{ gst_device_get_device_class(raw) };
    Caps caps{ gst_device_get_caps(raw) };
    Props props{ gst_device_get_properties(raw) };
    std::string path = "-";
    for (const char *key : { "device.path", "api.alsa.path", "node.name", "object.path" })
        if (const char *v = props ? gst_structure_get_string(props.get(), key) : nullptr) {
            path = v;
            break;
        }
    std::println("{:<8} {:<14} \"{}\" {} ({} caps structures)", what, klass.get(), name.get(),
                 path, caps ? gst_caps_get_size(caps.get()) : 0);
    std::fflush(stdout);
}
```

Two observations from the test. The devices that were present at the start came twice: in the list, and as `added` messages. Remove the duplicates. And without `show-all-devices`, the virtual camera was not listed ([Chapter 23](../23-video-device-enumeration/README.md) explains why).

### Go: kernel events without a library

```go file=examples/hotplug/hotplug_netlink.go tag=uevent
type uevent struct {
	action, devpath string
	env             map[string]string
}

// A kernel uevent is "ACTION@DEVPATH", then KEY=VALUE strings, all separated by NUL bytes.
func parse(b []byte) (uevent, bool) {
	fields := bytes.Split(bytes.TrimRight(b, "\x00"), []byte{0})
	action, path, ok := strings.Cut(string(fields[0]), "@")
	if !ok {
		return uevent{}, false
	}
	e := uevent{action, path, map[string]string{}}
	for _, f := range fields[1:] {
		if k, v, ok := strings.Cut(string(f), "="); ok {
			e.env[k] = v
		}
	}
	return e, true
}

func listen(ctx context.Context) (<-chan uevent, error) {
	const kernelGroup = 1 // group 2 carries the events of udevd, in a private binary format
	fd, err := syscall.Socket(syscall.AF_NETLINK, syscall.SOCK_RAW|syscall.SOCK_CLOEXEC,
		syscall.NETLINK_KOBJECT_UEVENT)
	if err != nil {
		return nil, err
	}
	if err = syscall.Bind(fd, &syscall.SockaddrNetlink{Family: syscall.AF_NETLINK,
		Groups: kernelGroup}); err != nil {
		return nil, err
	}
	// A receive timeout lets the loop notice the end of the context
	tv := syscall.NsecToTimeval((200 * time.Millisecond).Nanoseconds())
	_ = syscall.SetsockoptTimeval(fd, syscall.SOL_SOCKET, syscall.SO_RCVTIMEO, &tv)
	out := make(chan uevent)
	go func() {
		defer close(out)
		defer syscall.Close(fd)
		buf := make([]byte, 64*1024)
		for ctx.Err() == nil {
			n, from, err := syscall.Recvfrom(fd, buf, 0)
			if err != nil {
				continue // EAGAIN; ENOBUFS means that events were lost: enumerate again
			}
			if sa, ok := from.(*syscall.SockaddrNetlink); !ok || sa.Pid != 0 {
				continue // only the kernel has port id 0: ignore forged messages
			}
			if e, ok := parse(buf[:n]); ok {
				out <- e
			}
		}
	}()
	return out, nil
}

```

This program sees the devices before udev. Wait for the rights, or use it only to observe. If the socket buffer overflows, `recvfrom` returns `ENOBUFS`: events were lost, so enumerate again.

### Rust: jacks and volumes

Plugging a headset into the 3.5 mm jack creates **no** udev event: the card was always there. The driver changes a control named `... Jack`.

```rust file=examples/hotplug/hotplug_alsa.rs tag=ffi
#[link(name = "asound")]
extern "C" {
    fn snd_ctl_open(ctl: *mut *mut c_void, name: *const c_char, mode: c_int) -> c_int;
    fn snd_ctl_close(ctl: *mut c_void) -> c_int;
    fn snd_ctl_subscribe_events(ctl: *mut c_void, subscribe: c_int) -> c_int;
    fn snd_ctl_wait(ctl: *mut c_void, timeout_ms: c_int) -> c_int;
    fn snd_ctl_read(ctl: *mut c_void, event: *mut c_void) -> c_int;
    fn snd_ctl_event_malloc(event: *mut *mut c_void) -> c_int;
    fn snd_ctl_event_free(event: *mut c_void);
    fn snd_ctl_event_elem_get_mask(event: *const c_void) -> c_uint;
    fn snd_ctl_event_elem_get_name(event: *const c_void) -> *const c_char;
    fn snd_ctl_event_elem_get_numid(event: *const c_void) -> c_uint;
    fn snd_strerror(err: c_int) -> *const c_char;
}
const MASK_REMOVE: c_uint = !0;
const MASK_VALUE: c_uint = 1;
const MASK_ADD: c_uint = 4;

fn check(rc: c_int) -> Result<c_int, String> {
    if rc < 0 {
        // SAFETY: snd_strerror returns a static string
        Err(unsafe { CStr::from_ptr(snd_strerror(rc)) }.to_string_lossy().into_owned())
    } else {
        Ok(rc)
    }
}
```

```rust file=examples/hotplug/hotplug_alsa.rs tag=events
struct Control(*mut c_void, *mut c_void); // handle, reusable event

#[derive(Debug)]
struct Change { numid: u32, name: String, what: &'static str }

impl Control {
    fn open(card: &str) -> Result<Self, String> {
        let name = CString::new(card).map_err(|e| e.to_string())?;
        let mut c = Control(std::ptr::null_mut(), std::ptr::null_mut());
        // SAFETY: both functions initialize the pointer that they receive
        unsafe {
            check(snd_ctl_open(&mut c.0, name.as_ptr(), 0))?;
            check(snd_ctl_event_malloc(&mut c.1))?;
            check(snd_ctl_subscribe_events(c.0, 1))?;
        }
        Ok(c)
    }
    fn next(&mut self, timeout: Duration) -> Result<Option<Change>, String> {
        // SAFETY: the handle and the event live as long as self
        unsafe {
            if check(snd_ctl_wait(self.0, timeout.as_millis() as c_int))? == 0 {
                return Ok(None);
            }
            check(snd_ctl_read(self.0, self.1))?;
            let mask = snd_ctl_event_elem_get_mask(self.1);
            let what = match mask {
                MASK_REMOVE => "removed",
                m if m & MASK_ADD != 0 => "added",
                m if m & MASK_VALUE != 0 => "value",
                _ => "info",
            };
            let name = CStr::from_ptr(snd_ctl_event_elem_get_name(self.1));
            Ok(Some(Change { numid: snd_ctl_event_elem_get_numid(self.1),
                             name: name.to_string_lossy().into_owned(), what }))
        }
    }
}
impl Drop for Control {
    fn drop(&mut self) {
        // SAFETY: each pointer is freed once
        unsafe {
            if !self.1.is_null() { snd_ctl_event_free(self.1); }
            if !self.0.is_null() { snd_ctl_close(self.0); }
        }
    }
}

fn main() {
    let mut args = std::env::args().skip(1);
    let card = args.next().unwrap_or_else(|| "hw:0".into());
    let secs: u64 = args.next().and_then(|s| s.parse().ok()).unwrap_or(u64::MAX / 4);
    let end = Instant::now() + Duration::from_secs(secs.min(1 << 32));
    let mut ctl = match Control::open(&card) {
        Ok(c) => c,
        Err(e) => { eprintln!("{card}: {e}"); std::process::exit(1) }
    };
    println!("ready");
    while Instant::now() < end {
        match ctl.next(Duration::from_millis(200)) {
            Ok(None) => {}
            Ok(Some(c)) if c.name.ends_with("Jack") =>
                println!("jack    {} {:?}", c.numid, c.name),
            Ok(Some(c)) => println!("{:<7} {} {:?}", c.what, c.numid, c.name),
            Err(e) => { println!("card lost: {e}"); break } // the driver was unbound
        }
    }
}
```

```console
$ ./hotplug_alsa hw:Loopback
ready
value   2 "PCM Notify"
card lost: No such device
```

### Python: a camera pipeline that recovers

This is the supervisor of scenario 6, complete:

```python file=examples/hotplug/hotplug_recover.py tag=recover
class Recorder:
    BACKOFF = (0.1, 0.2, 0.5, 1, 2, 5)

    def __init__(self, match, sink):
        self.key, _, self.value = match.partition("=")
        self.sink = sink
        self.ctx = pyudev.Context()
        self.pipeline = self.node = None
        self.frames = self.total = self.starts = self.attempt = self.last_total = 0
        self.lost_at = None

    def log(self, text):
        print(f"{time.monotonic() - T0:7.3f} {text}", flush=True)

    def matches(self, dev):
        if dev.get(self.key) != self.value and dev.sys_name != self.value:
            return False
        return ":capture:" in dev.get("ID_V4L_CAPABILITIES", "")  # skip the metadata node

    def find(self):
        for d in self.ctx.list_devices(subsystem="video4linux"):
            if self.matches(d) and d.device_node:
                return d.device_node
        return None

    def start(self):
        if self.pipeline:
            return False
        node = self.find()
        if not node:
            self.log("camera absent, waiting for udev")
            return False
        self.node, self.frames = node, 0
        self.pipeline = Gst.parse_launch(
            f"v4l2src name=src device={node} ! videoconvert ! "
            f"identity name=count signal-handoffs=true ! {self.sink}"
        )
        self.pipeline.get_by_name("count").connect("handoff", self.on_frame)
        bus = self.pipeline.get_bus()
        bus.add_signal_watch()
        bus.connect("message::error", self.on_error)
        self.starts += 1
        self.log(f"start #{self.starts} on {node}")
        if self.pipeline.set_state(Gst.State.PLAYING) == Gst.StateChangeReturn.FAILURE:
            self.stop("cannot start")
            self.retry()
        return False  # GLib: do not call again

    def stop(self, reason):
        if not self.pipeline:
            return
        self.log(f"stop: {reason}, {self.frames} frames from {self.node}")
        self.pipeline.get_bus().remove_signal_watch()
        self.pipeline.set_state(Gst.State.NULL)  # closes the device
        self.pipeline = None
        self.lost_at = time.monotonic()

    def retry(self):
        delay = self.BACKOFF[min(self.attempt, len(self.BACKOFF) - 1)]
        self.attempt += 1
        self.log(f"retry in {delay} s")
        GLib.timeout_add(int(delay * 1000), self.start)

    def on_frame(self, _element, _buffer):  # streaming thread
        self.frames += 1
        self.total += 1
        if self.frames == 1:
            gap = (
                f", {time.monotonic() - self.lost_at:.3f} s without images"
                if self.lost_at
                else ""
            )
            self.log(f"first frame{gap}")
            self.attempt = 0

    def on_error(self, _bus, msg):
        err, _debug = msg.parse_error()
        self.stop(err.message)
        self.retry()  # covers errors without a disconnection

    def on_udev(self, _observer, dev):
        if dev.action == "remove" and dev.device_node == self.node:
            self.log(f"udev: {dev.device_node} removed")
            self.stop("camera disconnected")
        elif dev.action == "add" and self.matches(dev):
            self.log(f"udev: {dev.device_node} added")
            GLib.idle_add(self.start)

    def watchdog(self):
        """A camera can stop sending images without any error: compare the counter every 3 s."""
        if self.pipeline and self.total == self.last_total:
            self.stop("no image for 3 s")
            self.retry()
        self.last_total = self.total
        return True


```

```console
$ ./hotplug_recover.py ID_PATH=platform-vivid.0
 44.460 start #1 on /dev/video0
 44.526 first frame
 45.634 stop: Could not read from resource., 95 frames from /dev/video0
 45.639 retry in 0.1 s
 45.741 camera absent, waiting for udev
 46.028 udev: /dev/video0 removed
 46.873 udev: /dev/video0 added
 46.897 start #2 on /dev/video0
 46.970 first frame, 1.331 s without images
```

The camera was absent for one second. The pipeline needed 97 ms after the udev event to give a picture. Note the order: the error of the stream came 0.4 s **before** the udev event.

### Node.js: the PipeWire graph

`pw-dump --monitor` prints an array for the initial state, then an array for each change. They follow each other without a separator, so `JSON.parse` on the complete stream fails. The generator counts the brackets:

```javascript file=examples/hotplug/hotplug_pipewire.mjs tag=stream
// pw-dump prints one JSON array for the initial state, then one array for each change.
// The arrays are not separated: count the brackets, outside of the strings, to find their ends.
function* arrays(state, chunk) {
  for (const c of chunk) {
    state.text += c;
    if (state.inString) {
      if (state.escaped) state.escaped = false;
      else if (c === '\\') state.escaped = true;
      else if (c === '"') state.inString = false;
    } else if (c === '"') state.inString = true;
    else if (c === '[' || c === '{') state.depth++;
    else if ((c === ']' || c === '}') && --state.depth === 0) {
      yield JSON.parse(state.text);
      state.text = '';
    }
  }
}
```

```javascript file=examples/hotplug/hotplug_pipewire.mjs tag=watch
const nodes = new Map();
const KIND = { 'Audio/Source': 'microphone', 'Audio/Sink': 'output', 'Video/Source': 'camera',
               'Audio/Source/Virtual': 'virtual microphone' };

function update(object, initial) {
  if (object.info === null || object.info === undefined) {        // the object was removed
    const old = nodes.get(object.id);
    if (old) console.log(`removed ${old.kind.padEnd(18)} ${old.name}`);
    nodes.delete(object.id);
    return;
  }
  const p = object.info.props ?? {};
  const kind = KIND[p['media.class']];
  if (object.type !== 'PipeWire:Interface:Node' || !kind) return;
  const known = nodes.get(object.id);
  const now = { kind, name: p['node.name'], state: object.info.state };
  nodes.set(object.id, now);
  if (!known)
    console.log(initial ? 'list   ' : 'added  ', kind.padEnd(18), now.name,
                `"${p['node.description']}"`);
  else if (known.state !== now.state)
    console.log(`state   ${kind.padEnd(18)} ${now.name}: ${known.state} -> ${now.state}`);
}

const child = spawn('pw-dump', ['--monitor', '--no-colors'],
                    { stdio: ['ignore', 'pipe', 'inherit'] });
child.on('error', (e) => { console.error(`cannot run pw-dump: ${e.message}`); process.exit(1); });
child.on('exit', (code) => {
  console.log(`pw-dump ended (${code ?? 'signal'})`);
  process.exit(code ?? 0);
});
const state = { text: '', depth: 0, inString: false, escaped: false };
let first = true;
child.stdout.setEncoding('utf8').on('data', (chunk) => {
  for (const list of arrays(state, chunk)) {
    for (const object of list) update(object, first);
    if (first) console.log('ready');
    first = false;
  }
});
process.on('SIGTERM', () => child.kill('SIGTERM'));
if (process.argv[2]) setTimeout(() => child.kill('SIGTERM'), Number(process.argv[2]) * 1000);
```

```console
$ node hotplug_pipewire.mjs
removed microphone         alsa_input.platform-snd_aloop.0.analog-stereo
removed output             alsa_output.usb-QEMU_QEMU_USB_Audio_SERIAL-00.analog-stereo
added   output             auto_null "Dummy Output"
removed output             auto_null
added   output             alsa_output.platform-snd_aloop.0.analog-stereo "Loopback Analog Stereo"
added   microphone         alsa_input.platform-snd_aloop.0.analog-stereo "Loopback Analog Stereo"
```

When the last output leaves, WirePlumber creates `auto_null`. The applications continue to play into nothing, and do not stop. An application must therefore not conclude "there is a sink, so there is sound".

### Other interfaces

```bash
pactl subscribe                                   # PulseAudio: 'new', 'change', 'remove'
udevadm monitor --property --subsystem-match=drm  # screens: HOTPLUG=1
cam -m                                            # libcamera
bluetoothctl                                      # Bluetooth: Connected: yes / no
ip monitor link address                           # network
wpctl status; pw-mon                              # PipeWire
```

In C, the PulseAudio API needs `pa_context_set_subscribe_callback()` and `pa_context_subscribe()` with a mask. The event carries only a type and an index. Ask for the details with `pa_context_get_source_info_by_index()`, and accept that the object may already have gone.

In libcamera, connect `CameraManager::cameraAdded` and `cameraRemoved` **before** `start()`, and `Camera::disconnected` for the camera in use. In DRM, after `HOTPLUG=1`, call `drmModeGetConnector()` to probe the outputs again.

## Recovery strategies

| Strategy | Gap | Complexity | When |
|---|---|---|---|
| Stop with a clear message | Total | None | Command-line tools, tests |
| Restart the process (systemd `Restart=on-failure`) | 1 to 5 s | Low | Services that do only one thing |
| Rebuild the pipeline in the process | 0.1 to 1 s | Medium | Recorders, streaming |
| Replace only the source branch | A few frames | High | Mixers, live productions |
| Continue with silence and a black picture, then switch | None in the output | High | Broadcast: the encoder never stops |
| Leave it to the sound server | 0.1 to 1 s | None | Desktop audio |

For the last-but-one line, GStreamer offers `fallbackswitch` and `fallbacksrc` (plug-in `gst-plugins-rs`), or `audiomixer` and `compositor` with a permanent test source. The time stamps of the output stay continuous, and the receiver sees no interruption.

### Cleaning

The order matters, because each step frees what the next one needs:

1. Stop the timers and the callbacks of the old stream.
2. Stop the stream (`STREAMOFF`, `snd_pcm_drop`, state `NULL`). Ignore `ENODEV` here.
3. Unmap and free the buffers, including the DMA-BUF descriptors given to the GPU or to the encoder.
4. Close the node. Without this, the kernel keeps the old number.
5. Enumerate again, by identity.
6. Build a new stream. Read all the capabilities again: the device may be on a slower port now.
7. Mark the discontinuity: new segment, `DISCONT` flag, or a new file.

| Mistake | Effect |
|---|---|
| Retry in a loop without a delay | 100 % of a CPU, a full log |
| Retry with a fixed name | Another device, or never |
| No limit on the reaction to `change` events | A loop: opening the device can create events |
| No timeout on the first frame | "Recovered", but frozen |
| `sleep(2)` after the event | Works on your machine: wait for udev, then retry with a backoff |
| Freeing in the callback of the event | Deadlock or crash: change the thread first |

## Testing without hands

Removing a plug 200 times is not a test method. The kernel can simulate it:

| Method | Simulates | Needs |
|---|---|---|
| `echo 1-1 > /sys/bus/usb/drivers/usb/unbind`, then `bind` | Removal and return of a USB device | Root; the port number |
| `echo 0 > /sys/bus/usb/devices/1-1/authorized` | Device refused by the system | Root |
| `echo vivid.0 > /sys/bus/platform/drivers/vivid/unbind` | Camera without hardware | Module `vivid` |
| `modprobe -r snd-aloop` | Sound card; refused while it is used | Root |
| `uhubctl -a cycle -p 2` | Real power cut | A hub with switched ports |
| QEMU monitor: `device_del`, `device_add usb-audio` | USB in a virtual machine | QEMU |
| `v4l2-ctl` with the control `disconnect` of vivid | `ENODEV` on a running camera | Module `vivid` |

`unbind` follows the same path in the kernel as a true removal: `disconnect()` of the driver, uevents, `ENODEV`. It does not reproduce the electrical problems, the hub errors, and the devices that return in a bad state.

```bash
VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" \
    tests/run.sh tests/hotplug.vm.sh
```

This test runs the six programs together. It removes and returns a USB card, a loopback card, and a camera, and it checks 15 results. All passed. Not tested: a real plug, Bluetooth, screens, and the microphone of a USB device (the USB card of QEMU has only an output; the microphone was the loopback card).

LAB-DBG-13 looks at the events of a USB sound card, and LAB-DBG-14 at the recovery of a camera.

## Summary

- Combine two signals: the error of the stream for the end, and the udev or registry event for the return.
- Listen first, enumerate second. React to udev, not to the kernel.
- Identify a device by its serial or its path. After a reconnection the numbers can point to another device.
- Close everything after a removal, or the device returns under another number.
- Rebuild with a backoff, a timeout on the first frame, and a watchdog.
- Decide what the user wants: continue with another device, or stop and mark the gap.
- Test with `unbind` and `bind` in a virtual machine, hundreds of times.
