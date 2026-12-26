# Streaming Protocols with the Three Frameworks

A stream is a codec, a container or a payload format, and a transport. This chapter shows which protocol to choose, how each one starts a session, and the commands for FFmpeg, GStreamer, and VLC. Three other chapters go deeper:

- [Chapter 39](../39-transport-protocols/README.md): the transports themselves (UDP, TCP, RTP, SRT, RIST) with packet formats and code.
- [Chapter 40](../40-adaptive-streaming/README.md): HLS and DASH in detail.
- [Chapter 41](../41-low-latency-streaming/README.md): latency, its measurement, and its reduction.

The commands were run on the loopback interface by `tests/streaming.sh`, and against a MediaMTX server by `tests/streaming-mediamtx.sh`. Exceptions are indicated.

## The map

```mermaid
---
title: From the codec to the network
---
flowchart LR
  V["H.264, HEVC, AV1, AAC, Opus"]:::hw --> TS["MPEG-TS"]:::kernel
  V --> FLV[FLV]:::kernel
  V --> RTP["RTP payload"]:::kernel
  V --> FMP4["fragmented MP4, CMAF"]:::kernel
  TS --> SRT["SRT, RIST, UDP"]:::net
  FLV --> RTMP["RTMP over TCP"]:::net
  RTP --> RTSP["RTSP session"]:::net
  RTP --> WRTC["WebRTC: ICE, DTLS, SRTP"]:::sec
  RTP --> PRO["ST 2110, AES67"]:::net
  FMP4 --> HTTP["HLS, DASH over HTTP"]:::good
  TS --> HTTP
```

| Protocol | Transport | Typical latency | Loss recovery | Encryption | Browser | Main use |
|---|---|--:|---|---|---|---|
| RTP + SDP | UDP | < 100 ms | No (FEC, RTX optional) | SRTP | No | Local network, studio |
| RTSP | TCP control, RTP | 0.1–1 s | With TCP | RTSPS, SRTP | No | IP cameras |
| SRT | UDP | 0.1–1 s, configured | Retransmission | AES | No | Contribution over the Internet |
| RIST | UDP (RTP) | 0.1–1 s, configured | Retransmission | DTLS or PSK (main profile) | No | Contribution, broadcast |
| RTMP | TCP | 1–5 s | TCP | RTMPS | No | Upload to platforms |
| WebRTC | UDP, TCP fallback | < 0.3 s | NACK, FEC, bitrate adaptation | Mandatory | **Yes** | Conference, interaction |
| HLS, DASH | HTTP | 6–30 s; 2–5 s in low latency | TCP or QUIC | HTTPS, DRM | **Yes** | Distribution to many viewers |
| MPEG-TS on UDP | UDP | < 100 ms | No | No | No | Multicast IPTV |
| NDI | TCP, UDP | About one frame | Yes | Optional | No | Studio on a local network |
| ST 2110 | UDP multicast | Less than one frame | Redundant paths | No | No | Broadcast plants |

These latencies are orders of magnitude for the whole chain. The encoder, the buffers, and the player often add more than the protocol.

```mermaid
---
title: Choose a protocol
---
flowchart TB
  A{"Who receives?"}:::sec
  A -->|"Many viewers"| B["HLS or DASH through a CDN"]:::good
  A -->|"Browsers, conversation"| C[WebRTC]:::good
  A -->|"One server or studio"| D{"Which network?"}:::sec
  D -->|Internet| E["SRT or RIST; RTMP if the platform requires it"]:::good
  D -->|"Managed local network"| F["RTP, multicast, RTSP"]:::good
```

### Support in the frameworks

Checked in the laboratory image: FFmpeg 7.1, GStreamer 1.26, VLC 3.0.24 of Debian 13.

| Protocol | FFmpeg | GStreamer | VLC 3 |
|---|---|---|---|
| RTP | Send and receive (SDP file) | Complete: `rtpbin`, payloaders | Send and receive |
| RTSP client | Yes | `rtspsrc` | **Missing** in the Debian package |
| RTSP server | No | `gst-rtsp-server` library | Yes, UDP only |
| RTSP publication (RECORD) | `-f rtsp` | `rtspclientsink` | No |
| SRT | Yes, 3 modes | `srtsrc`, `srtsink`, 3 modes | Input. Output failed in our tests |
| RIST | Yes (librist) | `ristsrc`, `ristsink`, simple profile | Input and output |
| RTMP | Client; server for one connection | `rtmp2src`, `rtmp2sink` | Input only |
| WebRTC | WHIP output since FFmpeg 8 | `webrtcbin`; `whipclientsink` and others in the Rust plugins | No |
| HLS, DASH output | Yes | `hlssink2`, `hlssink3`, `dashsink` | HLS only |

## RTP and RTCP

RTP adds a sequence number, a timestamp, and a source identifier (SSRC) to each packet. RTCP travels next to it, on the next port or multiplexed: sender reports relate the timestamps to the wall clock (necessary for the synchronization of audio and video), and receiver reports give the loss and the jitter.

An RTP receiver needs information which is not in the packets: codec, clock rate, payload number. It comes from an **SDP** file or from a session protocol.

```text file=examples/streaming/cam.sdp
v=0
o=- 0 0 IN IP4 127.0.0.1
s=H.264 test stream
c=IN IP4 127.0.0.1
t=0 0
m=video 5000 RTP/AVP 96
a=rtpmap:96 H264/90000
a=fmtp:96 packetization-mode=1
```

```bash
# GStreamer sends H.264
gst-launch-1.0 v4l2src ! videoconvert \
  ! x264enc tune=zerolatency speed-preset=veryfast bitrate=1000 key-int-max=30 \
  ! rtph264pay pt=96 config-interval=-1 aggregate-mode=zero-latency \
  ! udpsink host=127.0.0.1 port=5000

# GStreamer receives: the caps replace the SDP
gst-launch-1.0 udpsrc port=5000 \
  caps='application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96' \
  ! rtpjitterbuffer latency=50 ! rtph264depay ! h264parse ! avdec_h264 ! autovideosink

# FFmpeg receives with the SDP file
ffplay -protocol_whitelist file,udp,rtp -i examples/streaming/cam.sdp

# FFmpeg sends, and writes the SDP
ffmpeg -re -i in.mp4 -map 0:v -c copy -f rtp -sdp_file cam.sdp rtp://127.0.0.1:5000

# VLC sends MPEG-TS in RTP: no SDP needed, payload type 33 is static
cvlc in.mp4 --sout '#rtp{dst=127.0.0.1,port=5004,mux=ts}'
ffplay rtp://127.0.0.1:5004
```

`config-interval=-1` repeats SPS and PPS with each key frame. Without it, a receiver that arrives late never decodes. The messages `non-existing PPS 0 referenced` before the first key frame are normal.

With two streams, or for statistics, use `rtpbin`: it combines jitter buffers, RTCP, and synchronization.

```bash
# Receiver with RTCP reports in both directions
gst-launch-1.0 -v rtpbin name=b latency=100 \
  udpsrc port=5010 \
    caps='application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96' \
    ! b.recv_rtp_sink_0  b. ! rtph264depay ! avdec_h264 ! autovideosink \
  udpsrc port=5011 ! b.recv_rtcp_sink_0 \
  b.send_rtcp_src_0 ! udpsink host=127.0.0.1 port=5012 sync=false async=false
```

## RTSP

RTSP is the remote control of RTP: it describes, prepares, and starts a session. Almost all IP cameras use it.

```mermaid
---
title: RTSP session of a player
---
sequenceDiagram
  participant P as Player
  participant S as Camera or server
  P->>S: OPTIONS
  S-->>P: 200, list of the methods
  P->>S: DESCRIBE
  S-->>P: 401, then 200 with the SDP
  P->>S: SETUP track 1, transport UDP ports or TCP interleaved
  S-->>P: 200, session identifier
  P->>S: PLAY
  S-->>P: 200
  S->>P: RTP and RTCP
  P->>S: GET_PARAMETER, every 30 s, keep-alive
  P->>S: TEARDOWN
```

```bash
# Clients. TCP crosses firewalls and loses nothing; UDP has a lower latency.
ffplay -rtsp_transport tcp rtsp://user:password@camera/stream
ffmpeg -rtsp_transport tcp -timeout 5000000 -i rtsp://camera/stream -c copy rec.mkv
gst-launch-1.0 rtspsrc location=rtsp://camera/stream protocols=tcp latency=100 \
  ! rtph264depay ! h264parse ! avdec_h264 ! autovideosink

# Publish to a media server
ffmpeg -re -i in.mp4 -c copy -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/cam

# Server with VLC
cvlc in.mp4 --loop --sout '#rtp{sdp=rtsp://:8554/live}'
```

> [!WARNING]
> `rtspsrc latency` is 2000 ms by default. It is the first value to change when "GStreamer is late". VLC as a server answers `461 Unsupported transport` to a client that asks for TCP.

### A server in 20 lines

The library `gst-rtsp-server` creates the pipeline when the first client arrives. With `shared`, all clients use the same encoder.

```c file=examples/streaming/rtsp_server.c tag=server
    GstRTSPServer *server = gst_rtsp_server_new();
    g_object_set(server, "service", argc > 1 ? argv[1] : "8554", NULL);

    GstRTSPMediaFactory *f = gst_rtsp_media_factory_new();
    /* pay0, pay1... are the streams of the SDP. config-interval=-1 repeats SPS and PPS. */
    gst_rtsp_media_factory_set_launch(f,
        "( videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=30/1 "
        "! x264enc tune=zerolatency speed-preset=veryfast bitrate=1000 key-int-max=30 "
        "! rtph264pay name=pay0 pt=96 config-interval=-1 "
        "audiotestsrc is-live=true ! audioconvert ! opusenc ! rtpopuspay name=pay1 pt=97 )");
    gst_rtsp_media_factory_set_shared(f, TRUE);     /* one pipeline for all the clients */
    gst_rtsp_media_factory_set_latency(f, 100);     /* of the RECORD jitter buffer, ms */

    GstRTSPMountPoints *m = gst_rtsp_server_get_mount_points(server);
    gst_rtsp_mount_points_add_factory(m, "/live", f);
    g_object_unref(m);
```

The payloaders must be named `pay0`, `pay1`, and so on. The test read this server with `ffprobe` (H.264 and Opus over TCP) and with `rtspsrc`.

## SRT

SRT sends any data, generally MPEG-TS, over UDP with retransmission during a fixed time window: the **latency**. One side calls, the other listens; the direction of the media is independent from this role.

```mermaid
---
title: SRT handshake and retransmission
---
sequenceDiagram
  participant C as Caller
  participant L as Listener
  C->>L: HSv5 induction
  L-->>C: cookie
  C->>L: conclusion: latency, stream ID, encryption
  L-->>C: conclusion: the larger latency is used
  C->>L: data 1, 2, 4
  L-->>C: NAK 3
  C->>L: data 3, again
  Note over L: delivers 1 2 3 4 at time of sending + latency
```

```bash
# FFmpeg waits for a client. The latency is in MICROSECONDS.
ffmpeg -re -i in.mp4 -c copy -f mpegts 'srt://0.0.0.0:9000?mode=listener&latency=200000'
ffplay 'srt://192.0.2.10:9000?latency=200000'

# GStreamer. The latency is in MILLISECONDS.
gst-launch-1.0 videotestsrc is-live=true ! x264enc tune=zerolatency key-int-max=30 \
  ! h264parse config-interval=-1 ! mpegtsmux alignment=7 \
  ! srtsink uri='srt://:9000?mode=listener' latency=200
gst-launch-1.0 srtsrc uri=srt://192.0.2.10:9000 latency=200 ! tsdemux ! h264parse \
  ! avdec_h264 ! autovideosink

# VLC receives. Milliseconds also.
vlc srt://192.0.2.10:9000 --latency=200

# Encryption: the same passphrase of 10 to 79 characters on both sides
ffmpeg -re -i in.mp4 -c copy -f mpegts \
  'srt://192.0.2.10:9000?passphrase=0123456789abcdef&pbkeylen=32'
```

> [!IMPORTANT]
> Three different units for one parameter. `latency=200` in FFmpeg means 0.2 ms: SRT then uses the larger value of the peer, or its default, and the configuration seems to have no effect.

Choose a latency of about 4 times the round-trip time, more if the loss exceeds 1 %. `alignment=7` puts 7 TS packets in one datagram of 1316 bytes, the size that SRT expects. [Chapter 39](../39-transport-protocols/README.md) measures SRT with loss and shows its API.

## RIST

RIST is the standard of the broadcast industry (VSF TR-06) for the same need. It is based on RTP and RTCP.

```bash
ffmpeg -i 'rist://@0.0.0.0:6000' -c copy rec.ts                   # @ = listen
ffmpeg -re -i in.mp4 -c copy -f mpegts 'rist://192.0.2.10:6000?buffer_size=300'
cvlc in.mp4 --sout '#std{access=rist,mux=ts,dst=192.0.2.10:6000}'
```

Only the direction from VLC to FFmpeg was tested. The GStreamer elements implement the simple profile, with an even port number.

| | SRT | RIST |
|---|---|---|
| Origin | Haivision, open source library | Specification of a group of companies |
| Implementations | One main library | Several: librist, GStreamer, equipment |
| Several network paths | Bonding, library ≥ 1.5 | In the simple profile |
| Presence in software | Very wide: OBS, FFmpeg, cloud services | Professional equipment |

## RTMP

RTMP dates from the Flash player. It remains the most common upload protocol of the video platforms. It carries FLV on TCP port 1935, or on 443 with TLS (RTMPS).

```bash
# Upload. The key is a password: do not write it in a script or a log.
ffmpeg -re -i in.mp4 -c:v libx264 -preset veryfast -b:v 4500k -maxrate 4500k -bufsize 9000k \
  -g 60 -c:a aac -b:a 160k -f flv "rtmps://live.example.com/app/$STREAM_KEY"

gst-launch-1.0 videotestsrc is-live=true ! x264enc tune=zerolatency key-int-max=60 \
  ! h264parse ! flvmux streamable=true ! rtmp2sink location=rtmp://127.0.0.1:1935/live/test

# FFmpeg as a small receiver, for one connection
ffmpeg -listen 1 -i rtmp://127.0.0.1:1935/live/test -c copy rec.mp4
```

| | Classic RTMP | Enhanced RTMP |
|---|---|---|
| Codecs | H.264, AAC, MP3 | + HEVC, AV1, VP9, Opus, AC-3, FLAC |
| Tracks | One video, one audio | Several (version 2) |
| FFmpeg | All versions | 6.1 for the codecs, 8 for more of version 2 |
| GStreamer | `flvmux` | `eflvmux`, since 1.28 |

Use a key frame every 2 seconds and a constant bitrate: this is what platforms verify. TCP has one consequence: when the network is slower than the encoder, the delay grows without limit. The encoder must reduce its bitrate, or the sender must drop frames.

## WebRTC, WHIP, and WHEP

WebRTC is not one protocol but a stack: ICE finds a path through the NATs, DTLS exchanges keys, SRTP carries the media, and RTCP controls the bitrate. The **signaling** (exchange of the two SDP texts) is the task of the application.

```mermaid
---
title: WHIP, the standard signaling for sending
---
sequenceDiagram
  participant E as Encoder
  participant S as Media server
  E->>S: HTTP POST /whip, SDP offer, Bearer token
  S-->>E: 201 Created, SDP answer, Location
  E->>S: ICE connectivity checks, UDP
  S-->>E: ICE response
  E->>S: DTLS handshake
  E->>S: SRTP media
  S-->>E: RTCP: NACK, PLI, bandwidth estimation
  E->>S: HTTP DELETE Location
```

WHIP (RFC 9725) is for sending; WHEP is the equivalent for reading. With them, no custom signaling is necessary.

```bash
# FFmpeg 8 or later. H.264 without B-frames and Opus.
ffmpeg -re -i in.mp4 -c:v libx264 -tune zerolatency -profile:v baseline -g 60 \
  -c:a libopus -ac 2 -f whip -authorization "$TOKEN" http://127.0.0.1:8889/cam/whip
```

This was tested with FFmpeg 9.1 and MediaMTX. In GStreamer, the high-level elements (`webrtcsink`, `whipclientsink`, `whepclientsrc`) belong to the Rust plugins, which Debian 13 does not package. The low-level element `webrtcbin` is available. The next listing connects two of them in one process:

```python file=examples/streaming/webrtc_loopback.py tag=signaling
class Peers:
    def __init__(self, seconds):
        self.loop = GLib.MainLoop()
        self.frames = 0
        self.a = Gst.parse_launch(SEND)
        self.b = Gst.Pipeline()
        w = Gst.ElementFactory.make("webrtcbin", "w")
        w.set_property("bundle-policy", GstWebRTC.WebRTCBundlePolicy.MAX_BUNDLE)
        w.set_property("latency", 50)               # jitter buffer, ms
        self.b.add(w)
        self.wa, self.wb = self.a.get_by_name("w"), self.b.get_by_name("w")
        # Each ICE candidate found by one peer is given to the other peer
        self.wa.connect("on-ice-candidate",
                        lambda _, m, c: self.wb.emit("add-ice-candidate", m, c))
        self.wb.connect("on-ice-candidate",
                        lambda _, m, c: self.wa.emit("add-ice-candidate", m, c))
        self.wa.connect("on-negotiation-needed", self.offer)
        self.wb.connect("pad-added", self.on_pad)
        self.wa.connect("notify::ice-connection-state", lambda w, _: print(
            "ICE:", w.get_property("ice-connection-state").value_nick))
        for p in (self.b, self.a):
            p.set_state(Gst.State.PLAYING)
        GLib.timeout_add_seconds(seconds, self.stats)

    def offer(self, _):
        self.wa.emit("create-offer", None, Gst.Promise.new_with_change_func(self.on_offer))

    def on_offer(self, promise):
        reply = promise.get_reply()         # keep a reference: the SDP lives inside the reply
        sdp = reply.get_value("offer")
        print("offer:", [ln for ln in sdp.sdp.as_text().splitlines() if ln.startswith("m=")])
        self.wa.emit("set-local-description", sdp, None)
        self.wb.emit("set-remote-description", self.transfer(sdp), None)
        self.wb.emit("create-answer", None, Gst.Promise.new_with_change_func(self.on_answer))

    def on_answer(self, promise):
        reply = promise.get_reply()         # keep a reference: the SDP lives inside the reply
        sdp = reply.get_value("answer")
        self.wb.emit("set-local-description", sdp, None)
        self.wa.emit("set-remote-description", self.transfer(sdp), None)

    @staticmethod
    def transfer(sdp):
        """What travels between the two machines is text."""
        _, msg = GstSdp.SDPMessage.new_from_text(sdp.sdp.as_text())
        return GstWebRTC.WebRTCSessionDescription.new(sdp.type, msg)
```

```text
offer: ['m=video 9 UDP/TLS/RTP/SAVPF 96']
ICE: checking
ICE: completed
inbound-rtp: packets 365 lost 0 jitter 0.0005888888888888889
frames decoded by the receiver: 133
```

> [!WARNING]
> In Python, keep the result of `promise.get_reply()` in a variable. The session description is stored inside the reply. `promise.get_reply().get_value("offer")` in one expression releases the reply too early, and the process stops with a segmentation fault in `gst_sdp_message_copy`.

[Chapter 42](../42-real-time-communication/README.md) covers real-time communication in depth.

## HLS and DASH in short

The stream is cut into files of a few seconds, and a playlist lists them. Any web server and any CDN can distribute it, to millions of viewers.

```bash
ffmpeg -re -i in.mp4 -c copy -f hls -hls_time 4 -hls_list_size 6 \
  -hls_flags delete_segments+independent_segments /srv/www/live.m3u8
ffmpeg -re -i in.mp4 -c copy -f dash -seg_duration 4 -window_size 6 /srv/www/live.mpd
```

The segment duration, the key-frame interval, and the player buffer decide the latency. Multiple qualities, CMAF, LL-HLS, encryption, and players are the subject of [Chapter 40](../40-adaptive-streaming/README.md).

## Multicast and professional networks

One packet reaches all the receivers of a group (`239.0.0.0/8` for private use). Switches must support IGMP snooping, otherwise the stream floods all ports. Wi-Fi sends multicast at the lowest rate: avoid it.

```bash
ffmpeg -re -i in.mp4 -c copy -f mpegts \
  'udp://239.1.1.1:5555?pkt_size=1316&ttl=1&localaddr=192.0.2.10'
ffplay 'udp://239.1.1.1:5555?localaddr=192.0.2.20&fifo_size=50000&overrun_nonfatal=1'
gst-launch-1.0 udpsrc address=239.1.1.1 port=5555 multicast-iface=eth0 ! tsdemux ! fakesink
```

| | NDI | AES67 | SMPTE ST 2110 |
|---|---|---|---|
| Content | Compressed video, audio, tally | PCM audio, L16 or L24, 1 ms packets | Uncompressed video, audio, data, separate streams |
| Rate for 1080p60 | About 150 Mbit/s | 2.3 Mbit/s for 2 channels | About 2.6 Gbit/s with 10-bit 4:2:2 |
| Clock | Free | PTP (IEEE 1588) | PTP, strict packet timing |
| Discovery | mDNS | SAP, mDNS | NMOS |
| On Linux | Proprietary SDK; GStreamer Rust plugin | Kernel or user-space drivers; PipeWire RTP modules; GStreamer | Special network cards; GStreamer and FFmpeg only for tests |

FFmpeg removed its NDI support in 2019, because of a license conflict. NDI and ST 2110 were not tested here. The format of AES67 can be tried without equipment:

```text file=examples/streaming/aes67.sdp
v=0
o=- 0 0 IN IP4 127.0.0.1
s=L24 stereo, 1 ms packets, as in AES67 and ST 2110-30
c=IN IP4 239.69.0.1/1
t=0 0
m=audio 5004 RTP/AVP 97
a=rtpmap:97 L24/48000/2
a=ptime:1
```

```bash
gst-launch-1.0 audiotestsrc is-live=true ! audio/x-raw,rate=48000,channels=2 ! audioconvert \
  ! rtpL24pay pt=97 min-ptime=1000000 max-ptime=1000000 \
  ! udpsink host=239.69.0.1 port=5004 multicast-iface=lo
ffplay -localaddr 127.0.0.1 -protocol_whitelist file,udp,rtp examples/streaming/aes67.sdp
```

This validates the packets, not the PTP synchronization, which a real AES67 network requires.

## A media server in the middle

In production, the encoder rarely speaks directly to the viewers. A server receives one protocol and offers all the others, without encoding again.

```mermaid
---
title: One publication, several readers
---
flowchart LR
  C["Camera or encoder: RTSP, SRT, RTMP, WHIP"]:::hw --> M["MediaMTX, or another server"]:::good
  M --> R["RTSP: recorder"]:::net
  M --> S["SRT: studio"]:::net
  M --> H["HLS: many browsers"]:::net
  M --> W["WebRTC: low latency browsers"]:::net
```

```bash
./mediamtx &
ffmpeg -re -i in.mp4 -c:v libx264 -tune zerolatency -c:a libopus \
  -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/cam
ffplay 'srt://127.0.0.1:8890?streamid=read:cam'
ffplay http://127.0.0.1:8888/cam/index.m3u8          # browser: http://127.0.0.1:8889/cam
```

```text
MediaMTX 1.23.0
PASS RTSP publish -> RTSP read: h264 opus
PASS RTSP publish -> SRT read:  h264 opus
PASS RTSP publish -> HLS read:  h264 opus
PASS WHIP publish (FFmpeg 9) -> RTSP read: h264 opus
```

A codec accepted by all the readers avoids a transcode: H.264 without B-frames, and Opus or AAC. WebRTC browsers do not read AAC; many HLS players do not read Opus in MPEG-TS.

## Diagnose a stream

| Symptom | Check | Usual cause |
|---|---|---|
| No packets | `tcpdump -ni any udp port 5000` | Firewall, wrong interface for the multicast |
| Packets arrive, no picture | `ffprobe -v debug` | No SPS and PPS, wrong payload type |
| Picture after several seconds | Key-frame interval | GOP too long |
| Green or gray blocks | `rtpjitterbuffer` statistics, RTCP reports | Loss; enlarge `net.core.rmem_max` and the `udpsrc buffer-size` |
| Latency grows | Encoder rate and network rate | TCP queue, or clock drift |
| Works locally, not remotely | `ttl`, NAT, MTU | TTL of 1, UDP blocked, packets larger than the MTU |
| Audio and video shifted | RTCP sender reports | RTCP blocked: each stream is then synchronized alone |

## Summary

- Choose with two questions: who receives, and through which network?
- RTP needs an SDP or caps. Repeat the parameter sets with each key frame.
- The `latency` parameter of SRT is in µs for FFmpeg and in ms for GStreamer and VLC. `rtspsrc` waits 2 s by default.
- WHIP removes the need for a custom WebRTC signaling; FFmpeg 8 and later can send it.
- A small media server converts the protocols without encoding.
