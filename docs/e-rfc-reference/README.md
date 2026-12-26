# RFC Reference

The 171 RFCs that concern the protocols, the codecs, and the containers of this book, by subject. Titles and states come from the index of the RFC Editor (December 26, 2026). An RFC never changes: a new number replaces it. Read the current one, but the old number stays in products and in documentation.

## Transport: UDP, TCP, SCTP, DCCP

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [768](https://www.rfc-editor.org/rfc/rfc768) | 1980 | User Datagram Protocol | Internet standard | UDP |
| [9293](https://www.rfc-editor.org/rfc/rfc9293) | 2022 | Transmission Control Protocol (TCP) | Internet standard | TCP, current specification |
| [7323](https://www.rfc-editor.org/rfc/rfc7323) | 2014 | TCP Extensions for High Performance | Proposed standard | TCP windows larger than 64 KiB, time stamps |
| [2018](https://www.rfc-editor.org/rfc/rfc2018) | 1996 | TCP Selective Acknowledgment Options | Proposed standard | TCP selective acknowledgments |
| [8985](https://www.rfc-editor.org/rfc/rfc8985) | 2021 | The RACK-TLP Loss Detection Algorithm for TCP | Proposed standard | TCP loss detection by time (RACK-TLP) |
| [9438](https://www.rfc-editor.org/rfc/rfc9438) | 2023 | CUBIC for Fast and Long-Distance Networks | Proposed standard | CUBIC congestion control |
| [3828](https://www.rfc-editor.org/rfc/rfc3828) | 2004 | The Lightweight User Datagram Protocol (UDP-Lite) | Proposed standard | UDP-Lite: damaged payloads are delivered |
| [8085](https://www.rfc-editor.org/rfc/rfc8085) | 2017 | UDP Usage Guidelines | Best current practice | Rules for applications that use UDP |
| [9260](https://www.rfc-editor.org/rfc/rfc9260) | 2022 | Stream Control Transmission Protocol | Proposed standard | SCTP, current specification |
| [3758](https://www.rfc-editor.org/rfc/rfc3758) | 2004 | Stream Control Transmission Protocol (SCTP) Partial Reliability Extension | Proposed standard | SCTP partial reliability |
| [7496](https://www.rfc-editor.org/rfc/rfc7496) | 2015 | Additional Policies for the Partially Reliable Stream Control Transmission Protocol Extension | Proposed standard | Policies for SCTP partial reliability |
| [8260](https://www.rfc-editor.org/rfc/rfc8260) | 2017 | Stream Schedulers and User Message Interleaving for the Stream Control Transmission Protocol | Proposed standard | SCTP: large messages do not block other streams |
| [8261](https://www.rfc-editor.org/rfc/rfc8261) | 2017 | Datagram Transport Layer Security (DTLS) Encapsulation of SCTP Packets | Proposed standard | SCTP over DTLS, for WebRTC |
| [4340](https://www.rfc-editor.org/rfc/rfc4340) | 2006 | Datagram Congestion Control Protocol (DCCP) | Proposed standard | DCCP |
| [5681](https://www.rfc-editor.org/rfc/rfc5681) | 2009 | TCP Congestion Control | Draft standard | TCP congestion control |
| [9330](https://www.rfc-editor.org/rfc/rfc9330) | 2023 | Low Latency, Low Loss, and Scalable Throughput (L4S) Internet Service: Architecture | Informational | L4S architecture: low queueing delay |
| [9331](https://www.rfc-editor.org/rfc/rfc9331) | 2023 | The Explicit Congestion Notification (ECN) Protocol for Low Latency, Low Loss, and Scalable Throughput (L4S) | Experimental | L4S: ECN protocol |
| [3168](https://www.rfc-editor.org/rfc/rfc3168) | 2001 | The Addition of Explicit Congestion Notification (ECN) to IP | Proposed standard | Explicit congestion notification |
| [2784](https://www.rfc-editor.org/rfc/rfc2784) | 2000 | Generic Routing Encapsulation (GRE) | Proposed standard | GRE tunnel, base of the RIST main profile |

## IP, multicast, quality of service

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [791](https://www.rfc-editor.org/rfc/rfc791) | 1981 | Internet Protocol | Internet standard | IPv4 |
| [8200](https://www.rfc-editor.org/rfc/rfc8200) | 2017 | Internet Protocol, Version 6 (IPv6) Specification | Internet standard | IPv6 |
| [1112](https://www.rfc-editor.org/rfc/rfc1112) | 1989 | Host extensions for IP multicasting | Internet standard | IPv4 multicast |
| [9776](https://www.rfc-editor.org/rfc/rfc9776) | 2025 | Internet Group Management Protocol, Version 3 | Internet standard | IGMPv3, current specification |
| [9777](https://www.rfc-editor.org/rfc/rfc9777) | 2025 | Multicast Listener Discovery Version 2 (MLDv2) for IPv6 | Internet standard | MLDv2 for IPv6 |
| [4607](https://www.rfc-editor.org/rfc/rfc4607) | 2006 | Source-Specific Multicast for IP | Proposed standard | Source-specific multicast |
| [2365](https://www.rfc-editor.org/rfc/rfc2365) | 1998 | Administratively Scoped IP Multicast | Best current practice | Administratively scoped multicast addresses (239/8) |
| [2474](https://www.rfc-editor.org/rfc/rfc2474) | 1998 | Definition of the Differentiated Services Field (DS Field) in the IPv4 and IPv6 Headers | Proposed standard | DSCP field |
| [3246](https://www.rfc-editor.org/rfc/rfc3246) | 2002 | An Expedited Forwarding PHB (Per-Hop Behavior) | Proposed standard | Expedited forwarding (EF) |
| [2597](https://www.rfc-editor.org/rfc/rfc2597) | 1999 | Assured Forwarding PHB Group | Proposed standard | Assured forwarding (AF41...) |
| [8837](https://www.rfc-editor.org/rfc/rfc8837) | 2021 | Differentiated Services Code Point (DSCP) Packet Markings for WebRTC QoS | Proposed standard | DSCP values for WebRTC |
| [4594](https://www.rfc-editor.org/rfc/rfc4594) | 2006 | Configuration Guidelines for DiffServ Service Classes | Informational | DSCP values by class of service |
| [5905](https://www.rfc-editor.org/rfc/rfc5905) | 2010 | Network Time Protocol Version 4: Protocol and Algorithms Specification | Proposed standard | NTP, clock synchronization |
| [8899](https://www.rfc-editor.org/rfc/rfc8899) | 2020 | Packetization Layer Path MTU Discovery for Datagram Transports | Proposed standard | Discovery of the packet size (DPLPMTUD) |

## RTP: base

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [3550](https://www.rfc-editor.org/rfc/rfc3550) | 2003 | RTP: A Transport Protocol for Real-Time Applications | Internet standard | RTP and RTCP: headers, statistics, jitter formula |
| [3551](https://www.rfc-editor.org/rfc/rfc3551) | 2003 | RTP Profile for Audio and Video Conferences with Minimal Control | Internet standard | Audio and video profile: static payload types |
| [8285](https://www.rfc-editor.org/rfc/rfc8285) | 2017 | A General Mechanism for RTP Header Extensions | Proposed standard | Header extensions |
| [5761](https://www.rfc-editor.org/rfc/rfc5761) | 2010 | Multiplexing RTP Data and Control Packets on a Single Port | Proposed standard | RTP and RTCP on one port |
| [8108](https://www.rfc-editor.org/rfc/rfc8108) | 2017 | Sending Multiple RTP Streams in a Single RTP Session | Proposed standard | Several streams in one RTP session |
| [7656](https://www.rfc-editor.org/rfc/rfc7656) | 2015 | A Taxonomy of Semantics and Mechanisms for Real-Time Transport Protocol (RTP) Sources | Informational | Vocabulary of RTP streams and sources |
| [8088](https://www.rfc-editor.org/rfc/rfc8088) | 2017 | How to Write an RTP Payload Format | Informational | How to write a payload format |
| [3611](https://www.rfc-editor.org/rfc/rfc3611) | 2003 | RTP Control Protocol Extended Reports (RTCP XR) | Proposed standard | RTCP extended reports (XR) |
| [7273](https://www.rfc-editor.org/rfc/rfc7273) | 2014 | RTP Clock Source Signalling | Proposed standard | Clock source in the SDP (`ts-refclk`) |
| [6051](https://www.rfc-editor.org/rfc/rfc6051) | 2010 | Rapid Synchronisation of RTP Flows | Proposed standard | Fast synchronization of flows |
| [5484](https://www.rfc-editor.org/rfc/rfc5484) | 2009 | Associating Time-Codes with RTP Streams | Proposed standard | SMPTE time code in RTP |
| [6464](https://www.rfc-editor.org/rfc/rfc6464) | 2011 | A Real-time Transport Protocol (RTP) Header Extension for Client-to-Mixer Audio Level Indication | Proposed standard | Audio level, client to mixer |
| [6465](https://www.rfc-editor.org/rfc/rfc6465) | 2011 | A Real-time Transport Protocol (RTP) Header Extension for Mixer-to-Client Audio Level Indication | Proposed standard | Audio level, mixer to client |
| [9143](https://www.rfc-editor.org/rfc/rfc9143) | 2022 | Negotiating Media Multiplexing Using the Session Description Protocol (SDP) | Proposed standard | Bundle: all media on one port |
| [9335](https://www.rfc-editor.org/rfc/rfc9335) | 2023 | Completely Encrypting RTP Header Extensions and Contributing Sources | Proposed standard | Cryptex: encrypted header extensions |
| [2250](https://www.rfc-editor.org/rfc/rfc2250) | 1998 | RTP Payload Format for MPEG1/MPEG2 Video | Proposed standard | MPEG-1/2 and MPEG-TS in RTP |

## RTP: repair and congestion control

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [4585](https://www.rfc-editor.org/rfc/rfc4585) | 2006 | Extended RTP Profile for Real-time Transport Control Protocol (RTCP)-Based Feedback (RTP/AVPF) | Proposed standard | Fast feedback: NACK, PLI (AVPF) |
| [5104](https://www.rfc-editor.org/rfc/rfc5104) | 2008 | Codec Control Messages in the RTP Audio-Visual Profile with Feedback (AVPF) | Proposed standard | FIR, TMMBR |
| [4588](https://www.rfc-editor.org/rfc/rfc4588) | 2006 | RTP Retransmission Payload Format | Proposed standard | Retransmission (RTX) |
| [5109](https://www.rfc-editor.org/rfc/rfc5109) | 2007 | RTP Payload Format for Generic Forward Error Correction | Proposed standard | ULP FEC |
| [2198](https://www.rfc-editor.org/rfc/rfc2198) | 1997 | RTP Payload for Redundant Audio Data | Proposed standard | Redundant audio (RED) |
| [8627](https://www.rfc-editor.org/rfc/rfc8627) | 2019 | RTP Payload Format for Flexible Forward Error Correction (FEC) | Proposed standard | Flexible FEC |
| [6363](https://www.rfc-editor.org/rfc/rfc6363) | 2011 | Forward Error Correction (FEC) Framework | Proposed standard | FEC framework |
| [2733](https://www.rfc-editor.org/rfc/rfc2733) | 1999 | An RTP Payload Format for Generic Forward Error Correction | Replaced by [5109](https://www.rfc-editor.org/rfc/rfc5109) | XOR FEC, base of ST 2022-1 |
| [8888](https://www.rfc-editor.org/rfc/rfc8888) | 2021 | RTP Control Protocol (RTCP) Feedback for Congestion Control | Proposed standard | Congestion control feedback |
| [8083](https://www.rfc-editor.org/rfc/rfc8083) | 2017 | Multimedia Congestion Control: Circuit Breakers for Unicast RTP Sessions | Proposed standard | RTP circuit breakers |
| [8298](https://www.rfc-editor.org/rfc/rfc8298) | 2017 | Self-Clocked Rate Adaptation for Multimedia | Experimental | SCReAM congestion control |
| [8698](https://www.rfc-editor.org/rfc/rfc8698) | 2020 | Network-Assisted Dynamic Adaptation (NADA): A Unified Congestion Control Scheme for Real-Time Media | Experimental | NADA congestion control |
| [8836](https://www.rfc-editor.org/rfc/rfc8836) | 2021 | Congestion Control Requirements for Interactive Real-Time Media | Informational | Requirements for congestion control of media |
| [5506](https://www.rfc-editor.org/rfc/rfc5506) | 2009 | Support for Reduced-Size Real-Time Transport Control Protocol (RTCP): Opportunities and Consequences | Proposed standard | Reduced-size RTCP |
| [5725](https://www.rfc-editor.org/rfc/rfc5725) | 2010 | Post-Repair Loss RLE Report Block Type for RTP Control Protocol (RTCP) Extended Reports (XRs) | Proposed standard | Loss reports before and after repair |

## RTP: video payloads

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [6184](https://www.rfc-editor.org/rfc/rfc6184) | 2011 | RTP Payload Format for H.264 Video | Proposed standard | H.264 |
| [6190](https://www.rfc-editor.org/rfc/rfc6190) | 2011 | RTP Payload Format for Scalable Video Coding | Proposed standard | H.264 SVC |
| [7798](https://www.rfc-editor.org/rfc/rfc7798) | 2016 | RTP Payload Format for High Efficiency Video Coding (HEVC) | Proposed standard | H.265 |
| [9328](https://www.rfc-editor.org/rfc/rfc9328) | 2022 | RTP Payload Format for Versatile Video Coding (VVC) | Proposed standard | H.266 |
| [7741](https://www.rfc-editor.org/rfc/rfc7741) | 2016 | RTP Payload Format for VP8 Video | Proposed standard | VP8 |
| [9628](https://www.rfc-editor.org/rfc/rfc9628) | 2025 | RTP Payload Format for VP9 Video | Proposed standard | VP9 |
| [4175](https://www.rfc-editor.org/rfc/rfc4175) | 2005 | RTP Payload Format for Uncompressed Video | Proposed standard | Uncompressed video, base of ST 2110-20 |
| [9134](https://www.rfc-editor.org/rfc/rfc9134) | 2021 | RTP Payload Format for ISO/IEC 21122 (JPEG XS) | Proposed standard | JPEG XS |
| [2435](https://www.rfc-editor.org/rfc/rfc2435) | 1998 | RTP Payload Format for JPEG-compressed Video | Proposed standard | JPEG (motion JPEG cameras) |
| [5371](https://www.rfc-editor.org/rfc/rfc5371) | 2008 | RTP Payload Format for JPEG 2000 Video Streams | Proposed standard | JPEG 2000 |
| [8331](https://www.rfc-editor.org/rfc/rfc8331) | 2018 | RTP Payload for Society of Motion Picture and Television Engineers (SMPTE) ST 291-1 Ancillary Data | Proposed standard | Ancillary data, ST 2110-40 |
| [9828](https://www.rfc-editor.org/rfc/rfc9828) | 2025 | RTP Payload Format for JPEG 2000 Streaming with Sub-Codestream Latency | Proposed standard | JPEG 2000 with low latency (sub-codestream) |

## RTP: audio payloads

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [7587](https://www.rfc-editor.org/rfc/rfc7587) | 2015 | RTP Payload Format for the Opus Speech and Audio Codec | Proposed standard | Opus |
| [3190](https://www.rfc-editor.org/rfc/rfc3190) | 2002 | RTP Payload Format for 12-bit DAT Audio and 20- and 24-bit Linear Sampled Audio | Proposed standard | L16, L20, L24 for professional audio |
| [3640](https://www.rfc-editor.org/rfc/rfc3640) | 2003 | RTP Payload Format for Transport of MPEG-4 Elementary Streams | Proposed standard | AAC and other MPEG-4 streams |
| [6416](https://www.rfc-editor.org/rfc/rfc6416) | 2011 | RTP Payload Format for MPEG-4 Audio/Visual Streams | Proposed standard | AAC with LATM |
| [4867](https://www.rfc-editor.org/rfc/rfc4867) | 2007 | RTP Payload Format and File Storage Format for the Adaptive Multi-Rate (AMR) and Adaptive Multi-Rate Wideband (AMR-WB) Audio Codecs | Proposed standard | AMR, AMR-WB |
| [4184](https://www.rfc-editor.org/rfc/rfc4184) | 2005 | RTP Payload Format for AC-3 Audio | Proposed standard | AC-3 |
| [4598](https://www.rfc-editor.org/rfc/rfc4598) | 2006 | Real-time Transport Protocol (RTP) Payload Format for Enhanced AC-3 (E-AC-3) Audio | Proposed standard | Enhanced AC-3 |
| [5574](https://www.rfc-editor.org/rfc/rfc5574) | 2009 | RTP Payload Format for the Speex Codec | Proposed standard | Speex |
| [4733](https://www.rfc-editor.org/rfc/rfc4733) | 2006 | RTP Payload for DTMF Digits, Telephony Tones, and Telephony Signals | Proposed standard | Telephone events (DTMF) |
| [5577](https://www.rfc-editor.org/rfc/rfc5577) | 2009 | RTP Payload Format for ITU-T Recommendation G.722.1 | Proposed standard | G.722.1 |

## Security of media

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [3711](https://www.rfc-editor.org/rfc/rfc3711) | 2004 | The Secure Real-time Transport Protocol (SRTP) | Proposed standard | SRTP |
| [7714](https://www.rfc-editor.org/rfc/rfc7714) | 2015 | AES-GCM Authenticated Encryption in the Secure Real-time Transport Protocol (SRTP) | Proposed standard | AES-GCM for SRTP |
| [6188](https://www.rfc-editor.org/rfc/rfc6188) | 2011 | The Use of AES-192 and AES-256 in Secure RTP | Proposed standard | AES-192, AES-256 for SRTP |
| [4568](https://www.rfc-editor.org/rfc/rfc4568) | 2006 | Session Description Protocol (SDP) Security Descriptions for Media Streams | Proposed standard | Keys in the SDP (SDES) |
| [5763](https://www.rfc-editor.org/rfc/rfc5763) | 2010 | Framework for Establishing a Secure Real-time Transport Protocol (SRTP) Security Context Using Datagram Transport Layer Security (DTLS) | Proposed standard | DTLS-SRTP: fingerprints |
| [5764](https://www.rfc-editor.org/rfc/rfc5764) | 2010 | Datagram Transport Layer Security (DTLS) Extension to Establish Keys for the Secure Real-time Transport Protocol (SRTP) | Proposed standard | DTLS-SRTP: key export |
| [8870](https://www.rfc-editor.org/rfc/rfc8870) | 2021 | Encrypted Key Transport for DTLS and Secure RTP | Proposed standard | Encrypted key transport |
| [8871](https://www.rfc-editor.org/rfc/rfc8871) | 2021 | A Solution Framework for Private Media in Privacy-Enhanced RTP Conferencing (PERC) | Proposed standard | Private media in conferences: architecture |
| [9605](https://www.rfc-editor.org/rfc/rfc9605) | 2024 | Secure Frame (SFrame): Lightweight Authenticated Encryption for Real-Time Media | Proposed standard | SFrame: end-to-end encryption of frames |
| [6189](https://www.rfc-editor.org/rfc/rfc6189) | 2011 | ZRTP: Media Path Key Agreement for Unicast Secure RTP | Informational | ZRTP |
| [3830](https://www.rfc-editor.org/rfc/rfc3830) | 2004 | MIKEY: Multimedia Internet KEYing | Proposed standard | MIKEY |
| [7201](https://www.rfc-editor.org/rfc/rfc7201) | 2014 | Options for Securing RTP Sessions | Informational | Options to secure RTP sessions |
| [9147](https://www.rfc-editor.org/rfc/rfc9147) | 2022 | The Datagram Transport Layer Security (DTLS) Protocol Version 1.3 | Proposed standard | DTLS 1.3 |
| [6347](https://www.rfc-editor.org/rfc/rfc6347) | 2012 | Datagram Transport Layer Security Version 1.2 | Replaced by [9147](https://www.rfc-editor.org/rfc/rfc9147) | DTLS 1.2 |
| [8446](https://www.rfc-editor.org/rfc/rfc8446) | 2018 | The Transport Layer Security (TLS) Protocol Version 1.3 | Replaced by [9846](https://www.rfc-editor.org/rfc/rfc9846) | TLS 1.3 |

## Sessions: SDP, SIP, RTSP, SAP

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [8866](https://www.rfc-editor.org/rfc/rfc8866) | 2021 | SDP: Session Description Protocol | Proposed standard | SDP, current specification |
| [4566](https://www.rfc-editor.org/rfc/rfc4566) | 2006 | SDP: Session Description Protocol | Replaced by [8866](https://www.rfc-editor.org/rfc/rfc8866) | SDP, older specification, still cited everywhere |
| [3264](https://www.rfc-editor.org/rfc/rfc3264) | 2002 | An Offer/Answer Model with Session Description Protocol (SDP) | Proposed standard | Offer and answer |
| [8829](https://www.rfc-editor.org/rfc/rfc8829) | 2021 | JavaScript Session Establishment Protocol (JSEP) | Replaced by [9429](https://www.rfc-editor.org/rfc/rfc9429) | JSEP: SDP in JavaScript |
| [5888](https://www.rfc-editor.org/rfc/rfc5888) | 2010 | The Session Description Protocol (SDP) Grouping Framework | Proposed standard | Groups of media lines |
| [8851](https://www.rfc-editor.org/rfc/rfc8851) | 2021 | RTP Payload Format Restrictions | Proposed standard | `rid`: several encodings (simulcast) |
| [8853](https://www.rfc-editor.org/rfc/rfc8853) | 2021 | Using Simulcast in Session Description Protocol (SDP) and RTP Sessions | Proposed standard | Simulcast in SDP |
| [5576](https://www.rfc-editor.org/rfc/rfc5576) | 2009 | Source-Specific Media Attributes in the Session Description Protocol (SDP) | Proposed standard | SSRC attributes in SDP |
| [5939](https://www.rfc-editor.org/rfc/rfc5939) | 2010 | Session Description Protocol (SDP) Capability Negotiation | Proposed standard | Negotiation of capabilities |
| [7826](https://www.rfc-editor.org/rfc/rfc7826) | 2016 | Real-Time Streaming Protocol Version 2.0 | Proposed standard | RTSP 2.0 |
| [2326](https://www.rfc-editor.org/rfc/rfc2326) | 1998 | Real Time Streaming Protocol (RTSP) | Replaced by [7826](https://www.rfc-editor.org/rfc/rfc7826) | RTSP 1.0, used by almost all cameras |
| [3261](https://www.rfc-editor.org/rfc/rfc3261) | 2002 | SIP: Session Initiation Protocol | Proposed standard | SIP |
| [3581](https://www.rfc-editor.org/rfc/rfc3581) | 2003 | An Extension to the Session Initiation Protocol (SIP) for Symmetric Response Routing | Proposed standard | SIP through NAT (`rport`) |
| [5626](https://www.rfc-editor.org/rfc/rfc5626) | 2009 | Managing Client-Initiated Connections in the Session Initiation Protocol (SIP) | Proposed standard | SIP connections kept open |
| [7118](https://www.rfc-editor.org/rfc/rfc7118) | 2014 | The WebSocket Protocol as a Transport for the Session Initiation Protocol (SIP) | Proposed standard | SIP over WebSocket |
| [3515](https://www.rfc-editor.org/rfc/rfc3515) | 2003 | The Session Initiation Protocol (SIP) Refer Method | Proposed standard | SIP REFER, call transfer |
| [2974](https://www.rfc-editor.org/rfc/rfc2974) | 2000 | Session Announcement Protocol | Experimental | SAP announcements |
| [6716](https://www.rfc-editor.org/rfc/rfc6716) | 2012 | Definition of the Opus Audio Codec | Proposed standard | Opus codec |
| [7845](https://www.rfc-editor.org/rfc/rfc7845) | 2016 | Ogg Encapsulation for the Opus Audio Codec | Proposed standard | Opus in Ogg |
| [9639](https://www.rfc-editor.org/rfc/rfc9639) | 2024 | Free Lossless Audio Codec (FLAC) | Proposed standard | FLAC format |
| [9559](https://www.rfc-editor.org/rfc/rfc9559) | 2024 | Matroska Media Container Format Specification | Proposed standard | Matroska container |
| [9043](https://www.rfc-editor.org/rfc/rfc9043) | 2021 | FFV1 Video Coding Format Versions 0, 1, and 3 | Informational | FFV1 codec |
| [6386](https://www.rfc-editor.org/rfc/rfc6386) | 2011 | VP8 Data Format and Decoding Guide | Informational | VP8 codec |

## NAT traversal and WebRTC

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [8489](https://www.rfc-editor.org/rfc/rfc8489) | 2020 | Session Traversal Utilities for NAT (STUN) | Proposed standard | STUN, current specification |
| [8656](https://www.rfc-editor.org/rfc/rfc8656) | 2020 | Traversal Using Relays around NAT (TURN): Relay Extensions to Session Traversal Utilities for NAT (STUN) | Proposed standard | TURN, current specification |
| [8445](https://www.rfc-editor.org/rfc/rfc8445) | 2018 | Interactive Connectivity Establishment (ICE): A Protocol for Network Address Translator (NAT) Traversal | Proposed standard | ICE |
| [8838](https://www.rfc-editor.org/rfc/rfc8838) | 2021 | Trickle ICE: Incremental Provisioning of Candidates for the Interactive Connectivity Establishment (ICE) Protocol | Proposed standard | Trickle ICE |
| [8863](https://www.rfc-editor.org/rfc/rfc8863) | 2021 | Interactive Connectivity Establishment Patiently Awaiting Connectivity (ICE PAC) | Proposed standard | ICE: patience before failure |
| [7675](https://www.rfc-editor.org/rfc/rfc7675) | 2015 | Session Traversal Utilities for NAT (STUN) Usage for Consent Freshness | Proposed standard | Consent to receive |
| [4787](https://www.rfc-editor.org/rfc/rfc4787) | 2007 | Network Address Translation (NAT) Behavioral Requirements for Unicast UDP | Best current practice | Behavior of NAT for UDP |
| [5780](https://www.rfc-editor.org/rfc/rfc5780) | 2010 | NAT Behavior Discovery Using Session Traversal Utilities for NAT (STUN) | Experimental | Discovery of the NAT behavior |
| [8825](https://www.rfc-editor.org/rfc/rfc8825) | 2021 | Overview: Real-Time Protocols for Browser-Based Applications | Proposed standard | WebRTC overview |
| [8826](https://www.rfc-editor.org/rfc/rfc8826) | 2021 | Security Considerations for WebRTC | Proposed standard | WebRTC security considerations |
| [8827](https://www.rfc-editor.org/rfc/rfc8827) | 2021 | WebRTC Security Architecture | Proposed standard | WebRTC security architecture |
| [8834](https://www.rfc-editor.org/rfc/rfc8834) | 2021 | Media Transport and Use of RTP in WebRTC | Proposed standard | RTP in WebRTC |
| [8835](https://www.rfc-editor.org/rfc/rfc8835) | 2021 | Transports for WebRTC | Proposed standard | Transports in WebRTC |
| [7874](https://www.rfc-editor.org/rfc/rfc7874) | 2016 | WebRTC Audio Codec and Processing Requirements | Proposed standard | Audio codecs of WebRTC |
| [7742](https://www.rfc-editor.org/rfc/rfc7742) | 2016 | WebRTC Video Processing and Codec Requirements | Proposed standard | Video codecs of WebRTC |
| [8854](https://www.rfc-editor.org/rfc/rfc8854) | 2021 | WebRTC Forward Error Correction Requirements | Proposed standard | FEC in WebRTC |
| [8831](https://www.rfc-editor.org/rfc/rfc8831) | 2021 | WebRTC Data Channels | Proposed standard | Data channels |
| [8832](https://www.rfc-editor.org/rfc/rfc8832) | 2021 | WebRTC Data Channel Establishment Protocol | Proposed standard | Protocol to open data channels |
| [9725](https://www.rfc-editor.org/rfc/rfc9725) | 2025 | WebRTC-HTTP Ingestion Protocol (WHIP) | Proposed standard | WHIP |
| [8828](https://www.rfc-editor.org/rfc/rfc8828) | 2021 | WebRTC IP Address Handling Requirements | Proposed standard | IP address handling and privacy |

## QUIC and HTTP

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [9000](https://www.rfc-editor.org/rfc/rfc9000) | 2021 | QUIC: A UDP-Based Multiplexed and Secure Transport | Proposed standard | QUIC transport |
| [9001](https://www.rfc-editor.org/rfc/rfc9001) | 2021 | Using TLS to Secure QUIC | Proposed standard | TLS in QUIC |
| [9002](https://www.rfc-editor.org/rfc/rfc9002) | 2021 | QUIC Loss Detection and Congestion Control | Proposed standard | Loss detection and congestion control of QUIC |
| [9221](https://www.rfc-editor.org/rfc/rfc9221) | 2022 | An Unreliable Datagram Extension to QUIC | Proposed standard | QUIC datagrams |
| [9369](https://www.rfc-editor.org/rfc/rfc9369) | 2023 | QUIC Version 2 | Proposed standard | QUIC version 2 |
| [9287](https://www.rfc-editor.org/rfc/rfc9287) | 2022 | Greasing the QUIC Bit | Proposed standard | Greasing the QUIC bit |
| [9297](https://www.rfc-editor.org/rfc/rfc9297) | 2022 | HTTP Datagrams and the Capsule Protocol | Proposed standard | HTTP datagrams, capsules |
| [9220](https://www.rfc-editor.org/rfc/rfc9220) | 2022 | Bootstrapping WebSockets with HTTP/3 | Proposed standard | WebSocket over HTTP/3, extended CONNECT |
| [8441](https://www.rfc-editor.org/rfc/rfc8441) | 2018 | Bootstrapping WebSockets with HTTP/2 | Proposed standard | Extended CONNECT for HTTP/2 |
| [9114](https://www.rfc-editor.org/rfc/rfc9114) | 2022 | HTTP/3 | Proposed standard | HTTP/3 |
| [9204](https://www.rfc-editor.org/rfc/rfc9204) | 2022 | QPACK: Field Compression for HTTP/3 | Proposed standard | QPACK |
| [9113](https://www.rfc-editor.org/rfc/rfc9113) | 2022 | HTTP/2 | Proposed standard | HTTP/2 |
| [9112](https://www.rfc-editor.org/rfc/rfc9112) | 2022 | HTTP/1.1 | Internet standard | HTTP/1.1, chunked transfer |
| [9110](https://www.rfc-editor.org/rfc/rfc9110) | 2022 | HTTP Semantics | Internet standard | HTTP semantics, ranges |
| [9111](https://www.rfc-editor.org/rfc/rfc9111) | 2022 | HTTP Caching | Internet standard | HTTP caching |
| [9218](https://www.rfc-editor.org/rfc/rfc9218) | 2022 | Extensible Prioritization Scheme for HTTP | Proposed standard | Priorities |
| [6455](https://www.rfc-editor.org/rfc/rfc6455) | 2011 | The WebSocket Protocol | Proposed standard | WebSocket |
| [5861](https://www.rfc-editor.org/rfc/rfc5861) | 2010 | HTTP Cache-Control Extensions for Stale Content | Informational | `stale-while-revalidate` in caches |
| [8246](https://www.rfc-editor.org/rfc/rfc8246) | 2017 | HTTP Immutable Responses | Proposed standard | `immutable` in caches |
| [8673](https://www.rfc-editor.org/rfc/rfc8673) | 2019 | HTTP Random Access and Live Content | Experimental | Ranges of growing files |
| [9211](https://www.rfc-editor.org/rfc/rfc9211) | 2022 | The Cache-Status HTTP Response Header Field | Proposed standard | `Cache-Status` header |

## Adaptive streaming and formats

| RFC | Year | Title | State | Use |
|---|---|---|---|---|
| [8216](https://www.rfc-editor.org/rfc/rfc8216) | 2017 | HTTP Live Streaming | Informational | HLS; the current text is the draft 8216bis |
| [6381](https://www.rfc-editor.org/rfc/rfc6381) | 2011 | The 'Codecs' and 'Profiles' Parameters for "Bucket" Media Types | Proposed standard | `codecs=` parameter |
| [4337](https://www.rfc-editor.org/rfc/rfc4337) | 2006 | MIME Type Registration for MPEG-4 | Proposed standard | MIME types of MP4 |
| [3339](https://www.rfc-editor.org/rfc/rfc3339) | 2002 | Date and Time on the Internet: Timestamps | Proposed standard | Dates in ISO 8601 form |
| [6797](https://www.rfc-editor.org/rfc/rfc6797) | 2012 | HTTP Strict Transport Security (HSTS) | Proposed standard | HTTPS only (HSTS) |
| [9317](https://www.rfc-editor.org/rfc/rfc9317) | 2022 | Operational Considerations for Streaming Media | Informational | Overview of the operation of video streaming |

## Internet-Drafts

A draft is not a standard and changes. State in December 2026.

| Draft | Subject | State |
|---|---|---|
| [draft-ietf-moq-transport](https://datatracker.ietf.org/doc/draft-ietf-moq-transport/) | Media over QUIC Transport | Version 23, working group |
| [draft-ietf-wish-whep](https://datatracker.ietf.org/doc/draft-ietf-wish-whep/) | WHEP | Version 5, evaluation by the area director |
| [draft-pantos-hls-rfc8216bis](https://datatracker.ietf.org/doc/draft-pantos-hls-rfc8216bis/) | HLS, second edition, with low latency | The reference that Apple maintains |
| [draft-sharabayko-srt](https://datatracker.ietf.org/doc/draft-sharabayko-srt/) | SRT | Expired; still the best description |
| [draft-ietf-avtcore-rtp-over-quic](https://datatracker.ietf.org/doc/draft-ietf-avtcore-rtp-over-quic/) | RTP over QUIC | Version 14, expired |
| [draft-ietf-avtcore-rtp-jpegxs-3ed](https://datatracker.ietf.org/doc/draft-ietf-avtcore-rtp-jpegxs-3ed/) | JPEG XS, third edition | Will replace RFC 9134 |
| [draft-ietf-webtrans-http3](https://datatracker.ietf.org/doc/draft-ietf-webtrans-http3/) | WebTransport over HTTP/3 | Working group |

## Standards that are not RFCs

| Standard | Where |
|---|---|
| SMPTE ST 2110, ST 2022, ST 2059 | [smpte.org](https://www.smpte.org/standards/st2110) |
| AES67 | [aes.org](https://www.aes.org/standards/) |
| RIST: VSF TR-06-1, TR-06-2, TR-06-3 | [vsf.tv](https://vsf.tv/) |
| NMOS: IS-04, IS-05, and others | [specs.amwa.tv](https://specs.amwa.tv/nmos/) |
| MPEG-TS: ITU-T H.222.0 | [itu.int](https://www.itu.int/rec/T-REC-H.222.0) |
| H.264, H.265, H.266 | [itu.int](https://www.itu.int/rec/T-REC-H.264) |
| AV1, AV1 in RTP | [aomedia.org](https://aomedia.org/specifications/av1/) |
| DASH-IF guidelines | [dashif.org](https://dashif.org/guidelines/) |
| WebRTC, WebCodecs, WebTransport APIs | [w3.org](https://www.w3.org/TR/webrtc/) |
| TSN: IEEE 802.1AS, 802.1Qbv, IEEE 1722 | [1.ieee802.org](https://1.ieee802.org/tsn/) |
