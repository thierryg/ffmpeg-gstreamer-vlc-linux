# Six Languages, One Task: Network Media

The chapters about protocols explain each transport with one or two languages. This chapter takes the opposite view: five small tasks, and each one is written in **C, C++23, Go, Rust, Python 3, and Node.js**, with the same command line and the same output. The differences between the programs are then the differences between the languages and their libraries.

All programs are in `examples/cookbook/network/`. One script builds a subject in the six languages:

```bash
examples/cookbook/network/build.sh rtp /tmp/rtp   # gives /tmp/rtp/{c,cpp,go,...}
tests/run.sh tests/cookbook-network-rtp.sh             # RTP and latency, about one minute
tests/run.sh tests/cookbook-network-srt.sh tests/cookbook-network-manifest.sh
LAB_TIMEOUT=500 tests/run.sh tests/cookbook-network-whip.sh   # compiles 2 libraries: 3 min
tests/run.sh tests/cookbook-network-clock.vm.sh        # asymmetric path, in the virtual machine
```

> [!NOTE]
> **Tested:** all the programs, on the loopback interface and, for the clock, on a virtual network with delays. No public STUN server is contacted. Versions: libsrt 1.5.4, gosrt 0.10, srt-tokio 0.4, Pion 4.2, webrtc-rs 0.13, libdatachannel 0.25, aiortc from PyPI, werift 0.29, GCC 14, Go 1.24, Rust 1.85, Python 3.13, Node.js 20. **Not tested:** the Internet, NAT traversal, HTTPS.

### Subjects and languages

The new programs complete those of the other chapters. This table is the map of all network programs in the book; paths start in `examples/`.

| Subject | C | C++23 | Go | Rust | Python 3 | Node.js |
|---|---|---|---|---|---|---|
| RTP and statistics | `cookbook` | `cookbook` | `cookbook` | `cookbook` | `cookbook` | `cookbook` |
| RTP payload, H.264 or FEC | | `protocols/cpp/ rtp_h264.cpp` | | `protocols/rust/ rtp_fec.rs` | | |
| UDP, UDP-Lite, TCP framing | `protocols/c/ udp_ts.c` | | `protocols/go/ tcpframe` | | `protocols/python/ udplite.py` | |
| RTSP | `streaming/ rtsp_server.c` | | | | `protocols/python/ rtsp_client.py` | |
| SRT | `cookbook`, `protocols/c/ srt_ts.c` | `cookbook` | `cookbook` | `cookbook` | `cookbook` | `cookbook` |
| Retransmission principle | | | `low-latency-protocols/go/ arq.go` | | | |
| HLS and DASH | `cookbook` | `cookbook` | `cookbook`, `adaptive/go/ llorigin` | `cookbook`, `adaptive/rust/ abr_sim.rs` | `cookbook`, `adaptive/python` | `cookbook`, `adaptive/nodejs` |
| WebRTC and WHIP | `cookbook`, `gstreamer/c/ webrtc_loopback.c` | `cookbook` | `cookbook`, `rtc/sfu` | `cookbook` | `cookbook`, `rtc/ loopback_call.py` | `cookbook` |
| QUIC, WebTransport, WebSocket | | | | | `protocols/python/ quic_media.py`, `low-latency-protocols/python/ roq_webtransport.py` | `protocols/nodejs/ ws-media.mjs` |
| Professional audio and video | `low-latency-protocols/c/ st2110_20.c`, `txtime.c` | `low-latency-protocols/cpp/ aes67.cpp` | | `low-latency-protocols/rust` (ST 2022-7) | | `low-latency-protocols/nodejs/ audio-cost.mjs` |
| SCTP, DCCP, SRTP, STUN | | | | | `low-latency-protocols/python`, `protocols/python/ stun.py` | |
| Latency measurement | `cookbook`, `low-latency/c` | `cookbook` | `cookbook` | `cookbook` | `cookbook`, `low-latency/python` | `cookbook` |

"`cookbook`" means `examples/cookbook/network/`, described here. The theory is in the chapters [39](../39-transport-protocols/README.md), [40](../40-adaptive-streaming/README.md), [41](../41-low-latency-streaming/README.md), [42](../42-real-time-communication/README.md), and [43](../43-low-latency-protocols/README.md).

## RTP: send, receive, and count

### Theory

An RTP header has 12 bytes. Two fields are sufficient to describe the health of a network:

- The **sequence number** (16 bits) increases by one for each packet. It finds losses and reordering. At 100 packets/s it returns to 0 after 11 minutes, therefore the receiver extends it to 32 bits.
- The **time stamp** (32 bits) says when the content was sampled, in units of the media clock: 48,000 for this audio, 90,000 for all video.

```mermaid
---
title: Where the three numbers come from
---
flowchart LR
  P["Packet: sequence, time stamp"]:::net --> E["Extend the sequence to 32 bits"]:::kernel
  P --> T["Transit = arrival - time stamp"]:::kernel
  E --> L["Lost = highest - first + 1 - received"]:::good
  E --> R["Reordered: sequence below the highest"]:::good
  T --> J["Jitter += (change of transit - jitter) / 16"]:::good
```

The transit time contains the unknown difference between the two clocks. RFC 3550 uses only its **change** between two packets, D, and the difference disappears:

`J = J + (|D| - J) / 16`

The factor 1/16 makes a slow average: a single late packet changes the value only by 6 %. Convert J into milliseconds with the clock rate. RTCP receiver reports carry the same number in clock units.

Three details decide if the numbers are right:

1. **Signed 16-bit difference.** `(int16_t)(seq - high)` is +1 between 65535 and 0. A simple comparison counts 65,535 lost packets.
2. **Monotonic clock.** NTP can move the wall clock during the measurement.
3. **RTCP on the same port.** A receiver can get RTCP there (RFC 5761). The second byte of RTCP is between 192 and 223: ignore it. During the tests, the RTCP packets of one FFmpeg process arrived at the RTP port of another receiver, and it reported 85 % of loss.

### Practice

```bash
/tmp/rtp/rust recv 5004 &                              # stops after 1 s without a packet
/tmp/rtp/go send 127.0.0.1 5004 500                    # 5 s of a tone, 100 packets/s
```

The test places `impair.py` between them. It is a bad network which is always the same: it loses 10 packets of 500, delays 9 others by 25 ms, and adds 0 to 3 ms to all. A correct receiver has only one possible answer for the loss and the reordering:

```text
c       received 490, lost 10 (2.00 %), reordered 9, jitter 1.73 ms
cpp     received 490, lost 10 (2.00 %), reordered 9, jitter 1.47 ms
go      received 490, lost 10 (2.00 %), reordered 9, jitter 1.55 ms
rust    received 490, lost 10 (2.00 %), reordered 9, jitter 1.52 ms
python  received 490, lost 10 (2.00 %), reordered 9, jitter 1.54 ms
nodejs  received 490, lost 10 (2.00 %), reordered 9, jitter 1.53 ms
```

The programs are also compatible with other software: they receive H.264 from `ffmpeg -f rtp` (clock rate 90000), and `rtpL16depay` of GStreamer plays their tone.

### Code

In C, the receiver. (The sender uses absolute times with `clock_nanosleep()`, which avoids an accumulated drift.)

```c file=examples/cookbook/network/c/rtp.c tag=recv
static int receive(int fd, double rate) {
    uint8_t p[2048];
    struct timeval wait = {.tv_sec = 10};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    uint32_t first = 0, high = 0, received = 0, reordered = 0; /* extended sequence numbers */
    double jitter = 0, transit = 0;
    for (ssize_t n; (n = recv(fd, p, sizeof p, 0)) > 0;) {
        if (n < 12 || p[0] >> 6 != 2 || (p[1] >= 192 && p[1] < 224))
            continue; /* not RTP, or RTCP */
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        uint16_t seq = (uint16_t)(p[2] << 8 | p[3]);
        uint32_t ts = ntohl(*(uint32_t *)(p + 4));
        double at = (t.tv_sec + t.tv_nsec / 1e9) * rate; /* arrival, in RTP units */
        if (!received++) {
            first = high = seq;
            wait.tv_sec = 1;
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
        } else {
            int16_t step = (int16_t)(seq - (uint16_t)high); /* survives the wrap at 65535 */
            if (step > 0)
                high += (uint32_t)step;
            else
                reordered++;
            double d = remainder(at - ts - transit, 4294967296.0);
            jitter += (fabs(d) - jitter) / 16; /* RFC 3550, section 6.4.1 */
        }
        transit = at - ts;
    }
    uint32_t expected = received ? high - first + 1 : 0;
    printf("received %u, lost %d (%.2f %%), reordered %u, jitter %.2f ms\n", received,
           (int)(expected - received), expected ? 100.0 * (expected - received) / expected : 0,
           reordered, jitter / rate * 1000);
    return !received;
}
```

C++ separates the statistics from the socket. `std::remainder` handles the wrap of the 32-bit time stamp:

```cpp file=examples/cookbook/network/cpp/rtp.cpp tag=stats
struct Statistics {
    double rate; // units of the RTP clock per second
    std::uint32_t first = 0, high = 0, received = 0, reordered = 0;
    double jitter = 0, transit = 0;

    void add(std::uint16_t seq, std::uint32_t ts, steady_clock::time_point now) {
        const double at = duration<double>(now.time_since_epoch()).count() * rate;
        if (received++ == 0) {
            first = high = seq;
        } else {
            const auto step = static_cast<std::int16_t>(seq - static_cast<std::uint16_t>(high));
            if (step > 0)
                high += step;
            else
                ++reordered;
            const double d = std::remainder(at - ts - transit, 4294967296.0);
            jitter += (std::abs(d) - jitter) / 16;
        }
        transit = at - ts;
    }
    void print() const {
        const int expected = received ? static_cast<int>(high - first + 1) : 0;
        const int lost = expected - static_cast<int>(received);
        std::println("received {}, lost {} ({:.2f} %), reordered {}, jitter {:.2f} ms", received,
                     lost, expected ? 100.0 * lost / expected : 0, reordered,
                     jitter / rate * 1000);
    }
};
```

Go uses the package `pion/rtp`, which also parses header extensions and padding:

```go file=examples/cookbook/network/go/rtp/main.go tag=recv
func receive(port string, rate float64) error {
	c, err := net.ListenPacket("udp4", ":"+port)
	if err != nil {
		return err
	}
	defer c.Close()
	var first, high, received, reordered uint32
	var jitter, transit float64
	start, wait, b := time.Now(), 10*time.Second, make([]byte, 2048)
	for {
		_ = c.SetReadDeadline(time.Now().Add(wait))
		n, _, err := c.ReadFrom(b)
		at := time.Since(start).Seconds() * rate // Since uses the monotonic clock
		if err != nil {
			break // silence: the end of the stream
		}
		var p rtp.Packet
		if n < 2 || (b[1] >= 192 && b[1] < 224) || p.Unmarshal(b[:n]) != nil {
			continue // RTCP on the same port, or garbage
		}
		wait = time.Second
		if received++; received == 1 {
			first, high = uint32(p.SequenceNumber), uint32(p.SequenceNumber)
		} else {
			if step := int16(p.SequenceNumber - uint16(high)); step > 0 {
				high += uint32(step)
			} else {
				reordered++
			}
			d := math.Remainder(at-float64(p.Timestamp)-transit, 1<<32)
			jitter += (math.Abs(d) - jitter) / 16
		}
		transit = at - float64(p.Timestamp)
	}
```

Rust makes the integer wrap explicit with `wrapping_sub`; a normal subtraction panics in a debug build:

```rust file=examples/cookbook/network/rust/src/rtp.rs tag=stats
#[derive(Default)]
struct Statistics {
    first: u32,
    high: u32, // extended with the number of wraps
    received: u32,
    reordered: u32,
    jitter: f64,
    transit: f64,
}

impl Statistics {
    fn add(&mut self, seq: u16, ts: u32, at: f64) {
        self.received += 1;
        if self.received == 1 {
            (self.first, self.high) = (seq.into(), seq.into());
        } else {
            match seq.wrapping_sub(self.high as u16) as i16 {
                step if step > 0 => self.high += step as u32,
                _ => self.reordered += 1,
            }
            let mut d = (at - f64::from(ts) - self.transit).abs() % 4294967296.0;
            d = d.min(4294967296.0 - d);
            self.jitter += (d - self.jitter) / 16.0;
        }
        self.transit = at - f64::from(ts);
    }
}

fn parse(p: &[u8]) -> Option<(u16, u32)> {
    let h: &[u8; 12] = p.first_chunk()?; // None when the packet is too short
    (h[0] >> 6 == 2 && !(192..224).contains(&h[1])).then(|| {
        (u16::from_be_bytes([h[2], h[3]]), u32::from_be_bytes([h[4], h[5], h[6], h[7]]))
    })
}
```

Python integers have no size, thus the program masks them:

```python file=examples/cookbook/network/python/rtp.py tag=recv
def receive(port, rate=48000):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)  # a pause of the interpreter
    s.bind(("0.0.0.0", port))
    s.settimeout(10)
    first = high = received = reordered = 0
    jitter = transit = 0.0
    while True:
        try:
            p = s.recv(2048)
        except TimeoutError:
            break  # silence: end of the stream
        at = time.monotonic() * rate
        if len(p) < 12 or p[0] >> 6 != 2 or 192 <= p[1] < 224:
            continue  # not RTP, or RTCP
        seq, ts = struct.unpack_from("!HI", p, 2)
        received += 1
        if received == 1:
            first = high = seq
            s.settimeout(1)
        else:
            step = (seq - high) & 0xFFFF  # integers never overflow: mask
            if 0 < step < 0x8000:
                high += step
            else:
                reordered += 1
            jitter += (abs(math.remainder(at - ts - transit, 2**32)) - jitter) / 16
        transit = at - ts
```

In JavaScript, `<< 16 >> 16` creates the signed 16-bit number:

```javascript file=examples/cookbook/network/nodejs/rtp.mjs tag=recv
  s.on('message', p => {
    const at = seconds() * rate; // includes the delay of the event loop
    if (p.length < 12 || p[0] >> 6 !== 2 || (p[1] >= 192 && p[1] < 224)) return; // RTCP
    const seq = p.readUInt16BE(2),
      ts = p.readUInt32BE(4);
    if (++received === 1) {
      first = high = seq;
    } else {
      const step = ((seq - high) << 16) >> 16; // 16-bit signed difference
      if (step > 0) high += step;
      else reordered++;
      const d = Math.abs(at - ts - transit) % 2 ** 32;
      jitter += (Math.min(d, 2 ** 32 - d) - jitter) / 16;
    }
    transit = at - ts;
    clearTimeout(timer);
    timer = setTimeout(finish, 1000);
  });
```

### Comparison

| Language | Library | Lines | Jitter measured | Trap of the language |
|---|---|---|---|---|
| C | None | 86 | 1.73 ms | `ntohl()` through a cast needs an aligned pointer: use `memcpy()` on old ARM |
| C++23 | None | 110 | 1.47 ms | A packed structure cannot be bound to a reference: copy the field first |
| Go | `pion/rtp` | 105 | 1.55 ms | The payload points into the read buffer: copy it before the next read |
| Rust | Standard library | 92 | 1.52 ms | Overflow stops a debug build and wraps in a release build |
| Python | Standard library | 73 | 1.54 ms | Slow above some 10,000 packets/s; enlarge `SO_RCVBUF` |
| Node.js | Standard library | 84 | 1.53 ms | `close()` just after `send()` loses the last packet: wait for the callback |

The expected jitter of this network is near 1.5 ms, and all languages measure it. The clock is read after the wake-up of the process, therefore the measured jitter includes the scheduler. `SO_TIMESTAMPNS` gives the arrival time of the kernel and removes this error; C, Go (`x/net`), and Python can read it.

**Exercises.** 1. Count the duplicates with a bit field for the last 64 packets, as SRTP does. 2. Send an RTCP receiver report every 5 s with your values. 3. Add `SO_TIMESTAMPNS` in C and compare the jitter while `stress-ng --cpu 0` runs.

## SRT: caller and listener

### Theory

SRT (see [Chapter 39](../39-transport-protocols/README.md)) sends UDP messages, asks for the lost ones again, and delivers everything after a constant latency. For the programmer, it is a socket with **messages**: one `send` of up to 1316 bytes, 7 packets of MPEG-TS, is one `recv` at the other side.

```mermaid
---
title: Three ways to use SRT from a language
---
flowchart LR
  A["C, C++"]:::user --> L["libsrt"]:::hw
  P["Python: ctypes"]:::user --> L
  N["Node.js: koffi"]:::user --> L
  G["Go: gosrt"]:::user --> U["UDP socket"]:::kernel
  R["Rust: srt-tokio"]:::user --> U
  L --> U
```

Python and Node.js have no complete and maintained binding in their registries. The function interface is small, so 15 lines of FFI are better than a subprocess. Go and Rust have independent implementations: no C compiler is necessary, but compatibility must be tested.

### Practice

```bash
/tmp/srt/python listen 7000 120 > out.ts &             # latency 120 ms
ffmpeg -v error -re -i in.ts -c copy -f mpegts - | /tmp/srt/cpp call 127.0.0.1 7000 120
SRT_PASS='at least ten characters' ...                 # on both sides: AES-128
```

The input must arrive at the speed of the stream (`-re`): in live mode, SRT does not slow the sender down, it drops. In the test, each language sends to the next one and `cmp` compares the files:

```text
c -> cpp: identical, sent 1091 packets, retransmitted 0, rtt 0.3 ms
cpp -> go: identical, sent 1091 packets, retransmitted 0, rtt 0.3 ms
go -> python: identical, sent 1091 packets, retransmitted 0, rtt 0.2 ms
python -> rust: identical
rust -> nodejs: identical
nodejs -> c: identical
c -> cpp, AES-128: identical, sent 1091 packets, retransmitted 0, rtt 0.0 ms
...
```

> [!WARNING]
> **Two real incompatibilities.** (1) `gosrt` accepts only peers that announce SRT 1.4.1 or later, and `srt-tokio` announces an older version: the connection between them fails with "peer SRT version is not sufficient". (2) The listener of `srt-tokio` 0.4 stops with "Key size mismatch" when a libsrt caller does not set `SRTO_PBKEYLEN`. Set it to 16 on the caller. Libraries that implement the same Internet-Draft are not automatically compatible.

### Code

C, listener side. The accepted socket inherits the options:

```c file=examples/cookbook/network/c/srt.c tag=srt
static SRTSOCKET make(int latency) {
    SRTSOCKET s = srt_create_socket();
    const char *pass = getenv("SRT_PASS");
    srt_setsockflag(s, SRTO_LATENCY, &latency, sizeof latency);
    if (pass) srt_setsockflag(s, SRTO_PASSPHRASE, pass, (int)strlen(pass));
    return s;
}

static int listener(struct sockaddr_in *me, int latency) {
    char b[CHUNK];
    SRTSOCKET s = make(latency);
    if (srt_bind(s, (struct sockaddr *)me, sizeof *me) == SRT_ERROR ||
        srt_listen(s, 1) == SRT_ERROR)
        return fail("listen");
    SRTSOCKET c = srt_accept(s, NULL, NULL); /* inherits the options of s */
    if (c == SRT_INVALID_SOCK) return fail("accept");
    for (int n; (n = srt_recvmsg(c, b, sizeof b)) > 0;) /* error = connection closed */
        fwrite(b, 1, (size_t)n, stdout);
    return srt_close(c) == SRT_ERROR;
}
```

In C++, a move-only class closes the socket, and `std::expected` carries the error text:

```cpp file=examples/cookbook/network/cpp/srt.cpp tag=raii
public:
    using Result = std::expected<Srt, std::string>;
    explicit Srt(int latency) : s_(srt_create_socket()) {
        set(SRTO_LATENCY, latency);
        if (const char *p = std::getenv("SRT_PASS"))
            srt_setsockflag(s_, SRTO_PASSPHRASE, p, static_cast<int>(std::string_view(p).size()));
    }
    Srt(Srt &&o) noexcept : s_(std::exchange(o.s_, SRT_INVALID_SOCK)) {}
    Srt &operator=(Srt &&o) noexcept { return std::swap(s_, o.s_), *this; }
    ~Srt() {
        if (s_ != SRT_INVALID_SOCK) srt_close(s_);
    }

    static Result connect(const sockaddr_in &to, int latency) {
        Srt s(latency);
        if (srt_connect(s.s_, reinterpret_cast<const sockaddr *>(&to), sizeof to) == SRT_ERROR)
            return std::unexpected(srt_getlasterror_str());
        return s;
    }
    static Result accept_one(const sockaddr_in &me, int latency) {
        Srt s(latency);
        if (srt_bind(s.s_, reinterpret_cast<const sockaddr *>(&me), sizeof me) == SRT_ERROR ||
            srt_listen(s.s_, 1) == SRT_ERROR)
            return std::unexpected(srt_getlasterror_str());
        return Srt(Adopt{}, srt_accept(s.s_, nullptr, nullptr)); // the listener closes here
    }
    bool send(std::span<const char> b) {
        return srt_sendmsg2(s_, b.data(), int(b.size()), nullptr) > 0;
    }
    std::span<char> receive(std::span<char> b) {
        const int n = srt_recvmsg(s_, b.data(), static_cast<int>(b.size()));
        return b.first(n > 0 ? static_cast<std::size_t>(n) : 0);
    }
```

Go. The accept function sees the request before the connection exists: it is the place for the control of the stream identifier.

```go file=examples/cookbook/network/go/srt/main.go tag=srt
func config(ms string) srt.Config {
	n, _ := strconv.Atoi(ms)
	c := srt.DefaultConfig()
	c.Latency = time.Duration(n) * time.Millisecond // sets the receiver and the peer latency
	c.Passphrase = os.Getenv("SRT_PASS")
	return c
}

```

```go file=examples/cookbook/network/go/srt/main.go tag=listen
func listen(addr string, c srt.Config) error {
	l, err := srt.Listen("srt", addr, c)
	if err != nil {
		return err
	}
	defer l.Close()
	conn, _, err := l.Accept(func(r srt.ConnRequest) srt.ConnType {
		if r.IsEncrypted() && r.SetPassphrase(c.Passphrase) != nil {
			return srt.REJECT // also the place to check r.StreamId()
		}
		return srt.PUBLISH
	})
	if err != nil || conn == nil {
		return errors.Join(err, errors.New("no connection"))
	}
	_, err = io.Copy(os.Stdout, conn)
	return err
}

```

Rust, caller side. A message is a pair of a time and data, and the socket is a `Sink` and a `Stream`:

```rust file=examples/cookbook/network/rust/src/srt.rs tag=srt
async fn call(addr: String, latency: Duration) -> Result<(), Error> {
    let mut b = SrtSocket::builder().latency(latency);
    if let Ok(pass) = env::var("SRT_PASS") {
        b = b.encryption(16, pass); // AES-128
    }
    let mut socket = b.call(addr.as_str(), None).await?;
    let (mut input, mut chunk) = (stdin(), vec![0; 1316]);
    loop {
        let mut n = 0;
        while n < chunk.len() {
            match input.read(&mut chunk[n..]).await? {
                0 => break,
                k => n += k,
            }
        }
        if n == 0 {
            break;
        }
        // Each message carries the time when it was produced: SRT reproduces the same rhythm.
        socket.send((Instant::now(), Bytes::copy_from_slice(&chunk[..n]))).await?;
    }
    tokio::time::sleep(latency + Duration::from_millis(200)).await; // the last retransmissions
    socket.close().await
}

```

Python with `ctypes`. Without `restype`, a pointer is cut to 32 bits:

```python file=examples/cookbook/network/python/srt.py tag=srt
name = next(filter(None, map(ctypes.util.find_library, ("srt-gnutls", "srt-openssl", "srt"))))
srt = C.CDLL(name)  # CDLL releases the GIL during each call
srt.srt_getlasterror_str.restype = C.c_char_p  # the default type is int: 64-bit crash
SRTO_LATENCY, SRTO_PASSPHRASE, SRTO_PBKEYLEN = 23, 26, 27  # values of the enum in srt.h


def check(result, what):
    if result == -1:
        raise OSError(f"{what}: {srt.srt_getlasterror_str().decode()}")
    return result


def make(latency):
    s = check(srt.srt_create_socket(), "socket")
    value = C.c_int(latency)
    check(srt.srt_setsockflag(s, SRTO_LATENCY, C.byref(value), 4), "latency")
    if key := os.environ.get("SRT_PASS", "").encode():
        check(srt.srt_setsockflag(s, SRTO_PASSPHRASE, key, len(key)), "passphrase")
        value.value = 16  # AES-128, announced: srt-tokio refuses "not specified"
        check(srt.srt_setsockflag(s, SRTO_PBKEYLEN, C.byref(value), 4), "key length")
    return s


```

```python file=examples/cookbook/network/python/srt.py tag=listen
def listen(port, latency):
    s, buffer = make(latency), C.create_string_buffer(1316)
    check(srt.srt_bind(s, address("0.0.0.0", port), 16), "bind")
    check(srt.srt_listen(s, 1), "listen")
    c = check(srt.srt_accept(s, None, None), "accept")
    while (n := srt.srt_recvmsg(c, buffer, 1316)) > 0:
        sys.stdout.buffer.write(buffer[:n])


```

Node.js with `koffi`. The blocking functions run in worker threads:

```javascript file=examples/cookbook/network/nodejs/srt.mjs tag=srt
const open = names => {
  for (const n of names) try { return koffi.load(n); } catch { /* next name */ }
  throw new Error('libsrt is not installed');
};
const lib = open(['libsrt-gnutls.so.1.5', 'libsrt-openssl.so.1.5', 'libsrt.so.1.5']);
const f = Object.fromEntries(Object.entries({
  startup: 'int srt_startup()', socket: 'int srt_create_socket()', close: 'int srt_close(int)',
  set: 'int srt_setsockflag(int, int, const void *, int)',
  error: 'const char *srt_getlasterror_str()',
  bind: 'int srt_bind(int, const void *, int)', listen: 'int srt_listen(int, int)',
  connect: 'int srt_connect(int, const void *, int)',
  accept: 'int srt_accept(int, void *, void *)',
  send: 'int srt_sendmsg2(int, const void *, int, void *)',
  recv: 'int srt_recvmsg(int, _Out_ void *, int)',
}).map(([k, v]) => [k, lib.func(v)]));
// Blocking functions run in the thread pool of libuv: the event loop stays free.
const later = Object.fromEntries(
  ['accept', 'connect', 'send', 'recv'].map(k => [k, promisify(f[k].async)]),
);
const check = (r, what) => {
  if (r === -1) throw new Error(`${what}: ${f.error()}`);
  return r;
};

```

```javascript file=examples/cookbook/network/nodejs/srt.mjs tag=listen
async function listen(port, latency) {
  const s = make(latency), b = Buffer.alloc(1316);
  check(f.bind(s, address('0.0.0.0', port), 16), 'bind');
  check(f.listen(s, 1), 'listen');
  const c = check(await later.accept(s, null, null), 'accept');
  for (let n; (n = await later.recv(c, b, b.length)) > 0;)
    process.stdout.write(Buffer.from(b.subarray(0, n)));
}
```

### Comparison

| Language | Library | Lines | Result | Trap of the language |
|---|---|---|---|---|
| C | libsrt | 68 | Identical file | Wait for the latency before `srt_close()`, or the end is lost |
| C++23 | libsrt | 98 | Identical file | `SRTSOCKET` is an `int`: easy to confuse with a latency |
| Go | `gosrt` 0.10 | 88 | Identical file | Refuses peers older than 1.4.1; newer versions need Go 1.26 |
| Rust | `srt-tokio` 0.4 | 60 | Identical file | Unfinished paths call `unimplemented!()`: isolate the task |
| Python | libsrt, `ctypes` | 82 | Identical file | Argument and result types are not checked |
| Node.js | libsrt, `koffi` | 79 | Identical file | 4 threads in the pool: set `UV_THREADPOOL_SIZE` for more connections |

**Exercises.** 1. Print `srt_bstats()` each second in Python. 2. Refuse callers without `streamid=publish:demo` in Go. 3. Add 5 % of loss with `examples/protocols/netns-lab.sh` and find the smallest latency that gives an identical file.

## HLS and DASH: choose and download

### Theory

A player repeats four steps: read the manifest, choose a rendition, download the next segment, measure the throughput. These programs do the first three ones, with the simplest rule: the best rendition below **80 %** of the known throughput, or the smallest one.

```mermaid
---
title: From a manifest to the segments
---
flowchart TB
  M["Manifest URL"]:::user --> K{"First line is #EXTM3U?"}:::sec
  K -->|yes| H["HLS: list of BANDWIDTH and URI"]:::kernel
  K -->|no| D["DASH: Representation elements"]:::kernel
  H --> C["Choose: rate below 80 %"]:::good
  D --> C
  C -->|HLS| P["Second playlist: lines without #"]:::net
  C -->|DASH| S["SegmentTemplate + SegmentTimeline: count, then build the names"]:::net
  P --> G["Initialization + last N segments"]:::good
  S --> G
```

| | HLS | DASH |
|---|---|---|
| Format | Text lines | XML |
| Segment addresses | Written in the playlist | Calculated from a template |
| Requests before the first segment | 2 | 1 |
| Reference for relative addresses | The playlist that contains them | The manifest, or `BaseURL` |
| Easy to forget | Attribute `AVERAGE-BANDWIDTH` also contains `BANDWIDTH` | `bandwidth="..."` also contains `width="..."` |

The last line is not theory: our first C++ version took the audio for video, because its expression accepted `width=` inside `bandwidth=`.

### Practice

```bash
/tmp/manifest/go http://127.0.0.1:8070/live.mpd 2600 3 out.mp4     # 2600 kbit/s, last 3 segments
ffprobe -v error -show_entries stream=width,height out.mp4
```

```text
master.m3u8, throughput 2600 kbit/s
  rendition 1572822 bit/s, 3 of 6 segments, 1088692 bytes
master.m3u8, throughput 100 kbit/s
  rendition 671106 bit/s, 3 of 6 segments, 441490 bytes
live.mpd, throughput 2600 kbit/s
  rendition 1500000 bit/s, 3 of 6 segments, 1088692 bytes
live.mpd, throughput 100 kbit/s
  rendition 600000 bit/s, 3 of 6 segments, 441490 bytes
```

At 2600 kbit/s, the limit is 2080 kbit/s: the rendition of 1.5 Mbit/s and 540 lines. HLS announces a higher rate for the same files because its `BANDWIDTH` contains the audio group. The downloaded data is a valid MP4 file: 180 frames of 640 or 960 pixels in each language.

### Code

The listings show the DASH part, where the languages differ most. C, by text search, for a packager that you control:

```c file=examples/cookbook/network/c/manifest.c tag=parse
static long dash(const char *url, const char *text, long limit) {
    const char *rep = NULL, *id, *t, *end, *v;
    long rate = 0;
    for (const char *p = text; (p = strstr(p, "<Representation ")); p++) {
        end = strchr(p, '>');
        if (attr(p, end, " width=\"") && (v = attr(p, end, " bandwidth=\"")) &&
            better(atol(v), rate, limit))
            rate = atol(v), rep = p;
    }
    if (!rep || !(t = strstr(rep, "<SegmentTemplate"))) /* FFmpeg writes one in each of them */
        return 0;
    id = attr(rep, strchr(rep, '>'), " id=\"");
    end = strchr(t, '>');
    int n = (v = attr(t, end, " startNumber=\"")) ? atoi(v) : 1;
    expand(url, attr(t, end, " initialization=\""), id, 0), inits = 1;
    for (const char *s = t, *stop = strstr(t, "</SegmentTimeline>");
         (s = strstr(s, "<S ")) && s < stop; s++)
        for (int r = (v = attr(s, strchr(s, '>'), " r=\"")) ? atoi(v) : 0; r >= 0; r--)
            expand(url, attr(t, end, " media=\""), id, n++);
    return rate;
}
```

C++ with `<regex>`, and `std::map` as a sorted list of renditions:

```cpp file=examples/cookbook/network/cpp/manifest.cpp tag=parse
Stream dash(const std::string &url, const std::string &text, long kbps) {
    static const std::regex rep(R"(<Representation [^>]*\swidth=[^>]*>)"),
        segment(R"(<S [^>]*>)"), number(R"(\$Number(?:%0(\d+)d)?\$)");
    std::map<long, std::pair<std::string, std::size_t>> found; // tag and position
    for (const auto &m : matches(text, rep))
        found[std::stol(attribute(m.str(), "bandwidth"))] = {
            m.str(), static_cast<std::size_t>(m.position())};
    if (found.empty()) throw std::runtime_error("no video in the manifest");
    const auto &[rate, where] = choose(found, kbps);
    const auto at = text.find("<SegmentTemplate", where.second);
    const auto t = text.substr(at, text.find("</SegmentTemplate>", at) - at);
    const auto head = t.substr(0, t.find('>') + 1);
    const auto name = [&](std::string p, int n) {
        std::smatch m;
        if (const auto i = p.find("$RepresentationID$"); i != p.npos)
            p.replace(i, 18, attribute(where.first, "id"));
        if (std::regex_search(p, m, number))
            p = m.prefix().str() + std::format("{:0{}}", n, m[1].matched ? std::stoi(m[1]) : 1) +
                m.suffix().str();
        return join(url, p);
    };
    Stream s{rate, {name(attribute(head, "initialization"), 0)}, {}};
    int n = std::stoi(attribute(head, "startNumber", "1"));
    for (const auto &m : matches(t, segment))
        for (int r = std::stoi(attribute(m.str(), "r", "0")); r >= 0; r--)
            s.media.push_back(name(attribute(head, "media"), n++));
    return s;
}
```

Go describes the document with structures; fields that are not declared are ignored:

```go file=examples/cookbook/network/go/manifest/main.go tag=parse
// Only the fields that the program needs: encoding/xml ignores the others.
type template struct {
	Media    string `xml:"media,attr"`
	Init     string `xml:"initialization,attr"`
	Start    *int   `xml:"startNumber,attr"` // pointer: "absent" is different from 0
	Segments []struct {
		Repeat int `xml:"r,attr"`
	} `xml:"SegmentTimeline>S"`
}
type mpd struct {
	Sets []struct {
		Type     string    `xml:"contentType,attr"`
		Template *template `xml:"SegmentTemplate"`
		Reps     []struct {
			ID       string    `xml:"id,attr"`
			Rate     int       `xml:"bandwidth,attr"`
			Width    int       `xml:"width,attr"`
			Template *template `xml:"SegmentTemplate"`
		} `xml:"Representation"`
	} `xml:"Period>AdaptationSet"`
}

```

Rust, with the read-only tree of `roxmltree`:

```rust file=examples/cookbook/network/rust/src/manifest.rs tag=parse
fn dash(url: &str, text: &str, kbps: u64) -> Res<Stream> {
    let doc = roxmltree::Document::parse(text)?;
    let list = doc.descendants().filter(|n| n.tag_name().name() == "Representation")
        .filter(|n| n.has_attribute("width"))                // video
        .filter_map(|n| Some((n.attribute("bandwidth")?.parse().ok()?, n))).collect();
    let (rate, rep) = choose(list, kbps).ok_or("no video")?;
    // The nearest template: ancestors() starts with the node itself.
    let t = rep.ancestors().flat_map(|n| n.children())
        .find(|n| n.tag_name().name() == "SegmentTemplate").ok_or("no SegmentTemplate")?;
    let number = |n: roxmltree::Node, a: &str, d: usize| {
        n.attribute(a).and_then(|v| v.parse().ok()).unwrap_or(d)
    };
    let count: usize = t.descendants().filter(|n| n.tag_name().name() == "S")
        .map(|s| number(s, "r", 0) + 1).sum();
    let name = |pattern: &str, n: usize| {
        let p = pattern.replace("$RepresentationID$", rep.attribute("id").unwrap_or(""));
        let mut parts: Vec<String> = p.split('$').map(String::from).collect();
        if let Some(x) = parts.iter_mut().find(|x| x.starts_with("Number")) {
            let digits = x.trim_start_matches("Number%0").trim_end_matches('d');
            let width = digits.parse().unwrap_or(1);
            *x = format!("{n:0width$}");
        }
        join(url, &parts.concat())
    };
    let first = number(t, "startNumber", 1);
    let pattern = |a| t.attribute(a).unwrap_or("");
    let media = (first..first + count).map(|n| name(pattern("media"), n)).collect();
    Ok(Stream { rate, init: vec![name(pattern("initialization"), 0)], media })
}
```

Python, with the standard library and namespaces:

```python file=examples/cookbook/network/python/manifest.py tag=parse
def dash(url, text, kbps):
    period = ET.fromstring(text).find("m:Period", NS)  # a real player handles all of them
    sets = period.findall("m:AdaptationSet", NS)
    video = next(a for a in sets if a.find("m:Representation[@width]", NS) is not None)
    reps = {int(r.get("bandwidth")): r for r in video.findall("m:Representation", NS)}
    rate = choose([(b,) for b in reps], kbps)[0]
    t = reps[rate].find("m:SegmentTemplate", NS)  # it can be inherited from the parent
    t = video.find("m:SegmentTemplate", NS) if t is None else t
    count = sum(int(s.get("r", 0)) + 1 for s in t.findall("m:SegmentTimeline/m:S", NS))
    first = int(t.get("startNumber", 1))

    def name(pattern, n=0):
        pattern = pattern.replace("$RepresentationID$", reps[rate].get("id"))
        digits = lambda m: str(n).zfill(int(m[1] or 1))
        return urljoin(url, re.sub(r"\$Number(?:%0(\d+)d)?\$", digits, pattern))

    media = [name(t.get("media"), first + i) for i in range(count)]
    return rate, [name(t.get("initialization"))] + media, 1


```

Node.js, with `fast-xml-parser` (the standard library has no XML parser):

```javascript file=examples/cookbook/network/nodejs/manifest.mjs tag=parse
const list = x => (x === undefined ? [] : [x].flat()); // one child is not an array

function dash(url, text, kbps) {
  const xml = new XMLParser({ ignoreAttributes: false, attributeNamePrefix: '' }).parse(text);
  const video = list(list(xml.MPD.Period)[0].AdaptationSet).find(
    a => /video/.test(a.contentType ?? a.mimeType) || list(a.Representation)[0]?.width,
  );
  const best = choose(
    list(video.Representation).map(r => ({ rate: +r.bandwidth, r })),
    kbps,
  );
  const t = best.r.SegmentTemplate ?? video.SegmentTemplate;
  const count = list(t.SegmentTimeline.S).reduce((n, s) => n + 1 + +(s.r ?? 0), 0);
  const name = (pattern, n = 0) =>
    new URL(
      pattern
        .replaceAll('$RepresentationID$', best.r.id)
        .replace(/\$Number(?:%0(\d+)d)?\$/, (_, w) => String(n).padStart(+(w ?? 1), '0')),
      url,
    ).href;
  const media = Array.from({ length: count }, (_, i) => name(t.media, +(t.startNumber ?? 1) + i));
  return { rate: best.rate, init: [name(t.initialization)], media };
}
```

### Comparison

| Language | HTTP and XML | Lines | Result | Trap of the language |
|---|---|---|---|---|
| C | Own `http.h`, text search | 115 | 4 of 4 cases | No TLS and no entities such as `&amp;`: libcurl and libxml2 in a product |
| C++23 | The same, `<regex>` | 112 | 4 of 4 | `std::regex` is slow and recursive: a very long line can exhaust the stack |
| Go | `net/http`, `encoding/xml` | 189 | 4 of 4 | `http.DefaultClient` has no timeout |
| Rust | `ureq`, `roxmltree` | 99 | 4 of 4 | Limit the size of a response yourself |
| Python | `urllib`, `ElementTree` | 81 | 4 of 4 | An element without children is false: compare with `None` |
| Node.js | `fetch`, `fast-xml-parser` | 75 | 4 of 4 | One child is an object, two are an array; `fetch` accepts a 404 |

> [!WARNING]
> A manifest is untrusted input. It can contain addresses of your internal network. A server that downloads manifests for its users must filter the hosts, the redirections, the number of segments, and the size.

**Exercises.** 1. Measure the throughput of each segment and choose again before the next one. 2. Support `$Time$` and `duration` without a timeline. 3. Make the program follow a live stream: reload the playlist after the target duration and download only new segments.

## WHIP: publish with WebRTC

### Theory

WHIP (RFC 9725) reduces the signaling of WebRTC to one HTTP request: the client sends its SDP offer, the server answers with 201, its SDP answer, and a `Location`. The end is a `DELETE` on this location. The media then uses ICE, DTLS, and SRTP.

```mermaid
---
title: The gateway of this section
---
sequenceDiagram
  participant F as FFmpeg
  participant P as Publisher, six languages
  participant W as WHIP server
  P->>P: create the offer, gather the candidates
  P->>W: POST /whip, application/sdp
  W-->>P: 201 Created, Location, SDP answer
  P->>W: ICE checks, then DTLS handshake
  F->>P: RTP Opus over UDP, payload type 111
  P->>W: SRTP: new SSRC and payload type, encrypted
  P->>W: DELETE Location
```

The programs do not encode. They receive RTP from FFmpeg and forward the packets: the CPU cost is only the encryption, and the same design works for H.264. Python is the exception: `aiortc` accepts only decoded frames, thus it decodes and encodes again.

### Practice

```bash
/tmp/whip/whipd 127.0.0.1:8100 4 out.ogg &              # test server: 4 s, writes what it receives
/tmp/whip/nodejs 8200 http://127.0.0.1:8100/whip &
ffmpeg -re -i tone.ogg -c copy -payload_type 111 -f rtp rtp://127.0.0.1:8200
```

```text
c: audio/OPUS: 227 packets, lost 0, 87 kbit/s, tone 439 Hz
cpp: audio/opus: 227 packets, lost 0, 87 kbit/s, tone 439 Hz
go: audio/opus: 227 packets, lost 0, 87 kbit/s, tone 439 Hz
rust: audio/opus: 227 packets, lost 0, 87 kbit/s, tone 439 Hz
python: audio/opus: 201 packets, lost 0, 106 kbit/s, tone 439 Hz
nodejs: audio/opus: 203 packets, lost 0, 79 kbit/s, tone 439 Hz
```

The number of packets depends on the moment of the connection. The validation is the content: the server writes an Ogg file, and `sox` measures its tone, 439 Hz for a source of 440 Hz.

### Code

C with `webrtcbin`. This part runs when all candidates are known:

```c file=examples/cookbook/network/c/whip.c tag=whip
/* All candidates are known: one POST is enough. A slow call: run it in another thread. */
static void on_gathering(GObject *webrtc, GParamSpec *spec, gpointer data) {
    GstWebRTCICEGatheringState state;
    GstWebRTCSessionDescription *local = NULL, *remote;
    GstSDPMessage *sdp;
    size_t size;
    g_object_get(webrtc, "ice-gathering-state", &state, NULL);
    if (state != GST_WEBRTC_ICE_GATHERING_STATE_COMPLETE) return;
    g_object_get(webrtc, "local-description", &local, NULL);
    char *offer = gst_sdp_message_as_text(local->sdp);
    char *answer = http(endpoint, "application/sdp", offer, &size);
    if (answer && gst_sdp_message_new_from_text(answer, &sdp) == GST_SDP_OK) {
        remote = gst_webrtc_session_description_new(GST_WEBRTC_SDP_TYPE_ANSWER, sdp);
        g_signal_emit_by_name(webrtc, "set-remote-description", remote, NULL);
        gst_webrtc_session_description_free(remote);
    } else {
        g_printerr("the WHIP server refused the offer\n");
        g_main_loop_quit(loop);
    }
    free(answer);
    g_free(offer);
    gst_webrtc_session_description_free(local);
    (void)spec, (void)data;
}
```

C++ with libdatachannel, a small library without media code:

```cpp file=examples/cookbook/network/cpp/whip.cpp tag=whip
    explicit Publisher(const std::string &url) {
        std::mutex m;
        std::condition_variable gathered;
        bool done = false;
        pc.onStateChange([](auto s) { std::cerr << "connection: " << s << '\n'; });
        pc.onGatheringStateChange([&](auto s) { // called from a thread of the library
            if (s != rtc::PeerConnection::GatheringState::Complete) return;
            {
                std::lock_guard lock(m);
                done = true;
            }
            gathered.notify_one();
        });
        rtc::Description::Audio audio("0", rtc::Description::Direction::SendOnly);
        audio.addOpusCodec(111);
        audio.addSSRC(ssrc, "cookbook");
        track = pc.addTrack(audio);
        pc.setLocalDescription(rtc::Description::Type::Offer);
        {
            std::unique_lock lock(m);
            gathered.wait(lock, [&] { return done; });
        }
        const std::string offer = *pc.localDescription();
        std::size_t n = 0;
        std::unique_ptr<char, decltype(&free)> answer(
            http(url.c_str(), "application/sdp", offer.c_str(), &n), &free);
        if (!answer) throw std::runtime_error("the WHIP server refused the offer");
        pc.setRemoteDescription(rtc::Description(std::string(answer.get(), n), "answer"));
        pc.onGatheringStateChange(nullptr); // the variables of this function disappear
    }
    void forward(std::byte *packet, std::size_t n) { // a complete RTP packet; SRTP is added here
        const auto id = htonl(ssrc);
        std::memcpy(packet + 8, &id, 4);
        if (track->isOpen()) track->send(packet, n);
    }
};
```

Go with Pion:

```go file=examples/cookbook/network/go/whip/main.go tag=whip
	if _, err = pc.AddTransceiverFromTrack(track, webrtc.RTPTransceiverInit{
		Direction: webrtc.RTPTransceiverDirectionSendonly}); err != nil {
		return nil, nil, err
	}
	pc.OnConnectionStateChange(func(s webrtc.PeerConnectionState) { log.Println("connection:", s) })
	offer, err := pc.CreateOffer(nil)
	if err != nil {
		return nil, nil, err
	}
	done := webrtc.GatheringCompletePromise(pc)
	if err = pc.SetLocalDescription(offer); err != nil {
		return nil, nil, err
	}
	<-done
	answer, resource, err := post(endpoint, token, pc.LocalDescription().SDP)
	if err != nil {
		return nil, nil, err
	}
	leave := func() { // the end of the session is an HTTP DELETE on the resource
		if r, err := http.NewRequest(http.MethodDelete, resource, nil); err == nil {
			_, _ = http.DefaultClient.Do(r)
		}
		_ = pc.Close()
	}
	return track, leave, pc.SetRemoteDescription(webrtc.SessionDescription{
		Type: webrtc.SDPTypeAnswer, SDP: answer})
}

```

Rust with `webrtc-rs`:

```rust file=examples/cookbook/network/rust/src/whip.rs tag=whip
async fn publish(url: String, token: Option<String>)
                 -> Res<(RTCPeerConnection, Arc<TrackLocalStaticRTP>)> {
    let (mut media, mut setting) = (MediaEngine::default(), SettingEngine::default());
    media.register_default_codecs()?;
    setting.set_include_loopback_candidate(true); // local tests
    let api = APIBuilder::new().with_media_engine(media).with_setting_engine(setting).build();
    let pc = api.new_peer_connection(RTCConfiguration::default()).await?; // no STUN server
    let opus = RTCRtpCodecCapability {
        mime_type: MIME_TYPE_OPUS.into(), clock_rate: 48000, channels: 2, ..Default::default()
    };
    let track = Arc::new(TrackLocalStaticRTP::new(opus, "audio".into(), "cookbook".into()));
    pc.add_track(track.clone()).await?;
    pc.on_peer_connection_state_change(Box::new(|s| {
        eprintln!("connection: {s}");
        Box::pin(async {})
    }));
    let mut gathered = pc.gathering_complete_promise().await;
    pc.set_local_description(pc.create_offer(None).await?).await?;
    let _ = gathered.recv().await;
    let offer = pc.local_description().await.ok_or("no description")?.sdp;
    // ureq blocks: spawn_blocking keeps the threads of Tokio free for ICE.
    let answer = tokio::task::spawn_blocking(move || -> Res<String> {
        let mut r = ureq::post(&url).set("Content-Type", "application/sdp");
        if let Some(t) = token {
            r = r.set("Authorization", &format!("Bearer {t}"));
        }
        Ok(r.send_string(&offer)?.into_string()?)
    }).await??;
    pc.set_remote_description(RTCSessionDescription::answer(answer)?).await?;
    Ok((pc, track))
}
```

Python with `aiortc`:

```python file=examples/cookbook/network/python/whip.py tag=whip
def request(method, url, token, body=None):
    head = {"Content-Type": "application/sdp"} | (
        {"Authorization": f"Bearer {token}"} if token else {}
    )
    r = urllib.request.Request(url, data=body, headers=head, method=method)
    with urllib.request.urlopen(r, timeout=10) as a:
        return a.read().decode(), a.headers.get("Location", "")


async def publish(source, url, token=""):
    # An empty list is necessary: without it, aiortc contacts a public STUN server.
    pc = RTCPeerConnection(RTCConfiguration(iceServers=[]))
    player = MediaPlayer(source)  # paced: 1 s of file = 1 s of stream
    pc.addTransceiver(player.audio, direction="sendonly")
    ended = asyncio.Event()

    @pc.on("connectionstatechange")
    async def changed():
        print("connection:", pc.connectionState, file=sys.stderr)
        if pc.connectionState in ("failed", "closed"):
            ended.set()

    player.audio.on("ended", ended.set)
    await pc.setLocalDescription(await pc.createOffer())  # waits for all the candidates
    # The HTTP call blocks: keep it out of the event loop, or ICE stops.
    answer, location = await asyncio.to_thread(
        request, "POST", url, token, pc.localDescription.sdp.encode()
    )
    await pc.setRemoteDescription(RTCSessionDescription(answer, "answer"))
    await ended.wait()
    await asyncio.to_thread(request, "DELETE", urljoin(url, location), token)
    await pc.close()


```

Node.js with `werift`, written in TypeScript without native code:

```javascript file=examples/cookbook/network/nodejs/whip.mjs tag=whip
async function publish(url, token) {
  const pc = new RTCPeerConnection({
    iceServers: [], // the default is a public STUN server
    codecs: { audio: [opus] },
    ...(process.env.LOOPBACK && { iceAdditionalHostAddresses: ['127.0.0.1'] }),
  });
  const track = new MediaStreamTrack({ kind: 'audio' });
  pc.addTransceiver(track, { direction: 'sendonly' });
  pc.connectionStateChange.subscribe(s => console.error('connection:', s));
  await pc.setLocalDescription(await pc.createOffer()); // waits for the candidates
  const headers = {
    'Content-Type': 'application/sdp',
    ...(token && { Authorization: `Bearer ${token}` }),
  };
  const r = await fetch(url, { method: 'POST', headers, body: pc.localDescription.sdp });
  if (r.status !== 201) throw new Error(`WHIP: ${r.status} ${await r.text()}`);
  await pc.setRemoteDescription({ type: 'answer', sdp: await r.text() });
  const resource = new URL(r.headers.get('location'), url);
  return {
    track,
    leave: async () => {
      await fetch(resource, { method: 'DELETE' }).catch(() => {});
      await pc.close();
    },
  };
}
```

The server, `go/whipd`, is also a good summary of the protocol: an HTTP handler of 30 lines.

### Comparison

| Language | Library | Lines | Input | Default STUN server | Trap |
|---|---|---|---|---|---|
| C | GStreamer `webrtcbin` | 100 | Any pipeline | None | Callbacks run in a streaming thread: an HTTP request there blocks it |
| C++23 | libdatachannel 0.25 | 86 | RTP packets | None | You write the SSRC in each packet; callbacks outlive local variables |
| Go | Pion 4.2 | 114 | RTP or samples | None | Loopback candidates are off by default |
| Rust | `webrtc` 0.13 | 66 | RTP or samples | None | 1 to 2 minutes of compilation; large binary |
| Python | `aiortc` | 57 | Decoded frames | **Google** | Blocking HTTP in the event loop stops ICE |
| Node.js | `werift` 0.29 | 51 | RTP packets | **Google** | All encryption in one JavaScript thread: a few streams only |

A default STUN server sends the address of your user to a third party. Always set the list, even to an empty one.

**Exercises.** 1. Change the codec to H.264: `ffmpeg -c:v libx264 -bf 0`, payload type 96, and answer the PLI requests with a short key frame distance. 2. Add a Bearer token to `whipd` and test a wrong one. 3. Publish to MediaMTX (`tests/streaming-mediamtx.sh`) and play the stream in a browser.

## Latency: four time stamps

### Theory

"One-way delay" needs two clocks, and they never agree exactly. NTP solves this with an exchange of four time stamps:

```mermaid
---
title: Four time stamps of one exchange
---
sequenceDiagram
  participant C as Client clock
  participant S as Server clock
  Note over C: t1: request leaves
  C->>S: seq, t1
  Note over S: t2: request arrives
  Note over S: t3: answer leaves
  S->>C: seq, t1, t2, t3
  Note over C: t4: answer arrives
```

| Value | Formula | Correct when |
|---|---|---|
| Round trip | `(t4 - t1) - (t3 - t2)` | Always: each difference uses one clock |
| Offset of the server clock | `((t2 - t1) + (t3 - t4)) / 2` | Both directions have the same delay |
| One-way delay | `t2 - t1 - offset` | The offset is correct |

Queues add delay to some exchanges only. The exchange with the **smallest** round trip met the fewest queues, therefore its offset is the best one. Take the offset from this single sample, then use it for all the others.

Report percentiles. The average hides the 1 % of late packets, and exactly these packets decide the size of the jitter buffer: a buffer for p99 accepts one loss in one hundred.

### Practice

```bash
CLOCK_SKEW_MS=250 /tmp/latency/c serve 6400 &           # a server whose clock is wrong by 250 ms
/tmp/latency/cpp probe 127.0.0.1 6400 300
```

```text
c server, cpp client
answers 300/300, rtt min 0.025 ms, clock offset 250.003 ms
one-way p50 0.044 ms, p95 0.078 ms, p99 0.100 ms, max 0.140 ms
cpp server, go client
answers 300/300, rtt min 0.068 ms, clock offset 250.011 ms
one-way p50 0.047 ms, p95 0.083 ms, p99 0.217 ms, max 1.659 ms
go server, rust client
answers 300/300, rtt min 0.046 ms, clock offset 250.012 ms
one-way p50 0.057 ms, p95 0.100 ms, p99 0.157 ms, max 1.111 ms
```

All 6 pairs find the 250 ms with an error below 0.05 ms, although the two programs never use the same language.

Now the limit of the method. In the virtual machine, both clocks are identical, but the path has 30 ms in one direction and 10 ms in the other one:

```text
answers 300/300, rtt min 38.215 ms, clock offset 9.014 ms
one-way p50 21.182 ms, p95 23.053 ms, p99 23.877 ms, max 58.318 ms
```

The program announces a clock error of 9 ms that does not exist, and a delay of 21 ms instead of 30. **The error is half of the asymmetry**, and no calculation can find it from the inside. ADSL, 4G, and 5G links are asymmetric. For a true one-way value, synchronize the clocks by another path: PTP on the LAN, or GNSS receivers.

### Code

```c file=examples/cookbook/network/c/latency.c tag=probe
static int probe(int fd, int count) {
    int64_t *out = calloc((size_t)count, sizeof *out), best = INT64_MAX, offset = 0;
    int n = 0;
    struct timeval wait = {.tv_usec = 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    for (int i = 0; i < count; i++) {
        struct msg m = {
            .magic = "LAT1", .seq = htonl((uint32_t)i), .t1 = htobe64((uint64_t)now())};
        send(fd, &m, sizeof m, 0);
        if (recv(fd, &m, sizeof m, 0) == sizeof m && ntohl(m.seq) == (uint32_t)i) {
            int64_t t4 = now(), t1 = (int64_t)be64toh(m.t1), t2 = (int64_t)be64toh(m.t2),
                    t3 = (int64_t)be64toh(m.t3);
            int64_t rtt = (t4 - t1) - (t3 - t2);
            if (rtt < best) /* the fastest exchange waited in no queue */
                best = rtt, offset = ((t2 - t1) + (t3 - t4)) / 2;
            out[n++] = t2 - t1; /* one-way delay + clock offset */
        }
        nanosleep(&(struct timespec){.tv_nsec = 5000000}, NULL);
    }
    if (!n) return fprintf(stderr, "no answer\n"), 1;
    qsort(out, (size_t)n, sizeof *out, compare);
#define P(q) ((double)(out[(n - 1) * (q) / 100] - offset) / 1e6)
    printf("answers %d/%d, rtt min %.3f ms, clock offset %.3f ms\n", n, count, best / 1e6,
           offset / 1e6);
    printf("one-way p50 %.3f ms, p95 %.3f ms, p99 %.3f ms, max %.3f ms\n", P(50), P(95), P(99),
           P(100));
    free(out);
    return 0;
}
```

C++: `std::chrono` separates times and durations, and projections replace the comparison functions:

```cpp file=examples/cookbook/network/cpp/latency.cpp tag=probe
struct Sample {
    nanoseconds rtt, offset, forward;
}; // forward still contains the offset

Sample exchange(const Message &m, nanoseconds t4) {
    const auto t1 = host(m.t1), t2 = host(m.t2), t3 = host(m.t3);
    return {(t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1};
}

int probe(int fd, int count) {
    std::vector<Sample> all;
    const timeval wait{0, 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    for (int i = 0; i < count; i++, std::this_thread::sleep_for(5ms)) {
        Message m{{'L', 'A', 'T', '1'}, htonl(i), wire(now()), 0, 0};
        send(fd, &m, sizeof m, 0);
        if (recv(fd, &m, sizeof m, 0) == sizeof m &&
            ntohl(m.seq) == static_cast<std::uint32_t>(i))
            all.push_back(exchange(m, now()));
    }
    if (all.empty()) return std::println(stderr, "no answer"), 1;
    const auto best = std::ranges::min(all, {}, &Sample::rtt); // projection on one member
    std::ranges::sort(all, {}, &Sample::forward);
    using ms = duration<double, std::milli>;
    const auto p = [&](std::size_t q) {
        return ms(all[(all.size() - 1) * q / 100].forward - best.offset).count();
    };
    std::println("answers {}/{}, rtt min {:.3f} ms, clock offset {:.3f} ms", all.size(), count,
                 ms(best.rtt).count(), ms(best.offset).count());
    std::println("one-way p50 {:.3f} ms, p95 {:.3f} ms, p99 {:.3f} ms, max {:.3f} ms", p(50),
                 p(95), p(99), p(100));
    return 0;
}
```

Go: `binary.Encode` writes a structure of fixed size in network order:

```go file=examples/cookbook/network/go/latency/main.go tag=probe
func probe(addr string, count int) error {
	c, err := net.Dial("udp4", addr)
	if err != nil {
		return err
	}
	defer c.Close()
	var forward []int64 // one-way delay + clock offset
	best, offset := int64(1<<62), int64(0)
	b := make([]byte, 32)
	for i := range count {
		m := message{Magic: [4]byte{'L', 'A', 'T', '1'}, Seq: uint32(i), T1: now()}
		_, _ = binary.Encode(b, binary.BigEndian, m) // a structure of fixed size
		_, _ = c.Write(b)
		_ = c.SetReadDeadline(time.Now().Add(200 * time.Millisecond))
		if n, err := c.Read(b); err == nil && n == 32 {
			t4 := now()
			_, _ = binary.Decode(b, binary.BigEndian, &m)
			if rtt := (t4 - m.T1) - (m.T3 - m.T2); m.Seq == uint32(i) {
				if rtt < best {
					best, offset = rtt, ((m.T2-m.T1)+(m.T3-t4))/2
				}
				forward = append(forward, m.T2-m.T1)
			}
		}
		time.Sleep(5 * time.Millisecond)
	}
```

Rust: the tuple (round trip, offset, forward) is compared by its first element, thus `min()` finds the best sample:

```rust file=examples/cookbook/network/rust/src/latency.rs tag=probe
fn probe(addr: &str, count: u32) -> io::Result<()> {
    let s = UdpSocket::bind("0.0.0.0:0")?;
    s.connect(addr)?;
    s.set_read_timeout(Some(Duration::from_millis(200)))?;
    let mut all: Vec<(i64, i64, i64)> = Vec::new(); // round trip, offset, forward + offset
    for i in 0..count {
        let mut b = [0; 32];
        b[..4].copy_from_slice(b"LAT1");
        b[4..8].copy_from_slice(&i.to_be_bytes());
        b[8..16].copy_from_slice(&now().to_be_bytes());
        s.send(&b)?;
        if s.recv(&mut b).is_ok_and(|n| n == 32) && b[4..8] == i.to_be_bytes() {
            let (t4, t1, t2, t3) = (now(), field(&b, 8), field(&b, 16), field(&b, 24));
            all.push(((t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1));
        }
        thread::sleep(Duration::from_millis(5));
    }
    let &(rtt, offset, _) = all.iter().min().ok_or(io::Error::other("no answer"))?;
    all.sort_by_key(|s| s.2);
    let p = |q: usize| (all[(all.len() - 1) * q / 100].2 - offset) as f64 / 1e6;
    println!("answers {}/{count}, rtt min {:.3} ms, clock offset {:.3} ms", all.len(),
             rtt as f64 / 1e6, offset as f64 / 1e6);
    println!("one-way p50 {:.3} ms, p95 {:.3} ms, p99 {:.3} ms, max {:.3} ms",
             p(50), p(95), p(99), p(100));
    Ok(())
}
```

Python uses the same idea with a list of tuples:

```python file=examples/cookbook/network/python/latency.py tag=probe
def probe(host, port, count):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.connect((host, port))
    s.settimeout(0.2)
    samples = []
    for i in range(count):
        s.send(MESSAGE.pack(b"LAT1", i, now(), 0, 0))
        try:
            data = s.recv(64)
            t4 = now()
        except TimeoutError:  # lost: percentiles hide it, print the count
            continue
        _, seq, t1, t2, t3 = MESSAGE.unpack(data)
        if seq == i:
            samples.append(((t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1))
        time.sleep(0.005)
    if not samples:
        sys.exit("no answer")
    rtt, offset, _ = min(samples)
    forward = sorted((f - offset) / 1e6 for _, _, f in samples)
    p50, p95, p99, top = (forward[(len(forward) - 1) * q // 100] for q in (50, 95, 99, 100))
    print(f"answers {len(samples)}/{count}, rtt min {rtt / 1e6:.3f} ms, "
          f"clock offset {offset / 1e6:.3f} ms")
    print(f"one-way p50 {p50:.3f} ms, p95 {p95:.3f} ms, p99 {p99:.3f} ms, max {top:.3f} ms")


```

Node.js: nanoseconds since 1970 do not fit in a `Number`, thus the program uses `BigInt`:

```javascript file=examples/cookbook/network/nodejs/latency.mjs tag=probe
async function probe(host, port, count) {
  const s = dgram.createSocket('udp4');
  s.connect(port, host);
  await once(s, 'connect');
  const samples = [];
  s.on('message', b => {
    // t4 includes the wait in the event loop
    const t4 = now(),
      [t1, t2, t3] = [8, 16, 24].map(i => b.readBigInt64BE(i));
    samples.push({
      rtt: t4 - t1 - (t3 - t2),
      offset: (t2 - t1 + (t3 - t4)) / 2n,
      forward: t2 - t1,
    });
  });
  for (let i = 0; i < count; i++) {
    const b = Buffer.alloc(32);
    b.write('LAT1');
    b.writeUInt32BE(i, 4);
    b.writeBigInt64BE(now(), 8);
    s.send(b);
    await sleep(5);
  }
  await sleep(200);
  s.close();
  if (!samples.length) throw new Error('no answer');
  const best = samples.reduce((a, b) => (b.rtt < a.rtt ? b : a));
  const ms = t => (Number(t) / 1e6).toFixed(3);
  const f = samples.map(x => x.forward - best.offset).sort((a, b) => Number(a - b));
  const p = q => ms(f[Math.floor(((f.length - 1) * q) / 100)]);
  console.log(`answers ${f.length}/${count}, rtt min ${ms(best.rtt)} ms, `
    + `clock offset ${ms(best.offset)} ms`);
  console.log(`one-way p50 ${p(50)} ms, p95 ${p(95)} ms, p99 ${p(99)} ms, max ${p(100)} ms`);
}
```

### Comparison

| Client | Clock | Lines | Server | p50 | p99 | Trap of the language |
|---|---|---|---|---|---|---|
| C | `clock_gettime()` | 93 | Node.js | 0.146 ms | 0.240 ms | `CLOCK_REALTIME` for t1 to t4, never for durations |
| C++23 | `std::chrono` | 92 | C | 0.044 ms | 0.100 ms | `system_clock` can move; its unit is not guaranteed |
| Go | `time.Now()` | 100 | C++23 | 0.047 ms | 0.217 ms | `UnixNano()` removes the monotonic part; the collector adds rare pauses of less than 1 ms |
| Rust | `SystemTime` | 66 | Go | 0.057 ms | 0.157 ms | `duration_since` can fail: the type makes the problem visible |
| Python | `time.time_ns()` | 68 | Rust | 0.057 ms | 0.243 ms | `time.time()` is a float with an error of 0.2 µs; the GIL delays t4 |
| Node.js | `process.hrtime.bigint()` | 71 | Python | 0.109 ms | 0.746 ms | `Date.now()` has a resolution of 1 ms; t4 waits for the event loop |

The values are for the pair of programs, on a loaded machine: they show the order of magnitude of the software part, 0.05 to 0.15 ms, which is small in comparison with a network or an encoder.

**Exercises.** 1. Estimate the drift: measure the offset for one hour and calculate the slope in parts per million. 2. Send the probes with the size and the rhythm of your video, and compare the percentiles with those of small packets. 3. Set `SCHED_FIFO` (C, or `chrt` for the others) and compare the maximum while the machine is loaded.

## What the comparison shows

| Need | Good choice | Reason |
|---|---|---|
| Lowest and most regular latency | C, C++, Rust | No garbage collector, kernel time stamps, real-time priority |
| Server with many connections | Go, Rust | Cheap tasks, libraries without C code |
| Test tool, analysis | Python | Short, standard library complete |
| Web service around media | Node.js, Go | HTTP is native; keep media packets out of the event loop |
| Use everything that FFmpeg and GStreamer offer | C, Python (PyGObject), Rust | First-class bindings |

- The same task needs 51 to 189 lines. The library, not the language, explains most of the difference.
- A common command line and a deterministic bad network make six implementations verifiable with one test.
- Independent implementations of a protocol must be tested against each other: we found two SRT incompatibilities.
- Integer size, signedness, clock choice, and blocking calls are the four sources of errors that appear in every language.

## Summary

- RTP statistics need a signed 16-bit difference, a monotonic clock, and a filter for RTCP.
- SRT: libsrt for C, C++, and by FFI for Python and Node.js; pure implementations for Go and Rust, with limits.
- HLS writes the addresses, DASH calculates them. Choose below 80 % of the throughput.
- WHIP is one POST and one DELETE; six libraries publish the same stream to the same server. Set the list of STUN servers explicitly.
- Four time stamps give the offset with an error of half of the asymmetry. Report percentiles.

The laboratories are in [Chapter 47](../47-laboratories/README.md), and the training plan in [Chapter 48](../48-training-curriculum/README.md).
