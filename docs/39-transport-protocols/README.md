# Transport Protocols for Media

A codec produces packets at a fixed rhythm. A network delivers them late, in disorder, twice, or never. A media protocol is a set of answers to one question: **what do we do with a packet that is not there when its time comes?** Wait for it (TCP), ask for it again within a deadline (SRT, RIST), repair it with redundancy (FEC), or hide the hole (telephony). This chapter explains each answer, with code that you can run.

[Chapter 17](../17-streaming-protocols/README.md) shows how to use these protocols from FFmpeg, GStreamer, and VLC. [Chapter 40](../40-adaptive-streaming/README.md) covers streaming over HTTP, and [Chapter 41](../41-low-latency-streaming/README.md) measures the delay of each of them.

## The family

```mermaid
---
title: Media protocols and the transports below them
---
flowchart LR
  HLS["HLS, DASH, LL-HLS"]:::user --> HTTP["HTTP/1.1, HTTP/2"]:::sec --> TLS[TLS]:::sec --> TCP[TCP]:::kernel
  HLS --> H3["HTTP/3, WebTransport"]:::sec --> QUIC["QUIC, TLS 1.3 inside"]:::net --> UDP[UDP and multicast]:::kernel
  RTMP["RTMP, E-RTMP"]:::user --> TLS
  MOQ[Media over QUIC]:::user --> H3
  MOQ --> QUIC
  WRTC["WebRTC: WHIP, WHEP"]:::user --> RTP["RTP, RTCP"]:::user --> SRTP["ICE, DTLS, SRTP"]:::sec --> UDP
  RTSP[RTSP]:::user --> RTP
  RTP -->|"without encryption"| UDP
  TS["MPEG-TS in SRT or RIST"]:::user -->|"own encryption"| UDP
```

### Comparison

Typical latency means the complete chain, encoder to screen, with usual settings. The network round trip is not included.

| Protocol | Transport | Typical latency | Recovery of losses | Encryption | Firewall and NAT | Main use |
|---|---|---|---|---|---|---|
| MPEG-TS over UDP | UDP | 0.1–1 s | None | None | Open a port | Studio, IPTV on a managed LAN |
| MPEG-TS over UDP multicast | UDP | 0.1–1 s | None | None (CAS inside TS) | Needs IGMP and routing | IPTV, hotels, trading floors |
| RTP | UDP | 50–300 ms | Optional: RTX, FEC | SRTP | Port range | Telephony, cameras, studio |
| RTSP | TCP + RTP | 0.1–2 s | None (UDP), TCP (interleaved) | RTSPS, SRTP | TCP mode passes | IP cameras |
| WebRTC | UDP (TCP possible) | 50–500 ms | NACK, FEC, concealment | Mandatory (DTLS-SRTP) | ICE, STUN, TURN | Conversation, browsers |
| SRT | UDP | 0.1–2 s, chosen | Retransmission in a time window | AES-128/192/256 | Caller or listener, one port | Contribution over the Internet |
| RIST | UDP | 0.1–2 s, chosen | Retransmission (RTCP), FEC | DTLS or PSK (main profile) | One port (main profile) | Contribution, broadcast vendors |
| RTMP | TCP 1935 | 1–5 s | TCP | RTMPS | Passes in general | Sending to platforms |
| HLS, DASH | HTTP | 6–30 s | TCP or QUIC, plus lower bit rate | HTTPS, DRM | Passes everywhere | Large audience |
| LL-HLS, LL-DASH | HTTP | 2–5 s | The same | HTTPS, DRM | Passes everywhere | Large audience, live |
| WebSocket + fMP4 | TCP | 0.2–3 s | TCP | WSS | Passes everywhere | Web pages of private systems |
| Media over QUIC | QUIC | 0.2–2 s (goal) | By stream, with priorities | Always (TLS 1.3) | UDP 443 | Emerging: live at large scale |
| Zixi | UDP | 0.1–2 s | ARQ + FEC | AES, DTLS | One port | Contribution, proprietary |
| NDI | TCP, UDP, or RUDP | 1–5 frames | By transport | Limited | LAN | Production on Ethernet, proprietary |
| ST 2110 | RTP multicast | Less than 1 frame | ST 2022-7: two paths | None in general | Dedicated network | Professional studios |
| AES67, Dante | RTP or own, UDP | 0.25–5 ms | None (Dante: two networks) | None in general | LAN | Professional audio |
| AVB/TSN (Milan) | Ethernet, layer 2 | 2 ms for 7 hops | None: bandwidth is reserved | None in general | Not routed | Live sound, vehicles |

```mermaid
---
title: Which protocol?
---
flowchart TB
  Q{{Who receives?}}
  Q -->|More than 1000 people| Q1{{Is less than 2 s necessary?}}
  Q1 -->|No| HLS["HLS and DASH, LL variants"]:::good
  Q1 -->|Yes| WE["WebRTC with SFU servers; MoQ later"]:::good
  Q -->|People who answer: conversation| W[WebRTC]:::good
  Q -->|One site, over the Internet| S[SRT or RIST]:::good
  Q -->|Machines on my own LAN| Q2{{Which quality?}}
  Q2 -->|Compressed| T["RTP or MPEG-TS, multicast"]:::good
  Q2 -->|Uncompressed| P["ST 2110, AES67, NDI"]:::good
  Q -->|A platform such as YouTube| R["RTMPS, or SRT if accepted"]:::good
```

## The four numbers of a network path

| Metric | Definition | Tool | Effect on media |
|---|---|---|---|
| RTT | Time for a packet and its answer | `ping`, `ss -ti`, RTCP, SRT statistics | One retransmission costs at least one RTT |
| Jitter | Variation of the delay | RTCP, `iperf3 -u`, `tshark -z rtp,streams` | Sets the minimum size of the receive buffer |
| Loss | Packets that never arrive | Sequence numbers, RTCP | Holes, or retransmissions |
| Throughput | Bits per second that really pass | `iperf3`, the slope of a transfer | Sets the bit rate; above it, queues grow |

The RTP definition of jitter is a filtered mean of the difference between two transit times: `J = J + (|D| - J) / 16`. It does not need synchronized clocks. A buffer sized with the *mean* jitter loses many packets: use the 99th percentile of the delay variation.

A queue that is full loses packets; a queue that is very large delays them (*bufferbloat*). In both cases the only real cure is to send less.

## UDP

UDP adds ports and a checksum to IP, and nothing else. The 8-byte header has no sequence number and no time.

```mermaid
---
title: UDP header
---
packet-beta
0-15: "Source port"
16-31: "Destination port"
32-47: "Length"
48-63: "Checksum"
```

### Rules for a media sender and receiver

| Rule | Reason | How |
|---|---|---|
| Never exceed the path MTU | A fragmented datagram is lost if one fragment is lost | 1316 bytes for MPEG-TS (7 × 188), 1200 for RTP on the Internet |
| Pace the packets | A key frame of 100 packets sent at once overflows a switch queue | One deadline per packet, or `SO_MAX_PACING_RATE` with the `fq` qdisc |
| Enlarge the receive buffer | The decoder can stop reading for 50 ms | `SO_RCVBUF`, limited by `net.core.rmem_max` |
| Count the drops of the socket | They look like network losses, but they are yours | `SO_RXQ_OVFL`, `nstat UdpRcvbufErrors` |
| Mark the packets | A managed network can give priority | DSCP: EF (46) for audio, AF41 (34) for video |
| Limit the bit rate | UDP does not slow down by itself | Congestion control in the application |

The program below sends a file with absolute deadlines. A relative `sleep` would accumulate the duration of each loop, and the stream would slowly fall behind.

```c file=examples/protocols/c/udp_ts.c tag=send
static void sender(struct sockaddr_in *to, int s, double kbps)
{
    unsigned char buf[DGRAM];
    struct timespec t;
    int ttl = 4, dscp = 34 << 2;             /* AF41: interactive video */
    long long step = (long long)(DGRAM * 8 / kbps * 1e6);        /* ns between datagrams */

    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    setsockopt(s, IPPROTO_IP, IP_TOS, &dscp, sizeof dscp);
    clock_gettime(CLOCK_MONOTONIC, &t);
    for (size_t n; (n = fread(buf, 1, sizeof buf, stdin)) > 0;) {
        if (sendto(s, buf, n, 0, (void *)to, sizeof *to) < 0 && errno != ECONNREFUSED)
            die("sendto");
        t.tv_nsec += step;                   /* absolute deadlines: no accumulated drift */
        while (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
    }
}
```

The receiver checks the **continuity counter**, the 4-bit number in each MPEG-TS packet. This is the only loss detection of MPEG-TS over UDP.

```c file=examples/protocols/c/udp_ts.c tag=recv
static void receiver(struct sockaddr_in *on, int s, const char *ifname)
{
    int one = 1, size = 4 << 20;
    socklen_t len = sizeof size;
    unsigned char buf[65536], cbuf[256];
    signed char last[8192];                  /* continuity counter of each PID */
    unsigned long dgrams = 0, cc_err = 0;
    unsigned drops = 0;

    memset(last, -1, sizeof last);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, sizeof size);    /* limited by rmem_max */
    getsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, &len);
    setsockopt(s, SOL_SOCKET, SO_RXQ_OVFL, &one, sizeof one);    /* the kernel counts drops */
    if (bind(s, (void *)on, sizeof *on))     /* the group address filters other groups */
        die("bind");
    if (IN_MULTICAST(ntohl(on->sin_addr.s_addr))) {
        struct ip_mreqn m = { .imr_multiaddr = on->sin_addr,
                              .imr_ifindex = ifname ? (int)if_nametoindex(ifname) : 0 };
        if (setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m))     /* IGMP report */
            die("IP_ADD_MEMBERSHIP");
    }
    struct pollfd p = { .fd = s, .events = POLLIN };
    while (poll(&p, 1, dgrams ? 2000 : 15000) > 0) {
        struct iovec v = { buf, sizeof buf };
        struct msghdr h = { .msg_iov = &v, .msg_iovlen = 1,
                            .msg_control = cbuf, .msg_controllen = sizeof cbuf };
        ssize_t n = recvmsg(s, &h, 0);
        if (n < 0) die("recvmsg");
        for (struct cmsghdr *c = CMSG_FIRSTHDR(&h); c; c = CMSG_NXTHDR(&h, c))
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SO_RXQ_OVFL)
                memcpy(&drops, CMSG_DATA(c), sizeof drops);
        for (unsigned char *q = buf; q + TS <= buf + n && *q == 0x47; q += TS) {
            int pid = (q[1] & 0x1f) << 8 | q[2], cc = q[3] & 15;
            if (pid != 8191 && q[3] & 0x10) {                    /* has a payload */
                if (last[pid] >= 0 && cc != last[pid] && cc != ((last[pid] + 1) & 15))
                    cc_err++;
                last[pid] = cc;
            }
        }
        dgrams++;
        fwrite(buf, 1, n, stdout);
    }
    fprintf(stderr, "datagrams %lu, continuity errors %lu, dropped by the socket %u, "
            "SO_RCVBUF %d\n", dgrams, cc_err, drops, size);
}
```

```text
$ ./udp_ts recv 127.0.0.1 5000 > out.ts &   ./udp_ts send 127.0.0.1 5000 1594 < in.ts
datagrams 606, continuity errors 0, dropped by the socket 0, SO_RCVBUF 425984
```

The program asked for 4 MB and received 425,984 bytes: the kernel limited the request to `rmem_max` (212,992) and doubled it for its own bookkeeping. A video of 20 Mbit/s fills this buffer in 170 ms at best, and in less time with small datagrams, because the kernel counts its own overhead.

> [!IMPORTANT]
> In the laboratory, a receiver with a buffer request of 64 KB did not read for 3 seconds. The sender transmitted 1,536 datagrams, and 1,355 were lost. The network lost none: `UdpRcvbufErrors` counted all of them, and `ss -uanm` showed them as `d1355`. Look at these two counters before you accuse the network.

### Multicast

One sender, any number of receivers, and one copy on each link. The receiver asks for a group address (224.0.0.0/4, or ff00::/8), the kernel sends an **IGMP** report (MLD for IPv6), and the switch forwards the group to this port.

```mermaid
---
title: Joining and leaving a multicast group
---
sequenceDiagram
  participant R as Receiver
  participant K as Kernel
  participant W as Switch, IGMP snooping
  participant Q as Router, querier
  participant S as Sender 239.1.2.3
  S->>W: packets to 239.1.2.3
  W->>W: no member: only to the router port
  R->>K: IP_ADD_MEMBERSHIP(239.1.2.3)
  K->>W: IGMPv2 report 239.1.2.3
  W->>Q: report
  W->>R: stream forwarded to this port
  loop every 125 s
    Q->>R: general query
    R-->>Q: report
  end
  R->>K: close()
  K->>W: IGMP leave
```

| Range | Use |
|---|---|
| 224.0.0.0/24 | Local protocols, never routed: do not use |
| 232.0.0.0/8 | Source-specific multicast: `IP_ADD_SOURCE_MEMBERSHIP` |
| 239.0.0.0/8 | Private use: the right choice for your streams |

- **It works for exactly two or three minutes, then stops.** No device sends IGMP queries. The switch forgets the members. Enable the *querier* on one switch or router.
- **It floods the whole network.** IGMP snooping is disabled, or the group shares its MAC address with another group (23 bits only are copied).
- **It works on the machine of the sender only.** The default TTL of multicast is 1: set `IP_MULTICAST_TTL`.
- **The wrong interface receives.** Give the interface in `ip_mreqn`; do not trust the routing table. Check with `ip maddr` and `/proc/net/igmp`.
- **Wi-Fi is terrible.** Multicast frames are sent at the lowest rate without acknowledgment. Use unicast, or multicast-to-unicast conversion in the access point.

The Internet does not route multicast between operators.

### UDP-Lite

UDP-Lite (RFC 3828, IP protocol 136) protects only the first bytes with the checksum. A damaged payload is delivered instead of discarded, which helps codecs that tolerate bit errors on radio links. In practice, Ethernet and Wi-Fi discard damaged frames before IP, and NAT devices do not know protocol 136.

```python file=examples/protocols/python/udplite.py
#!/usr/bin/env python3
"""UDP-Lite (RFC 3828): deliver a datagram whose payload is damaged, protect only its start.

    udplite.py            loopback demonstration
"""
import socket

UDPLITE_SEND_CSCOV, UDPLITE_RECV_CSCOV = 10, 11     # not defined by the socket module
HEADER = 8 + 12                                     # UDP-Lite header + RTP header


def pair():
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDPLITE)
    rx.setsockopt(socket.IPPROTO_UDPLITE, UDPLITE_RECV_CSCOV, HEADER)   # minimum accepted
    rx.bind(("127.0.0.1", 0))
    rx.settimeout(1)
    tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDPLITE)
    tx.setsockopt(socket.IPPROTO_UDPLITE, UDPLITE_SEND_CSCOV, HEADER)   # checksum coverage
    tx.connect(rx.getsockname())
    return tx, rx


tx, rx = pair()
tx.send(b"\x80\x60" + bytes(10) + b"payload that may contain bit errors")
data = rx.recv(2048)
print(f"received {len(data)} bytes, checksum covers {HEADER} of {len(data) + 8}")
```

## TCP

TCP delivers every byte in order. For a live stream, this guarantee is the problem: when one segment is lost, all following bytes wait in the kernel of the receiver until the retransmission arrives. This is **head-of-line blocking**.

```mermaid
---
title: One lost segment delays all following frames
---
sequenceDiagram
  participant S as Sender
  participant N as Network
  participant K as TCP of the receiver
  participant A as Player
  S->>N: frame 1
  N->>K: frame 1
  K->>A: frame 1
  S->>N: frame 2
  Note over N: frame 2 is lost
  S->>N: frame 3
  N->>K: frame 3, kept: 2 is missing
  S->>N: frame 4
  N->>K: frame 4, kept
  K-->>S: duplicate acknowledgments
  S->>N: frame 2 again, one RTT later
  N->>K: frame 2
  K->>A: frames 2, 3, 4 in a burst
```

### Options that matter

| Option | Effect | For live media |
|---|---|---|
| `TCP_NODELAY` | Disables the Nagle algorithm, which waits for the acknowledgment of a small segment | Always |
| `TCP_NOTSENT_LOWAT` | Limits the data that waits unsent in the kernel | 16 to 128 KB: old frames stay in your queue, where you can drop them |
| `SO_SNDBUF` | Send buffer; a fixed value disables the automatic adjustment | Leave it, use the option above |
| `TCP_USER_TIMEOUT` | Closes a connection whose data is not acknowledged | 5000 ms, instead of about 15 minutes |
| `TCP_QUICKACK` | Immediate acknowledgments, not permanent | Small effect |
| `TCP_CONGESTION` | `cubic` (default), `bbr` | `bbr` resists random loss much better |
| `SO_MAX_PACING_RATE` | Smooths bursts | About 1.5 × the bit rate |

### Framing

TCP has no message boundaries. `read()` can return half a frame, or three frames. A protocol needs a length, a maximum, and a loop that reads exactly this length.

```go file=examples/protocols/go/tcpframe/main.go tag=frame
// writeFrame sends header and payload in one system call (writev): one segment, not two.
func writeFrame(c net.Conn, payload []byte) error {
	h := make([]byte, 12)
	binary.BigEndian.PutUint32(h, uint32(len(payload)))
	binary.BigEndian.PutUint64(h[4:], uint64(time.Now().UnixNano()))
	b := net.Buffers{h, payload}
	_, err := b.WriteTo(c)
	return err
}

func readFrame(r *bufio.Reader, buf []byte) ([]byte, time.Duration, error) {
	var h [12]byte
	if _, err := io.ReadFull(r, h[:]); err != nil { // never a bare Read: it can return less
		return nil, 0, err
	}
	n := binary.BigEndian.Uint32(h[:])
	if n > 16<<20 {
		return nil, 0, fmt.Errorf("frame of %d bytes refused", n) // protects the memory
	}
	buf = slices.Grow(buf[:0], int(n))[:n]
	_, err := io.ReadFull(r, buf)
	sent := time.Unix(0, int64(binary.BigEndian.Uint64(h[4:])))
	return buf, time.Since(sent), err // both clocks must be the same or synchronized
}

```

A live sender must also decide what to do when the network is slower than the encoder. A growing queue is never right. This one contains two frames:

```go file=examples/protocols/go/tcpframe/main.go tag=send
func send(addr string, nodelay bool, lowat, fps, size, frames int) error {
	c, err := net.Dial("tcp", addr)
	if err != nil {
		return err
	}
	defer c.Close()
	t := c.(*net.TCPConn)
	t.SetNoDelay(nodelay) // Go sets TCP_NODELAY by default, C programs do not
	if lowat > 0 {        // keep unsent data in the application, where it can still be dropped
		raw, _ := t.SyscallConn()
		raw.Control(func(fd uintptr) {
			const tcpNotSentLowat = 25
			err = syscall.SetsockoptInt(int(fd), syscall.IPPROTO_TCP, tcpNotSentLowat, lowat)
		})
		if err != nil {
			return err
		}
	}
	queue := make(chan []byte, 2) // two frames, never more
	dropped := 0
	done := make(chan error, 1)
	go func() {
		for f := range queue {
			if err := writeFrame(c, f); err != nil {
				done <- err
				return
			}
		}
		done <- nil
	}()
	tick := time.NewTicker(time.Second / time.Duration(fps))
	for i := 0; i < frames; i++ {
		<-tick.C
		select {
		case queue <- make([]byte, size):
		default:
			dropped++ // the network is late: a video sender must then request a key frame
		}
	}
	close(queue)
	err = <-done
	fmt.Fprintf(os.Stderr, "sender: %d frames, %d dropped before the socket\n", frames, dropped)
	return err
}

```

The same program on a link with an RTT of 40 ms, 300 frames at 30 frames/s, with an unsent limit of 16 KB:

| Loss | Frames sent | Dropped by the sender | Delay p50 | Delay p95 | Delay max |
|--:|--:|--:|--:|--:|--:|
| 0 % | 300 | 0 | 20.2 ms | 20.8 ms | 43 ms |
| 2 % | 184 | 116 | 133 ms | 275 ms | 451 ms |

With loss, the throughput of TCP is lower than the bit rate. The queue drops the excess, and the delay stays below half a second. Without the queue, it would grow until the end of the transmission.

After a drop, the decoder cannot use the following P-frames. A complete sender also asks its encoder for a key frame, or drops until the next one.

## RTP and RTCP

RTP (RFC 3550) adds to UDP what media needs: an order, a time, and a source.

```mermaid
---
title: RTP header, 12 bytes
---
packet-beta
0-1: "V=2"
2-2: "P"
3-3: "X"
4-7: "CC"
8-8: "M"
9-15: "Payload type"
16-31: "Sequence number"
32-63: "Time stamp (clock of the media)"
64-95: "SSRC: identifies the source"
```

| Field | Use | Trap |
|---|---|---|
| Sequence number | Order and losses; +1 for each packet | 16 bits: it wraps every 90 s at 5 Mbit/s |
| Time stamp | Instant of sampling: 90 kHz for video, sample rate for audio | All packets of a picture have the same value; random start |
| Marker | Last packet of a picture; start of speech | The receiver can decode at once, without waiting for the next picture |
| Payload type | Codec; 96–127 are dynamic | The number means nothing without the SDP |
| SSRC | Stream identity | Changes after a restart |

### Packetization of H.264

A NAL unit that fits goes in one packet. A larger one is cut in **FU-A** fragments (RFC 6184). Small ones can be grouped (STAP-A).

```cpp file=examples/protocols/cpp/rtp_h264.cpp tag=packetize
template <class Send>
void packetize(View nal, RtpHeader& h, bool last_of_picture, Send&& send) {
    if (nal.size() <= kMtuPayload) {                        // single NAL unit packet
        h.marker = last_of_picture;
        Bytes p; h.write(p);
        append(p, nal);
        send(p); ++h.seq;
        return;
    }
    const std::uint8_t indicator = (nal[0] & 0xe0) | 28, type = nal[0] & 0x1f;      // FU-A
    for (View rest = nal.subspan(1); !rest.empty();) {
        const auto n = std::min(rest.size(), kMtuPayload - 2);
        const bool first = rest.size() == nal.size() - 1, end = n == rest.size();
        h.marker = end && last_of_picture;
        Bytes p; h.write(p);
        p.push_back(indicator);
        p.push_back(std::uint8_t(first << 7 | end << 6 | type));
        append(p, rest.first(n));
        send(p); ++h.seq;
        rest = rest.subspan(n);
    }
}
```

The header parser must skip the contributing sources, the extensions, and the padding. Many quick implementations assume 12 bytes and fail with WebRTC peers, which always send extensions.

```cpp file=examples/protocols/cpp/rtp_h264.cpp tag=header
struct RtpHeader {
    bool marker{};                              // last packet of the picture
    std::uint8_t type{96};                      // dynamic payload type, defined in the SDP
    std::uint16_t seq{};
    std::uint32_t ts{}, ssrc{};                 // 90 kHz clock for video

    void write(Bytes& out) const {
        out.insert(out.end(), {0x80, std::uint8_t(marker << 7 | type),
            std::uint8_t(seq >> 8), std::uint8_t(seq),
            std::uint8_t(ts >> 24), std::uint8_t(ts >> 16), std::uint8_t(ts >> 8),
            std::uint8_t(ts),
            std::uint8_t(ssrc >> 24), std::uint8_t(ssrc >> 16), std::uint8_t(ssrc >> 8),
            std::uint8_t(ssrc)});
    }
    static std::expected<std::pair<RtpHeader, View>, const char*> parse(View p) {
        if (p.size() < 12 || p[0] >> 6 != 2) return std::unexpected("not RTP version 2");
        std::size_t off = 12 + 4 * (p[0] & 15);                     // contributing sources
        if (p[0] & 0x10) {                                          // header extension
            if (p.size() < off + 4) return std::unexpected("truncated extension");
            off += 4 + 4 * (p[off + 2] << 8 | p[off + 3]);
        }
        std::size_t pad = p[0] & 0x20 ? p.back() : 0;
        if (off + pad > p.size()) return std::unexpected("truncated packet");
        auto be32 = [&](int i) {
            return std::uint32_t(p[i]) << 24 | p[i+1] << 16 | p[i+2] << 8 | p[i+3];
        };
        RtpHeader h{bool(p[1] >> 7), std::uint8_t(p[1] & 127), std::uint16_t(p[2] << 8 | p[3]),
                    be32(4), be32(8)};
        return std::pair{h, p.subspan(off, p.size() - off - pad)};
    }
};
```

The receiver computes the losses with a subtraction modulo 65,536, and the jitter with the formula of the RFC:

```cpp file=examples/protocols/cpp/rtp_h264.cpp tag=receive
        // Arrival time in RTP units; interarrival jitter of RFC 3550, section 6.4.1
        const double now = std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count() * 90000;
        const double transit = now - h.ts;
        if (started) jitter += (std::abs(transit - last_transit) - jitter) / 16;
        last_transit = transit;
        const std::uint16_t gap = h.seq - expected;             // modulo 65536
        if (started && gap != 0) {
            if (gap > 32768) continue;                          // late or duplicated packet
            lost += gap; damaged = true;
        }
        started = true; expected = h.seq + 1; ++packets;
        if (pay.empty()) continue;
        if (const int t = pay[0] & 31; t < 24) {                // single NAL unit
            emit(pay); damaged = false;
        } else if (t == 28 && pay.size() > 2) {                 // FU-A
            if (pay[1] & 0x80) {                                // start of the NAL unit
                nal.assign(1, std::uint8_t((pay[0] & 0xe0) | (pay[1] & 31)));
                damaged = false;
            }
            append(nal, pay.subspan(2));
            if (pay[1] & 0x40) {                                // end
                if (damaged) ++broken; else emit(nal);
            }
        }
```

The first line is a short stream on the loopback interface; the two others pass between two network namespaces. FFmpeg also reads the packets of this program.

| Network | Received | Declared lost | Incomplete NAL units |
|---|--:|--:|--:|
| Loopback, no impairment | 784 of 784 | 0 % | 0 |
| 1 % loss, 20 ms of delay | 1717 of 1733 | 0.9 % | 14 |
| No loss, jitter of ±3 ms with reordering | 619 of 1733 | **64 %** | 240 |

The last line is the reason for the next section. The network lost nothing. But a delay variation larger than the interval between two packets changes their order, and this small receiver refuses late packets.

### Jitter buffer

A jitter buffer delays every packet by the same amount, puts packets in order, and gives time for a retransmission or a FEC repair. This one sorts with a `BTreeMap` and plays one packet at each deadline:

```rust file=examples/protocols/rust/rtp_fec.rs tag=jitter
fn recv(port: u16, k: u16, delay: Duration) -> std::io::Result<()> {
    let s = UdpSocket::bind(("0.0.0.0", port))?;
    let mut buffer: BTreeMap<u16, Vec<u8>> = BTreeMap::new();     // sorted by sequence number
    let mut parity: BTreeMap<u16, Vec<u8>> = BTreeMap::new();
    let (mut played, mut concealed, mut repaired, mut late) = (0, 0, 0, 0);
    let mut buf = [0u8; 2048];
    let n = s.recv(&mut buf)?;                                    // first packet: sets the clock
    let first = u16::from_be_bytes([buf[2], buf[3]]);
    let start = Instant::now() + delay;
    buffer.insert(first, buf[12..n].to_vec());
    for (i, seq) in (first..COUNT as u16).enumerate() {
        let deadline = start + TICK * i as u32;                   // playout time of this packet
        loop {
            let left = deadline.saturating_duration_since(Instant::now());
            if left.is_zero() { break; }
            s.set_read_timeout(Some(left))?;
            let Ok(n) = s.recv(&mut buf) else { break };
            let q = u16::from_be_bytes([buf[2], buf[3]]);
            match buf[1] & 127 {
                PARITY => { parity.insert(q, buf[12..n].to_vec()); }
                _ if q < seq => late += 1,                        // arrived after its deadline
                _ => { buffer.insert(q, buf[12..n].to_vec()); }
            }
        }
        if !buffer.contains_key(&seq) {
            let base = seq / k * k;
            let have = (base..base + k).filter(|q| buffer.contains_key(q)).count();
            if let (Some(p), true) = (parity.get(&base), have + 1 == k as usize) {
                let mut body = p.clone();
                (base..base + k).filter_map(|q| buffer.get(&q)).for_each(|b| xor(&mut body, b));
                buffer.insert(seq, body);
                repaired += 1;
            }
        }
        match buffer.get(&seq) {
            Some(b) => {
                let good = b.iter().enumerate()
                    .all(|(j, v)| *v == (j as u32 * 7 + seq as u32) as u8);
                assert!(good, "corrupted packet {seq}");
                played += 1;
            }
            None => concealed += 1,                               // the codec hides the gap (PLC)
        }
        let old = (seq / k * k).saturating_sub(k);
        buffer = buffer.split_off(&old);
        parity = parity.split_off(&old);
    }
    println!("played {played}, repaired by FEC {repaired}, concealed {concealed}, late {late}");
    Ok(())
}
```

An **adaptive** jitter buffer, as in WebRTC, changes its delay with the measured jitter, and hides the changes by stretching the sound by a few percent.

### Forward error correction

FEC sends redundancy in advance. The repair needs no round trip. One XOR parity packet repairs **one** loss in a group of K packets.

```rust file=examples/protocols/rust/rtp_fec.rs tag=fec
/// XOR `body` into `acc`. The XOR of K packets and their parity is zero, therefore
/// the XOR of the parity with the K-1 packets received is the missing packet.
fn xor(acc: &mut Vec<u8>, body: &[u8]) {
    if acc.len() < body.len() {
        acc.resize(body.len(), 0);
    }
    acc.iter_mut().zip(body).for_each(|(a, b)| *a ^= b);
}

fn send(to: &str, k: u16, loss: f64) -> std::io::Result<()> {
    let s = UdpSocket::bind("0.0.0.0:0")?;
    s.connect(to)?;
    let (mut rng, mut parity, mut dropped) = (0x9E37_79B9u32, Vec::new(), 0);
    let mut out = |p: &[u8]| -> std::io::Result<()> {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;      // xorshift32
        if f64::from(rng) / f64::from(u32::MAX) * 100.0 < loss { dropped += 1; return Ok(()); }
        s.send(p).map(|_| ())
    };
    let start = Instant::now();
    for i in 0..COUNT {
        let seq = i as u16;
        let body: Vec<u8> = (0..160).map(|b| (b as u32 * 7 + i) as u8).collect();
        xor(&mut parity, &body);
        out(&packet(MEDIA, seq, i * 160, &body))?;
        if (seq + 1) % k == 0 {                                   // parity after each group
            out(&packet(PARITY, seq + 1 - k, i * 160, &parity))?; // seq = first of the group
            parity.clear();
        }
        std::thread::sleep((start + TICK * (i + 1)).saturating_duration_since(Instant::now()));
    }
    eprintln!("sender: {COUNT} media packets, overhead 1/{k}, {dropped} dropped on purpose");
    Ok(())
}
```

Results on 500 audio packets. "Concealed" packets were missing at their deadline. The loss also hits the parity packets.

| Loss | Group K | Overhead | Repaired | Concealed |
|---|--:|--:|--:|--:|
| 5 %, loopback | 5 | 20 % | 14 | 7 |
| 3 %, delay 20 ± 5 ms | 5 | 20 % | 12 | 1 |
| 3 %, delay 20 ± 5 ms | 10 | 10 % | 13 | 11 |

| Scheme | Used by | Overhead | Repairs |
|---|---|---|---|
| XOR in one dimension | RTP (RFC 5109), this example | 1/K | One loss for each group |
| XOR in rows and columns | SMPTE ST 2022-1, FFmpeg `prompeg`, SRT packet filter | 1/L + 1/D | Bursts up to L packets |
| FlexFEC (RFC 8627) | WebRTC | Variable | Selected patterns |
| Reed–Solomon | Zixi, satellite | (N−K)/K | Any N−K losses of N |
| In-band FEC of Opus | WebRTC, telephony | 20–30 % of the audio | One packet, with lower quality |

Losses come in bursts. A simple parity is useless against ten consecutive losses, whatever the average says. **Interleaving** spreads a burst over several groups, at the price of delay.

### RTCP feedback

RTCP travels beside RTP, on the next port or multiplexed on the same one.

| Message | From | Content |
|---|---|---|
| SR, sender report | Sender | NTP time ↔ RTP time: the base of lip synchronization; counters |
| RR, receiver report | Receiver | Loss fraction, highest sequence, jitter, LSR and DLSR to compute the RTT |
| NACK | Receiver | List of missing packets: retransmission by RTX (RFC 4588) |
| PLI, FIR | Receiver | "I cannot decode": the sender produces a key frame |
| REMB | Receiver | Estimated bandwidth (old) |
| TWCC | Receiver | Arrival time of each packet: the sender estimates the bandwidth |
| BYE | Both | End of the stream |

```mermaid
---
title: Repair with NACK, then with a key frame
---
sequenceDiagram
  participant E as Encoder
  participant S as RTP sender
  participant R as Receiver
  participant D as Decoder
  S->>R: packets 100, 101, 103
  R->>S: RTCP NACK 102
  S->>R: RTX: packet 102
  R->>D: complete picture
  S->>R: packets 104, 108
  R->>S: NACK 105 to 107
  Note over R: the deadline has passed
  R->>S: RTCP PLI
  S->>E: force a key frame
  E->>S: IDR picture
  S->>R: IDR picture
  R->>D: decoding starts again
```

RTT from RTCP: `RTT = A − LSR − DLSR`, where A is the arrival time of the report at the sender, LSR the time in the last sender report, and DLSR the time that the receiver kept it. No common clock is necessary.

**SRTP** (RFC 3711) encrypts the payload and authenticates the packet. The header stays readable, therefore a server can route packets without the key of the media. The keys come from SDP (SDES), or from DTLS in WebRTC.

## RTSP

RTSP is a remote control: `SETUP`, `PLAY`, `PAUSE`, `TEARDOWN`. The media travels in RTP, on UDP ports or interleaved in the TCP connection. Version 1.0 (RFC 2326) is used by all cameras. Version 2.0 (RFC 7826) is almost never used.

A complete client is short. This one uses the interleaved mode, in which each RTP packet follows a `$`, a channel, and a length:

```python file=examples/protocols/python/rtsp_client.py tag=request
    def request(self, method, url=None, **headers):
        self.seq += 1
        h = {"CSeq": self.seq, "User-Agent": "rtsp-demo", **headers}
        if self.session:
            h["Session"] = self.session
        msg = f"{method} {url or self.url} RTSP/1.0\r\n" + "".join(
            f"{k.replace('_', '-')}: {v}\r\n" for k, v in h.items()) + "\r\n"
        self.s.sendall(msg.encode())
        print("C->S", msg.split("\r\n")[0])
        while (first := self.f.read(1)) == b"$":            # RTP can arrive between replies
            self.interleaved()
        status = (first + self.f.readline()).decode().strip()
        print("S->C", status)
        r = {}
        while line := self.f.readline().decode().strip():
            k, _, v = line.partition(":")
            r[k.lower()] = v.strip()
        body = self.f.read(int(r.get("content-length", 0))).decode()
        if "session" in r:
            self.session = r["session"].split(";")[0]
        if " 200 " not in status:
            raise SystemExit(f"{method}: {status}")
        return r, body

    def interleaved(self):
        """After '$': channel (1 byte), length (2 bytes), then the RTP or RTCP packet."""
        ch, n = self.f.read(1)[0], int.from_bytes(self.f.read(2), "big")
        return ch, self.f.read(n)
```

```text
C->S DESCRIBE rtsp://127.0.0.1:8554/live RTSP/1.0
S->C RTSP/1.0 200 OK
  m=video 0 RTP/AVP 96
  a=rtpmap:96 H264/90000
  a=control:stream=0
C->S SETUP rtsp://127.0.0.1:8554/live/stream=0 RTSP/1.0
S->C RTSP/1.0 200 OK
C->S PLAY rtsp://127.0.0.1:8554/live/ RTSP/1.0
S->C RTSP/1.0 200 OK
packets by channel (even = RTP, odd = RTCP): {0: 200}
```

| Transport | Advantage | Choose it when |
|---|---|---|
| UDP | No head-of-line blocking | Wired LAN |
| TCP interleaved | One port, no loss | Wi-Fi, NAT, Internet, "gray pictures" with UDP |
| UDP multicast | One stream for all viewers | Many viewers on a LAN |
| HTTP tunnel, RTSPS | Passes proxies; encrypted | Imposed by the network |

A session expires, often after 60 seconds, if the client sends neither RTCP nor `GET_PARAMETER`. A camera that stops after exactly one minute has this problem.

## RTMP

RTMP was the protocol of Flash. The players are gone, but it is still the common language between encoders and platforms. It multiplexes audio, video, and commands in *chunks* over one TCP connection.

```mermaid
---
title: Publishing with RTMP
---
sequenceDiagram
  participant E as Encoder
  participant S as Server, port 1935
  E->>S: C0, C1: version, time, random bytes
  S->>E: S0, S1, S2
  E->>S: C2: end of the handshake
  E->>S: connect(app = "live")
  S->>E: window size, chunk size, _result
  E->>S: createStream
  S->>E: _result(stream 1)
  E->>S: publish("stream-key", "live")
  S->>E: onStatus NetStream.Publish.Start
  E->>S: onMetaData, AVC and AAC configuration
  loop live
    E->>S: audio and video messages in FLV format
  end
```

| Variant | Difference |
|---|---|
| RTMPS | TLS, port 443; required by most platforms |
| RTMPT | Inside HTTP, obsolete |
| Enhanced RTMP (Veovera) | HEVC, AV1, VP9, Opus, multitrack. FFmpeg 6.1+ (extended in 8.0), OBS 29.1+, GStreamer 1.28 `eflvmux` |

The latency problem of RTMP is TCP: when the uplink becomes slower, data accumulates in the send buffer. `TCP_NOTSENT_LOWAT` and an encoder that reduces its bit rate are the cure. The stream key is a password: never show it in a log or a screenshot.

## SRT

SRT (Secure Reliable Transport, Haivision, open source since 2017) sends datagrams over UDP and **retransmits the lost ones if there is still time**. Every packet is delivered to the application exactly `latency` after its sending time, in order. A packet that cannot arrive in time is dropped (*too-late packet drop*).

```mermaid
---
title: SRT session, caller and listener
---
sequenceDiagram
  participant C as Caller
  participant L as Listener
  C->>L: handshake induction
  L->>C: induction: SYN cookie, version 5
  C->>L: conclusion: cookie, latency 120, key material
  L->>C: conclusion: negotiated latency = maximum of both
  C->>L: data 1, 2, 4, each with a time stamp
  L->>C: NAK: 3 is missing
  C->>L: data 3, retransmitted
  L->>L: deliver 1, 2, 3, 4 at time stamp + latency
  L->>C: ACK every 10 ms
  C->>L: ACKACK: measures the RTT
```

### Latency

The latency must contain several attempts of retransmission. Start with this table, which follows the recommendations of Haivision, then watch the statistics.

| Loss | Multiple of the RTT | RTT 20 ms | RTT 80 ms | RTT 200 ms |
|---|--:|--:|--:|--:|
| Up to 1 % | 3–4 | 80 ms | 320 ms | 800 ms |
| 3–7 % | 5–6 | 120 ms | 480 ms | 1.2 s |
| 10 % | 7–8 | 160 ms | 640 ms | 1.6 s |

The value is negotiated: the larger of the two sides wins. FFmpeg uses **microseconds** in the URL (`latency=120000`), libsrt, GStreamer, and VLC use milliseconds. `latency=120` in FFmpeg means 0.12 ms, and the stream breaks at the first loss.

| Mode | Behavior |
|---|---|
| `caller` | Opens the connection; works behind NAT |
| `listener` | Waits on a port |
| `rendezvous` | Both call at the same time, both behind NAT |

`streamid` (up to 512 characters) selects a stream on a server, for example `#!::r=live/cam1,m=publish`. `passphrase` (10 to 79 characters) enables AES. `mode`, `streamid`, and `passphrase` are URL parameters in all three frameworks.

### A program with libsrt

```c file=examples/protocols/c/srt_ts.c tag=options
static void options(SRTSOCKET s, int latency)
{
    int live = SRTT_LIVE;
    const char *pass = getenv("SRT_PASS");
    srt_setsockflag(s, SRTO_TRANSTYPE, &live, sizeof live);     /* sets the live defaults */
    srt_setsockflag(s, SRTO_LATENCY, &latency, sizeof latency); /* both directions */
    if (pass)
        srt_setsockflag(s, SRTO_PASSPHRASE, pass, (int)strlen(pass));
}

static void stats(SRTSOCKET s, const char *who)
{
    SRT_TRACEBSTATS b;
    if (srt_bstats(s, &b, 0) == SRT_ERROR) return;
    fprintf(stderr, "%s: rtt %.1f ms, sent %lld, retransmitted %d, received %lld, "
            "lost %d, too late %d, undecrypted %d, bandwidth %.0f Mbit/s\n", who, b.msRTT,
            (long long)b.pktSentTotal, b.pktRetransTotal, (long long)b.pktRecvTotal,
            b.pktRcvLossTotal, b.pktRcvDropTotal, b.pktRcvUndecryptTotal, b.mbpsBandwidth);
}
```

```c file=examples/protocols/c/srt_ts.c tag=listener
        if (srt_bind(s, (void *)&a, sizeof a) == SRT_ERROR || srt_listen(s, 1) == SRT_ERROR)
            return fail("listen");
        SRTSOCKET c = srt_accept(s, NULL, NULL);
        if (c == SRT_INVALID_SOCK) return fail("accept");
        while ((n = srt_recvmsg(c, buf, sizeof buf)) > 0) {      /* one message = one chunk */
            fwrite(buf, 1, n, stdout);
            static int count;
            if (++count % 500 == 0) stats(c, "receiver");
        }
        stats(c, "receiver, final");
        srt_close(c);
```

With 2 % of loss, an RTT of 40 ms, and a latency of 160 ms, the file arrived **identical**:

```text
sender, final: rtt 40.8 ms, sent 1629, retransmitted 93, received 0, lost 0, too late 0
receiver: rtt 41.1 ms, retransmitted 0, received 1606, lost 91, too late 0, undecrypted 0
```

| Statistic | Healthy | Action when it is not |
|---|---|---|
| `msRTT` | Stable | Rising: a queue fills, reduce the bit rate |
| `pktRcvLossTotal` | Any small value | Normal: this is what SRT repairs |
| `pktRcvDropTotal` | 0 | Losses that were visible: increase the latency |
| `pktRetransTotal` / sent | Below 5–10 % | The link is saturated or bad |
| `mbpsBandwidth` | > 1.25 × the bit rate | Reduce the bit rate; `SRTO_OHEADBW` (25 %) limits the retransmissions |

A wrong passphrase is refused during the handshake: libsrt logs `BADSECRET`, and the caller receives the reason 1010, "Incorrect passphrase".

**SRT in file mode** (`SRTT_FILE`) transfers files with congestion control, without a deadline. In live mode, SRT has **no** congestion control: it sends what you give. Connection bonding, in libsrt 1.5 when it is compiled with it, sends over two networks (broadcast mode) or switches between them (main and backup).

## RIST

RIST comes from the broadcast industry (Video Services Forum). It uses standard RTP and RTCP: the simple profile (TR-06-1) is RTP with NACK, and any RTP receiver can read it. The main profile (TR-06-2) adds a GRE tunnel, encryption, and one port. The advanced profile (TR-06-3) adds more tunneling features.

| | SRT | RIST |
|---|---|---|
| Origin | One company, then an alliance; Internet-Draft | Industry group, public specifications |
| Base | Derived from UDT | RTP and RTCP |
| Library | libsrt (MPL 2.0) | librist (BSD 2-clause) |
| Ecosystem | Very large: OBS, cameras, clouds | Broadcast equipment |
| Frameworks | FFmpeg, GStreamer, VLC | FFmpeg (`librist`), GStreamer (simple profile), VLC |
| Multiple links | Bonding | Built in: load sharing and ST 2022-7 |

## WebRTC transport

WebRTC is RTP with mandatory encryption, mandatory congestion control, and a method to pass NAT devices. This section treats the transport. Conferences, servers, and the JavaScript statistics are in [Chapter 42](../42-real-time-communication/README.md).

```mermaid
---
title: From HTTP to encrypted media with WHIP
---
sequenceDiagram
  participant P as Publisher
  participant H as WHIP endpoint
  participant T as STUN and TURN
  participant M as Media server
  P->>T: STUN binding request
  T-->>P: your public address
  P->>H: HTTP POST, SDP offer, Bearer token
  H-->>P: 201 Created, SDP answer, Location
  P->>M: ICE: STUN checks on each pair of candidates
  M-->>P: a pair works
  P->>M: DTLS handshake: fingerprints of the SDP are checked
  M-->>P: SRTP keys are derived
  loop live
    P->>M: SRTP audio and video, one UDP port
    M-->>P: SRTCP: NACK, PLI, TWCC
  end
  P->>H: HTTP DELETE on Location: end
```

| Step | Protocol | Standard | Task |
|---|---|---|---|
| Signaling | WHIP, WHEP, or your own | RFC 9725; WHEP is a draft in the IESG (December 2026) | Exchange the SDP |
| Address discovery | STUN | RFC 8489 | "Which address do you see?" |
| Relay | TURN | RFC 8656 | Last solution when no direct path exists |
| Path selection | ICE | RFC 8445 | Tests all pairs of candidates |
| Keys | DTLS | RFC 9147 (1.3), RFC 5764 | Certificate check, SRTP keys |
| Media | SRTP, RTP profile SAVPF | RFC 3711, RFC 8834 | Transport |
| Data | SCTP over DTLS | RFC 8831 | Data channels |

A STUN request is only 20 bytes, and the answer contains the address, XORed with a constant because some NAT devices modify addresses that they recognize in the payload:

```python file=examples/protocols/python/stun.py tag=stun
def request():
    tid = os.urandom(12)
    return struct.pack("!HHI", 0x0001, 0, COOKIE) + tid, tid      # type, length, cookie, id


def mapped_address(msg, tid):
    typ, n, cookie = struct.unpack("!HHI", msg[:8])
    if typ != 0x0101 or cookie != COOKIE or msg[8:20] != tid:
        raise ValueError("not the answer to this request")
    i = 20
    while i < 20 + n:
        a, ln = struct.unpack("!HH", msg[i:i + 4])
        if a == 0x0020:                                             # XOR-MAPPED-ADDRESS
            port, ip = struct.unpack("!HI", msg[i + 6:i + 12])      # IPv4
            return socket.inet_ntoa(struct.pack("!I", ip ^ COOKIE)), port ^ (COOKIE >> 16)
        i += 4 + (ln + 3) // 4 * 4
    raise ValueError("no mapped address")
```

Some users of every public service can connect only through TURN. Plan it, on port 443 with TLS as well. A service that works in the office and fails for some customers has, in most cases, no TURN server.

FFmpeg has a WHIP output since version 8 (`-f whip`). GStreamer has `webrtcbin` and the Rust elements `whipclientsink` and `whepclientsrc`.

## QUIC and Media over QUIC

QUIC (RFC 9000) is a transport in user space, over UDP, with TLS 1.3 inside. It carries many independent **streams** in one connection. A loss blocks only its own stream.

| | TCP + TLS | QUIC |
|---|---|---|
| Connection | 2 RTT (TLS 1.3) | 1 RTT, 0 RTT when resumed |
| Head-of-line blocking | Whole connection | One stream |
| Give up old data | Impossible without closing | `RESET_STREAM` |
| Unreliable data | No | Datagrams (RFC 9221) |
| Change of network | Connection lost | Continues (connection ID) |
| CPU | Low, offloads | Higher; GSO helps |

The idea of Media over QUIC is simple: send each group of pictures in its own stream, give a priority to each stream, and cancel the ones that are too old.

```python file=examples/protocols/python/quic_media.py tag=quic
class Publisher(QuicConnectionProtocol):
    def quic_event_received(self, event):
        if isinstance(event, StreamDataReceived) and event.data == b"SUBSCRIBE live/video":
            self.task = asyncio.ensure_future(self.publish())

    async def publish(self):
        for g in range(GROUPS):
            sid = self._quic.get_next_available_stream_id(is_unidirectional=True)
            for f in range(FRAMES):
                head = g.to_bytes(2, "big") + f.to_bytes(2, "big") \
                    + time.time_ns().to_bytes(8, "big")
                self._quic.send_stream_data(sid, head + bytes(SIZE - 12),
                                             end_stream=f == FRAMES - 1)
                self.transmit()
                if g == 2 and f == 7:                    # this group became too old: abandon it
                    self._quic.reset_stream(sid, error_code=1)
                    self.transmit()
                    break
                await asyncio.sleep(1 / 60)
        await asyncio.sleep(.3)
        self.close()


class Player(QuicConnectionProtocol):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.buf, self.delay, self.groups, self.reset = {}, [], set(), 0

    def quic_event_received(self, event):
        if isinstance(event, StreamReset):
            self.reset += 1
        if not isinstance(event, StreamDataReceived):
            return
        b = self.buf.setdefault(event.stream_id, bytearray())
        b += event.data
        while len(b) >= SIZE:                            # streams are byte streams: reassemble
            self.groups.add(int.from_bytes(b[:2], "big"))
            self.delay.append((time.time_ns() - int.from_bytes(b[4:12], "big")) / 1e6)
            del b[:SIZE]
```

```text
groups [0, 1, 2, 3, 4], frames 68, streams reset 1, delay p50 1.45 ms, max 4.40 ms
```

Group 2 was abandoned after 8 frames, and group 3 arrived normally. TCP cannot do this.

**MoQ Transport** (IETF working group *moq*) adds names (namespace and track), subscriptions, relays that can cache and multiply the objects, and priorities. In December 2026, it is still an Internet-Draft (version 23, November 2026). Implementations exist, but they must use the same draft version. Follow it; do not base a five-year product on it yet. Browsers reach it through **WebTransport**.

## HTTP and WebSocket

| Version | Transport | Property for media |
|---|---|---|
| HTTP/1.1 | TCP | Chunked transfer: a segment can be sent while it is produced (LL-DASH) |
| HTTP/2 | TCP | Many requests in one connection: required by LL-HLS |
| HTTP/3 | QUIC | Independent requests, faster start on bad networks |
| WebSocket | TCP | Messages in both directions, no cache, no CDN logic |

WebSocket (RFC 6455) with fragmented MP4 and Media Source Extensions is the simplest private live player in a browser. The server below has no dependency. It keeps the initialization segment for new clients, and **skips** fragments for slow clients.

```javascript file=examples/protocols/nodejs/ws-media.mjs tag=ws
/** One unmasked binary frame (server to client). */
function frame(data) {
  const n = data.length;
  const long = b => (b.writeBigUInt64BE(BigInt(n)), b);
  const h = n < 126 ? Buffer.from([0x82, n])
    : n < 65536 ? Buffer.from([0x82, 126, n >> 8, n & 255])
    : Buffer.concat([Buffer.from([0x82, 127]), long(Buffer.alloc(8))]);
  return Buffer.concat([h, data]);
}

/** Split a byte stream into MP4 boxes; yields [type, box]. */
async function* boxes(stream) {
  let b = Buffer.alloc(0);
  for await (const c of stream) {
    b = Buffer.concat([b, c]);
    while (b.length >= 8 && b.length >= b.readUInt32BE(0)) {
      const n = b.readUInt32BE(0);
      yield [b.toString('latin1', 4, 8), b.subarray(0, n)];
      b = b.subarray(n);
    }
  }
}

async function serve(port) {
  const clients = new Set();
  let init = Buffer.alloc(0), moof = null, skipped = 0;
  const server = http.createServer((q, r) => r.setHeader('Content-Type', 'text/html').end(PAGE));
  server.on('upgrade', (req, s) => {
    const accept = createHash('sha1')
      .update(req.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11')
      .digest('base64');
    s.write('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
      + `Sec-WebSocket-Accept: ${accept}\r\n\r\n`);
    s.setNoDelay(true);
    if (init.length) s.write(frame(init));
    clients.add(s);
    s.on('error', () => {}).on('close', () => clients.delete(s));
  });
  server.listen(port, '127.0.0.1');
  for await (const [type, box] of boxes(process.stdin)) {
    if (type === 'ftyp' || type === 'moov') { init = Buffer.concat([init, box]); continue; }
    if (type === 'moof') { moof = box; continue; }
    if (type !== 'mdat') continue;
    const f = frame(Buffer.concat([moof, box]));       // one fragment = one message
    for (const s of clients)                           // slow client: skip, do not queue
      if (s.writableLength < 1 << 20) s.write(f); else skipped++;
  }
  console.error(`end of input, fragments skipped for slow clients: ${skipped}`);
  for (const s of clients) s.end(Buffer.from([0x88, 0]));  // close frame
  server.close();
}
```

FFmpeg produces the input with one fragment per frame:

```bash
ffmpeg -re -i demo.mp4 -an -c:v libx264 -profile:v baseline -tune zerolatency -g 30 \
       -pix_fmt yuv420p -movflags +frag_every_frame+empty_moov+default_base_moof -f mp4 - |
    node examples/protocols/nodejs/ws-media.mjs serve 8090      # open http://127.0.0.1:8090/
```

> [!WARNING]
> A server that skips a fragment removes a P-frame, and the picture is damaged until the next key frame. A better version skips until the next fragment that starts with a key frame. WebSocket has no same-origin protection either: check the `Origin` header in a real service.

## Professional media networks

| | ST 2110 | NDI | Dante | AES67 | AVB / TSN |
|---|---|---|---|---|---|
| Content | Uncompressed video, audio, data, in separate streams | Compressed video + audio | Audio (video as an option) | Audio | Audio, video |
| Layer | RTP multicast | TCP, UDP | UDP/IP | RTP/IP | Ethernet (IEEE 1722) |
| Clock | PTP, ST 2059 | None required | PTP v1 | PTP v2 | gPTP (802.1AS) |
| Bandwidth, 1080p60 | 2.6 Gbit/s | 100–150 Mbit/s | — | 1–10 Mbit/s for 1–8 channels | Reserved |
| Switches | PTP, non-blocking, 25G+ | Any gigabit | Good gigabit, QoS | QoS, PTP preferred | Certified AVB |
| Linux | GStreamer, DPDK, MTL | SDK | Certified products, Inferno (independent) | PipeWire RTP, `aes67-linux-daemon` | `avtp` ALSA plug-in, GStreamer `avtp` |
| License | Open standard | Proprietary SDK | Proprietary | Open standard | Open standard |

These protocols were not tested in the laboratory: they need special switches or equipment. The PTP commands are in the section about measurement of [Chapter 41](../41-low-latency-streaming/README.md).

## Network diagnosis tools

### Which tool for which question

| Question | Tool | Command |
|---|---|---|
| Does the path work? Which RTT? | `ping`, `mtr` | `mtr -r -c 100 -u HOST` |
| Which capacity, loss, and jitter? | `iperf3` | `iperf3 -c HOST -u -b 8M -l 1200 -t 30` |
| What does TCP do now? | `ss` | `ss -tin dst HOST` |
| Does my socket lose packets? | `ss`, `nstat` | `ss -uanm`, `nstat -az UdpRcvbufErrors` |
| Is the interface losing? | `ip`, `ethtool` | `ip -s link show eth0`, `ethtool -S eth0` |
| Who uses the link? | `iftop`, `nload`, `bmon` | `sudo iftop -i eth0 -P` |
| What is in the packets? | `tcpdump`, `tshark` | see below |
| Is the NAT table a problem? | `conntrack` | `sudo conntrack -L -p udp` |
| How does it work on a bad network? | `tc` + `netem` | see below |
| Record and replay RTP | `rtpdump`, `rtpplay` (rtptools) | `rtpdump -F dump -o s.rtp /5004`; `rtpplay -f s.rtp HOST/5004` |

`rtptools` is not packaged in Debian 13, therefore the last line was not tested.

### Output of the tools on a bad link

The link has a delay of 20 ms ± 3 ms in each direction, and 1 % of loss from the sender to the receiver.

```text
$ iperf3 -c 10.0.0.2 -u -b 5M -t 3 -l 1200
[ ID] Interval           Transfer     Bitrate         Jitter    Lost/Total Datagrams
[  5]   0.00-3.02   sec  1.79 MBytes  4.97 Mbits/sec  0.000 ms  0/1564 (0%)     sender
[  5]   0.00-3.06   sec  1.77 MBytes  4.84 Mbits/sec  2.623 ms  20/1564 (1.3%)  receiver
$ iperf3 -c 10.0.0.2 -t 4            # TCP on the same link
[  5]   0.00-4.02   sec  16.0 MBytes  33.4 Mbits/sec  147       sender
[  5]   0.00-4.06   sec  12.5 MBytes  25.8 Mbits/sec            receiver
$ ss -tin dst 10.0.0.2               # during the transfer
cubic rto:244 rtt:41.125/2.451 mss:1448 cwnd:15 ssthresh:11 bytes_retrans:209960
      data_segs_out:8856 send 4225167bps
$ mtr -r -c 20 -i .1 -n 10.0.0.2
HOST: HOST                        Loss%   Snt   Last   Avg  Best  Wrst StDev
  1.|-- 10.0.0.2                   0.0%    20   35.5  43.0  35.5  57.0   5.0
```

Read this output with care:

- `mtr` and `ping` sent 20 packets and saw **no loss** on a link that loses 1 %. A short test proves nothing about small losses: send thousands of packets.
- Reordering makes TCP believe in losses: it retransmitted 210 KB, and its window `cwnd` stayed at 15 segments.
- `send` = `cwnd × mss × 8 / rtt` is the rate that TCP allows at this instant. When it is below your bit rate, a queue grows somewhere.

`tshark` finds the lost packets in a capture. It needs the port, because nothing in a UDP datagram says that it contains RTP:

```text
$ tshark -r r.pcap -d udp.port==5004,rtp -q -z rtp,streams
  Src IP addr  Port  Dest IP addr  Port      SSRC      Payload  Pkts        Lost  Max Delta(ms)
     10.0.0.1 58277      10.0.0.2  5004 0xF362035C  RTPType-96  1717   16 (0.9%)         43.896
$ tshark -r r.pcap -d udp.port==5004,rtp -Y rtp -T fields -e rtp.seq -e rtp.timestamp \
         -e frame.time_delta_displayed
56422  3421126067  0.000000000
56423  3421126067  0.000000979
```

The second command shows that the packets of one picture arrive within a microsecond of each other: this sender does not pace. With a dynamic payload type, `tshark` does not know the clock rate, and its jitter columns stay at zero.

`tcpdump -v` verifies the DSCP mark. The byte `tos 0x88` contains DSCP 34 (AF41) and two bits of ECN:

```text
$ tcpdump -c1 -vni v0 udp port 5014
IP (tos 0x88, ttl 64, id 10571, offset 0, flags [DF], proto UDP (17), length 1344)
    10.0.0.1.45605 > 10.0.0.2.5014: UDP, length 1316
```

The connection table of a firewall shows a one-way stream as `[UNREPLIED]`:

```text
$ conntrack -L -p udp
udp  17 30 src=10.0.0.1 dst=10.0.0.2 sport=36706 dport=5013 [UNREPLIED] src=10.0.0.2 ...
```

The number 30 is the time to live in seconds. A paused UDP stream disappears from the table after 30 seconds, and the firewall then blocks the return path. Keep-alive packets every 15 to 20 seconds prevent this.

### Reproduce a bad network

`netem` is a queue discipline of the kernel. It acts on the **output** of an interface. Two network namespaces joined by a virtual cable give a complete laboratory in one machine, without risk for the real network:

```bash file=examples/protocols/netns-lab.sh
# netns-lab.sh: two network namespaces joined by a virtual cable, to test protocols with loss and
# delay on one machine. Source it as root in the laboratory VM. The traffic control applies to the
# virtual cable only.
#   tx (10.0.0.1) ---- veth ---- rx (10.0.0.2)
modprobe sch_netem 2>/dev/null; modprobe veth 2>/dev/null
ip netns add tx; ip netns add rx
ip link add v0 netns tx type veth peer name v1 netns rx
for x in "tx v0 10.0.0.1" "rx v1 10.0.0.2"; do
    read -r ns dev ip <<<"$x"
    ip -n "$ns" addr add "$ip/24" dev "$dev"
    ip -n "$ns" link set "$dev" up; ip -n "$ns" link set lo up
    # Real packet sizes, without segmentation offload
    ip netns exec "$ns" ethtool -K "$dev" tso off gso off gro off >/dev/null 2>&1
    ip -n "$ns" route add default dev "$dev"
done
sysctl -qw net.core.rmem_max=8388608 net.core.wmem_max=8388608
tx() { ip netns exec tx "$@"; }
rx() { ip netns exec rx "$@"; }
# impair DELAY_MS JITTER_MS LOSS%: the same conditions in both directions; loss only from tx to rx
impair() {
    tx tc qdisc replace dev v0 root netem delay "$1ms" "$2ms" loss "$3%" limit 10000
    rx tc qdisc replace dev v1 root netem delay "$1ms" "$2ms" limit 10000
}
```

| Parameter | Example | Remark |
|---|---|---|
| Fixed delay | `delay 20ms` | In both directions, for an RTT of 40 ms |
| Jitter | `delay 20ms 3ms distribution normal` | Reorders packets, unless `rate` is also set |
| Loss | `loss 1%` | Independent losses: optimistic |
| Bursts | `loss gemodel 1% 25%` | Gilbert–Elliott model: closer to Wi-Fi and 4G |
| Reordering, duplication | `reorder 25% 50%`, `duplicate 1%` | |
| Capacity | `rate 5mbit` | Add `limit` in packets: the size of the queue |

> [!CAUTION]
> On a remote machine, `tc qdisc add dev eth0 root netem loss 100%` cuts your own SSH session. Use namespaces, or plan `sleep 60; tc qdisc del dev eth0 root` in the background before the test.

### Results: four transports, same video, same network

Video of 640×360 at 30 frames/s and 2 Mbit/s in MPEG-TS, RTT of 40 ms, about 210 measured frames, one run for each cell. "Damaged" frames were displayed with an unreadable time stamp.

| Transport | Loss | Good frames | Damaged | Latency p50 | Latency p95 |
|---|--:|--:|--:|--:|--:|
| UDP | 0 % | 209 | 0 | 90 ms | 93 ms |
| UDP | 1 % | 190 | 19 | 92 ms | 96 ms |
| UDP | 5 % | 107 | 100 | 99 ms | 519 ms |
| SRT, 80 ms | 0 % | 206 | 0 | 172 ms | 178 ms |
| SRT, 80 ms | 1 % | 206 | 0 | 178 ms | 184 ms |
| SRT, 80 ms | 5 % | 206 | 0 | 180 ms | 219 ms |
| SRT, 160 ms | 5 % | 204 | 0 | 264 ms | 320 ms |
| TCP | 0 % | 209 | 0 | 92 ms | 105 ms |
| TCP | 1 % | 209 | 0 | 114 ms | 186 ms |
| TCP | 5 % | 209 | 0 | **1660 ms** | **3387 ms** |

```mermaid
---
title: Median latency in ms with 5 percent of loss and an RTT of 40 ms
---
xychart-beta
  x-axis ["UDP (half damaged)", "SRT 80", "SRT 160", "TCP"]
  y-axis "ms" 0 --> 1800
  bar [99, 180, 264, 1660]
```

UDP is fast and wrong. TCP is right and slow: its throughput falls with the loss, and the delay increases without limit. SRT gives a constant delay that you choose. This is the complete argument for SRT, RIST, and WebRTC.

## Linux settings

| Setting | Default | For a media server | Effect |
|---|---|---|---|
| `net.core.rmem_max`, `wmem_max` | 212992 | 8388608 or more | Maximum for `SO_RCVBUF`, `SO_SNDBUF` |
| `net.core.netdev_max_backlog` | 1000 | 5000 | Queue between the driver and the protocol |
| `net.core.default_qdisc` | `fq_codel` (set by systemd) | `fq` | Pacing for each connection |
| `net.ipv4.tcp_congestion_control` | `cubic` | `bbr` | Tolerates random loss |
| `net.ipv4.tcp_notsent_lowat` | unlimited | 131072 | Less stale data in all sockets |
| `net.ipv4.igmp_max_memberships` | 20 | 200 | Multicast groups for each socket |
| `net.netfilter.nf_conntrack_max` | by memory | higher | Many UDP flows through a firewall |
| `ethtool -C eth0 rx-usecs 0` | Adaptive | For very low latency | One interrupt for each packet: more CPU |
| `ethtool -G eth0 rx 4096` | 256–1024 | Larger ring | Absorbs bursts |

`sendmmsg()`, `recvmmsg()`, and `UDP_SEGMENT` (GSO) divide the number of system calls for a server that sends to many receivers. `SO_TXTIME` with the `etf` qdisc sends a packet at an exact time, which ST 2110 requires.

## Security

- UDP protocols without a handshake can be used for **amplification**. Do not expose a server that answers more bytes than it receives.
- Never publish an RTSP camera on the Internet, even with a password: use a VPN or a server with TLS.
- Every parser of this chapter checks the lengths before it reads. Media parsers are a favorite target: see [Chapter 20](../20-quality-security-deployment/README.md).
- An SRT passphrase in a URL is visible in `ps`. Prefer a configuration file or an environment variable.

## Summary

- Decide first what happens with a late packet. This choice selects the protocol.
- UDP needs a correct packet size, pacing, large buffers, and a counter of losses.
- TCP is correct for files and segments. For live video with loss, its delay grows without limit.
- SRT, RIST, and WebRTC repair the losses inside a deadline. Three to four round trips are a good start.
- Test with `netem` before the field does it for you, and look at the counters of the socket first.
