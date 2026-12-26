# Six Languages, One Task: Devices and Performance

This chapter solves five tasks in C, C++23, Go, Rust, Python 3, and Node.js: list the sound devices, list the cameras, share video frames between processes, write logs that a machine can read, and measure a program. The six programs of a task give the **same output**, and the tests compare them. Read one language to learn the task; read two to learn the difference.

The programs are in `examples/cookbook/devices/`. The listings show the essential part of each file.

## What is covered, and where

| Subject | File in each language directory | Interoperability |
|---|---|---|
| Sound devices | `audio` | Same JSON output |
| Cameras | `video` | Same JSON output |
| Shared frames | `frames` (`native.c` for Node.js) | 36 pairs of sender and receiver |
| JSON logs | `logjson` | Same fields |
| Benchmark | `bench` | Same JSON output |

Two other subjects have their programs in other chapters:

| Subject | C | C++23 | Go | Rust | Python 3 | Node.js |
|---|---|---|---|---|---|---|
| [Hotplug](../33-device-hotplug/README.md) | udev | GStreamer | Netlink | ALSA | Recovery | PipeWire |
| [Diagnosis](../37-application-debugging/README.md) | GStreamer | FFmpeg | V4L2 | ALSA | LibVLC | PipeWire |

Their files are in `examples/hotplug/` and `examples/diagnostics/`.

### Run the programs

```bash
tests/run.sh tests/cookbook-devices-enum.vm.sh     # virtual cards and cameras
tests/run.sh tests/cookbook-devices-frames.sh      # 36 pairs of sender and receiver
tests/run.sh tests/cookbook-devices-logs.sh        # logs and benchmark
```

The times in this chapter were measured on a laptop that had other work. Compare the languages with each other; do not use the values as absolute performance.

## Enumerate the sound devices

### Theory

ALSA does not have a list of supported modes. A PCM has a **configuration space**: the set of all combinations of format, rate, channels, and buffer. `snd_pcm_hw_params_any()` fills the space with all that is possible; each `set` function makes it smaller. To enumerate, fill it and read the limits, then stop.

```mermaid
---
title: From the card to the limits of one PCM
---
flowchart LR
  A["snd_card_next: 0, 1, ..."]:::kernel --> B["snd_ctl_pcm_next_device"]:::kernel
  B --> C["snd_pcm_open hw:C,D, playback or capture"]:::kernel
  C -->|ENOENT| N[Direction does not exist]:::bad
  C -->|EBUSY| M[Used by another program]:::bad
  C --> D["hw_params_any: the full space"]:::good
  D --> E["get_channels_min and max, get_rate_min and max, test_format"]:::user
```

| Subject | Rule |
|---|---|
| `hw:0,0` or `default` | Open `hw:` to see the hardware. `default` and `plughw:` convert, and accept almost everything |
| Independent limits | The limits are not all combinations. A card can refuse 192 kHz with 8 channels. Test the exact combination before you use it |
| `EBUSY` | PipeWire has the device. Use `SND_PCM_NONBLOCK`, or the program waits forever |
| Desktop | An application must normally ask PipeWire. Its nodes have names and routes, not card numbers |

### Practice

```bash
gcc -std=gnu17 -O2 -Wall -o audio examples/cookbook/devices/c/audio.c -lasound && ./audio
aplay -l; arecord -l                       # the same devices, for people
pw-dump | jq -r '.[].info.props | select(."media.class"? | strings | startswith("Audio/"))
    | "\(."media.class")  \(."node.name")"'        # the view of PipeWire
```

```json
{"pcm":"hw:0,0","card":"Loopback","direction":"PLAYBACK","channels":[1,32],"rates":[8000,768000],
 "formats":["S16_LE","S16_BE","S24_LE","S24_BE","S32_LE","S32_BE","FLOAT_LE", ...]}
{"pcm":"hw:1,0","card":"Dummy","direction":"CAPTURE","channels":[1,2],"rates":[5500,48000],
 "formats":["U8","S16_LE"]}
```

### C

```c file=examples/cookbook/devices/c/audio.c tag=audio
static void pcm(const char *card, int c, int d, snd_pcm_stream_t dir)
{
    char name[32];
    snd_pcm_t *h;
    snd_pcm_hw_params_t *p;
    unsigned cmin, cmax, rmin, rmax;
    int sub = 0;
    snprintf(name, sizeof name, "hw:%d,%d", c, d);
    if (snd_pcm_open(&h, name, dir, SND_PCM_NONBLOCK) < 0)
        return;                          /* no such direction, or busy (EBUSY) */
    snd_pcm_hw_params_alloca(&p);
    snd_pcm_hw_params_any(h, p);         /* "all that is possible", not a choice */
    snd_pcm_hw_params_get_channels_min(p, &cmin);
    snd_pcm_hw_params_get_channels_max(p, &cmax);
    snd_pcm_hw_params_get_rate_min(p, &rmin, &sub);
    snd_pcm_hw_params_get_rate_max(p, &rmax, &sub);
    printf("{\"pcm\":\"%s\",\"card\":\"%s\",\"direction\":\"%s\",\"channels\":[%u,%u],"
           "\"rates\":[%u,%u],\"formats\":[", name, card, snd_pcm_stream_name(dir),
           cmin, cmax, rmin, rmax);
    const char *sep = "";
    for (snd_pcm_format_t f = 0; f <= SND_PCM_FORMAT_LAST; f++)
        if (snd_pcm_hw_params_test_format(h, p, f) == 0) {
            printf("%s\"%s\"", sep, snd_pcm_format_name(f));
            sep = ",";
        }
    puts("]}");
    snd_pcm_close(h);
}
```

### C++23

`std::unique_ptr` with the closing function as deleter replaces all `close` calls and all error labels.

```cpp file=examples/cookbook/devices/cpp/audio.cpp tag=audio
using Pcm = std::unique_ptr<snd_pcm_t, decltype(&snd_pcm_close)>;
using Params = std::unique_ptr<snd_pcm_hw_params_t, decltype(&snd_pcm_hw_params_free)>;

void describe(const std::string &card, int c, int d, snd_pcm_stream_t dir) {
    const auto name = std::format("hw:{},{}", c, d);
    snd_pcm_t *raw = nullptr;
    if (snd_pcm_open(&raw, name.c_str(), dir, SND_PCM_NONBLOCK) < 0) return;
    const Pcm pcm(raw, snd_pcm_close);  // closed on each path, also with an exception
    snd_pcm_hw_params_t *space = nullptr;
    snd_pcm_hw_params_malloc(&space);
    const Params p(space, snd_pcm_hw_params_free);
    snd_pcm_hw_params_any(pcm.get(), p.get());

    // The four getters have the same shape: one small lambda replaces four local variables.
    int sub = 0;
    const auto get = [&](auto function, auto... more) {
        unsigned v = 0;
        function(p.get(), &v, more...);
        return v;
    };
    std::string formats;
    for (int f = 0; f <= SND_PCM_FORMAT_LAST; f++)
        if (const auto fmt = static_cast<snd_pcm_format_t>(f);
            snd_pcm_hw_params_test_format(pcm.get(), p.get(), fmt) == 0)
            formats +=
                std::format("{}\"{}\"", formats.empty() ? "" : ",", snd_pcm_format_name(fmt));
    std::println(R"({{"pcm":"{}","card":"{}","direction":"{}","channels":[{},{}],)"
                 R"("rates":[{},{}],"formats":[{}]}})",
                 name, card, snd_pcm_stream_name(dir), get(snd_pcm_hw_params_get_channels_min),
                 get(snd_pcm_hw_params_get_channels_max),
                 get(snd_pcm_hw_params_get_rate_min, &sub),
                 get(snd_pcm_hw_params_get_rate_max, &sub), formats);
}
```

### Go

```go file=examples/cookbook/devices/go/audio.go tag=audio
func describe(card string, c, d C.int, dir C.snd_pcm_stream_t) (r pcm, ok bool) {
	r = pcm{PCM: fmt.Sprintf("hw:%d,%d", c, d), Card: card,
		Direction: C.GoString(C.snd_pcm_stream_name(dir))}
	name := C.CString(r.PCM) // memory of C: the garbage collector does not see it
	defer C.free(unsafe.Pointer(name))
	var h *C.snd_pcm_t
	if C.snd_pcm_open(&h, name, dir, C.SND_PCM_NONBLOCK) < 0 {
		return r, false
	}
	defer C.snd_pcm_close(h)
	var p *C.snd_pcm_hw_params_t
	C.snd_pcm_hw_params_malloc(&p) // the "alloca" macros do not work with cgo
	defer C.snd_pcm_hw_params_free(p)
	C.snd_pcm_hw_params_any(h, p)
	var sub C.int
	C.snd_pcm_hw_params_get_channels_min(p, &r.Channels[0])
	C.snd_pcm_hw_params_get_channels_max(p, &r.Channels[1])
	C.snd_pcm_hw_params_get_rate_min(p, &r.Rates[0], &sub)
	C.snd_pcm_hw_params_get_rate_max(p, &r.Rates[1], &sub)
	for f := C.snd_pcm_format_t(0); f <= C.SND_PCM_FORMAT_LAST; f++ {
		if C.snd_pcm_hw_params_test_format(h, p, f) == 0 {
			r.Formats = append(r.Formats, C.GoString(C.snd_pcm_format_name(f)))
		}
	}
	return r, true
}

```

### Rust

The bindings are the interesting part. The body calls the functions in the same order as the C program.

```rust file=examples/cookbook/devices/rust/audio.rs tag=audio
extern "C" {
    fn snd_pcm_open(pcm: *mut P, name: *const c_char, stream: c_int, mode: c_int) -> c_int;
    fn snd_pcm_close(pcm: P) -> c_int;
    fn snd_pcm_hw_params_malloc(params: *mut P) -> c_int;
    fn snd_pcm_hw_params_free(params: P);
    fn snd_pcm_hw_params_any(pcm: P, params: P) -> c_int;
    fn snd_pcm_format_name(format: c_int) -> *const c_char;
    fn free(p: P);
}

/// The guard closes the device when it goes out of scope, like a file of the standard library.
struct Pcm(P);
impl Drop for Pcm {
    fn drop(&mut self) {
        unsafe { snd_pcm_close(self.0) };
    }
}
```

### Python 3

```python file=examples/cookbook/devices/python/audio.py tag=audio
alsa = ct.CDLL("libasound.so.2")
alsa.snd_pcm_format_name.restype = ct.c_char_p          # the default type, int, cuts pointers
alsa.snd_pcm_hw_params_free.argtypes = [ct.c_void_p]


def limits(function, params, *more):
    v = ct.c_uint()
    function(params, ct.byref(v), *more)
    return v.value


def describe(card, name, stream):
    pcm, p, sub = ct.c_void_p(), ct.c_void_p(), ct.c_int()
    if alsa.snd_pcm_open(ct.byref(pcm), name.encode(), stream, 1) < 0:      # 1: non-blocking
        return None
    try:
        alsa.snd_pcm_hw_params_malloc(ct.byref(p))
        alsa.snd_pcm_hw_params_any(pcm, p)
        a = alsa
        return {
            "pcm": name, "card": card, "direction": ("PLAYBACK", "CAPTURE")[stream],
            "channels": [limits(a.snd_pcm_hw_params_get_channels_min, p),
                         limits(a.snd_pcm_hw_params_get_channels_max, p)],
            "rates": [limits(a.snd_pcm_hw_params_get_rate_min, p, ct.byref(sub)),
                      limits(a.snd_pcm_hw_params_get_rate_max, p, ct.byref(sub))],
            "formats": [a.snd_pcm_format_name(f).decode() for f in range(53)
                        if a.snd_pcm_hw_params_test_format(pcm, p, f) == 0]}
    finally:
        alsa.snd_pcm_hw_params_free(p)
        alsa.snd_pcm_close(pcm)
```

### Node.js

Node.js has no access to C libraries without a native module. Parsing the text of a tool is acceptable for an inventory at the start of a program.

```javascript file=examples/cookbook/devices/nodejs/audio.mjs tag=audio
/** aplay prints the limits BEFORE it applies the options. 255 channels is refused by almost all
 *  cards: the program stops there, and nothing is played or recorded. */
function limits(name, direction) {
  const args = ['-D', name, '--dump-hw-params', '-c', '255', '-t', 'raw'];
  const [cmd, file] = direction === 'CAPTURE' ? ['arecord', '/dev/null'] : ['aplay', '/dev/zero'];
  const { stderr } = spawnSync(cmd, [...args, '-d', '1', file], {
    encoding: 'utf8', timeout: 5000, env: { ...process.env, LC_ALL: 'C' },    // stable text
  });
  const field = k => stderr.match(new RegExp(`^${k}: *(.*)$`, 'm'))?.[1] ?? '';
  const range = k => {                                          // "[8000 192000]" or "48000"
    const n = field(k).match(/\d+/g)?.map(Number) ?? [];
    return n.length === 1 ? [n[0], n[0]] : n;
  };
  const formats = field('FORMAT').trim().split(/\s+/).filter(Boolean);
  return formats.length ? { channels: range('CHANNELS'), rates: range('RATE'), formats } : null;
}

```

### Comparison

| Language | Library | Lines | CPU time | Peak memory | Trap |
|---|---|---|---|---|---|
| C | libasound | 52 | 8 ms | 1.8 MiB | `alloca` macros in a loop fill the stack: use one function for each device |
| C++23 | libasound | 57 | 13 ms | 2.7 MiB | `snd_pcm_close` returns a value: a deleter ignores it |
| Go | cgo | 78 | 17 ms | 5.4 MiB | `C.CString` must be freed; macros of C do not exist in cgo |
| Rust | FFI by hand | 88 | 10 ms | 2.1 MiB | A wrong signature compiles, and fails at run time. The crate `alsa` avoids it |
| Python 3 | `ctypes` | 55 | 76 ms | 8.8 MiB | Without `restype`, a pointer is cut to 32 bits |
| Node.js | `aplay` | 42 | 361 ms | 38 MiB | The text depends on the version and the locale: set `LC_ALL=C` |

CPU time contains the start of the interpreter. For Node.js, it contains one child process for each device and direction.

### Exercises

1. Add the smallest period size and the number of substreams to the output.
2. Print `"busy": true` instead of nothing for `EBUSY`, and find the owner in `/proc/asound/card0/pcm0p/sub0/status`.
3. Test the exact combination 96 kHz, `S24_3LE`, 8 channels. Compare the answer with the limits.

## Enumerate the cameras

### Theory

V4L2 is a set of `ioctl()` calls on `/dev/videoN`. The enumerations are nested: each pixel format has its sizes, and each size its intervals.

```mermaid
---
title: Nested enumerations of a V4L2 capture device
---
flowchart LR
  Q["QUERYCAP: device_caps"]:::kernel -->|no capture flag| X["Metadata or output node: ignore"]:::bad
  Q -->|capture| F["ENUM_FMT: index 0, 1, ... until EINVAL"]:::kernel
  F --> S["ENUM_FRAMESIZES: discrete or stepwise"]:::kernel
  S --> I["ENUM_FRAMEINTERVALS: a time, not a rate"]:::kernel
  I --> R["Largest size, best rate"]:::good
```

| Subject | Rule |
|---|---|
| `device_caps` | Capabilities of **this** node. `capabilities` describes the complete device: a webcam has a second node only for metadata |
| Number of the `ioctl` | Direction, size of the structure, letter `V`, number. A wrong size gives `ENOTTY` |
| Discrete or stepwise | Webcams give a list. ISPs and scalers give one range |
| Interval | 1/30 s is 30 frames/s. The smallest interval is the highest rate |
| FourCC, bit 31 | The same format in big-endian. It is not a letter: `AR12` and `AR12-BE` are two formats |
| Compressed formats | USB 2 carries about 1080p at 5 frames/s in `YUYV`: high rates exist only in `MJPG` or `H264` |

### Practice

```bash
./video | jq -r '"\(.device) \(.card)", (.formats | to_entries[] | "    \(.key) \(.value)")'
v4l2-ctl -d /dev/video0 --list-formats-ext            # the reference tool
```

```text
/dev/video0 vivid
    YUYV 3840x2160@15.00
    AR12-BE 3840x2160@15.00
/dev/video1 vimc
    BGR3 4096x2160@0.00
```

A rate of 0 means that the driver does not implement the enumeration of intervals, like `vimc`. The camera still works.

> [!NOTE]
> The first version of these programs failed the comparison: the driver `vivid` offers big-endian formats, and Python refused to decode the fourth byte as text. Tests with a virtual driver find this type of error before the first unusual camera does.

### C

```c file=examples/cookbook/devices/c/video.c tag=video
static void format(int fd, __u32 fourcc, const char *sep)
{
    __u32 w = 0, h = 0;
    double fps = 0;
    for (struct v4l2_frmsizeenum s = { .pixel_format = fourcc };
         xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &s) == 0; s.index++) {
        int d = s.type == V4L2_FRMSIZE_TYPE_DISCRETE;           /* or one range: stepwise */
        __u32 sw = d ? s.discrete.width : s.stepwise.max_width;
        __u32 sh = d ? s.discrete.height : s.stepwise.max_height;
        if ((__u64)sw * sh > (__u64)w * h)
            w = sw, h = sh;
        if (!d)
            break;
    }
    for (struct v4l2_frmivalenum i = { .pixel_format = fourcc, .width = w, .height = h };
         xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &i) == 0; i.index++) {
        /* An interval is a time: the SMALLEST one is the highest rate. */
        struct v4l2_fract f = i.type == V4L2_FRMIVAL_TYPE_DISCRETE ? i.discrete : i.stepwise.min;
        if (f.numerator && (double)f.denominator / f.numerator > fps)
            fps = (double)f.denominator / f.numerator;
        if (i.type != V4L2_FRMIVAL_TYPE_DISCRETE)
            break;
    }
    /* Bit 31 of the code means "the same format, big-endian": it is not a letter. */
    printf("%s\"%c%c%c%c%s\":\"%ux%u@%.2f\"", sep, fourcc & 127, fourcc >> 8 & 127,
           fourcc >> 16 & 127, fourcc >> 24 & 127, fourcc >> 31 ? "-BE" : "", w, h, fps);
}
```

### C++23

All V4L2 enumerations have the same shape. One template with `std::generator` describes it once.

```cpp file=examples/cookbook/devices/cpp/video.cpp tag=video
/// All V4L2 enumerations have the same shape: set "index", call, until the driver says EINVAL.
template <unsigned long Request, typename T>
std::generator<const T &> enumerate(int fd, T query) {
    for (query.index = 0; ioctl(fd, Request, &query) == 0; query.index++) co_yield query;
}

std::string best(int fd, __u32 fourcc) {
    __u32 w = 0, h = 0;
    v4l2_frmsizeenum sizes{};
    sizes.pixel_format = fourcc;
    for (const auto &s : enumerate<VIDIOC_ENUM_FRAMESIZES>(fd, sizes)) {
        const bool one = s.type == V4L2_FRMSIZE_TYPE_DISCRETE;
        const __u32 sw = one ? s.discrete.width : s.stepwise.max_width;
        const __u32 sh = one ? s.discrete.height : s.stepwise.max_height;
        if (__u64{sw} * sh > __u64{w} * h) w = sw, h = sh;
        if (!one) break;  // stepwise: a single answer describes all
    }
    // The intervals of the largest size: the same loop on VIDIOC_ENUM_FRAMEINTERVALS.
```

### Go

The binary has no dependency on the C library. The size and rate are read at fixed positions of the byte array.

```go file=examples/cookbook/devices/go/video.go tag=video
// Each structure is a byte array; the size is a part of the number of the ioctl. A wrong size
// gives ENOTTY, never a corrupted memory.
const (
	queryCap      = 2<<30 | 104<<16 | 'V'<<8 | 0 // _IOR('V', 0, struct v4l2_capability)
	enumFmt       = 3<<30 | 64<<16 | 'V'<<8 | 2  // _IOWR('V', 2, struct v4l2_fmtdesc)
	enumSizes     = 3<<30 | 44<<16 | 'V'<<8 | 74
	enumIntervals = 3<<30 | 52<<16 | 'V'<<8 | 75
)

var le = binary.LittleEndian

// enumerate calls f with each answer, until EINVAL or until f returns false.
func enumerate(fd uintptr, request uintptr, b []byte, f func([]byte) bool) {
	for i := uint32(0); ; i++ {
		le.PutUint32(b, i)
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, fd, request, uintptr(unsafe.Pointer(&b[0])))
		if e != 0 || !f(b) {
			return
		}
	}
}

```

### Rust

```rust file=examples/cookbook/devices/rust/video.rs tag=video
#[repr(C)]
struct SizeEnum { index: u32, format: u32, kind: u32, v: [u32; 6], reserved: [u32; 2] }
#[repr(C)]
struct IntervalEnum {
    index: u32, format: u32, w: u32, h: u32, kind: u32, v: [u32; 6], reserved: [u32; 2],
}

extern "C" {
    fn ioctl(fd: c_int, request: c_ulong, arg: *mut c_void) -> c_int;
}

/// _IOR (2) or _IOWR (3): the size of T is a part of the number.
const fn request<T>(direction: u64, number: u64) -> u64 {
    direction << 30 | (size_of::<T>() as u64) << 16 | (b'V' as u64) << 8 | number
}

fn call<T>(fd: c_int, direction: u64, number: u64, arg: &mut T) -> bool {
    // SAFETY: arg is exclusive and lives during the call; the kernel copies size_of::<T>() bytes.
    unsafe { ioctl(fd, request::<T>(direction, number) as c_ulong, (arg as *mut T).cast()) == 0 }
}

fn best(fd: c_int, format: u32) -> String {
    let (mut w, mut h, mut fps) = (0, 0, 0f64);
    let mut s = SizeEnum { index: 0, format, kind: 0, v: [0; 6], reserved: [0; 2] };
    while call(fd, 3, 74, &mut s) {
        let (sw, sh) = if s.kind == 1 { (s.v[0], s.v[1]) } else { (s.v[1], s.v[4]) };
        if u64::from(sw) * u64::from(sh) > u64::from(w) * u64::from(h) { (w, h) = (sw, sh) }
        if s.kind != 1 { break }                                  // 1: discrete
        s.index += 1;
    }
    let mut i = IntervalEnum { index: 0, format, w, h, kind: 0, v: [0; 6], reserved: [0; 2] };
    while call(fd, 3, 75, &mut i) {
        if i.v[0] > 0 { fps = fps.max(f64::from(i.v[1]) / f64::from(i.v[0])) }
        if i.kind != 1 { break }
        i.index += 1;
    }
    format!("{w}x{h}@{fps:.2}")
}
```

### Python 3

```python file=examples/cookbook/devices/python/video.py tag=video
QUERYCAP, ENUM_FMT = (0, "16s32s32s6I"), (2, "3I32s4s4I")
ENUM_SIZES, ENUM_INTERVALS = (74, "3I6I2I"), (75, "5I6I2I")


def call(fd, request, *values):
    """The size of the structure is computed from its description: no magic number."""
    number, layout = request
    direction = 2 if request is QUERYCAP else 3
    code = direction << 30 | struct.calcsize(layout) << 16 | ord("V") << 8 | number
    data = struct.pack(layout, *values) if values else bytes(struct.calcsize(layout))
    return struct.unpack(layout, fcntl.ioctl(fd, code, data))      # raises OSError


def enumerate_v4l2(fd, request, *fixed):
    size = len(struct.unpack(request[1], bytes(struct.calcsize(request[1]))))
    for index in range(1000):
        try:
            yield call(fd, request, index, *fixed, *[0] * (size - 1 - len(fixed)))
        except OSError:                                             # EINVAL: end of the list
            return


def best(fd, fourcc):
    code, w, h, fps = int.from_bytes(fourcc, "little"), 0, 0, 0
    for _, _, kind, *v in enumerate_v4l2(fd, ENUM_SIZES, code):
        w, h = max((w, h), (v[0], v[1]) if kind == 1 else (v[1], v[4]), key=lambda s: s[0] * s[1])
        if kind != 1:                                               # 1: discrete
            break
    for _, _, _, _, kind, num, den, *_ in enumerate_v4l2(fd, ENUM_INTERVALS, code, w, h):
        fps = max(fps, den / num if num else 0)
        if kind != 1:
            break
    return f"{w}x{h}@{fps:.2f}"
```

### Node.js

```javascript file=examples/cookbook/devices/nodejs/video.mjs tag=video
const ctl = (node, ...args) =>
  execFileSync('v4l2-ctl', ['-d', node, ...args],
    { encoding: 'utf8', env: { ...process.env, LC_ALL: 'C' } });

/** A small state machine: the text is a tree of formats, sizes, and intervals. */
export function parseFormats(text) {
  const formats = {};
  let fourcc, size, best;
  for (const line of text.split('\n')) {
    let m;
    if ((m = line.match(/^\s*\[\d+\]: '(.{4}(?:-BE)?)'/))) {
      fourcc = m[1];
      best = { area: -1, fps: 0, text: '0x0' };
      formats[fourcc] = '0x0@0.00';
    } else if ((m = line.match(/Size: (?:Discrete|Stepwise .* -|Continuous .* -) (\d+)x(\d+)/))) {
      size = { area: m[1] * m[2], fps: 0, text: `${m[1]}x${m[2]}` };
      if (size.area > best.area) best = size;
    } else if ((m = line.match(/Interval: .*?\((?:[\d.]+-)?([\d.]+) fps\)/))) {
      size.fps = Math.max(size.fps, +m[1]);
    } else continue;
    if (best.area >= 0) formats[fourcc] = `${best.text}@${best.fps.toFixed(2)}`;
  }
  return formats;
}
```

### Comparison

| Language | Access | Lines | CPU time | Peak memory | Trap |
|---|---|---|---|---|---|
| C | `ioctl` | 74 | 1 ms | 1.0 MiB | `EINTR` is not an error; a structure that is not zero gives random results |
| C++23 | `ioctl` | 74 | 5 ms | 2.0 MiB | A generator returns a reference: copy the value to keep it |
| Go | `syscall`, no cgo | 97 | 3 ms | 3.8 MiB | `uintptr(unsafe.Pointer(...))` only inside the call, or the collector can move the data |
| Rust | FFI, `repr(C)` | 84 | 3 ms | 1.5 MiB | Without `repr(C)`, the compiler changes the order of the fields |
| Python 3 | `fcntl`, `struct` | 76 | 76 ms | 8.2 MiB | `struct` adds padding with the native format; check the size with `calcsize` |
| Node.js | `v4l2-ctl` | 44 | 349 ms | 46 MiB | No `ioctl` exists in the platform |

### Exercises

1. Add the controls (`VIDIOC_QUERY_EXT_CTRL`): exposure, gain, focus.
2. Choose automatically the format with the lowest bandwidth for 1920x1080 at 30 frames/s.
3. Group the nodes by physical camera with `bus_info`.

## Share frames between processes

### Theory

A 1080p frame in I420 has 3.1 MB. A pipe copies it two times: from the producer to the kernel, then to the consumer. Shared memory copies nothing: both processes map the same pages, and only a small message says "frame 42 is in slot 2".

```mermaid
---
title: One descriptor at the start, then only small messages
---
sequenceDiagram
  participant S as Sender
  participant K as Unix socket
  participant R as Receiver
  S->>S: memfd_create, ftruncate, mmap, add seals
  S->>K: description of 20 bytes + descriptor (SCM_RIGHTS)
  K->>R: the kernel creates a new descriptor for the same file
  R->>R: check seals and size, mmap read-only
  loop each frame
    S->>S: write the pixels in a free slot
    S->>R: slot, sequence, time (16 bytes)
    R->>R: read the pixels in place
    R->>S: slot is free (4 bytes)
  end
```

| Element | Task |
|---|---|
| `memfd_create()` | A file in memory without a name. It disappears with the last descriptor: no cleanup after a crash |
| `SCM_RIGHTS` | Ancillary data that carries descriptors. The receiver needs no permission on a path |
| `F_SEAL_SHRINK` | The file cannot become smaller. **Without it, a hostile or broken sender causes `SIGBUS` in the receiver** |
| `F_SEAL_FUTURE_WRITE` | No new writable mapping. The mapping of the sender still works |
| `SOCK_SEQPACKET` | Keeps the limits of the messages and signals the end of the peer |
| Slots | The sender must not write in a slot that is still read. The answer gives the slot back; it is also the flow control |

**memfd or DMA-BUF?** Both are descriptors that travel with `SCM_RIGHTS`, but they are different memory.

| | memfd | DMA-BUF |
|---|---|---|
| Memory | Normal pages, with processor cache | Allocated by a driver: GPU, camera, display |
| Access by the processor | Always, fast | Possible with `mmap`, sometimes uncached; needs `DMA_BUF_IOCTL_SYNC` |
| Access by a GPU or a display | After an upload, or through `udmabuf` | Direct: import as texture, surface, or framebuffer |
| Description necessary | Width, height, format | Also the **modifier** (tiling), planes, and offsets |
| Synchronization | Your messages | Fences of the kernel |
| Use | Software codecs, analysis, tests | Zero-copy between hardware blocks, see [Chapter 28](../28-zero-copy-and-memory-management/README.md) |

PipeWire uses exactly this mechanism, with both memory types. GStreamer 1.24 and later has `unixfdsink` and `unixfdsrc`.

### Practice

```bash
./frames send /tmp/cam 200 100 &                    # C: 200 frames, 100 frames/s
python3 examples/cookbook/devices/python/frames.py recv /tmp/cam
```

```json
{"frames": 200, "errors": 0, "p50_us": 50, "p95_us": 93, "fps": 100}
```

The protocol is the same in all languages, thus all pairs work. Median time between "the frame is ready" and "the receiver knows it", in microseconds, at 100 frames/s:

| Sender, then receiver | C | C++23 | Go | Rust | Python | Node.js |
|---|---|---|---|---|---|---|
| **C** | 19 | 18 | 36 | 20 | 30 | 34 |
| **C++23** | 21 | 24 | 38 | 29 | 37 | 41 |
| **Go** | 33 | 42 | 55 | 36 | 55 | 63 |
| **Rust** | 37 | 36 | 44 | 29 | 35 | 49 |
| **Python** | 33 | 35 | 42 | 29 | 33 | 41 |
| **Node.js** | 34 | 30 | 102 | 57 | 94 | 99 |

The language is almost invisible: the pixels do not cross it. The same frames through a pipe reached 170 to 300 frames/s in [Chapter 18](../18-interoperability/README.md); here, all languages exceeded 2,000 frames/s, and the time was spent in filling the picture.

### C

```c file=examples/cookbook/devices/c/frames.c tag=frames
/* One message with an optional descriptor in the ancillary data. */
static ssize_t message(int s, void *data, size_t n, int *fd, int sending)
{
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } c = { 0 };
    struct iovec io = { data, n };
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = c.b,
                        .msg_controllen = sizeof c.b };
    if (sending) {
        c.h = (struct cmsghdr){ CMSG_LEN(sizeof(int)), SOL_SOCKET, SCM_RIGHTS };
        memcpy(CMSG_DATA(&c.h), fd, sizeof(int));
        return sendmsg(s, &m, MSG_NOSIGNAL);
    }
    ssize_t r = recvmsg(s, &m, MSG_CMSG_CLOEXEC);
    struct cmsghdr *h = CMSG_FIRSTHDR(&m);
    *fd = -1;
    if (h && h->cmsg_type == SCM_RIGHTS)
        memcpy(fd, CMSG_DATA(h), sizeof(int));          /* a new number, the same file */
    return r;
}

static uint8_t *create(int *fd)
{
    *fd = memfd_create("frames", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (*fd < 0 || ftruncate(*fd, SLOTS * SIZE))
        return MAP_FAILED;
    uint8_t *p = mmap(NULL, SLOTS * SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, *fd, 0);
    /* Nobody can change the size, and the receiver cannot write. Our mapping stays valid. */
    fcntl(*fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_FUTURE_WRITE | F_SEAL_SEAL);
    return p;
}
```

### C++23

```cpp file=examples/cookbook/devices/cpp/frames.cpp tag=frames
/// Owns a mapping and gives each slot as a span: the length travels with the pointer.
template <typename Byte>
class Frames {
    std::span<Byte> all_;
    std::uint32_t size_;

public:
    Frames(int fd, std::uint32_t n, std::uint32_t size) : size_(size) {
        const int access = std::is_const_v<Byte> ? PROT_READ : PROT_READ | PROT_WRITE;
        void *p = mmap(nullptr, std::size_t{n} * size, access, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) throw std::system_error(errno, std::generic_category(), "mmap");
        all_ = {static_cast<Byte *>(p), std::size_t{n} * size};
    }
    Frames(const Frames &) = delete;
    ~Frames() { munmap(const_cast<std::uint8_t *>(all_.data()), all_.size()); }
    std::span<Byte> operator[](std::uint32_t i) const {
        if (i >= all_.size() / size_) throw std::out_of_range("slot");  // data of a peer
        return all_.subspan(std::size_t{i} * size_, size_);
    }
};
```

### Go

```go file=examples/cookbook/devices/go/frames/main.go tag=frames
// open receives the description and the descriptor, and maps the frames read-only.
func open(c *net.UnixConn) (mem []byte, frame, n int, err error) {
	hello, oob := make([]byte, 20), make([]byte, unix.CmsgSpace(4))
	_, on, _, _, err := c.ReadMsgUnix(hello, oob)
	if err != nil {
		return
	}
	messages, err := unix.ParseSocketControlMessage(oob[:on])
	if err != nil || len(messages) == 0 {
		return nil, 0, 0, errors.New("no descriptor")
	}
	fds, err := unix.ParseUnixRights(&messages[0])
	if err != nil {
		return
	}
	defer unix.Close(fds[0]) // the mapping stays valid
	n, frame = int(le.Uint32(hello[12:])), int(le.Uint32(hello[16:]))
	seals, _ := unix.FcntlInt(uintptr(fds[0]), unix.F_GET_SEALS, 0)
	var st unix.Stat_t
	if unix.Fstat(fds[0], &st) != nil || string(hello[:4]) != "FRM1" ||
		seals&unix.F_SEAL_SHRINK == 0 || st.Size < int64(n)*int64(frame) {
		return nil, 0, 0, errors.New("bad hello")
	}
	mem, err = unix.Mmap(fds[0], 0, n*frame, unix.PROT_READ, unix.MAP_SHARED)
	return
}

```

### Rust

```rust file=examples/cookbook/devices/rust/frames.rs tag=frames
/// A negative result of the C library becomes an error with errno.
fn check(r: c_int) -> Result<c_int> {
    if r < 0 { Err(Error::last_os_error()) } else { Ok(r) }
}

/// A shared mapping. It gives slices, thus the borrow checker protects it after munmap().
struct Frames { p: *mut u8, slots: usize, size: usize }

impl Frames {
    fn map(fd: &OwnedFd, slots: u32, size: u32, access: c_int) -> Result<Self> {
        let (slots, size) = (slots as usize, size as usize);
        // SAFETY: a new mapping chosen by the kernel; the file has at least this size.
        let fd = fd.as_raw_fd();
        let p = unsafe { mmap(ptr::null_mut(), slots * size, access, MAP_SHARED, fd, 0) };
        if p == MAP_FAILED { return Err(Error::last_os_error()); }
        Ok(Self { p: p.cast(), slots, size })
    }
    fn slot(&self, i: u32) -> &[u8] {
        assert!((i as usize) < self.slots, "slot of the peer out of range");
        // SAFETY: in range. The other process writes only in slots that we gave back.
        unsafe { slice::from_raw_parts(self.p.add(i as usize * self.size), self.size) }
    }
    fn slot_mut(&mut self, i: u32) -> &mut [u8] {
        assert!((i as usize) < self.slots);
        // SAFETY: as above, and &mut self forbids another slice in this process.
        unsafe { slice::from_raw_parts_mut(self.p.add(i as usize * self.size), self.size) }
    }
}

impl Drop for Frames {
    fn drop(&mut self) { unsafe { munmap(self.p.cast(), self.slots * self.size) }; }
}
```

### Python 3

```python file=examples/cookbook/devices/python/frames.py tag=frames
def receive(c):
    hello, fds, _, _ = socket.recv_fds(c, 20, 1)
    magic, _, _, slots, size = struct.unpack("<4s4I", hello)
    if magic != b"FRM1" or not fcntl.fcntl(fds[0], fcntl.F_GET_SEALS) & fcntl.F_SEAL_SHRINK:
        raise ValueError("bad hello")
    view = memoryview(mmap.mmap(fds[0], slots * size, prot=mmap.PROT_READ))
    late, times, errors = [], [], 0
    while len(m := c.recv(16)) == 16:
        times.append(time.monotonic_ns())
        slot, seq, sent = struct.unpack("<IIQ", m)
        late.append(times[-1] - sent)
        frame = view[slot * size:(slot + 1) * size]      # a view: no pixel is copied
        sample = bytes(frame[::4096])
        errors += len(sample) - sample.count(seq & 255)
        c.send(m[:4])
    return late, times, errors
```

### Node.js

Node.js has neither `mmap` nor descriptors in messages. A small **Node-API** addon in C gives both. Its binary interface is stable: it does not need a new compilation for each version of Node.js.

```c file=examples/cookbook/devices/nodejs/native.c tag=native
/* message(socket, buffer, fd): sends the descriptor, or receives one when fd is -1 */
static napi_value message(napi_env e, napi_callback_info i)
{
    ARGS(3);
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } c = { 0 };
    struct iovec io;
    int fd = (int)num(e, a[2]), s = (int)num(e, a[0]);
    napi_get_buffer_info(e, a[1], &io.iov_base, &io.iov_len);
    struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = c.b,
                        .msg_controllen = sizeof c };
    if (fd >= 0) {
        c.h = (struct cmsghdr){ CMSG_LEN(sizeof(int)), SOL_SOCKET, SCM_RIGHTS };
        memcpy(CMSG_DATA(&c.h), &fd, sizeof fd);
        return ret(e, sendmsg(s, &m, MSG_NOSIGNAL));
    }
    if (recvmsg(s, &m, MSG_CMSG_CLOEXEC) > 0 && CMSG_FIRSTHDR(&m))
        memcpy(&fd, CMSG_DATA(CMSG_FIRSTHDR(&m)), sizeof fd);
    return ret(e, fd);
}
```

```javascript file=examples/cookbook/devices/nodejs/frames.mjs tag=frames
function receive(path) {
  const s = native.endpoint(path, 0), hello = Buffer.alloc(20);
  const fd = native.message(s, hello, -1);
  const slots = hello.readUInt32LE(12), size = hello.readUInt32LE(16);
  if (fd < 0 || hello.toString('latin1', 0, 4) !== 'FRM1'
      || !(native.seal(fd, 0) & F_SEAL_SHRINK))
    throw new Error('bad hello');
  const memory = native.map(fd, slots * size, 0);             // a write would be a SIGSEGV
  const late = [], times = [], m = Buffer.alloc(16);
  let errors = 0;
  while (native.transfer(s, m, 0) === 16) {
    times.push(now());
    late.push(Number(times.at(-1) - m.readBigUInt64LE(8)) / 1e3);
    const at = m.readUInt32LE(0) * size;
    const frame = memory.subarray(at, at + size);  // a view, not a copy
    for (let i = 0; i < size; i += 4096) errors += frame[i] !== m[4];
    native.transfer(s, m.subarray(0, 4), 1);
  }
  return { late, times, errors };
}
```

### Comparison

| Language | Library | Lines | Maximum rate | Trap |
|---|---|---|---|---|
| C | libc | 138 | 2,300–11,800 frames/s | `CMSG_SPACE` for the buffer, `CMSG_LEN` for the header |
| C++23 | libc | 169 | 3,600–12,300 | A `span` after `munmap()` is a dangling pointer: tie both to one object |
| Go | `x/sys/unix` | 184 | 2,100–9,400 | A slice from `Mmap` is not known to the collector: call `Munmap` yourself |
| Rust | `libc` | 169 | 2,400–12,900 | Memory that another process modifies breaks the rules of `&[u8]`: the protocol must guarantee the exclusion |
| Python 3 | standard library | 92 | 3,500–13,000 | `memory[a:b]` copies the frame. `memoryview` does not |
| Node.js | Node-API addon | 63 + 157 | 3,300–13,300 | A blocking call stops the event loop: use a worker thread in a server |

The range comes from two runs, on a busy and on a quiet machine. It says more about the machine than about the languages.

> [!WARNING]
> The first version had an error that appeared only with some pairs: the sender closed the socket while the last answers were unread. Linux then reports `ECONNRESET` to the receiver, which loses the last frames. Read all answers before `close()`.

### Exercises

1. Kill the sender with `SIGKILL` during the transfer. What does the receiver see, and does a file remain?
2. Remove `F_SEAL_SHRINK` and the check in a copy of the C program, call `ftruncate(fd, 0)`, and observe the signal.
3. Replace the FIFO order by a list of free slots, and accept two receivers with a reference count.

## Logs that a machine can read

### Theory

FFmpeg, GStreamer, and your application write three different texts. A common record for each event makes them comparable: one JSON object on one line, with the same fields.

| Field | Content | Reason |
|---|---|---|
| `ts` | Seconds since 1970, with microseconds | Merge the files of several processes |
| `level` | `ERROR`, `WARN`, `INFO` | One scale for three systems |
| `source`, `component` | `ffmpeg` and `h264`; `gst` and `libav` | Find the layer |
| `job` | Identifier of the task, from the environment | **Correlation**: all the messages of one conversion, in all processes |
| `msg` | The original text | Never translate it: people search for it |

```mermaid
---
title: Three sources, one stream
---
flowchart LR
  A["av_log callback, or stderr of ffmpeg"]:::hw --> N["Normalize: level, component"]:::user
  G["GStreamer log function, or GST_DEBUG"]:::kernel --> N
  P[Application]:::user --> N
  N --> Q["Queue or lock: one writer"]:::sec
  Q --> J["JSON lines, with the job"]:::good
  J --> V["jq, journald, Loki"]:::net
```

| Method | Advantage | Disadvantage |
|---|---|---|
| In process: `av_log_set_callback`, `gst_debug_add_log_function` | Exact object and level, no parsing | Called from the threads of the codec: a slow callback slows the video |
| Child process: read `stderr` | Isolation, all languages | Parse a text; the time is the time of reading |

`-loglevel repeat+level+warning` makes the text of `ffmpeg` parsable: `repeat` disables "last message repeated", and `level` adds `[error]`. For GStreamer, set `GST_DEBUG_NO_COLOR=1`.

### Practice

The test damages a video, and each program decodes it with both frameworks:

```bash
JOB=import-42 ./logjson damaged.mp4 > job.json
jq -c 'select(.level == "ERROR")' job.json | head -2                  # first errors
jq -s 'sort_by(.ts)' a.json b.json                                    # merge two processes
jq -s 'group_by(.source) | map({(.[0].source): length}) | add' job.json
```

```json
{"ts":1798284691.898938,"level":"ERROR","source":"gst","component":"libav","job":"job-python",
 "msg":"error while decoding MB 0 4, bytestream -18"}
{"app":3,"ffmpeg":119,"gst":72}
```

### C

The two libraries are in the same process. This has a consequence that surprises many people:

> [!WARNING]
> The plug-in `gst-libav` installs its **own** `av_log` callback when it is loaded. Your callback disappears without an error. In the test, our function received 144 messages when it was installed after the plug-in, and **0** when it was not. Create the pipeline first, then call `av_log_set_callback()`.

```c file=examples/cookbook/devices/c/logjson.c tag=log
/* Called from the threads of the decoder. A message can arrive in several pieces. */
static void on_av(void *ctx, int level, const char *format, va_list args)
{
    static _Thread_local char line[1024];
    static _Thread_local int prefix = 1;
    char part[1024];
    if (level > av_log_get_level())
        return;                                        /* the filter is OUR task */
    av_log_format_line2(ctx, level, format, args, part, sizeof part, &(int){ 0 });
    g_strlcat(line, strchr(part, ']') && prefix ? strrchr(part, ']') + 2 : part, sizeof line);
    prefix = strchr(line, '\n') != NULL;
    if (!prefix)
        return;
    const AVClass *c = ctx ? *(AVClass **)ctx : NULL;
    emit(level <= AV_LOG_ERROR ? "ERROR" : level <= AV_LOG_WARNING ? "WARN" : "INFO", "ffmpeg",
         c ? c->item_name(ctx) : "-", g_strchomp(line));
    line[0] = 0;
}

static void on_gst(GstDebugCategory *cat, GstDebugLevel level, const gchar *file, const gchar *f,
                   gint line, GObject *object, GstDebugMessage *m, gpointer user)
{
    if (level <= gst_debug_category_get_threshold(cat))
        emit(level == GST_LEVEL_ERROR ? "ERROR" : level == GST_LEVEL_WARNING ? "WARN" : "INFO",
             "gst", gst_debug_category_get_name(cat), gst_debug_message_get(m));
}
```

### C++23

The callback only fills a queue. `std::jthread` writes, and stops when the logger is destroyed.

```cpp file=examples/cookbook/devices/cpp/logjson.cpp tag=log
struct Record {
    double ts;
    std::string level, source, component, msg;
};

/// Bounded queue + one writer. When it is full, records are counted, not waited for.
class Logger {
    std::mutex m_;
    std::condition_variable_any cv_;
    std::deque<Record> q_;
    std::size_t lost_ = 0;
    std::string job_ = std::getenv("JOB") ? std::getenv("JOB") : "-";
    std::jthread writer_{[this](std::stop_token stop) {
        std::unique_lock lock(m_);
        while (cv_.wait(lock, stop, [&] { return !q_.empty(); }) || !q_.empty()) {
            const Record r = std::move(q_.front());
            q_.pop_front();
            lock.unlock();
            std::println(
                R"({{"ts":{:.6f},"level":"{}","source":"{}","component":"{}",)"
                R"("job":"{}","msg":"{}"}})",
                r.ts, r.level, r.source, json(r.component), json(job_), json(r.msg));
            lock.lock();
        }
        if (lost_) std::println(stderr, "{} records lost", lost_);
    }};
public:
    void operator()(std::string level, std::string source, std::string component,
                    std::string msg) {
        const std::scoped_lock lock(m_);
        if (q_.size() >= 10000) {
            lost_++;
            return;
        }
        const auto t = std::chrono::system_clock::now().time_since_epoch();
        q_.push_back({std::chrono::duration<double>(t).count(), std::move(level),
                      std::move(source), std::move(component), std::move(msg)});
        cv_.notify_one();
    }
};
```

### Go

```go file=examples/cookbook/devices/go/logjson.go tag=log
var (
	reAV  = regexp.MustCompile(`^(?:\[([^\]]+?) @ [^\]]+\] )*\[(\w+)\] (.*)`)
	reGst = regexp.MustCompile(`^\d+:\d\d:\d\d\.\d+ +\d+ +\S+ +(\w+) +(\S+) +\S+ ?(.*)`)
)

func newLogger(job string) *slog.Logger {
	h := slog.NewJSONHandler(os.Stdout, &slog.HandlerOptions{
		ReplaceAttr: func(_ []string, a slog.Attr) slog.Attr {
			if a.Key == slog.TimeKey { // the common schema: "ts", seconds
				return slog.Float64("ts", float64(a.Value.Time().UnixMicro())/1e6)
			}
			return a
		}})
	return slog.New(h).With("job", job) // on all records
}

type parser func(line string) (level slog.Level, component, msg string, ok bool)

// follow runs a child and converts each line of its error output.
func follow(ctx context.Context, log *slog.Logger, parse parser, env []string,
	name string, args ...string) error {
	c := exec.CommandContext(ctx, name, args...)
	c.Env = append(os.Environ(), env...)
	pipe, err := c.StderrPipe()
	if err != nil {
		return err
	}
	if err := c.Start(); err != nil {
		return err
	}
	for s := bufio.NewScanner(pipe); s.Scan(); { // read until the end, then Wait
		if level, component, msg, ok := parse(s.Text()); ok {
			log.Log(ctx, level, msg, "component", component)
		}
	}
	return c.Wait()
}

```

### Rust

```rust file=examples/cookbook/devices/rust/logjson.rs tag=log
struct Record<'a> { level: &'a str, component: &'a str, msg: &'a str }

fn emit(source: &str, r: &Record) {
    let job = env::var("JOB").unwrap_or_default();
    let mut out = io::stdout().lock();              // time and write under the same lock
    let t = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs_f64();
    let (level, component, job, msg) = (r.level, quote(r.component), quote(&job), quote(r.msg));
    let _ = writeln!(out, "{{\"ts\":{t:.6},\"level\":\"{level}\",\"source\":\"{source}\",\
        \"component\":{component},\"job\":{job},\"msg\":{msg}}}");
}

fn level(s: &str) -> &'static str {
    match s.to_ascii_lowercase().as_str() {
        "error" | "fatal" | "panic" => "ERROR",
        "warn" | "warning" => "WARN",
        _ => "INFO",
    }
}

/// "[h264 @ 0x55..] [error] text": the last bracket is the level, the one before the component.
fn parse_av(line: &str) -> Option<Record<'_>> {
    let (mut rest, mut component, mut last) = (line, "", "");
    while let Some((inside, after)) = rest.strip_prefix('[').and_then(|r| r.split_once("] ")) {
        match inside.split_once(" @ ") {
            Some((name, _)) => component = name,
            None => last = inside,
        }
        rest = after;
    }
    (!last.is_empty()).then(|| Record { level: level(last), component, msg: rest })
}

/// time, pid, thread, level, category, place, text
fn parse_gst(line: &str) -> Option<Record<'_>> {
    let mut w = line.split_whitespace();
    w.next().filter(|t| t.starts_with("0:"))?;
    let (l, component, place) = (w.nth(2)?, w.next()?, w.next()?);
    let msg = line.split_once(place)?.1.trim_start();
    Some(Record { level: level(l), component, msg })
}
```

### Python 3

```python file=examples/cookbook/devices/python/logjson.py tag=log
class JsonLines(logging.Formatter):
    job = os.environ.get("JOB", "-")

    def format(self, r):
        source, _, component = r.name.partition(".")      # logger "gst.qtdemux"
        level = "WARN" if r.levelname == "WARNING" else r.levelname
        # r.created is older than the lock of the handler: lines would not be sorted
        return json.dumps({"ts": round(time.time(), 6), "level": level, "source": source,
                           "component": component or "main", "job": self.job,
                           "msg": r.getMessage()},
                          ensure_ascii=False)


def on_gst(category, level, file, function, line, obj, message, _):
    """Called from the streaming threads, with the GIL: keep the threshold at WARNING."""
    if level <= category.get_threshold():
        n = logging.ERROR if level == Gst.DebugLevel.ERROR else logging.WARNING
        logging.getLogger(f"gst.{category.get_name()}").log(n, "%s", message.get())


def ffmpeg(file):
    p = subprocess.Popen(["ffmpeg", "-hide_banner", "-nostdin", "-loglevel",
                          "repeat+level+warning", "-i", file, "-f", "null", "-"],
                         stderr=subprocess.PIPE, text=True, errors="replace")
    for line in p.stderr:
        if m := AV.match(line):
            component = (m[1] or "main").replace(".", "_")
            logging.getLogger(f"ffmpeg.{component}").log(LEVELS.get(m[2], 20), "%s", m[3])
    logging.getLogger("app").info("ffmpeg finished: %d", p.wait())
```

### Node.js

```javascript file=examples/cookbook/devices/nodejs/logjson.mjs tag=log
const job = process.env.JOB ?? '-';
const LEVEL = { error: 'ERROR', fatal: 'ERROR', panic: 'ERROR', warn: 'WARN', warning: 'WARN' };

/** JavaScript has one thread: no lock is necessary, and lines are never mixed. */
const emit = (source, component, level, msg) => process.stdout.write(JSON.stringify({
  ts: (performance.timeOrigin + performance.now()) / 1000,   // microseconds
  level: LEVEL[level.toLowerCase()] ?? 'INFO', source, component, job, msg }) + '\n');

const parsers = {
  ffmpeg: /^(?:\[(?<component>[^\]]+?) @ [^\]]+\] )*\[(?<level>\w+)\] (?<msg>.*)/,
  gst: /^\d+:\d\d:\d\d\.\d+ +\d+ +\S+ +(?<level>\w+) +(?<component>\S+) +\S+ ?(?<msg>.*)/,
};

async function follow(source, command, args, env = {}) {
  const child = spawn(command, args, { stdio: ['ignore', 'ignore', 'pipe'],
    env: { ...process.env, ...env } });
  const closed = once(child, 'close');             // before the loop: no lost event
  for await (const line of createInterface({ input: child.stderr })) {
    const m = line.match(parsers[source])?.groups;
    if (m) emit(source, m.component ?? 'main', m.level, m.msg);
  }
  const [code, signal] = await closed;
  emit('app', 'main', 'info', `${source} finished: ${signal ?? code}`);
}
```

### Comparison

| Language | FFmpeg | GStreamer | Lines | Trap |
|---|---|---|---|---|
| C | In process | In process | 112 | The callback is replaced by `gst-libav`; one message arrives in several calls |
| C++23 | In process | Child | 147 | A C callback cannot throw an exception |
| Go | Child | Child | 105 | `Wait()` before the end of the reading loses lines |
| Rust | Child | Child | 89 | The format `{:?}` looks like JSON, but its escapes are different |
| Python 3 | Child | In process | 80 | `record.created` is older than the lock of the handler: the lines were not sorted until we took the time inside the formatter |
| Node.js | Child | Child | 43 | Wait for `close`, not for `exit`: the pipes can still contain data |

The numbers of messages differ, 144 in process and 119 + 72 with children, because the command `ffmpeg` uses several decoding threads and conceals errors in another way.

### Exercises

1. Send the records to the journal with `systemd-cat`, then find a job with `journalctl -o json`.
2. Limit identical messages: write the first one, then "repeated 118 times" after one second.
3. Add the field `frame` from the time stamp of the buffer, and find the first damaged frame in both sources.

## A small benchmark harness

### Theory

A measurement answers a question only when it can be repeated.

| Rule | Reason |
|---|---|
| Warm-up runs, not counted | The first run fills the page cache, the shader cache, and the registry of GStreamer |
| Median, with minimum and maximum | One interruption changes the mean, not the median |
| CPU time and wall time | Wall time says how long you wait; CPU time says what it costs. With threads, CPU time is larger |
| Peak memory | A faster program that needs 4 GB is not better on a small board |
| Monotonic clock | NTP can move the wall clock during the run |
| A failed run stops the measurement | An error is very fast |

`wait4()` gives the CPU time and the peak memory of exactly one child, with all its threads. Work done by the GPU does **not** appear in it.

### Practice

```bash
./bench -w 1 -n 5 ffmpeg -v error -f lavfi -i testsrc2=s=640x360:d=2 \
    -c:v libx264 -threads 2 -f null -
```

```json
{"runs":5,"wall_ms":[212.2,213.8,245.4],"cpu_ms":317.7,"rss_mib":112.9}
```

The three values of `wall_ms` are the minimum, the median, and the maximum. The six programs measured the same command:

| Harness | Median wall time | CPU time | Peak memory | Peak memory of `true` |
|---|---|---|---|---|
| C | 213.8 ms | 318 ms | 112.9 MiB | 1.4 MiB |
| C++23 | 226.4 ms | 335 ms | 112.0 MiB | 3.2 MiB |
| Go | 226.7 ms | 335 ms | 112.5 MiB | 2.3 MiB |
| Rust | 229.3 ms | 340 ms | 112.5 MiB | 2.1 MiB |
| Python 3 | 216.9 ms | 315 ms | 113.2 MiB | **12.4 MiB** |
| Node.js | 213.3 ms | 312 ms | 113.3 MiB | **48.9 MiB** |

The differences in time are noise. The last column is not: `ru_maxrss` contains the memory of the parent before `exec()`. A harness in Node.js cannot measure a program that uses less than about 49 MiB. Use the C program, or `/usr/bin/time -v`, for small programs.

### C

```c file=examples/cookbook/devices/c/bench.c tag=bench
struct sample { double wall, cpu, rss; };       /* milliseconds, milliseconds, MiB */

static double ms(struct timeval t) { return t.tv_sec * 1e3 + t.tv_usec / 1e3; }

static struct sample run(char **argv)
{
    struct timespec a, b;
    struct rusage u;
    int status;
    pid_t pid;
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    clock_gettime(CLOCK_MONOTONIC, &a);         /* never the wall clock: NTP moves it */
    if (posix_spawnp(&pid, argv[0], &quiet, NULL, argv, environ))
        exit(127);
    wait4(pid, &status, 0, &u);                 /* the usage of THIS child, threads included */
    clock_gettime(CLOCK_MONOTONIC, &b);
    posix_spawn_file_actions_destroy(&quiet);
    if (status) {                               /* a failed run is fast: never count it */
        fprintf(stderr, "%s: status %d\n", argv[0], status);
        exit(1);
    }
    return (struct sample){ (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6,
                            ms(u.ru_utime) + ms(u.ru_stime), u.ru_maxrss / 1024.0 };
}
```

### C++23

```cpp file=examples/cookbook/devices/cpp/bench.cpp tag=bench
using namespace std::chrono;
struct Sample {
    double wall, cpu, rss;
};

Sample run(char **argv) {
    posix_spawn_file_actions_t quiet;
    posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
    const auto start = steady_clock::now();  // steady_clock, not high_resolution_clock
    pid_t pid = 0;
    int status = 0;
    rusage u{};
    if (posix_spawnp(&pid, argv[0], &quiet, nullptr, argv, environ))
        throw std::runtime_error("spawn");
    wait4(pid, &status, 0, &u);
    const duration<double, std::milli> wall = steady_clock::now() - start;
    posix_spawn_file_actions_destroy(&quiet);
    if (status) throw std::runtime_error(std::format("status {}", status));
    const auto ms = [](timeval t) { return t.tv_sec * 1e3 + t.tv_usec / 1e3; };
    return {wall.count(), ms(u.ru_utime) + ms(u.ru_stime), u.ru_maxrss / 1024.0};
}

/// Works with a pointer to member: median(samples, &Sample::wall).
double median(std::vector<Sample> s, double Sample::*field) {
    std::ranges::nth_element(s, s.begin() + s.size() / 2, {}, field);
    return s[s.size() / 2].*field;
}
```

### Go

```go file=examples/cookbook/devices/go/bench.go tag=bench
type sample struct{ wall, cpu, rss float64 }

func run(argv []string) (s sample, err error) {
	c := exec.Command(argv[0], argv[1:]...) // standard output: /dev/null when it is nil
	c.Stderr = os.Stderr
	start := time.Now() // contains the monotonic clock
	if err = c.Run(); err != nil {
		return s, fmt.Errorf("%s: %w", argv[0], err)
	}
	s.wall = float64(time.Since(start).Microseconds()) / 1e3
	p := c.ProcessState
	s.cpu = float64((p.UserTime() + p.SystemTime()).Microseconds()) / 1e3
	s.rss = float64(p.SysUsage().(*syscall.Rusage).Maxrss) / 1024 // Linux: KiB. macOS: bytes
	return s, nil
}

```

### Rust

```rust file=examples/cookbook/devices/rust/bench.rs tag=bench
/// struct rusage on 64-bit Linux: two timeval, then 14 longs. The first one is ru_maxrss.
#[repr(C)]
struct Rusage { user: [i64; 2], system: [i64; 2], maxrss: i64, other: [i64; 13] }

extern "C" {
    fn wait4(pid: c_int, status: *mut c_int, options: c_int, usage: *mut Rusage) -> c_int;
}

#[derive(Clone, Copy)]
struct Sample { wall: f64, cpu: f64, rss: f64 }

fn run(argv: &[String]) -> io::Result<Sample> {
    let start = Instant::now();
    #[allow(clippy::zombie_processes)]                         // wait4() below collects it
    let child = Command::new(&argv[0]).args(&argv[1..]).stdout(Stdio::null()).spawn()?;
    let (mut status, mut u) = (0, unsafe { mem::zeroed::<Rusage>() });
    // SAFETY: our child; Child::wait() is never called after this. The standard library has
    // no function that gives the resources of a child.
    if unsafe { wait4(child.id() as c_int, &mut status, 0, &mut u) } < 0 {
        return Err(io::Error::last_os_error());
    }
    let wall = start.elapsed().as_secs_f64() * 1e3;
    if status != 0 {
        return Err(io::Error::other(format!("{}: status {status}", argv[0])));
    }
    let ms = |t: [i64; 2]| t[0] as f64 * 1e3 + t[1] as f64 / 1e3;
    Ok(Sample { wall, cpu: ms(u.user) + ms(u.system), rss: u.maxrss as f64 / 1024.0 })
}

```

### Python 3

```python file=examples/cookbook/devices/python/bench.py tag=bench
def run(argv):
    null = [(os.POSIX_SPAWN_OPEN, 1, os.devnull, os.O_WRONLY, 0)]
    start = time.perf_counter()
    pid = os.posix_spawnp(argv[0], argv, os.environ, file_actions=null)
    _, status, u = os.wait4(pid, 0)          # subprocess gives no resource usage
    wall = (time.perf_counter() - start) * 1e3
    if status:
        raise SystemExit(f"{argv[0]}: exit code {os.waitstatus_to_exitcode(status)}")
    return wall, (u.ru_utime + u.ru_stime) * 1e3, u.ru_maxrss / 1024


def measure(argv, warm, runs):
    for _ in range(warm):
        run(argv)
    wall, cpu, rss = zip(*(run(argv) for _ in range(runs)))
    # median_high() is a real sample, like the programs in the other languages
    return {"runs": runs,
            "wall_ms": [round(f(wall), 1) for f in (min, statistics.median_high, max)],
            "cpu_ms": round(statistics.median_high(cpu), 1), "rss_mib": round(max(rss), 1)}
```

### Node.js

```javascript file=examples/cookbook/devices/nodejs/bench.mjs tag=bench
/** child_process has no CPU time and no memory of the child. The addon calls wait4(). It blocks
 *  the event loop on purpose: another task of this process would disturb the measurement. */
function run(argv) {
  const start = process.hrtime.bigint();
  const [status, cpu, rss] = native.measure(argv);
  const wall = Number(process.hrtime.bigint() - start) / 1e6;
  if (status) throw new Error(`${argv[0]}: status ${status}`);
  return { wall, cpu, rss };
}

function measure(argv, warm, runs) {
  for (let i = 0; i < warm; i++) run(argv);
  const all = Array.from({ length: runs }, () => run(argv));
  const sorted = key => all.map(s => +s[key].toFixed(1)).sort((a, b) => a - b);  // numbers
  const wall = sorted('wall');
  return { runs, wall_ms: [wall[0], wall[runs >> 1], wall.at(-1)],
    cpu_ms: sorted('cpu')[runs >> 1],
    rss_mib: sorted('rss').at(-1) };
}
```

### Comparison

| Language | Resource usage from | Lines | Trap |
|---|---|---|---|
| C | `wait4` | 69 | `RUSAGE_CHILDREN` is a sum and a maximum of all children: not one run |
| C++23 | `wait4` | 63 | `high_resolution_clock` can be the wall clock |
| Go | `ProcessState.SysUsage` | 64 | `Maxrss` is in KiB on Linux, in bytes on macOS |
| Rust | `wait4` by FFI | 59 | `Child::wait()` before `wait4()` takes the status, and the usage is lost |
| Python 3 | `os.wait4` | 39 | `subprocess` gives no usage |
| Node.js | Addon | 32 | `sort()` without a function compares text: 1000 comes before 213 |

[Chapter 32](../32-performance-benchmarking/README.md) shows how to measure quality, GPU load, and latency.

### Exercises

1. Alternate two commands A, B, A, B instead of all A then all B, and explain why it is more honest.
2. Add a warning when (maximum − minimum) is larger than 20 % of the median.
3. Measure the effect of `-threads 1`, `2`, and `8`: draw wall time and CPU time.

## Which language for which task?

| Task | Good choice | Reason |
|---|---|---|
| Inventory at startup, reports | Python, Go | Short; Go gives one file without dependencies |
| Capture loop, shared memory | C, C++, Rust | Exact structures, no pause of a collector |
| Service with many streams | Go, Rust | Concurrency with cancellation |
| Web interface, event hub | Node.js | Let child processes and addons do the media work |
| Tests, experiments, benchmark | Python | The cost is outside the measured part |

## Summary

- The same system interfaces are available in all languages. The difference is in the declarations, the ownership of memory, and the threads.
- An ALSA enumeration reads a configuration space; a V4L2 enumeration calls until `EINVAL`.
- A sealed memfd and `SCM_RIGHTS` share frames without a copy between any two languages. DMA-BUF is the version for hardware.
- `F_SEAL_SHRINK` protects the receiver against `SIGBUS`; reading all answers before `close()` protects it against `ECONNRESET`.
- One JSON line for each event, with a job identifier, makes three log systems comparable. `gst-libav` replaces your FFmpeg callback.
- Measure with warm-up, repetitions, median, CPU time, and memory, and know the lower limit of your instrument.
