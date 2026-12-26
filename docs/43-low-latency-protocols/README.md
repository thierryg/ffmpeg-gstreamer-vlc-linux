# Low-Latency Protocols in Detail

[Chapter 39](../39-transport-protocols/README.md) introduced the transports. This chapter opens each low-latency protocol: what is in the packets, which rule creates the delay, how to calculate it, and what Linux gives you. It covers contribution (SRT, RIST, Zixi), studios (ST 2110, ST 2022, NDI, JPEG XS), conversation (RTP, SRTP, ICE, WebRTC), large audiences (LL-HLS, LL-DASH, CMAF), professional audio (AES67, Dante, AVB), and the QUIC family.

> [!NOTE]
> **Tested here:** ST 2110-20, AES67, SRTP, RTP over QUIC, WebTransport (`tests/lowlat-local.sh`), and ARQ, ST 2022-7, SCTP, DCCP, `SO_TXTIME`, `taprio`, AVTP in the virtual machine (`tests/lowlat-net.vm.sh`). **Not tested, no equipment or no free implementation:** Zixi, NDI, Dante, Ravenna, Livewire+, PTP hardware, JPEG XS, Media over QUIC relays.

## A map with precise words

Lists of "low-latency protocols" mix five different kinds of things. Comparing two of them makes sense only inside one kind.

| Kind | Question that it answers | Members |
|---|---|---|
| Transport | How do bytes cross the network? | UDP, TCP, QUIC, SCTP, DCCP |
| Media transport | Which time stamp, which order, which repair? | RTP, SRT, RIST, Zixi, RTMP, NDI, AVTP, MoQ |
| Session and path | Who, where, with which keys? | RTSP, SDP, ICE, STUN, TURN, DTLS, WHIP, WHEP |
| Format | How are the media cut and packed? | MPEG-TS, CMAF, JPEG XS (a codec), Opus |
| System of standards | How does a complete plant work? | ST 2110, AES67, Dante, WebRTC, AVB/Milan |

```mermaid
---
title: The four strategies against a lost packet
---
flowchart TB
  L["A packet is missing"]:::bad
  L --> A["Wait for a new copy: ARQ"]:::kernel
  L --> F["Calculate it: FEC"]:::kernel
  L --> D["Take it from a second network: ST 2022-7"]:::kernel
  L --> C["Continue without it: concealment"]:::kernel
  A --> A1["Costs 1 or more round trips: SRT, RIST, WebRTC NACK, QUIC"]:::user
  F --> F1["Costs a block of packets and 5 to 30 % of rate: ST 2022-1, FlexFEC"]:::user
  D --> D1["Costs 100 % of rate, and the difference of the paths: ST 2110"]:::user
  C --> C1["Costs quality: Opus PLC, video freeze"]:::user
```

### Corrections to common tables

| Often written | More exact |
|---|---|
| "SRT: 100–500 ms" | SRT adds the `latency` that **you** configure, 120 ms by default. The codec and the player come on top |
| "WebRTC over UDP" | Preferred. ICE also uses TCP, and TURN over TLS on port 443 |
| "CMAF: a streaming protocol" | CMAF is a file format (ISO/IEC 23000-19). HLS and DASH are the delivery |
| "LL-HLS over HTTP/2 or HTTP/3" | Apple requires HTTP/2 or later for LL-HLS; LL-DASH also works with HTTP/1.1 chunked transfer |
| "JPEG XS: a protocol" | A codec (ISO/IEC 21122), carried by RTP (RFC 9134, ST 2110-22) |
| "OBS supports WebRTC by extensions" | WHIP output is integrated since OBS Studio 30 |
| "FFmpeg: no WebRTC" | A `whip` output exists since FFmpeg 8, for publishing only |
| "DCCP: a technology to watch" | Retired: Linux deleted its DCCP sockets in 2025 |
| "RTP over QUIC" | Research. The last draft (version 14, 2025) has expired |

### The complete comparison

"Added latency" is what the protocol itself adds when it is configured correctly, without codec, capture, and display.

| Protocol | Added latency | Repair | Congestion control | Keys | Clock | Standard |
|---|---|---|---|---|---|---|
| UDP + MPEG-TS | PCR buffer, 20–200 ms | — | No | — | PCR, 27 MHz | ISO 13818-1 |
| RTP | Jitter buffer, 5–200 ms | Optional | Optional | SRTP | Media rate, RTCP SR | RFC 3550 |
| SRT | 3–4 RTT, constant | ARQ, FEC option | No in live mode | AES, passphrase | Time stamp, µs | Internet-Draft |
| RIST | 3–4 RTT, constant | ARQ, ST 2022-1, ST 2022-7 | Optional (null packets deleted, adaptation) | DTLS, PSK, SRP | RTP | VSF TR-06-1/2/3 |
| Zixi | Configurable | ARQ, FEC, several links | Yes | AES, DTLS | Proprietary | Proprietary |
| RTMP | Send buffer of TCP, 0.5–3 s | TCP | TCP | TLS (RTMPS) | ms | Published by Adobe |
| WebRTC | Adaptive, 20–150 ms | NACK, FEC, concealment | Mandatory | DTLS-SRTP | RTP | RFC 8825 and others |
| LL-HLS, LL-DASH | 2–5 s in products | HTTP | TCP or QUIC | TLS, DRM | `tfdt`, wall clock | RFC 8216bis, ISO 23009-1 |
| MoQ | Chosen by priority and timeout | QUIC, by stream | QUIC | TLS 1.3 | In the media format | Internet-Draft |
| NDI | About 1 frame | Depends on the mode | Yes (RUDP) | — | Own | Proprietary |
| ST 2110 | 33 µs to 3 ms | ST 2022-7 | No: planned capacity | — | PTP | SMPTE |
| AES67 | 1–3 packet times | — | No | — | PTP | AES |
| AVB, Milan | 2 ms (class A, 7 hops) | — | No: reservation | — | gPTP | IEEE 802.1BA, 1722 |

## ARQ: how SRT and RIST really work

ARQ (automatic repeat request) with a deadline is the heart of SRT, RIST, and Zixi, and of the NACK of WebRTC. The sender keeps the recent packets. The receiver detects a hole in the sequence numbers, asks for it, and delivers each packet at a **fixed time after it was sent**.

```mermaid
---
title: One loss, repaired before the deadline
---
sequenceDiagram
  participant S as Sender
  participant R as Receiver
  participant D as Decoder
  S->>R: 41
  S--xR: 42 is lost
  S->>R: 43, 44, 45
  Note over R: hole at 42, but 43 alone can be disorder
  R->>S: NAK 42
  S->>R: 42 again, from the history
  Note over R: each packet waits until sending time + latency
  R->>D: 41, 42, 43 at constant intervals
```

The example `arq.go` contains the complete principle in 180 lines.

```go file=examples/low-latency-protocols/go/arq.go tag=receiver
	type packet struct{ sent time.Time }
	buffer := map[uint32]packet{}
	asked := map[uint32]time.Time{}
	var next, highest uint32 // next to deliver, highest received
	var base time.Duration   // smallest observed transit time: aligns the two clocks
	var origin time.Time     // sending time of packet 0 (1 packet per millisecond)
	var peer net.Addr
	first := true
	delivered, dropped, late := 0, 0, 0
	b := make([]byte, 1500)
	for int(next) < count {
		_ = pc.SetReadDeadline(time.Now().Add(time.Millisecond))
		n, from, err := pc.ReadFrom(b)
		now := time.Now()
		if err == nil && n >= 13 && b[0] == data {
			seq := binary.BigEndian.Uint32(b[1:])
			sent := time.Unix(0, int64(binary.BigEndian.Uint64(b[5:])))
			if transit := now.Sub(sent); first || transit < base {
				base = transit
			}
			if first {
				origin, first = sent.Add(-time.Duration(seq)*time.Millisecond), false
			}
			if seq < next {
				late++ // arrived after its time: useless
			} else {
				buffer[seq] = packet{sent}
			}
			highest, peer = max(highest, seq), from
		} else if first {
			continue
		}
		// Ask for the holes, but tolerate packets that are only in disorder. Repeat after a bit
		// more than one round trip (a real protocol measures it) until the deadline.
		req := []byte{nak}
		for s := next; s+reorder < highest && len(req) < 1200; s++ {
			if _, ok := buffer[s]; !ok && now.Sub(asked[s]) > repeat {
				req = binary.BigEndian.AppendUint32(req, s)
				asked[s] = now
			}
		}
		if len(req) > 1 {
			_, _ = pc.WriteTo(req, peer)
		}
		// Deliver at sending time + transit + latency: a constant delay. Never wait longer.
		for int(next) < count {
			p, ok := buffer[next]
			t := p.sent
			if !ok {
				t = origin.Add(time.Duration(next) * time.Millisecond)
			}
			if now.Before(t.Add(base + latency)) {
				break
			}
			if ok {
				delivered++
			} else {
				dropped++ // "too-late packet drop" in SRT
			}
			delete(buffer, next)
			delete(asked, next)
			next++
		}
	}
```

### How much latency?

With a loss probability *p* and *n* possible transmissions inside the deadline, the residual loss is about *pⁿ*. One transmission needs half a round trip; each repetition needs one more round trip, plus the time to detect the hole.

*n* ≈ 1 + (latency − detection time) / RTT

Measured with `arq.go`, 1000 packets of 1200 bytes per second (9.6 Mbit/s), round trip of 40 ms, 4000 packets per case:

| Latency | In round trips | Loss 1 % | Loss 5 % | Loss 10 % | Overhead at 10 % |
|---|---|---|---|---|---|
| 20 ms | 0.5 | 1.35 % | 4.88 % | 9.95 % | 0 % |
| 60 ms | 1.5 | 0.40 % | 0.20 % | 1.02 % | 9 % |
| 120 ms | 3 | 0 | 0.05 % | 0.23 % | 11 % |
| 200 ms | 5 | 0 | 0 | 0.03 % | 11 % |

Three conclusions:

- A latency below one round trip repairs **nothing**. The first line is the raw loss of the network.
- 3 to 4 round trips are correct for a good Internet path, 5 or more for a bad one. This is the origin of the rule "latency = 4 × RTT".
- The overhead is only about the loss rate. ARQ is much cheaper than FEC when time is available.

> [!TIP]
> Our first version asked for each hole immediately, and retransmitted 13 % of the packets for 1 % of loss: a jitter of 1 ms had only changed their order. SRT solves this with `SRTO_LOSSMAXTTL`, and RIST with a *reorder buffer*. If your statistics show many retransmissions and almost no loss, increase this tolerance.

### SRT: packets, options, and statistics

SRT comes from UDT, a file transfer protocol. A data packet has a header of 16 bytes: sequence number (31 bits), message number and flags, time stamp in microseconds, and identifier of the destination socket. The control packets have the first bit set.

| Control packet | When | Content |
|---|---|---|
| HANDSHAKE | Start | Version, cookie, latency, key material, stream ID |
| ACK | Each 10 ms, or each 64 packets (light) | Last sequence, RTT, RTT variance, free buffer, receiving rate |
| ACKACK | Answer to an ACK | Gives the RTT without a synchronized clock |
| NAK | Hole detected, and repeated | List of ranges of sequence numbers |
| KEEPALIVE | 1 s without data | — |
| DROPREQ | The sender abandons a message | Range |
| SHUTDOWN | End | — |

| Option (URI) | Default | Meaning |
|---|---|---|
| `latency`, `rcvlatency`, `peerlatency` | 120 ms | The greater value of both sides wins. **Microseconds in FFmpeg, milliseconds elsewhere** |
| `tlpktdrop` | on (live) | Give up a packet that is too late |
| `maxbw`, `inputbw`, `oheadbw` | 0, 0, 25 % | Limit of the retransmissions |
| `pbkeylen`, `passphrase` | 16, empty | AES-128, 192, 256; 10 to 79 characters |
| `streamid` | empty | Up to 512 characters: channel and user, `#!::r=live/cam1,m=publish` |
| `packetfilter` | empty | FEC, `fec,cols:10,rows:5` |
| `mode` | caller | `caller`, `listener`, `rendezvous` (both sides open the NAT) |
| `sndbuf`, `rcvbuf`, `fc` | 8192 packets | Must contain RTT + latency at your bit rate |

The buffer is a common trap on fast links: at 100 Mbit/s with a latency of 1 s, 1316 bytes per packet, you need 9,500 packets, more than the default of 8192. The complete C program with statistics is in [Chapter 39](../39-transport-protocols/README.md).

### RIST: three profiles

| | Simple, TR-06-1 | Main, TR-06-2 | Advanced, TR-06-3 |
|---|---|---|---|
| Packets | RTP + RTCP, 2 UDP ports (even, odd) | The same in a GRE tunnel, 1 port | New RTP-based header, 1 port |
| Request | NACK, bitmask or range (RTCP APP) | The same | Control messages |
| Encryption | — | DTLS, PSK (AES), SRP authentication | DTLS, PSK |
| Direction | One | Both, several streams, any IP data | The same, fragments, lossless compression |
| Interoperability | A normal RTP receiver works, without repair | RIST equipment | Recent equipment |

RIST does not have a `latency` handshake like SRT: the receiver chooses its buffer, and the sender must keep at least as much. Its extension to 32-bit sequence numbers and the deletion of null TS packets are options of the main profile.

```bash
# RIST simple profile with GStreamer: the port must be even; RTCP uses 5005
gst-launch-1.0 videotestsrc is-live=true ! x264enc tune=zerolatency ! mpegtsmux ! rtpmp2tpay \
    ! ristsink address=127.0.0.1 port=5004
gst-launch-1.0 ristsrc address=0.0.0.0 port=5004 receiver-buffer=200 ! rtpmp2tdepay ! fakesink
# FFmpeg, librist: buffer in milliseconds, main profile (1), encryption
ffmpeg -re -i in.ts -c copy -f mpegts \
    "rist://HOST:6000?rist_profile=main&buffer_size=200&secret=PASSPHRASE&encryption=256"
```

### SRT, RIST, or Zixi?

| Criterion | SRT | RIST | Zixi |
|---|---|---|---|
| You connect cameras, OBS, clouds | **Best choice** | Less common | — |
| Equipment of several broadcast vendors | Good | **Best choice**: a real multi-vendor specification | — |
| Two Internet links together | Bonding, if compiled | **Integrated** | Integrated |
| Standard RTP tools must read the stream | No | Yes (simple profile) | No |
| Service with monitoring by the vendor | — | — | **Its purpose** |
| License of the code | MPL 2.0 | BSD | Commercial |

None of them adapts the video to the network. If the bit rate is greater than the capacity, all three fail. The application must read the statistics and reduce the encoder: see the adaptive sender of [Chapter 41](../41-low-latency-streaming/README.md).

## Two networks at the same time: ST 2022-7

SMPTE ST 2022-7 sends **identical** RTP packets on two paths, called *red* and *blue*. The receiver takes the first copy of each sequence number. A cable, a switch, or a router can fail without one lost picture.

```mermaid
---
title: Seamless protection
---
flowchart LR
  S["Sender: same RTP header and payload"]:::user --> R["Red network, delay P1"]:::bad --> M["Receiver: merge by sequence number"]:::user
  S --> B["Blue network, delay P2"]:::net --> M
  M --> O["One stream, delay = slower path"]:::good
```

| Class of receiver | Difference of the paths, below 270 Mbit/s | From 270 Mbit/s | Use |
|---|---|---|---|
| D, ultra-low skew | 150 µs | 150 µs | One building |
| A, low skew | 10 ms | 10 ms | Local links |
| B, moderate | 50 ms | 50 ms | Region |
| C, high | 450 ms | 150 ms | Continents |

The difficult part of the program is the 16-bit sequence number, which wraps in less than one second for uncompressed video. `extend()` transforms it to 64 bits.

```rust file=examples/low-latency-protocols/rust/src/main.rs tag=merge
/// 16-bit sequence numbers become 64-bit numbers: the nearest value to the last one.
fn extend(seq: u16, last: i64) -> i64 {
    last + i64::from(seq.wrapping_sub(last as u16) as i16)
}

fn merge(rx: mpsc::Receiver<Packet>, out: &UdpSocket, window: Duration) -> io::Result<()> {
    let mut waiting: BTreeMap<i64, (Instant, Vec<u8>)> = BTreeMap::new();
    let (mut next, mut last) = (None::<i64>, 0i64);
    let (mut seen, mut used, mut lost) = ([0u64; 2], [0u64; 2], 0u64);
    loop {
        match rx.recv_timeout(Duration::from_millis(1)) {
            Ok((path, p)) if p.len() >= 12 => {
                seen[path] += 1;
                let raw = u16::from_be_bytes([p[2], p[3]]);
                let start = next.is_none() && waiting.is_empty();
                last = if start { i64::from(raw) } else { extend(raw, last) };
                if next.is_none_or(|n| last >= n) && !waiting.contains_key(&last) {
                    used[path] += 1;
                    waiting.insert(last, (Instant::now(), p));
                }
            }
            Err(mpsc::RecvTimeoutError::Disconnected) => break,
            _ if waiting.is_empty() && next.is_some() && seen_end(&rx) => break,
            _ => {}
        }
        // A packet leaves WINDOW after its first arrival: the slower path has its chance.
        while let Some((&seq, (t, _))) = waiting.first_key_value() {
            if t.elapsed() < window {
                break;
            }
            lost += next.map_or(0, |n| (seq - n).max(0) as u64);
            next = Some(seq + 1);
            let (_, (_, p)) = waiting.pop_first().unwrap();
            let _ = out.send(&p);                    // no listener yet: not our problem
        }
    }
    println!("path A: {} received, {} used; path B: {} received, {} used; lost on both: {lost}",
             seen[0], used[0], seen[1], used[1]);
    Ok(())
}
```

Two virtual networks, 5 % of independent loss on each one, delays of 5 ms and 12 ms:

```text
path A: 7587 received, 7586 used; path B: 7614 received, 387 used; lost on both: 27
```

The theory gives 0.05 × 0.05 × 8000 = 20 lost packets. We lost 27 of 8000 instead of 400, **without any request**. But the result needs independent paths: two VLANs in the same cable protect against nothing.

GStreamer has no complete ST 2022-7 receiver in version 1.26. RIST includes the function (`ristsink bonding-addresses=A:5004,B:5004 bonding-method=broadcast`).

### FEC with rows and columns: ST 2022-1

ST 2022-1 arranges the packets in a matrix of L columns and D rows and sends the XOR of each column, and optionally of each row. A column repairs a **burst** of up to L packets.

| Matrix L × D | Overhead, columns only | Repairs a burst of | Delay at 1000 packets/s |
|---|---|---|---|
| 5 × 5 | 20 % | 5 packets | 25–50 ms |
| 10 × 10 | 10 % | 10 packets | 100–200 ms |
| 20 × 5 | 20 % | 20 packets | 100–200 ms |

```bash
ffmpeg -re -i in.ts -c copy -f rtp_mpegts -fec prompeg=l=5:d=5 rtp://127.0.0.1:5000
```

FFmpeg only sends this FEC (ports +2 and +4). GStreamer sends and receives it with `rtpst2022-1-fecenc` and `rtpst2022-1-fecdec`.

## The professional studio: SMPTE ST 2110

ST 2110 replaces SDI cables. Video, audio, and data travel in **separate** RTP streams, usually multicast, which are aligned only by their time stamps. ST 2022-6 is the older method: the complete SDI signal, blanking included, in RTP.

| Part | Content | Rate for 1080p59.94, 10-bit 4:2:2 |
|---|---|---|
| ST 2110-10 | System, PTP, SDP, packet sizes (1,460 or 8,960 bytes of UDP) | — |
| ST 2110-20 | Uncompressed video, active picture only | 2.49 Gbit/s |
| ST 2110-21 | Timing of the packets | — |
| ST 2110-22 | Constant bit rate compressed video, for example JPEG XS | 0.1–0.4 Gbit/s |
| ST 2110-30 | PCM audio, AES67 profile, conformance levels A, B, C | 2–37 Mbit/s |
| ST 2110-31 | AES3 frames, for example Dolby E | About 3 Mbit/s for 2 channels |
| ST 2110-40 | Ancillary data: captions, time code, SCTE 104 (RFC 8331) | < 1 Mbit/s |
| ST 2022-6 (older) | Complete SDI in RTP | 3.1 Gbit/s |

```mermaid
---
title: One SDI cable becomes several streams
---
flowchart LR
  P["PTP grandmaster, ST 2059"]:::sec --> C[Camera]:::hw
  P --> R[Vision mixer]:::hw
  P --> A[Audio console]:::hw
  C -->|"video, 2110-20"| N["Two multicast networks, red and blue"]:::net
  C -->|"audio, 2110-30"| N
  C -->|"data, 2110-40"| N
  N --> R
  N --> A
  I["NMOS IS-04 and IS-05: discovery, connections"]:::user -.-> C
  I -.-> R
```

### RFC 4175: the packets of ST 2110-20

Pixels are transported in groups (*pgroups*): for 10-bit 4:2:2, two pixels use exactly 5 bytes, in the order Cb Y Cr Y. Each packet says which line and which offset it contains. A lost packet damages a small part of one line.

```c file=examples/low-latency-protocols/c/st2110_20.c tag=packet
/* One packet: RTP, high part of the sequence number, then one line segment (RFC 4175). */
static size_t packet(uint8_t *p, uint32_t seq, uint32_t ts, int last, int line, int offset,
                     const uint8_t *pixels, int bytes)
{
    p[0] = 0x80;
    p[1] = (uint8_t)(last << 7 | 112);                     /* marker = last packet of the frame */
    *(uint16_t *)(p + 2) = htons((uint16_t)seq);
    *(uint32_t *)(p + 4) = htonl(ts);                      /* 90 kHz, from the PTP time */
    *(uint32_t *)(p + 8) = htonl(0x2110);
    *(uint16_t *)(p + 12) = htons((uint16_t)(seq >> 16));  /* 16 bits last less than 1 s here */
    *(uint16_t *)(p + 14) = htons((uint16_t)bytes);
    *(uint16_t *)(p + 16) = htons((uint16_t)line);         /* bit 15: second field */
    *(uint16_t *)(p + 18) = htons((uint16_t)offset);       /* pixels; bit 15: another header */
    memcpy(p + HEAD, pixels, (size_t)bytes);
    return (size_t)(HEAD + bytes);
}
```

The laboratory program sends to GStreamer, which rebuilds the pictures. All 30 frames were identical, bit for bit:

```bash
./st2110_20 640 360 30 30 127.0.0.1 5020 < in.uyvp &
gst-launch-1.0 udpsrc port=5020 buffer-size=8000000 ! "application/x-rtp,media=video,\
clock-rate=90000,encoding-name=RAW,sampling=(string)YCbCr-4:2:2,depth=(string)10,\
width=(string)640,height=(string)360,colorimetry=(string)BT709-2,payload=112" \
    ! rtpvrawdepay ! videoconvert ! autovideosink
```

### ST 2110-21: the rule of the rhythm

A switch has small buffers. If each camera sends its frame in one burst, the switch loses packets although the average is correct. ST 2110-21 defines two leaky buckets: **CMAX** limits the burst in the network, and **VRXFULL** the packets that wait in the receiver.

```c file=examples/low-latency-protocols/c/st2110_20.c tag=plan
/* Numbers of ST 2110-21, for a progressive picture and standard UDP packets (1500). */
static void plan(int w, int h, double fps)
{
    double active = 1080.0 / 1125, frame = 1 / fps;
    int per_line = (w * 5 / 2 + PAYLOAD - 1) / PAYLOAD;            /* one line = whole packets */
    int n = per_line * h;
    double cmax_n = n / (43200 * active * frame), vrx_n = n / (27000 * frame);
    double cmax_w = n / (21600 * frame), vrx_w = n / (300 * frame);
#define MAX(a, b) ((int)(a) > (int)(b) ? (int)(a) : (int)(b))
    printf("payload rate       %.3f Gbit/s\n", w * h * 20.0 * fps / 1e9);
    printf("packets per frame  %d (%.0f packets/s)\n", n, n * fps);
    printf("packet spacing     %.2f us (gapped), %.2f us (linear)\n",
           active * frame / n * 1e6, frame / n * 1e6);
    printf("narrow sender      burst at the switch CMAX %d, receiver buffer VRXFULL %d packets\n",
           MAX(4, cmax_n), MAX(8, vrx_n));
    printf("wide sender        burst at the switch CMAX %d, receiver buffer VRXFULL %d packets\n",
           MAX(16, cmax_w), MAX(720, vrx_w));
    printf("time in the buffer %.0f us (narrow), %.0f us (wide)\n",
           MAX(8, vrx_n) * active * frame / n * 1e6, MAX(720, vrx_w) * active * frame / n * 1e6);
}
```

| | 1080p59.94 | 2160p59.94 |
|---|---|---|
| Payload | 2.486 Gbit/s | 9.943 Gbit/s |
| Packets per frame | 4,320 | 17,280 |
| Time between two packets | 3.71 µs | 0.93 µs |
| Narrow sender (N): CMAX, VRXFULL | 6 and 9 packets | 24 and 38 packets |
| Wide sender (W): CMAX, VRXFULL | 16 and 863 packets | 47 and 3,452 packets |
| Buffer time of the receiver, N / W | 33 µs / 3.2 ms | 35 µs / 3.2 ms |

The type *narrow linear* (NL) also spreads the packets over the blanking. A normal Linux program cannot respect the narrow type: in our container, the worst packet of a busy loop was **1.1 ms** late, 300 times the interval. Solutions, from simple to difficult: accept type W, use `SO_TXTIME` with a network card that has hardware pacing, or bypass the kernel (DPDK, Intel MTL, NVIDIA Rivermax).

### Send at an exact time: SO_TXTIME

The application gives the packet to the kernel a little early, with its transmission time. The queueing discipline `etf`, or the network card itself, sends it at this time.

```c file=examples/low-latency-protocols/c/txtime.c tag=txtime
    struct sock_txtime cfg = { .clockid = CLOCK_TAI, .flags = SOF_TXTIME_REPORT_ERRORS };
    setsockopt(fd, SOL_SOCKET, SO_PRIORITY, &prio, sizeof prio);     /* selects the queue */
    if (!use_sleep && setsockopt(fd, SOL_SOCKET, SO_TXTIME, &cfg, sizeof cfg))
        return perror("SO_TXTIME"), 1;

    struct timespec t;
    clock_gettime(CLOCK_TAI, &t);
    int64_t due = t.tv_sec * 1000000000LL + t.tv_nsec + 5000000;
    for (int i = 0; i < count; i++, due += period) {
        /* Wake 2 ms before the time with etf, or exactly at the time without it. */
        int64_t wake = use_sleep ? due : due - 2000000;
        struct timespec w = { wake / 1000000000, wake % 1000000000 };
        clock_nanosleep(CLOCK_TAI, TIMER_ABSTIME, &w, NULL);

        char data[64] = { 0 }, ctl[CMSG_SPACE(sizeof(uint64_t))] = { 0 };
        struct iovec io = { data, sizeof data };
        struct msghdr m = { .msg_name = &to, .msg_namelen = sizeof to,
                            .msg_iov = &io, .msg_iovlen = 1 };
        if (!use_sleep) {
            m.msg_control = ctl;
            m.msg_controllen = sizeof ctl;
            struct cmsghdr *c = CMSG_FIRSTHDR(&m);
            c->cmsg_level = SOL_SOCKET;
            c->cmsg_type = SCM_TXTIME;
            c->cmsg_len = CMSG_LEN(sizeof(uint64_t));
            memcpy(CMSG_DATA(c), &due, sizeof due);
        }
        if (sendmsg(fd, &m, 0) < 0)
            return perror("sendmsg"), 1;
    }
```

```bash
sudo tc qdisc replace dev eth0 root etf clockid CLOCK_TAI delta 500000 skip_sock_check
sudo tc qdisc replace dev eth0 parent 100:1 etf offload clockid CLOCK_TAI delta 300000   # hardware
```

| 2000 packets, interval 1 ms, virtual cable | p50 error | p99 error | Maximum |
|---|---|---|---|
| `clock_nanosleep()`, run 1 / run 2 | 9.7 / 19 µs | 968 / 1414 µs | 3.0 / 3.5 ms |
| `etf` in software, run 1 / run 2 | 7.0 / 18 µs | 463 / 1955 µs | 3.0 / 3.0 ms |

In a virtual machine on a busy computer, `etf` in software gives **no guarantee**: it uses the same timers. In four runs, the median was similar, p99 was better three times and worse once, and the maximum stayed between 1 and 3 ms. It also dropped up to 7 % of the packets, those that came after their time. Only the *offload* of a network card such as the Intel I210, I225, or E810 gives an accuracy below one microsecond. Verify with `ethtool -T eth0` and `tc -s qdisc`.

### JPEG XS and ST 2110-22

| | Uncompressed | JPEG XS | H.264 all intra | H.264, HEVC long GOP |
|---|---|---|---|---|
| Ratio | 1 | 6–10 | 10–20 | 50–200 |
| Codec latency | 0 | Lines: less than 1 ms | About 1 frame | 1 frame to seconds |
| Generation loss | None | Very small | Small | Visible |
| 1080p59.94 | 2.5 Gbit/s | 250–400 Mbit/s | 100–200 Mbit/s | 5–20 Mbit/s |

RFC 9134 has two modes: *codestream* (the frame is one unit) and *slice* (each slice of 16 lines leaves as soon as it is ready), which gives the lowest latency. On Linux, FFmpeg uses the library SVT-JPEG-XS when it is compiled with it (FFmpeg 8.1 and later), and GStreamer the plug-in `svtjpegxs` (1.28). JPEG XS is protected by patents.

### NDI

NDI (Vizrt) makes video sources visible on the network by mDNS, without configuration. Its strength is simplicity, not openness.

| | NDI (High Bandwidth) | NDI HX2, HX3 | ST 2110 |
|---|---|---|---|
| Codec | SpeedHQ, intra only | H.264, HEVC | None |
| 1080p60 | About 130 Mbit/s | About 10–60 Mbit/s | 2.5 Gbit/s |
| Latency | About 1 frame, or less by slices | 2–5 frames, less with HX3 | Lines |
| Transport | Reliable UDP by default (NDI 5 and later), multi-TCP, TCP, multicast UDP | The same | RTP |
| Discovery | mDNS (UDP 5353), or a discovery server (TCP 5959) | The same | NMOS |
| Clock | Free | Free | PTP |
| Linux | SDK in binary form; `gst-plugin-ndi` (Rust); OBS plug-in DistroAV | The same | GStreamer, MTL |

FFmpeg deleted its NDI devices in 2019 because of a license violation. A package that promises "FFmpeg with NDI" cannot be redistributed legally. In different subnets, mDNS does not pass: use the discovery server.

### Choose for a studio

```mermaid
---
title: Local production
---
flowchart TB
  A{{"Network of 25 Gbit/s with PTP, and specialists?"}}:::sec
  A -->|yes| B{{"Must it work with several vendors for 10 years?"}}:::sec
  B -->|yes| C["ST 2110 + ST 2022-7 + NMOS"]:::good
  B -->|no| D["ST 2110-22 with JPEG XS on 10 Gbit/s"]:::good
  A -->|no| E{{"Proprietary SDK accepted?"}}:::sec
  E -->|yes| F["NDI on 1 or 10 Gbit/s"]:::good
  E -->|no| G["RTP or SRT with HEVC intra refresh"]:::good
```

## Professional audio on IP

All modern systems send PCM in small UDP or Ethernet packets, and all synchronize the converters with PTP. The packet time gives the latency; the clock gives the absence of clicks.

| | AES67 | Dante | Ravenna | Livewire+ | AVB, Milan |
|---|---|---|---|---|---|
| Owner | AES standard | Audinate | ALC NetworX, open | Telos | IEEE, Avnu |
| Network | IP, multicast (unicast possible) | IP, unicast or multicast | IP | IP | Ethernet only |
| Clock | PTPv2 (IEEE 1588-2008) | PTPv1; PTPv2 for AES67 and newer modes | PTPv2 | Own; PTPv2 for AES67 | gPTP (802.1AS) |
| Packet time | 1 ms (mandatory); 125 µs, 250 µs, 333 µs, 4 ms | Depends on the latency | 1 sample to 4 ms | 0.25–5 ms | 125 µs (class A) |
| Usual latency | 1–3 ms | 0.25–5 ms, 1 ms by default | < 1–3 ms | 1–5 ms | 2 ms guaranteed |
| Format | L16, L24, 48 kHz (44.1, 96) | L16, L24, L32, 44.1–192 kHz | The same + DSD | L24, 48 kHz | L24, L32, 48–192 kHz |
| Discovery | **None**: SAP, or SDP by hand | Integrated (mDNS) | mDNS + RTSP | Own | IEEE 1722.1 (ATDECC) |
| Ports, addresses | RTP 5004; 239.0.0.0/8 | Multicast UDP 4321, 239.255.0.0/16; AES67 mode 5004, 239.69.0.0/16 | RTP 5004 | 239.192.0.0/15 | EtherType 0x22F0 |
| Quality of service | DSCP EF (clock), AF41 (media) | DSCP CS7 (clock), EF (audio) | As AES67 | — | Reserved bandwidth |
| Linux | PipeWire, GStreamer, `aes67-linux-daemon` | No official free driver | ALSA driver of Merging | — | GStreamer, `libavtp` |

AES67 is not a competitor of the others: it is a common subset that Dante, Ravenna, and Livewire+ can speak in addition.

### An AES67 sender in C++23

The RTP time stamp is not "the number of samples since the start". It is the **number of samples since the PTP epoch**, modulo 2³². Therefore, two devices that never spoke to each other can align their streams to the sample.

```cpp file=examples/low-latency-protocols/cpp/aes67.cpp tag=send
void stream(int fd, int seconds, int packet_us, int channels) {
    const int samples = rate * packet_us / 1'000'000;    // 48 for 1 ms, 6 for 125 us
    std::vector<std::uint8_t> p(12 + samples * channels * 3);
    // First sample on a multiple of the packet time since the epoch: all senders are aligned.
    std::int64_t sample = (tai() / second + 1) * rate;
    std::uint16_t seq = 0;
    const std::int64_t end = sample + std::int64_t{seconds} * rate;
    for (; sample < end; sample += samples) {
        p[0] = 0x80, p[1] = 97;
        const auto put32 = [&](int at, std::uint32_t v) {
            for (int i = 0; i < 4; i++) p[at + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
        };
        p[2] = static_cast<std::uint8_t>(seq >> 8), p[3] = static_cast<std::uint8_t>(seq);
        seq++;
        put32(4, static_cast<std::uint32_t>(sample));    // the time stamp counts samples
        put32(8, 0x00AE5067);
        for (int i = 0; i < samples; i++) {
            const double phase = std::fmod(1000.0 * static_cast<double>(sample + i) / rate, 1.0);
            const double x = std::sin(2 * std::numbers::pi * phase) / 2;
            const int v = static_cast<int>(x * 8388607);
            for (int c = 0; c < channels; c++) {         // interleaved, big-endian, 3 bytes
                auto *b = &p[12 + (i * channels + c) * 3];
                b[0] = static_cast<std::uint8_t>(v >> 16);
                b[1] = static_cast<std::uint8_t>(v >> 8), b[2] = static_cast<std::uint8_t>(v);
            }
        }
        // A packet leaves when its last sample exists.
        const std::int64_t due = (sample + samples) / rate * second
                               + (sample + samples) % rate * second / rate;
        const timespec t{due / second, due % second};
        clock_nanosleep(CLOCK_TAI, TIMER_ABSTIME, &t, nullptr);
        send(fd, p.data(), p.size(), 0);
    }
}
```

The SDP announces the clock (`ts-refclk`) and the offset (`mediaclk`). Without these two lines, professional equipment refuses the stream:

```cpp file=examples/low-latency-protocols/cpp/aes67.cpp tag=sdp
std::string sdp(std::string_view host, int port, int packet_us, int channels) {
    return std::format(
        "v=0\r\no=- 1 1 IN IP4 {0}\r\ns=AES67 example\r\nc=IN IP4 {0}\r\nt=0 0\r\n"
        "m=audio {1} RTP/AVP 97\r\na=rtpmap:97 L24/{2}/{3}\r\na=ptime:{4}\r\n"
        "a=ts-refclk:ptp=IEEE1588-2008:00-00-00-FF-FE-00-00-00:0\r\n"      // the grandmaster
        "a=mediaclk:direct=0\r\n",                       // RTP time = media clock, offset 0
        host, port, rate, channels, packet_us / 1000.0);
}
```

`rtpL24depay` of GStreamer decoded both packet times without loss. For PipeWire, the module `libpipewire-module-rtp-sink` with `sess.ts-refclk`, `rtp.ptime = 1`, and a PTP clock driver does the same.

```bash
sudo ptp4l -i eth0 -m -s --domainNumber 0          # follow the grandmaster; AES67: domain 0
sudo phc2sys -s eth0 -c CLOCK_REALTIME -w -m       # network card clock to system clock
sudo pmc -u -b 0 'GET TIME_STATUS_NP'              # offset in nanoseconds
```

### The price of small packets

```javascript file=examples/low-latency-protocols/nodejs/audio-cost.mjs tag=cost
const cost = (kbps, ptime, { srtp = false, ipv6 = false, ethernet = true } = {}) => {
  const payload = kbps * ptime / 8;                              // bytes in one packet
  const headers = 12 + 8 + (ipv6 ? 40 : 20) + (srtp ? 10 : 0)    // RTP, UDP, IP, SRTP tag
    + (ethernet ? 38 : 0);                                       // with preamble and gap
  const size = Math.max(payload + headers, ethernet ? 84 : 0);   // smallest Ethernet frame
  return { payload, pps: 1000 / ptime, kbps: size * 8 / ptime, efficiency: payload / size };
};
```

| Stream | Packet time | Payload | Packets/s | Codec kbit/s | On the wire kbit/s | Efficiency |
|---|---|---|---|---|---|---|
| Opus voice, SRTP | 20 ms | 60 bytes | 50 | 24 | 59 | 41 % |
| Opus voice, SRTP | 60 ms | 180 bytes | 17 | 24 | 36 | 67 % |
| Opus music, SRTP | 20 ms | 320 bytes | 50 | 128 | 163 | 78 % |
| G.711, G.722 | 20 ms | 160 bytes | 50 | 64 | 95 | 67 % |
| L16 mono 48 kHz | 1 ms | 96 bytes | 1,000 | 768 | 1,392 | 55 % |
| L24 stereo 48 kHz | 1 ms | 288 bytes | 1,000 | 2,304 | 2,928 | 79 % |
| L24 stereo 48 kHz | 125 µs | 36 bytes | 8,000 | 2,304 | 7,296 | 32 % |
| L24, 8 channels | 125 µs | 144 bytes | 8,000 | 9,216 | 14,208 | 65 % |

### RTP payloads for audio

| Payload | RFC | Clock rate | Static type | Trap |
|---|---|---|---|---|
| Opus | 7587 | Always 48,000 | — | `rtpmap` always says `opus/48000/2`, also for mono |
| G.722 | 3551 | **8,000**, although it samples at 16 kHz | 9 | A historical error that everybody must keep |
| G.711 µ-law, A-law | 3551 | 8,000 | 0, 8 | — |
| L16 | 3551 | Sample rate | 10, 11 (44.1 kHz) | Big-endian |
| L24 | 3190 | Sample rate | — | Big-endian, 3 bytes |
| AAC | 3640, 6416 | Sample rate | — | Two different formats, MPEG4-GENERIC and LATM |
| Telephone events | 4733 | As the audio | — | Offer 48,000 with Opus |

```bash
# Opus with 5 ms packets: algorithmic delay 7.5 ms (5 + 2.5 look-ahead)
gst-launch-1.0 pipewiresrc ! audioconvert ! audioresample ! \
    opusenc frame-size=5 audio-type=restricted-lowdelay bitrate=96000 ! rtpopuspay ! udpsink \
    host=HOST port=5006
```

## AVB and TSN: the network guarantees the time

IP networks do their best. **Time-Sensitive Networking** (TSN) is a set of IEEE 802.1 standards that reserves time or bandwidth in each switch. AVB is its first application, for audio and video.

| Standard | Function | Linux |
|---|---|---|
| 802.1AS | Clock, better than 1 µs over 7 hops | `ptp4l -f gPTP.cfg` |
| 802.1Qav | Credit-based shaper: smooth rate by class | `tc qdisc … cbs` |
| 802.1Qbv | Time slots, a cyclic schedule | `tc qdisc … taprio` |
| 802.1Qbu, 802.3br | Interrupts a long frame for an urgent one | `ethtool --set-mm` |
| 802.1Qat (SRP), Qcc | Reservation, central configuration | OpenAvnu `mrpd`; switch vendor |
| 802.1CB | Copies on two paths, duplicates deleted | Hardware |
| IEEE 1722 (AVTP) | Packets of audio, video, clock | `libavtp`, GStreamer `avtp`, ALSA plug-in `aaf` |

```mermaid
---
title: taprio, a cycle of 1 ms
---
flowchart LR
  A["0 to 300 µs: gate mask 02, only queue 1, media"]:::good --> B["300 to 1000 µs: gate mask 01, only queue 0, other traffic"]:::net
  B -->|"repeat, aligned to the TAI clock"| A
```

```bash
# 2 classes: priority 3 (media) in queue 1; the gate mask 02 opens queue 1, and 01 queue 0
sudo tc qdisc replace dev eth0 parent root handle 100 taprio num_tc 2 \
    map 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 queues 1@0 1@1 base-time 0 \
    sched-entry S 02 300000 sched-entry S 01 700000 clockid CLOCK_TAI
```

The virtual machine accepts this schedule on a virtual cable with four queues, and transmits the media traffic. A schedule is useful only when **all** switches of the path have a compatible one, with the same clock.

AVTP has no IP and no port. The destination is a MAC address, the stream has an identifier, and each packet carries its **presentation time**.

```bash
# Tested on a virtual cable: 2000 of 2000 packets received
gst-launch-1.0 audiotestsrc is-live=true samplesperbuffer=48 ! \
    audio/x-raw,format=S24BE,rate=48000,channels=2 ! avtpaafpay mtt=2000000 ! \
    avtpsink ifname=eth0 address=01:AA:AA:AA:AA:AA priority=3
gst-launch-1.0 avtpsrc ifname=eth0 address=01:AA:AA:AA:AA:AA ! queue ! avtpaafdepay ! \
    audioconvert ! autoaudiosink
```

`mtt` is the maximum transit time in nanoseconds: 2 ms for class A. Raw Ethernet needs `CAP_NET_RAW`.

## Conversation: RTP, SRTP, DTLS, ICE

Calls, SFU servers, and congestion control are in [Chapter 42](../42-real-time-communication/README.md). Here are the packets.

### SRTP: what is protected

SRTP (RFC 3711) encrypts the payload and authenticates the complete packet. The RTP header stays **readable**: a network probe sees the codec type, the losses, and the sizes, but not the content. RFC 9335 (Cryptex) also encrypts the header extensions.

```mermaid
---
title: From the DTLS handshake to the packet keys
---
flowchart LR
  D["DTLS handshake: master secret"]:::sec --> X["Exporter, RFC 5764"]:::kernel
  X --> K["Master key + master salt, one pair per direction"]:::sec
  S["SDES: key in the SDP"]:::bad --> K
  K --> E["Label 0: encryption key"]:::user
  K --> A["Label 1: authentication key"]:::user
  K --> T["Label 2: salt"]:::user
  E --> P["AES-CTR with IV = salt, SSRC, packet index"]:::good
  T --> P
  A --> H["HMAC-SHA1, 10 bytes at the end"]:::good
```

| Suite | Tag | Use |
|---|---|---|
| `AES_CM_128_HMAC_SHA1_80` | 10 bytes | The common suite; telephony |
| `AES_CM_128_HMAC_SHA1_32` | 4 bytes | Old, short tag |
| `AEAD_AES_128_GCM`, `_256_GCM` (RFC 7714) | 16 bytes | Modern, fast with AES-NI |

| Keys come from | Standard | Security |
|---|---|---|
| DTLS-SRTP | RFC 5763, 5764 | Certificates checked with the fingerprints of the SDP. Mandatory in WebRTC |
| SDES (`a=crypto`) | RFC 4568 | The key is visible to every signaling server. Forbidden in WebRTC |
| ZRTP | RFC 6189 | Key agreement in the media, words read aloud |
| MIKEY | RFC 3830 | Broadcast, RTSP cameras (ONVIF) |

```python file=examples/low-latency-protocols/python/srtp.py tag=srtp
def keystream(key, iv, n):
    e = Cipher(algorithms.AES(key), modes.CTR(iv.to_bytes(16, "big"))).encryptor()
    return e.update(bytes(n))


def derive(master_key, master_salt, label, n):
    """Labels: 0 encryption, 1 authentication, 2 salt; 3, 4, 5 are the same for SRTCP."""
    x = int.from_bytes(master_salt, "big") ^ (label << 48)
    return keystream(master_key, x << 16, n)


class Receiver:
    def __init__(self, master):                       # 16 bytes of key + 14 bytes of salt
        key, salt = master[:16], master[16:30]
        self.enc, self.auth = derive(key, salt, 0, 16), derive(key, salt, 1, 20)
        self.salt = int.from_bytes(derive(key, salt, 2, 14), "big")
        self.roc, self.last = 0, None

    def unprotect(self, packet):
        body, tag = packet[:-10], packet[-10:]
        seq = int.from_bytes(body[2:4], "big")
        roc = self.roc                                # rollover counter: never on the wire
        if self.last is not None and self.last - seq > 0x8000:
            roc += 1
        mac = hmac.new(self.auth, body + roc.to_bytes(4, "big"), hashlib.sha1).digest()[:10]
        if not hmac.compare_digest(mac, tag):
            raise ValueError("authentication failed")
        self.roc, self.last = roc, seq                # only after the check
        ssrc = int.from_bytes(body[8:12], "big")
        head = 12 + 4 * (body[0] & 15)                # the header is authenticated, not encrypted
        iv = self.salt << 16 ^ ssrc << 64 ^ (roc << 16 | seq) << 16
        ks = keystream(self.enc, iv, len(body) - head)
        return body[:head], bytes(a ^ b for a, b in zip(body[head:], ks))
```

The receiver decrypts the packets of FFmpeg and refuses every packet with one modified bit:

```text
RFC 3711 key derivation: OK
15 packets decrypted, 15 modified packets refused, payload type 0
```

The **rollover counter** (ROC) is the usual cause of "SRTP works for 20 minutes, then silence". It counts the overflows of the 16-bit sequence number and is never transmitted. A receiver that joins late, or a server that restarts with a low sequence number, uses a wrong value.

### ICE in numbers

| Step | Time |
|---|---|
| Collect host candidates | < 1 ms |
| Server reflexive candidate | 1 RTT to the STUN server |
| Relay candidate | 2 RTT (TURN authentication), + TCP and TLS |
| One check | 1 RTT of the path; checks start each 50 ms (Ta) |
| DTLS 1.2 / 1.3 handshake | 2 RTT / 1 RTT |
| First media | Typically 200–800 ms with trickle ICE, several seconds without it and with one dead server |

| NAT behavior (RFC 4787) | Direct path with a peer behind... an easy NAT | ... a symmetric NAT |
|---|---|---|
| Endpoint-independent mapping | Yes | Yes, if its filter accepts |
| Address-dependent filter | Yes, after both sent | Sometimes |
| Symmetric (address and port-dependent) | Sometimes | **No: TURN** |
| UDP blocked | TURN over TCP or TLS | TURN over TCP or TLS |

### WHIP and WHEP

WHIP (RFC 9725) reduces the signaling of a publisher to one HTTP request. WHEP does the same for a viewer; it is an Internet-Draft in evaluation (version 5, October 2026).

| Request | WHIP | WHEP |
|---|---|---|
| `POST` SDP offer, `Authorization: Bearer` | `sendonly` media, returns 201 + answer + `Location` | `recvonly` media, the same |
| `PATCH` on `Location` | Trickle ICE, ICE restart (`If-Match`) | The same |
| `DELETE` on `Location` | Ends the session | Ends the session |
| `Link` header | STUN and TURN servers | The same |
| Missing | Statistics, renegotiation | Choice of the layer: by extension |

WHIP gives an answer to the contribution question "WebRTC or SRT?":

| | WHIP | SRT |
|---|---|---|
| Network becomes slower | The encoder reduces its bit rate | The application must do it; without this, packets are lost |
| Quality when the network is good | Lower: small buffers, no B-frames | Any codec and GOP |
| Loss | Picture may freeze for a short time | Constant delay, no visible effect inside the deadline |
| Audio | Opus | AAC, AC-3, several tracks, PCM |
| Metadata, captions, SCTE 35 | Difficult | Everything in MPEG-TS |
| Browser as the source | **Yes** | No |

## One protocol with streams: SCTP

SCTP (RFC 9260) keeps the limits of the messages, has independent streams, can use several addresses, and with RFC 3758 can **abandon** a message after a time. WebRTC data channels use it inside DTLS, in user space, because NAT devices often block native SCTP. In telephone networks, it carries the signaling.

```python file=examples/low-latency-protocols/python/sctp_dccp.py tag=constants
SOL_SCTP, SCTP_NODELAY, SCTP_DEFAULT_SNDINFO = 132, 3, 34
SCTP_DEFAULT_PRINFO, SCTP_PR_TTL, SCTP_UNORDERED = 114, 0x0010, 1
SOCK_DCCP, IPPROTO_DCCP, SOL_DCCP, DCCP_SOCKOPT_SERVICE = 6, 33, 269, 2
SERVICE = int.from_bytes(b"LIVE", "big")          # DCCP: port + service code


def make(kind):
    if kind == "dccp":
        s = socket.socket(socket.AF_INET, SOCK_DCCP, IPPROTO_DCCP)
        s.setsockopt(SOL_DCCP, DCCP_SOCKOPT_SERVICE, struct.pack("!I", SERVICE))
        return s
    # A one-to-one SCTP socket looks like TCP, but keeps the limits of the messages.
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM, socket.IPPROTO_SCTP)
    s.setsockopt(SOL_SCTP, SCTP_NODELAY, 1)
    if kind == "sctp-pr":
        # struct sctp_sndinfo: stream, flags, protocol identifier, context, association
        info = struct.pack("HHIIi", 0, SCTP_UNORDERED, 0, 0, 0)
        s.setsockopt(SOL_SCTP, SCTP_DEFAULT_SNDINFO, info)
        # struct sctp_default_prinfo (RFC 7496): association, value in milliseconds, policy
        s.setsockopt(SOL_SCTP, SCTP_DEFAULT_PRINFO, struct.pack("iIH2x", 0, 60, SCTP_PR_TTL))
    return s
```

1000 messages of 1 kB, 200 per second, round trip of 40 ms, 3 % of loss; two runs:

| | Received | Delay p50 | Delay p95 | Maximum |
|---|---|---|---|---|
| SCTP, reliable and in order | 1000 / 1000 | 46 / 149 ms | 116 / 821 ms | 155 / 1066 ms |
| SCTP, unordered, lifetime 60 ms | 672 / 860 | 62 / 53 ms | 81 / 81 ms | 83 / 82 ms |
| DCCP, CCID 2 | 841 / 831 | 31 / 30 ms | 53 / 55 ms | 101 / 80 ms |

The delay of the partial mode has a limit: this is the promise of the protocol. But many more than 3 % of the messages are missing. The congestion control believes that each loss means "network full" and reduces the rate, thus messages expire **before** their first transmission. This is the reason why WebRTC does not send video in data channels, and why media protocols use a congestion control based on delay.

**DCCP** (RFC 4340) was "UDP with congestion control". It never passed NAT devices and got few users. Linux deleted the sockets in 2025. It works only in older kernels, such as the 6.12 of our laboratory. Its ideas live in QUIC datagrams.

## The QUIC family

```mermaid
---
title: What is built on QUIC
---
flowchart BT
  U[UDP]:::kernel --> Q["QUIC, RFC 9000: streams, TLS 1.3, migration"]:::net
  Q --> DG["Datagrams, RFC 9221"]:::net
  Q --> H3["HTTP/3, RFC 9114"]:::net
  H3 --> WT["WebTransport"]:::user
  DG --> WT
  H3 --> LL["LL-HLS, LL-DASH"]:::user
  Q --> MQ["Media over QUIC"]:::user
  WT --> MQ
  Q --> RQ["RTP over QUIC"]:::user
  DG --> RQ
```

| | HTTP/3 | WebTransport | Media over QUIC | RTP over QUIC | WebRTC |
|---|---|---|---|---|---|
| Model | Request, answer | Streams and datagrams, both directions | Publish and subscribe, with relays | RTP session | Call between peers |
| Scale | CDN | Your server | Relays with a cache: CDN | Point to point | SFU |
| Browser | All | Chromium, Firefox, Safari 26.4 and later | Through WebTransport | No | All |
| Peer to peer | No | No | No | Possible | Yes |
| Decoder | MSE | WebCodecs, your code | WebCodecs, your code | Native | Integrated |
| State, December 2026 | RFC | W3C and IETF drafts | Draft 23, publication planned | Expired draft | RFC |

### RTP over QUIC

Each datagram or stream starts with a **flow identifier**. It replaces the UDP ports. The sender chooses for each packet: a datagram (never repeated) or a stream (repeated by QUIC).

```python file=examples/low-latency-protocols/python/roq_webtransport.py tag=roq
class RoqReceiver(QuicConnectionProtocol):
    """Audio in datagrams (a late packet is useless), video in one stream per frame."""
    stats = {"audio": 0, "video": 0, "bytes": 0}

    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.streams = {}

    def quic_event_received(self, event):
        if isinstance(event, DatagramFrameReceived):
            b = Buffer(data=event.data)
            if b.pull_uint_var() == AUDIO:
                self.stats["audio"] += b.pull_bytes(12)[1] & 0x7f == 111      # payload type
        elif isinstance(event, StreamDataReceived):
            self.streams.setdefault(event.stream_id, bytearray()).extend(event.data)
            if event.end_stream:
                b = Buffer(data=bytes(self.streams.pop(event.stream_id)))
                assert b.pull_uint_var() == VIDEO
                while not b.eof():                        # length + RTP packet, repeated
                    self.stats["bytes"] += len(b.pull_bytes(b.pull_uint_var()))
                self.stats["video"] += 1


async def roq_send(client):
    for i in range(COUNT):
        client._quic.send_datagram_frame(encode_uint_var(AUDIO)
                                          + rtp(111, i, i * 960, bytes(160)))
        if i % 2 == 0:                                    # 25 frames/s, audio packets of 20 ms
            frame = encode_uint_var(VIDEO)
            for k in range(8):
                p = rtp(96, i * 4 + k, i * 1800, bytes(1100))
                frame += encode_uint_var(len(p)) + p
            sid = client._quic.get_next_available_stream_id(is_unidirectional=True)
            client._quic.send_stream_data(sid, frame, end_stream=True)
        client.transmit()
        await asyncio.sleep(.004)
    await asyncio.sleep(.3)
```

### WebTransport

WebTransport gives QUIC to a web page. The session starts with an *extended CONNECT* request; then both sides open streams and send datagrams.

```python file=examples/low-latency-protocols/python/roq_webtransport.py tag=webtransport
class WebTransportServer(QuicConnectionProtocol):
    """Accepts a session on /live and returns each datagram and each stream."""

    def quic_event_received(self, event):
        if isinstance(event, ProtocolNegotiated):
            self.h3 = H3Connection(self._quic, enable_webtransport=True)
        for e in self.h3.handle_event(event):
            if isinstance(e, HeadersReceived):
                h = dict(e.headers)
                ok = h.get(b":protocol") == b"webtransport" and h.get(b":path") == b"/live"
                self.h3.send_headers(e.stream_id, [(b":status", b"200" if ok else b"404")],
                                     end_stream=not ok)
            elif isinstance(e, DatagramReceived):
                self.h3.send_datagram(e.stream_id, e.data)
            elif isinstance(e, WebTransportStreamDataReceived):
                self._quic.send_stream_data(e.stream_id, e.data, e.stream_ended)
        self.transmit()


class WebTransportClient(QuicConnectionProtocol):
    rtt = []

    def start(self):
        self.session = self._quic.get_next_available_stream_id()
        self.accepted = asyncio.get_running_loop().create_future()
        self.h3.send_headers(self.session, [
            (b":method", b"CONNECT"), (b":scheme", b"https"), (b":authority", b"localhost"),
            (b":path", b"/live"), (b":protocol", b"webtransport"),
            (b"origin", b"https://localhost")])
        self.transmit()

    def quic_event_received(self, event):
        if isinstance(event, ProtocolNegotiated):          # now: the settings follow
            self.h3 = H3Connection(self._quic, enable_webtransport=True)
        for e in self.h3.handle_event(event) if hasattr(self, "h3") else []:
            if isinstance(e, HeadersReceived):
                self.accepted.set_result(dict(e.headers)[b":status"])
            elif isinstance(e, DatagramReceived):
                sent = int.from_bytes(e.data[:8], "big")
                self.rtt.append((time.perf_counter_ns() - sent) / 1e6)
```

```text
RTP over QUIC: {'audio': 200, 'video': 100, 'bytes': 889600}
WebTransport: status 200, 200/200 datagrams returned, round trip p50 0.50 ms
```

In the browser:

```javascript
const wt = new WebTransport('https://media.example.com/live');
await wt.ready;
const w = wt.datagrams.writable.getWriter();
await w.write(chunk);                                  // one datagram, never repeated
for await (const stream of wt.incomingUnidirectionalStreams) {
  decode(stream);                                      // one stream = one group of pictures
}
```

> [!WARNING]
> Create the HTTP/3 object as soon as QUIC is negotiated. Our first client created it later, missed the SETTINGS frame of the server, and refused to send datagrams. The error says "unless both endpoints enable HTTP/3 datagrams", although both did.

### Media over QUIC

MoQ Transport is the most important project of this family. It defines a **data model** that relays understand without understanding the media:

| Object | Meaning | Usual content |
|---|---|---|
| Track | Name with a namespace | `example.com/match42` + `video-1080p` |
| Group | Independent starting point | One GOP |
| Subgroup | Objects with a dependency: one QUIC stream | One temporal or spatial layer |
| Object | Smallest unit, with an identifier | One frame |

```mermaid
---
title: A viewer joins through a relay
---
sequenceDiagram
  participant P as Publisher
  participant R as Relay with cache
  participant V1 as Viewer 1
  participant V2 as Viewer 2
  P->>R: PUBLISH_NAMESPACE example.com/match42
  V1->>R: SUBSCRIBE video-1080p
  R->>P: SUBSCRIBE video-1080p, once
  P-->>R: SUBSCRIBE_OK, then a stream for each subgroup
  R-->>V1: the same objects
  V2->>R: SUBSCRIBE, start with the next group
  R-->>V2: from the same upstream subscription
  V2->>R: FETCH earlier groups
  R-->>V2: from the cache
  Note over R,V2: congestion: high priority first, late objects are given up
```

| Mechanism | Effect on latency |
|---|---|
| Priority of publisher and subscriber | Audio before video, base layer before enhancement |
| Group order, ascending or descending | Descending: the newest group first, for live |
| Delivery timeout | An object that is too old is not sent: the stream is reset |
| Subgroup = stream | A loss in the enhancement layer does not block the base layer |

The same relay can therefore serve a viewer at 300 ms and another at 5 seconds. What is still missing in December 2026: the final RFC, stable media formats (LOC, CMSF, MSF drafts), and mature servers. Client and relay must implement the same draft version. The abandoned group of [Chapter 39](../39-transport-protocols/README.md) (`quic_media.py`) shows the central mechanism in 60 lines.

## Large audiences: LL-HLS, LL-DASH, CMAF

[Chapter 40](../40-adaptive-streaming/README.md) contains the manifests, the players, and an LL-HLS origin in Go. This is the calculation of the latency:

| | HLS | DASH | LL-HLS | LL-DASH |
|---|---|---|---|---|
| Unit of transfer | Segment, 2–6 s | Segment, 2–6 s | Part, 0.2–1 s | Chunk, 1 frame to 0.5 s |
| Playback starts behind live | 3 target durations | `suggestedPresentationDelay` | `PART-HOLD-BACK`, ≥ 3 parts | `ServiceDescription` latency target |
| How the client knows | Reads the playlist again | Clock (`UTCTiming`) | Blocking request | Clock |
| Requests per second | 0.3–1 | 0.2–0.5 | 1–5 + playlists | 0.2–0.5 |
| Measuring the throughput | Easy | Easy | Difficult | Difficult: the transfer is limited by the encoder |
| Theory with 2 s segments, parts of 0.33 s | 6–8 s | 4–8 s | 1–2 s | 1–2 s |
| Products | 10–30 s | 5–30 s | 2–5 s | 2–5 s |

The difference between theory and products is the safety margin of the player against the variations of the network. A chunk has no influence on the latency when the player keeps 4 seconds in its buffer.

## Decide

| Need | First choice | Second choice | Why not the others |
|---|---|---|---|
| Video conference | WebRTC with an SFU | — | Everything else lacks echo cancellation, adaptation, or the browser |
| IP telephony | SIP + SRTP with Opus | G.722, G.711 | — |
| One camera to a studio, Internet | SRT | RIST | RTMP: no HEVC in old servers, delay of TCP |
| Contribution, several vendors | RIST main profile | SRT | — |
| Contribution from a browser or phone | WHIP | — | SRT does not exist in a browser |
| Production, small LAN | NDI | SRT or RTP | ST 2110 costs a new network |
| Production, large plant | ST 2110 + ST 2022-7 | ST 2110-22 JPEG XS | — |
| Audio, several vendors | AES67 | Dante with AES67 mode | — |
| Audio, live sound, guaranteed delay | Milan (AVB) | Dante | Internet protocols have no guarantee |
| Security cameras | RTSP + RTP | WebRTC by a gateway for the viewers | — |
| Television on a managed LAN | MPEG-TS, UDP multicast | RTP + FEC ST 2022-1 | HLS: one copy per viewer |
| 100,000 viewers, 3–5 s | LL-HLS and LL-DASH with CMAF | — | WebRTC costs one server per 500–2000 viewers |
| 100,000 viewers, < 1 s | WebRTC, cascade of SFUs | MoQ, as an experiment | — |
| Remote control of machines | WebRTC, or RTP on a private network | WebTransport | Each buffer makes control more difficult |

### A complete example: professional conference with contribution

```mermaid
---
title: Each protocol where it is strong
---
flowchart LR
  subgraph Studio
    CAM["Cameras, ST 2110 or NDI"]:::hw --> MIX[Mixer]:::user
    MIC["Microphones, AES67"]:::hw --> MIX
  end
  MIX -->|"SRT, 4 x RTT, HEVC 10-bit"| GW["Gateway: decode, encode"]:::kernel
  P["Participants: WebRTC, Opus, VP8, H.264, AV1"]:::user <-->|"SRTP, ICE, TURN"| SFU[SFU]:::net
  GW -->|WHIP| SFU
  SFU -->|"recording, RTP"| REC[Recorder]:::user
  SFU --> TR["Transcoder: ladder"]:::kernel
  TR -->|"LL-HLS, CMAF"| CDN[CDN]:::net --> AUD[Large audience]:::user
```

| Segment | Budget |
|---|---|
| Studio, capture to mixer | 20–40 ms |
| SRT with an RTT of 25 ms | 100 ms |
| Gateway: decode and encode without B-frames | 20–40 ms |
| SFU and WebRTC receiver | 50–100 ms |
| **Studio to participant** | **About 200–280 ms** |
| Transcoder, packager, CDN, player | 2–5 s more |

## Implementations on Linux

| Project | SRT | RIST | RTMP | RTSP | WebRTC | WHIP/WHEP | LL-HLS | Other |
|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|---|
| FFmpeg 9 | ● | ● | ● | ● client | — | WHIP out | HLS, LL-DASH | SRTP, Pro-MPEG FEC |
| GStreamer 1.28 | ● | ● simple | ● | ● both | ● | ● | HLS | AVTP, SCTP, NDI (Rust) |
| VLC 3 | ● | ● | ● in | ● both | — | — | HLS | — |
| MediaMTX | ● | — | ● | ● | ● | ● both | ● | One file, Go |
| OvenMediaEngine | ● | — | ● | ● pull | ● | ● WHIP | ● | Transcoder |
| SRS | ● | — | ● | — | ● | ● both | HLS | — |
| Janus | — | — | — | ● pull | ● | Extra server | — | SIP gateway |
| mediasoup, LiveKit, Pion | — | — | LiveKit Ingress | — | ● | LiveKit Ingress | LiveKit Egress | Libraries and SFU |
| libdatachannel | — | — | — | — | ● | Examples | — | C and C++, small |
| OBS Studio 30+ | ● | ● | ● | — | WHIP out | ● out | HLS | NDI by plug-in |

The repositories are in [Appendix F](../f-repositories/README.md), and the RFCs in [Appendix E](../e-rfc-reference/README.md).

## Summary

- Compare protocols of the same kind. CMAF and JPEG XS are formats; ST 2110 and WebRTC are complete systems.
- ARQ needs 3 to 4 round trips. Below one round trip, it repairs nothing.
- Two independent networks (ST 2022-7) repair without delay, for twice the bit rate.
- ST 2110 needs PTP and hardware pacing. A normal process was 1.1 ms late for an interval of 3.7 µs.
- The packet time controls the latency and the cost of professional audio.
- SRTP hides the content, not the headers. The rollover counter is never sent.
- Loss-based congestion control and media do not go together: 3 % of loss removed 14–33 % of our SCTP messages.
- MoQ is the technology to follow. RTP over QUIC and DCCP are not.
