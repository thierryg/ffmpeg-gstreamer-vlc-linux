# Real-Time Communication

A conversation is the most difficult case of streaming. The media flows in both directions, the delay must stay below about 150 ms, the network is the public Internet, and nobody can wait for a buffer. This chapter covers the parts that the other streaming chapters leave out: how two parties find each other and agree (SIP, SDP, ICE), how a group is connected (mesh, MCU, SFU), how the bitrate follows the network, and how to measure the quality of a call.

[Chapter 39](../39-transport-protocols/README.md) explains the RTP packet, the jitter buffer, and the feedback messages. [Chapter 41](../41-low-latency-streaming/README.md) covers latency in one direction.

## The parts of a call

```mermaid
---
title: What a real-time call contains
---
flowchart TB
  S["Signaling: SIP, WebSocket, WHIP, with SDP"]:::user --> C["ICE, STUN, TURN: find a path"]:::net
  C --> D["DTLS: exchange the keys"]:::sec
  D --> E["AEC, NS, AGC, encoder"]:::good
  E --> P["SRTP packets"]:::net
  P --> J["Jitter buffer, concealment, decoder"]:::good
  J --> R["RTCP: reports, NACK, PLI"]:::kernel
  R --> B["Bandwidth estimation"]:::kernel
  B -->|"bitrate, key frames"| E
```

| Question | Telephony (SIP) | WebRTC |
|---|---|---|
| Signaling | SIP, standardized | Free choice; WHIP and WHEP for streaming |
| Description | SDP | SDP |
| NAT traversal | Often a media relay of the operator (SBC, rtpengine) | ICE, required |
| Encryption | Optional: SRTP with SDES or DTLS | DTLS-SRTP, required |
| Audio codecs | G.711, G.722, Opus, AMR | Opus and G.711 required |
| Video codecs | H.264 | VP8 and H.264 required, VP9, AV1, H.265 in some browsers |
| Congestion control | Rare | Part of every implementation |

## SDP: the contract

SDP (RFC 8866) is a text of `letter=value` lines. It describes a session: it does not negotiate by itself. Each `m=` line opens a media section, and the lines after it belong to this section.

```text
v=0
o=- 4007270128 4007270128 IN IP4 0.0.0.0        session identifier and version
s=-
t=0 0
a=group:BUNDLE 0 1 2                            all the media on one UDP port
m=video 46322 UDP/TLS/RTP/SAVPF 97 98           port, profile, payload types by preference
c=IN IP4 172.20.0.4
a=mid:0                                         name of this section, used by BUNDLE
a=sendrecv                                      direction: sendonly, recvonly, inactive
a=rtcp-mux                                      RTP and RTCP on the same port
a=rtpmap:97 VP8/90000                           payload type 97 = VP8, clock 90 kHz
a=rtcp-fb:97 nack                               accepts requests for retransmission
a=rtcp-fb:97 nack pli                           accepts requests for a key frame
a=rtcp-fb:97 goog-remb                          accepts a bitrate limit
a=rtpmap:98 rtx/90000                           payload type 98 = retransmissions
a=fmtp:98 apt=97                                ... of payload type 97
a=candidate:7277411a 1 udp 2130706431 172.20.0.4 46322 typ host
a=ice-ufrag:ucsn                                ICE user name and password
a=ice-pwd:...
a=fingerprint:sha-256 52:2B:...                 hash of the DTLS certificate
a=setup:actpass                                 can be DTLS client or server
```

This is a shortened offer of the example of this chapter. `SAVPF` means: secure (S), with immediate feedback (F).

### Offer and answer

RFC 3264 defines the negotiation. One side sends an **offer** with everything that it accepts. The other side sends an **answer** that keeps a subset, with the same `m=` lines in the same order. A refused section has port 0; it is never removed.

| Line in the offer | Possible answer | Effect |
|---|---|---|
| `a=sendrecv` | `sendrecv`, `recvonly`, `inactive` | `recvonly`: the answerer receives and sends nothing |
| `m=audio … 111 0 8` | `m=audio … 111` | Only Opus remains |
| `a=setup:actpass` | `active` or `passive` | `active` starts the DTLS handshake |
| `m=video 9 …` | `m=video 0 …` | Video refused |

```mermaid
---
title: States of the negotiation in WebRTC
---
stateDiagram-v2
  [*] --> stable
  stable --> have_local_offer: setLocalDescription(offer)
  stable --> have_remote_offer: setRemoteDescription(offer)
  have_local_offer --> stable: setRemoteDescription(answer)
  have_remote_offer --> stable: setLocalDescription(answer)
  have_local_offer --> stable: rollback
```

If both sides send an offer at the same time (*glare*), one of them must go back. The W3C document calls this pattern *perfect negotiation*: one side is polite and accepts the rollback.

> [!WARNING]
> Do not edit the SDP with string replacements to choose a codec or a bitrate. Use the API: `setCodecPreferences`, `RTCRtpSender.setParameters`, or the codec preferences of `webrtcbin`. Edited descriptions break with the next version of the browser.

## SIP: the telephone network

SIP (RFC 3261) looks like HTTP: text, methods, and status codes. It creates, changes, and ends a session. SDP travels in its body.

```mermaid
---
title: A SIP call
---
sequenceDiagram
  participant A as Alice
  participant P as SIP proxy
  participant B as Bob
  A->>P: REGISTER (contact address)
  P-->>A: 200 OK
  A->>P: INVITE with the SDP offer
  P->>B: INVITE
  B-->>P: 180 Ringing
  P-->>A: 180 Ringing
  B-->>P: 200 OK with the SDP answer
  P-->>A: 200 OK
  A->>B: ACK
  A->>B: RTP audio
  B->>A: RTP audio
  B->>A: BYE
  A-->>B: 200 OK
```

| Header | Role |
|---|---|
| `Via` | Path of the request; the answers follow it back. `branch` identifies the transaction |
| `From`, `To` with `tag` | The two parties. The two tags and `Call-ID` identify the dialog |
| `Call-ID` | The call; the best key to search in a log |
| `CSeq` | Number and method of the request |
| `Contact` | The direct address for the next requests |
| `Record-Route` | A proxy that wants to stay on the path |

| Code | Meaning | First thing to check |
|---|---|---|
| 401, 407 | Authentication required | Normal once; in a loop: wrong password or realm |
| 404, 480 | Unknown user, not registered | Expiry of the registration |
| 408 | No answer | Firewall, UDP fragmentation |
| 486, 603 | Busy, declined | — |
| 488 | Not acceptable here | No common codec, or SRTP on one side only |
| 503 | Overload | Capacity of the server |

The classic failure is a call that connects with **no sound, or sound in one direction**. The signaling works, but the `c=` and `m=` lines contain a private address. Look at the SDP first, then at the RTP packets.

### Generate calls with SIPp

SIPp plays XML scenarios. The built-in ones are enough to test a server or a capture tool:

```bash
sipp -sn uas -i 127.0.0.1 -p 5060 -bg                     # answers calls
sipp -sn uac -i 127.0.0.1 -p 5062 127.0.0.1:5060 -m 20 -r 10 -d 300 -trace_msg
tcpdump -i lo -w sip.pcap udp                             # as root, in another terminal
tshark -r sip.pcap -q -z sip,stat                         # statistics
sngrep -I sip.pcap                                        # ladder diagram in the terminal
```

```text
  Successful call        |        0                  |       20
  Failed call            |        0                  |        0

  SIP 180 Ringing         :    20 Packets
  INVITE          :    20 Packets
* Average setup time 9 ms
```

### A call with baresip

baresip is a complete telephone for the terminal, made of modules. The laboratory starts two of them with a synthetic microphone (`ausine`), so that no sound card is needed.

```ini file=examples/rtc/baresip/config
# Two of these run in the test, on the ports 5070 and 5080: no sound card is used.
module_path             /usr/lib/baresip/modules
module                  stdio.so
module                  opus.so
module                  g711.so
module                  ausine.so
module                  aufile.so
module_app              account.so
module_app              menu.so
audio_source            ausine,440
audio_alert             aufile,/dev/null
opus_bitrate            64000
rtp_stats               yes
```

```bash
baresip -f b5080 -e '/dial sip:u5070@10.9.9.1:5070' -t 5     # folder, command, duration
```

```text
audio: Set audio decoder: opus 48000Hz 2ch
audio tx pipeline:      ausine ---> opus
audio rx pipeline:      aufile <--- opus
u5080@10.9.9.1: Call established: sip:u5070@10.9.9.1:5070
Call with sip:u5070@10.9.9.1:5070 terminated (duration: 5 secs)
audio           Transmit:     Receive:
packets:            240          241
errors:               0            0
```

240 packets of 20 ms are 4.8 s of audio. baresip refuses to use the loopback address for media ("Cannot assign requested address"): give the machine a real or a `dummy` interface.

## ICE, STUN, and TURN

Two computers behind home routers do not know their public address, and the routers block unexpected packets. ICE (RFC 8445) solves this by trying everything.

| Candidate | Address | Obtained from | Cost |
|---|---|---|---|
| `host` | Local interface | The system; browsers hide it behind an mDNS name | None |
| `srflx` (server reflexive) | Public address of the NAT | A STUN server | One request |
| `prflx` (peer reflexive) | Address discovered during the tests | The other peer | None |
| `relay` | Address on a TURN server | A TURN server, with a password | All the media crosses the server |

```mermaid
---
title: ICE and DTLS before the first media packet
---
sequenceDiagram
  participant A as Peer A
  participant S as STUN or TURN server
  participant B as Peer B
  A->>S: Binding request
  S-->>A: Your public address
  A->>B: Offer and candidates (through the signaling)
  B->>S: Binding request
  S-->>B: Your public address
  B->>A: Answer and candidates (through the signaling)
  A->>B: STUN check on each pair
  B->>A: STUN check on each pair
  Note over A,B: The controlling peer nominates the best pair
  A->>B: DTLS handshake
  Note over A,B: Keys for SRTP. Media starts
```

**Trickle ICE** (RFC 8838) sends each candidate as soon as it is known, and saves seconds when a server does not answer. **ICE restart** exchanges new credentials when the network changes, for example from Wi-Fi to mobile, without a new call.

STUN is enough for many home networks. It fails with a *symmetric NAT*, which gives a different port for each destination, and with company networks that block UDP. Only TURN works there, on port 443 with TLS in the worst case. Plan the bandwidth: each relayed call crosses your server twice.

### Test a TURN server

```bash
turnserver -a -u user:secret -r example.org --no-cli -n          # coturn, static test account
turnutils_stunclient HOST                                        # which address does it see?
turnutils_uclient -u user -w secret -n 50 -m 1 -y -e HOST HOST   # relays packets to itself
```

```text
IPv4. UDP reflexive addr: 127.0.0.1:39166
start_mclient: tot_send_msgs=200, tot_recv_msgs=200
Total lost packets 0 (0.000000%), total send dropped 0 (0.000000%)
```

> [!WARNING]
> An open TURN server is a free proxy into your private network. Use temporary passwords (`use-auth-secret`), deny the private ranges with `denied-peer-ip`, and set quotas. The laboratory allows the loopback address only because the machine is isolated.

Many libraries contact a public STUN server by default. aiortc does, and it reveals the public address of the test machine. The example of this chapter passes an empty list of servers.

## A complete call in Python

`aiortc` implements WebRTC in Python, with FFmpeg codecs. The two peers are in the same process: the signaling is a function call, everything else is real, including ICE, DTLS, and SRTP over UDP.

```python file=examples/rtc/loopback_call.py tag=call
    bob.on("track", lambda track: tasks.append(asyncio.ensure_future(consume(track))))
    alice.on("connectionstatechange",
             lambda: print(f"{time.monotonic() - t0:6.3f} s  alice: {alice.connectionState}"))
    chat = alice.createDataChannel("chat")
    bob.on("datachannel", lambda ch: ch.on("message", lambda m: ch.send("echo " + m)))
    chat.on("open", lambda: chat.send("hello"))
    chat.on("message", lambda m: print(f"{time.monotonic() - t0:6.3f} s  data channel: {m}"))

    alice.addTrack(Bars())
    alice.addTrack(Tone())
    await alice.setLocalDescription(await alice.createOffer())      # gathers the ICE candidates
    await bob.setRemoteDescription(alice.localDescription)          # signaling: offer
    await bob.setLocalDescription(await bob.createAnswer())
    await alice.setRemoteDescription(bob.localDescription)          # signaling: answer
```

The statistics have the same names as in a browser:

```python file=examples/rtc/loopback_call.py tag=stats
    report = {}
    for name, pc in (("alice", alice), ("bob", bob)):
        for s in (await pc.getStats()).values():
            if s.type == "outbound-rtp" and name == "alice":
                report[f"{s.kind} sent"] = dict(packets=s.packetsSent,
                                                kbytes=s.bytesSent // 1000)
            elif s.type == "remote-inbound-rtp" and name == "alice":     # RTCP of bob
                report[f"{s.kind} remote report"] = dict(
                    lost=s.packetsLost, jitter=s.jitter,
                    rtt_ms=round((s.roundTripTime or 0) * 1000, 1))
            elif s.type == "inbound-rtp" and name == "bob":
                report[f"{s.kind} received"] = dict(packets=s.packetsReceived, lost=s.packetsLost,
                                                    jitter=s.jitter)
```

```text
 0.016 s  alice: connecting
 0.047 s  alice: connected
 0.077 s  data channel: echo hello
audio frames          decoded=295  first_after_s=0.135
audio remote report   lost=0  jitter=0.00135  rtt_ms=1.2
audio sent            packets=299  kbytes=89
video frames          decoded=179  first_after_s=0.097
video remote report   lost=0  jitter=0.00272  rtt_ms=0.9
video sent            packets=195  kbytes=114
```

A `remote-inbound-rtp` entry is what the **other** peer says about our stream, in its RTCP receiver reports. This is how a sender knows that its packets are lost.

> [!NOTE]
> The unit of `jitter` depends on the implementation. The W3C defines seconds; aiortc 1.11, the version of Debian 13, gives clock units (48,000 per second for Opus, 90,000 for video), and 1.18 gives seconds. The same old version also gives the same identifier to a stream and to its RTX stream, so that one replaces the other in the report.

### The same call on a bad network

The test `rtc-loss.vm.sh` repeats the call for six seconds with `netem` on the loopback interface. Each packet crosses this interface once in each direction, so the round trip is twice the delay.

| Network | Connected after | RTT | Audio lost | Audio frames | Video frames |
|---|--:|--:|--:|--:|--:|
| No impairment | 0.21 s | 1 ms | 0 of 290 | 286 | 174 |
| 20 ms | 0.32 s | 43 ms | 0 of 283 | 278 | 170 |
| 40 ms ± 10 ms, 2% loss | 0.37 s | 73 ms | 6 of 280 | 222 | 164 |
| 40 ms ± 10 ms, 10% loss | 0.43 s | 80 ms | 22 of 278 | 152 | 150 |

Three lessons:

- The number of audio frames falls more than the losses explain: 58 missing frames for 6 lost packets. The jitter of ±10 ms changes the order of the packets, and the simple jitter buffer of aiortc does not wait long enough. A browser has an adaptive buffer.
- Video resists better, because NACK repairs the losses: the RTT of 80 ms leaves the time for it.
- With 10% of loss, the message on the data channel arrived after 3.9 s instead of 0.3 s. The channel is reliable: it repeats, and waits for its timers.

## Topologies: mesh, MCU, SFU

With more than two participants, someone must copy the media.

```mermaid
---
title: Three ways to connect a group
---
flowchart LR
  subgraph ME[Mesh]
    A1[A]:::user <--> B1[B]:::user
    B1 <--> C1[C]:::user
    A1 <--> C1
  end
  subgraph MC[MCU]
    A2[A]:::user <--> X["Decode, mix, encode"]:::bad
    B2[B]:::user <--> X
    C2[C]:::user <--> X
  end
  subgraph SF[SFU]
    A3[A]:::user <--> Y["Forward packets"]:::good
    B3[B]:::user <--> Y
    C3[C]:::user <--> Y
  end
```

| For N participants | Mesh | MCU | SFU |
|---|---|---|---|
| Streams sent by each | N − 1 | 1 | 1, or 2 to 3 layers |
| Streams received by each | N − 1 | 1 | N − 1, or the active speakers |
| Encoders on each client | N − 1 in practice | 1 | 1 to 3 |
| Work of the server | None | Decode and encode everything | Copy and encrypt packets |
| Added delay | None | 50 to 200 ms | A few milliseconds |
| Layout chosen by | Client | Server | Client |
| End-to-end encryption | Yes | Impossible | Possible with SFrame |
| Practical limit | 4 | CPU of the server | Hundreds, with cascades of servers |

The SFU is the standard choice. An MCU remains useful for recording, for telephones that accept one stream, and for a broadcast of the conference. Many systems combine them: an SFU, plus a GStreamer or Chromium process that mixes.

### An SFU in Go

Pion is a WebRTC implementation in pure Go. The core of an SFU is short: read a packet, write it to a track that all the subscribers share.

```go file=examples/rtc/sfu/main.go tag=forward
	// One outgoing track, shared by all the subscribers: WriteRTP copies the packet to each
	// of them and rewrites the SSRC and the payload type. The media is never decoded.
	shared := must(webrtc.NewTrackLocalStaticRTP(opus, "audio", "room"))
	var in, plis atomic.Int64
	ingest := must(webrtc.NewPeerConnection(webrtc.Configuration{}))
	ingest.OnTrack(func(t *webrtc.TrackRemote, r *webrtc.RTPReceiver) {
		for {
			pkt, _, err := t.ReadRTP()
			if err != nil {
				return
			}
			in.Add(1)
			if err := shared.WriteRTP(pkt); err != nil {
				return
			}
		}
	})
```

The RTCP messages of the subscribers must also be read. A request for a key frame goes to the publisher:

```go file=examples/rtc/sfu/main.go tag=feedback
		go func() { // RTCP of a subscriber: NACK is answered by Pion, PLI must go to the publisher
			for {
				pkts, _, err := sender.ReadRTCP()
				if err != nil {
					return
				}
				for _, p := range pkts {
					if _, ok := p.(*rtcp.PictureLossIndication); ok {
						plis.Add(1) // a video SFU limits the rate, then: ingest.WriteRTCP(PLI)
					}
				}
			}
		}()
```

```text
$ go run . -subscribers 3
publisher: connected
published 200 packets, SFU received 200
subscriber 1 received 200
subscriber 2 received 200
subscriber 3 received 200
```

A production SFU adds the difficult parts: bandwidth estimation for each subscriber, choice of the layer, limit of the key frame requests, and rewriting of sequence numbers when it drops or switches a layer.

| Server | Language | License | Character |
|---|---|---|---|
| Janus | C | GPL 3 | Plug-ins: SFU, SIP gateway, streaming from RTP |
| mediasoup | C++ with Node.js or Rust | ISC | Library for building an SFU, no signaling included |
| LiveKit | Go, on Pion | Apache 2.0 | Complete product: rooms, recording, client SDKs |
| Jitsi Videobridge | Kotlin, Java | Apache 2.0 | Part of Jitsi Meet |
| MediaMTX | Go, on Pion | MIT | Streaming server with WHIP and WHEP |
| rtpengine | C, with a kernel module | GPL 3 | Media relay for SIP servers, converts SRTP and RTP |
| GStreamer `webrtcbin`, `webrtcsink` | C, Rust | LGPL, MPL 2.0 | A peer inside a pipeline |

[Chapter 11](../11-gstreamer-applications/README.md) uses `webrtcbin`. FFmpeg 8 and later publish with WHIP ([Chapter 17](../17-streaming-protocols/README.md)). VLC 3 has no WebRTC support.

## One sender, many networks: simulcast and SVC

One participant has fiber, another has a weak mobile network. A single bitrate cannot serve both.

| Technique | The sender produces | The SFU | Cost for the sender | Codecs |
|---|---|---|---|---|
| Simulcast | 2 or 3 independent streams, for example 180p, 360p, 720p | Switches at a key frame | About 30 to 40% more CPU and bitrate | All |
| Temporal layers | One stream where some frames are never a reference | Drops frames: 30, 15, 7.5 frames/s | Almost none | VP8, VP9, AV1, H.264, H.265 |
| Spatial layers (SVC) | One stream; each layer refines the smaller one | Drops layers, often without a key frame | 10 to 20% more bitrate | VP9, AV1 |

```mermaid
---
title: Three temporal layers: any layer can be removed from the top
---
flowchart LR
  F0["T0 frame 0"]:::good --> F4["T0 frame 4"]:::good
  F0 --> F2["T1 frame 2"]:::net
  F0 --> F1["T2 frame 1"]:::user
  F2 --> F3["T2 frame 3"]:::user
  F4 --> F6["T1 frame 6"]:::net
  F4 --> F5["T2 frame 5"]:::user
  F6 --> F7["T2 frame 7"]:::user
```

The scalability modes have a short name: `L1T3` is one spatial layer and three temporal layers, `L3T3_KEY` is three of each, where the spatial layers depend on each other only at key frames. In a browser: `encodings: [{scalabilityMode: 'L3T3_KEY'}]`. In SDP, `a=simulcast` and `a=rid` describe simulcast (RFC 8853). The SFU does not decode: it reads the layer in the VP8 or VP9 payload descriptor, or in the AV1 dependency descriptor, a header extension.

## Congestion control

UDP does not slow down when the network is full. The application must do it, or it destroys its own call and the other traffic. The goal is different from TCP: keep the **queue** short, not the link full.

```mermaid
---
title: Bandwidth estimation with transport-wide feedback
---
flowchart LR
  E[Encoder]:::user --> P["Pacer: spread the packets"]:::kernel
  P --> N[Network]:::net
  N --> R["Receiver: arrival time of each packet"]:::user
  R -->|"TWCC feedback, every 50 to 100 ms"| D["Delay trend: is the queue growing?"]:::good
  R -->|"loss"| L["Loss: above 10%, reduce"]:::good
  D --> T[Target bitrate]:::sec
  L --> T
  T --> E
  T --> P
```

**Google Congestion Control** (GCC) combines two estimates. The delay estimate compares the spacing of the packets at departure and at arrival: when the difference grows, a queue fills, and the bitrate goes down to 85% of what was received. The loss estimate acts above 10%, raises the bitrate below 2%, and does nothing in between. The lowest estimate wins.

| Mechanism | The calculation is in | Message | Status |
|---|---|---|---|
| REMB | Receiver | Maximum bitrate, in RTCP | Old; still used by aiortc and small devices |
| TWCC | Sender | Arrival time of every packet | De facto standard |
| RFC 8888 | Sender | Arrival time and ECN mark | Standard format, for example with L4S |
| SCReAM (RFC 8298) | Sender | RFC 8888 | For mobile networks; GStreamer and Ericsson code |

In GStreamer, `rtpgccbwe` of the Rust plug-ins implements GCC, and `webrtcsink` uses it to drive the encoder. An encoder for real time must accept a new bitrate without a restart, must respect it within one or two frames (`rc-lookahead=0`, small VBV), and must not use B-frames.

The **pacer** is often forgotten. A key frame of 100 kB sent at once is a burst of 80 packets that overflows a small router. The pacer spreads it over several milliseconds.

## Repair a loss

| Method | Delay added | Overhead | Best when |
|---|---|---|---|
| NACK and RTX | One RTT | Only what was lost | RTT below about 100 ms |
| FEC: ULPFEC, FlexFEC | A few packets | 10 to 50%, always | High RTT, random losses |
| Opus in-band FEC | One packet (20 ms) | Part of the audio bitrate | Audio, isolated losses |
| RED for audio (RFC 2198) | One or more packets | 100% for each copy | Audio, cheap compared to the video |
| PLI, FIR: new key frame | RTT and encoding | A large frame | The decoder is lost |
| Concealment (PLC) | None | None | Up to about 60 ms of audio |

**PLI** says "my picture is damaged". **FIR** says "I need a complete refresh", for example for a new participant. Too many of them create a storm: every key frame increases the congestion, which creates more losses. An SFU combines the requests of all the receivers and limits them to one each half second or less often.

### Hide what cannot be repaired

- **Audio**: the decoder of Opus continues the last pitch period and fades out after a few packets. Opus 1.5 adds a neural version and *Deep Redundancy* (DRED), which carries up to one second of low-bitrate copy.
- **Clock drift**: the two sound cards never have exactly the same rate. The jitter buffer compensates by stretching or shortening the speech without changing its pitch (*NetEq* in the WebRTC library).
- **Video**: freeze the last good picture, then ask for a key frame. A frozen picture disturbs less than a damaged one.

## Voice processing in a call

AEC, NS, and AGC run before the encoder. [Chapter 19](../19-companion-tools/README.md) explains them and measures `webrtcdsp`. For a call, the order of the diagnosis is:

| Symptom | Side to examine | Probable cause |
|---|---|---|
| I hear my own voice, late | The **other** person's device | No AEC there, or the wrong reference signal |
| Echo returns every few minutes | Device of the other person | Clock drift between microphone and loudspeaker |
| Voice cut when both speak | Device of the speaker | Aggressive AEC in half-duplex mode |
| Noise rises in the silences | Device of the speaker | AGC before NS, or gain too high |
| Metallic voice | Network or device | Concealment, or two noise reductions in series |

Do not process twice. If a headset or the sound server already cancels the echo, disable it in the application: `echoCancellation: false` in `getUserMedia`.

**DTX** (discontinuous transmission) stops the packets during silence. It saves bandwidth, but a monitoring tool must not count the pause as a loss.

## Encryption, and what the server sees

DTLS-SRTP protects each network segment. An SFU decrypts and encrypts again: it can see the media. **End-to-end encryption** adds a second layer inside.

```mermaid
---
title: SFrame inside SRTP
---
flowchart LR
  A["Encoder of A"]:::user --> S1["SFrame: group key"]:::sec
  S1 --> R1["SRTP: key of A and SFU"]:::net
  R1 --> F["SFU: reads the headers only"]:::good
  F --> R2["SRTP: key of SFU and B"]:::net
  R2 --> S2["SFrame: group key"]:::sec
  S2 --> D["Decoder of B"]:::user
```

SFrame (RFC 9605) encrypts complete frames with AES-GCM or AES-CTR and HMAC, before the packetization. In browsers, *Encoded Transform* (formerly Insertable Streams) gives a worker access to the encoded frames. MLS (RFC 9420) can distribute the group keys.

Consequences: the server can no longer record, mix, transcode, or make subtitles, and the layer information must stay readable for the SFU, in a header extension.

## Professional audio and video on the local network

Studios have the same delay requirement with a controlled network. They use uncompressed media, multicast, and a common clock, not adaptation.

| Technology | Layer | Clock | Media | On Linux |
|---|---|---|---|---|
| AES67 | RTP over UDP | PTPv2 | PCM, L16 and L24, usually packets of 1 ms | PipeWire `module-rtp-sink`, GStreamer, `aes67-linux-daemon` |
| Dante | UDP, proprietary; AES67 mode available | PTPv1 | PCM | Commercial driver, or the reverse-engineered Inferno |
| SMPTE ST 2110 | RTP over UDP | PTPv2 | Uncompressed video, audio, data | GStreamer, FFmpeg with Intel MTL |
| AVB and TSN | Ethernet, IEEE 1722 | gPTP (802.1AS) | Audio and video, guaranteed bandwidth | GStreamer `avtp`, qdiscs `cbs` and `etf`, `linuxptp` |

RTP alone does not make two devices compatible with AES67: check the PTP domain, the packet time, and the multicast address. AVB also needs switches that support it. Chapters [17](../17-streaming-protocols/README.md) and [39](../39-transport-protocols/README.md) give the commands for multicast and professional networks. No hardware of this section was available for the tests.

## Monitor a call

### Metrics and thresholds

These thresholds are practical starting points for a conversation, not limits of a standard, except the delay: ITU-T G.114 recommends less than 150 ms in one direction and rejects more than 400 ms.

| Metric | Field of `getStats` | Good | Poor | First action |
|---|---|--:|--:|---|
| Round-trip time | `remote-inbound-rtp.roundTripTime` | < 150 ms | > 400 ms | Closer server, check for a relay |
| Loss | `packetsLost` / (`packetsReceived` + `packetsLost`) | < 1% | > 5% | Lower bitrate, FEC, wired network |
| Jitter | `inbound-rtp.jitter` | < 20 ms | > 50 ms | Wi-Fi, bufferbloat |
| Jitter buffer delay | `jitterBufferDelay` / `jitterBufferEmittedCount` | < 60 ms | > 200 ms | Result of the jitter |
| Concealed audio | `concealedSamples` / `totalSamplesReceived` | < 1% | > 5% | The best single indicator of audible damage |
| Freezes | `freezeCount`, `totalFreezesDuration` | 0 | > 1 per minute | Loss without repair, CPU |
| Frame rate | `framesPerSecond` | > 24 | < 12 | See the limitation |
| Limitation | `qualityLimitationReason` | `none` | `cpu`, `bandwidth` | Hardware encoder, or lower resolution |
| Available bitrate | `candidate-pair.availableOutgoingBitrate` | > target | < 300 kbit/s | Audio only |
| Key frame requests | `pliCount`, `firCount` | Rare | Continuous | Loss, or a faulty SFU |
| Path | `localCandidateId` → `candidateType` | `host`, `srflx` | `relay` over TCP | Firewall |

Counters are cumulative. Read them every one to ten seconds and calculate the difference, otherwise an old problem hides the present state.

### Tools

| Tool | Shows | Command |
|---|---|---|
| `chrome://webrtc-internals` | Offers, ICE pairs, all the statistics as graphs, dump file | In Chromium; `about:webrtc` in Firefox |
| `sngrep` | SIP dialogs live, as a ladder | `sngrep -d eth0 port 5060` |
| `tshark` | RTP loss and jitter without the keys | `tshark -r call.pcap -d udp.port==4000,rtp -q -z rtp,streams` |
| Wireshark | Playback of unencrypted G.711 and Opus calls | Telephony > RTP > RTP Player |
| `ss`, `nstat` | UDP errors in the kernel | `nstat -az UdpRcvbufErrors` |
| `conntrack` | NAT entries | `sudo conntrack -L -p udp` |
| `GST_DEBUG` | Inside GStreamer | `GST_DEBUG=webrtcbin:6,rtpjitterbuffer:5` |
| SIPp, `pjsua`, baresip | Synthetic calls | See above |

The headers of SRTP are not encrypted. A capture on the network therefore still shows the sequence numbers, the time stamps, the loss, and the jitter of an encrypted call.

### Diagnosis

```mermaid
---
title: The call does not work
---
flowchart TB
  A{Signaling complete?}:::user
  A -->|No| A1["SIP code, WebSocket, certificate"]:::bad
  A -->|Yes| B{ICE connected?}:::user
  B -->|No| B1["Candidates: missing TURN, UDP blocked"]:::bad
  B -->|Yes| C{DTLS connected?}:::user
  C -->|No| C1["Fingerprint, setup role, MTU, clock"]:::bad
  C -->|Yes| D{Packets received?}:::user
  D -->|No| D1["Direction in SDP, muted track, one-way NAT"]:::bad
  D -->|Yes| E{Frames decoded?}:::user
  E -->|No| E1["No key frame, wrong payload type or profile"]:::bad
  E -->|Yes| F["Play-out: autoplay policy, output device"]:::good
```

## Run the examples

```bash
docker build -t multimedia-lab-tools -f docker/Dockerfile.tools docker
tests/run.sh tests/rtc-call.sh                                        # aiortc and the Pion SFU
IMAGE=multimedia-lab-tools tests/run.sh tests/rtc-sip.vm.sh           # SIPp, baresip, coturn
IMAGE=multimedia-lab-tools tests/run.sh tests/rtc-loss.vm.sh          # the call with netem
```

These three tests were run. Janus, mediasoup, LiveKit, rtpengine, and `pjsua` are described from their documentation; simulcast, SVC, SFrame, and a complete GCC loop need browsers and were not measured here.

## Summary

- SDP describes, offer and answer negotiate, SIP or a WebSocket transports, and ICE finds the path.
- Provide a TURN server with temporary passwords: without it, some users can never connect.
- For a group, use an SFU, with simulcast or SVC to serve different networks.
- Congestion control reacts to the delay before the loss. The encoder must obey quickly.
- NACK for a short RTT, FEC for a long one, a key frame as the last resort.
- Watch the concealed audio, the freezes, the RTT, and the limitation reason. Always calculate differences between two readings.
