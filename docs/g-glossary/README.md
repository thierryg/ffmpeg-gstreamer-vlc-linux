# Glossary

267 terms. The index gives the pages where they are used.


### A

| Term | Definition |
|---|---|
| **AAC** | Advanced Audio Coding, a family of lossy audio codecs (LC, HE, xHE); a block has 1024 samples. |
| **ABR** | Adaptive bitrate; the player selects a version of the stream according to the network. Also "average bitrate" in encoders. |
| **ACL** | Access control list; rights added to a file for named users. systemd-logind uses it to give devices to the user of the seat. |
| **ACPI** | Tables of the PC firmware that describe the devices which cannot be discovered on a bus. |
| **AEC** | acoustic echo cancellation; removes from the microphone signal the sound played by the loudspeaker. |
| **AES67** | Common subset of audio-over-IP systems: L16 or L24 in RTP, PTP clock, 1 ms packets |
| **AGC** | automatic gain control; keeps the level of the voice constant. |
| **Aggregator** | a GStreamer element with several inputs and its own output thread, such as a mixer or a multiplexer |
| **ALSA** | Advanced Linux Sound Architecture, the sound subsystem of the kernel and its library alsa-lib. |
| **Alternate setting** | Variant of a USB interface with other endpoints, usually another bandwidth. Alternate 0 is the idle state. |
| **Annex B** | Packaging of H.264 or HEVC with start codes, used in MPEG-TS and raw streams. |
| **ARQ** | Automatic repeat request. The receiver asks for the missing packets; with a deadline in SRT and RIST |
| **Atomic rename** | Replacement of a name in one step: another program sees the old file or the complete new file, never a partial one |
| **Autoplugging** | the automatic choice of elements by class, caps, and rank |
| **AV1** | Royalty-free video codec of the Alliance for Open Media, published in 2018. |
| **AVB** | Audio Video Bridging. Reservation and shaping in switches; the first application of TSN |
| **AVTP** | Audio Video Transport Protocol, IEEE 1722. Media directly in Ethernet frames |

### B

| Term | Definition |
|---|---|
| **Backoff** | Waiting time that grows after each failed attempt. |
| **Back pressure** | A slow consumer makes the producer wait, through a full pipe or a full queue, instead of filling the memory |
| **BAR** | Base Address Register; a memory window through which the CPU reaches a PCI device. |
| **B-frame** | Picture predicted from the past and from the future; it improves compression and adds latency. |
| **Bin** | a GStreamer element that contains other elements |
| **Binding** | Library that makes a C API usable from another language. |
| **Bit depth** | Number of bits per sample: 8, 10, or 12 for video; 16 or 24 for audio. |
| **Bit-exact** | said of a decoder whose output is identical, bit by bit, to the output defined by the standard. |
| **Bitstream filter** | Operation on compressed packets without decoding. |
| **bpftrace** | Language and tool that compile short tracing programs to eBPF. |
| **Bus** | the queue that carries messages from the streaming threads to the application |
| **Bufferbloat** | Excessive delay caused by very large network queues that fill. |

### C

| Term | Definition |
|---|---|
| **CABAC** | Arithmetic entropy coding of H.264 and HEVC; difficult to parallelize. |
| **Candidate** | transport address that ICE can use: host, server reflexive, peer reflexive, or relay. |
| **Caps** | the description of a media format on a pad: media type, memory features, and fields |
| **Capability (VLC)** | Type of service that a VLC module offers, such as "video decoder". The core tries the modules by decreasing score. |
| **Capped CRF** | constant quality with a maximum bitrate and a buffer size. |
| **Caps filter** | an element that lets only one format pass, without converting it |
| **CBR** | Constant bitrate. |
| **CENC** | Common Encryption. Standard encryption of the samples of an MP4 file, shared by several DRM systems. |
| **cgo** | Mechanism of the Go compiler to call C code. |
| **Chroma subsampling** | Storage of the color with fewer samples than the brightness: 4:2:2, 4:2:0. |
| **Clock drift** | Slow difference between two clocks that have the same nominal frequency. |
| **Clock offset** | Difference between two clocks at the same moment. Four time stamps estimate it, with an error of half of the path asymmetry. |
| **CMA** | Contiguous Memory Allocator; reserved physical memory for devices that cannot use scattered pages. |
| **CMAF** | Common Media Application Format, fragmented MP4 shared by HLS and DASH. |
| **CMAX** | Largest burst that a ST 2110-21 sender may create in the network |
| **Codec** | Coder and decoder; the method that compresses a stream. |
| **Coherency** | property of a system where the CPU caches and the devices see the same data without explicit operations. |
| **Concealment** | replacement of lost audio or video by an estimate made by the decoder. |
| **Configuration space** | In ALSA, the set of all parameter combinations that a PCM accepts. |
| **Connector** | In DRM, a physical output such as HDMI, DisplayPort, or eDP. |
| **Container** | File or transport format that carries several streams with their time stamps. |
| **Continuity counter** | 4-bit number in each MPEG-TS packet that shows losses. |
| **Correlation identifier** | Value repeated in all messages of one task, across processes and libraries. |
| **CRF** | Constant rate factor, a rate control that aims at a constant visual quality. |

### D

| Term | Definition |
|---|---|
| **Dante** | Proprietary audio network of Audinate |
| **debugfs** | Virtual file system for kernel developers, mounted on /sys/kernel/debug, without a stable format. |
| **Device Tree** | Data structure given by the boot loader that describes the hardware of an embedded board. |
| **Dither** | Noise added before a reduction of the bit depth, to avoid distortion or banding. |
| **DMA-BUF** | kernel object that represents memory shared between devices, seen by processes as a file descriptor. |
| **Drain** | send an end-of-stream signal to a codec or graph and take the frames that it still holds. |
| **DRM** | Direct Rendering Manager, the graphics subsystem of the kernel. Also digital rights management. |
| **DRM PRIME** | conversion between GEM handles and DMA-BUF file descriptors. |
| **DSCP** | Differentiated Services Code Point. Priority mark in the IP header. |
| **DTLS** | TLS for datagrams. WebRTC uses it to agree on the SRTP keys. |
| **DTS** | Decoding time stamp. Also the name of an audio codec family. |
| **DTX** | discontinuous transmission; no packets are sent during silence. |
| **Dynamic Debug** | Kernel facility that activates debug messages of a driver at run time. |

### E

| Term | Definition |
|---|---|
| **eBPF** | Verified programs that run in the kernel, attached to probes; used for tracing with low overhead. |
| **EDID** | Block of data in which a screen describes its modes, colors, and audio formats. |
| **ELD** | EDID-Like Data; the audio part of the EDID, given by the graphics driver to the audio driver. |
| **Element** | the basic processing unit of a GStreamer pipeline |
| **Elementary stream** | One coded stream without container. |
| **Element factory** | the registry entry that describes an element and creates it |
| **Entity** | In the Media Controller, one block of the hardware graph: sensor, scaler, ISP, or DMA engine. |
| **Entry point** | in VA-API, an operation available for a profile, such as VLD (decode) or EncSlice (encode). |
| **ES (elementary stream)** | One audio, video, or subtitle stream after the demultiplexer. |
| **Exit status** | Number that a process returns when it ends; 0 means success |
| **Extended sequence number** | The 16-bit sequence number of RTP with the number of wraps in the upper 16 bits. |
| **Extradata** | codec configuration, such as SPS and PPS, stored outside the packets. |

### F

| Term | Definition |
|---|---|
| **fdinfo** | text in /proc/PID/fdinfo where DRM drivers publish the engine time and the memory of each client. |
| **FEC** | Forward error correction. Redundant packets that repair losses without a new transmission. |
| **Fence** | object signaled when a piece of hardware work is finished. |
| **FFI (Foreign Function Interface)** | Mechanism of a language to call functions of a C library. |
| **FIFO (named pipe)** | Pipe with a name in the file system. An open blocks until the other side is open. |
| **Filter graph** | network of filters connected by links, with negotiated formats. |
| **FIR** | full intra request; RTCP message that asks for a key frame. |
| **Fixed-function** | circuit that performs one task, such as HEVC decoding, and cannot be programmed for another one. |
| **FourCC** | Code of four characters that names a codec or a pixel format. |
| **Frames context** | pool of GPU surfaces with one size and one format (AVHWFramesContext). |
| **ftrace** | Tracer built into the Linux kernel, controlled through tracefs. |

### G

| Term | Definition |
|---|---|
| **GBM** | Generic Buffer Management, library that allocates buffers for rendering and display. |
| **GCC** | Google Congestion Control; bitrate estimation from the delay trend and the loss. |
| **GEM** | Graphics Execution Manager, the buffer manager of DRM drivers. |
| **Ghost pad** | a pad on the border of a bin that represents a pad of an element inside it |
| **Glass-to-glass latency** | Time from the light in front of the camera to the light of the screen. |
| **GObject introspection** | Machine-readable description of GLib-based libraries, used to generate bindings. |
| **GOP** | Group of pictures, from one key frame to the next. |
| **gPTP** | PTP profile of AVB and TSN, IEEE 802.1AS |
| **Grandmaster** | Clock that all other PTP clocks follow |

### H

| Term | Definition |
|---|---|
| **Hardware device context** | open connection to a GPU or codec device (AVHWDeviceContext). |
| **HDR** | High dynamic range; needs a PQ or HLG transfer function and usually 10 bits. |
| **Head-of-line blocking** | Delay of correct data because earlier data is missing. |
| **HFP and A2DP** | Bluetooth profiles: hands-free with a microphone, and high-quality playback without one. |
| **Hotplug** | Insertion or removal of a device while the system runs. |
| **HuC** | firmware of Intel GPUs, required by the rate control of the low-power encoders. |

### I

| Term | Definition |
|---|---|
| **ICE** | Method that tests all possible paths between two peers and selects one. |
| **IDR** | Key frame after which no picture refers to the past before it. |
| **IGMP** | Protocol with which a host joins an IPv4 multicast group. |
| **Intra refresh** | Replacement of key frames by a column of intra blocks that moves across the picture. |
| **Introspection (GObject)** | Description of a C library that lets a language build its binding at run time |
| **IOMMU** | unit that translates and checks the addresses used by devices. |
| **IPA** | Image Processing Algorithm module of libcamera: exposure, white balance, focus. |
| **Isochronous transfer** | USB transfer with reserved bandwidth and without retransmission, used by microphones and webcams. |

### J

| Term | Definition |
|---|---|
| **Jitter** | Variation of the delay between packets or frames. |
| **Jitter buffer** | Buffer that delays packets by a chosen time to hide jitter and reordering. |
| **JPEG XS** | Codec with a latency of some lines and a ratio of about 10 |

### K

| Term | Definition |
|---|---|
| **Key frame** | Picture that can be decoded alone. |
| **kprobe** | Dynamic probe on almost any kernel function; it depends on the kernel version. |

### L

| Term | Definition |
|---|---|
| **Ladder** | Set of resolutions and bit rates of an adaptive stream. |
| **LADSPA** | simple standard for Linux audio effect plug-ins. |
| **Latency** | Time between an event and its restitution. |
| **Level** | Limit of size, rate, and bitrate in a codec standard. |
| **libcamera** | User-space library for complex cameras and their image algorithms. |
| **LibVLC** | C library with the VLC engine, for applications. |
| **Linesize** | number of bytes between two rows of a picture in memory; also called stride or pitch. |
| **Live edge** | Most recent media that a player can request. |
| **LL-DASH** | Low-latency DASH. CMAF chunks are transferred while the segment is produced. |
| **LL-HLS** | Low-Latency HLS. Partial segments, preload hints, and blocking playlist requests. |
| **Loopback decoder** | decoder of ffmpeg that receives the packets of one of its own encoders. |
| **LUFS** | Loudness units relative to full scale, the unit of perceived loudness. |
| **LV2** | extensible successor of LADSPA, with MIDI, state, and user interfaces. |

### M

| Term | Definition |
|---|---|
| **M2M** | memory-to-memory; V4L2 device that reads from memory and writes to memory, such as a codec or a scaler. |
| **Macroblock** | Square block of 16 x 16 pixels, the unit of H.264; larger units in later codecs are the CTU and the superblock. |
| **Marshaling** | Conversion of the arguments and results between two languages, sometimes with a copy of each byte |
| **MCU** | multipoint control unit; server that decodes, mixes, and encodes the streams of a conference. |
| **Media Controller** | Kernel interface that shows a camera or codec as a graph of entities. |
| **memfd** | Anonymous file in memory, created with memfd_create() and shared through its descriptor. |
| **modalias** | String with the identifiers of a device, used to find the right kernel module. |
| **Modifier** | 64-bit number that describes the tiling and compression of a DRM buffer. |
| **Monotonic clock** | Clock that never jumps; the reference to compare kernel and application events. |
| **MoQ** | Media over QUIC. Publish and subscribe protocol with relays, in development at the IETF |
| **Motion vector** | Displacement of a block between two pictures. |
| **MPD** | Media Presentation Description. The XML manifest of DASH. |
| **MPRIS** | D-Bus interface used by Linux desktops to control media players. |
| **MRL** | Media resource locator; the URL-like syntax of VLC for a source. |
| **MTU** | Largest packet that a link carries, 1500 bytes on Ethernet. |
| **Multiplexer (muxer)** | Component that joins streams in a container; the demultiplexer (demuxer) separates them. |

### N

| Term | Definition |
|---|---|
| **NACK** | Message that lists missing packets. |
| **NDI** | Proprietary system for video on local networks, by Vizrt |
| **NMOS** | Open specifications of the AMWA for discovery and connection of studio devices (IS-04, IS-05) |
| **Node-API** | Stable C interface for native addons of Node.js. |
| **Null sink** | virtual audio output without hardware, whose monitor can be recorded. |
| **NUT** | Simple container of FFmpeg that can carry any stream through a pipe. |
| **NV12** | 4:2:0 format with one luma plane and one interleaved chroma plane. |
| **NVDEC** | decoding engine of NVIDIA GPUs. |
| **NVENC** | encoding engine of NVIDIA GPUs. |

### O

| Term | Definition |
|---|---|
| **Offer and answer** | SDP negotiation where one side proposes and the other keeps a subset. |

### P

| Term | Definition |
|---|---|
| **Pacer** | component that spreads the packets of a frame over time. |
| **Pacing** | Regular spacing of packets instead of bursts. |
| **Pad** | a connection point of an element, source or sink |
| **Pad probe** | a callback that observes, changes, drops, or blocks what crosses a pad |
| **Passthrough** | the mode in which a transform element does not touch the data |
| **Peak RSS** | Largest quantity of physical memory used by a process, ru_maxrss in getrusage() and wait4(). |
| **Percentile** | Value below which a given part of the measurements is found. p99 = 99 % are lower. |
| **Pgroup** | Smallest group of pixels that ends on a byte limit in RFC 4175; 2 pixels in 5 bytes for 10-bit 4:2:2 |
| **Pipeline handler** | Part of libcamera that knows how to configure one camera platform. |
| **PipeWire** | Service that routes audio and video between applications and devices. |
| **Pixel format** | Subsampling, depth, planes, and order of the bytes of a picture. |
| **PLI** | Picture Loss Indication. RTCP message that requests a key frame. |
| **Portal** | D-Bus service that gives a sandboxed or Wayland program access to the screen, camera, or files, with the consent of the user. |
| **Preroll** | the first buffer that a sink receives and keeps before the playback starts |
| **Priming samples** | Extra samples at the start of an encoded audio stream, removed by the player. |
| **Probe (driver)** | Function of a driver that initializes a device after the match; a failure leaves the device without node. |
| **Profile** | Set of coding tools that a decoder must support. |
| **PR-SCTP** | Partial reliability of SCTP: a message is abandoned after a time or a number of attempts |
| **PSNR** | Peak signal-to-noise ratio, a mathematical quality metric in dB. |
| **PTP** | Precision Time Protocol, IEEE 1588. Clock synchronization below one microsecond with hardware support |
| **PTS** | Presentation time stamp. |

### Q

| Term | Definition |
|---|---|
| **QP** | Quantizer parameter; a high value removes more details. |
| **QUIC** | Encrypted transport over UDP with independent streams. |
| **Quick Sync** | name of the codec engines of Intel GPUs, used through VPL or VA-API. |

### R

| Term | Definition |
|---|---|
| **RAII** | C++ rule that ties a resource to the lifetime of an object: the destructor closes the file or releases the buffer |
| **Rank** | the priority of an element for autoplugging |
| **Registry** | List of the global objects of a PipeWire server; it announces additions and removals. |
| **Remux** | Change of container without a new encoding. |
| **Render node** | device file /dev/dri/renderD* that gives access to computing and codecs without display rights. |
| **Request pad** | a pad created when the application asks for it, for example on a tee |
| **Residual** | Difference between a block and its prediction. |
| **Ring buffer** | Fixed-size circular memory; new messages overwrite the oldest. |
| **RIST** | Reliable Internet Stream Transport. ARQ based on RTP, specified by the VSF |
| **ROC** | Rollover counter. Number of overflows of the RTP sequence number in SRTP; never transmitted |
| **Route** | Physical path inside an audio profile, such as the internal microphone or the headset jack. In the Media Controller, a stream inside an entity. |
| **RTT** | Round-trip time. |
| **RTX** | retransmission stream of RTP, used after a NACK. |
| **Running time** | the time spent in the PLAYING state; the common time line of a pipeline |

### S

| Term | Definition |
|---|---|
| **Scheduling latency** | Time between the wake-up of a thread and its execution on a CPU. |
| **SCM_RIGHTS** | Message type of Unix sockets that transfers open file descriptors to another process. |
| **SCTE-35** | Messages that mark advertisement positions in a stream. |
| **SDES** | Exchange of SRTP keys in the SDP, in clear text for the signaling servers |
| **SDP** | Session Description Protocol; text that lists the media, codecs, addresses, and keys of a session. |
| **Seal** | Permanent restriction on a memfd, for example "the size cannot decrease" (F_SEAL_SHRINK). |
| **Segment** | the event that relates the time stamps of a stream to the running time and the stream time |
| **SegmentTimeline** | List of the durations of DASH segments, with repetitions, from which the player builds the addresses. |
| **SFC** | Scaler and Format Converter, unit attached to the codec engines of Intel GPUs. |
| **SFrame** | end-to-end encryption of complete media frames, inside SRTP. |
| **SFU** | selective forwarding unit; server that forwards packets without decoding them. |
| **Shim** | Small C library with a simple interface that hides a complex one from another language. |
| **Side data** | additional information attached to a stream, packet, or frame. |
| **Simulcast** | the sender encodes the same picture several times with different sizes. |
| **SIP** | Session Initiation Protocol; signaling of Internet telephony. |
| **SO_TXTIME** | Linux socket option that gives the transmission time of each packet |
| **Software fallback** | silent decoding by the CPU when the hardware refuses a stream. |
| **SPA POD** | Self-describing binary value of PipeWire, used for formats and parameters. |
| **SPS, PPS** | Parameter sets of H.264 and HEVC, needed before the first picture. |
| **SRT** | Secure Reliable Transport; UDP protocol with retransmission in a fixed latency window and AES encryption. |
| **SSIM** | Structural similarity, a quality metric between 0 and 1. |
| **SSRC** | Number that identifies a source in RTP. |
| **ST 2022-7** | The same RTP packets on two paths; the receiver takes the first copy |
| **ST 2110** | SMPTE standards for uncompressed video, audio, and data in separate RTP streams |
| **Stateful codec** | codec whose firmware parses the stream and keeps the reference pictures. |
| **Stateless codec** | codec whose driver receives parsed parameters with each picture; the application keeps the state. |
| **Sticky event** | an event that a pad stores and sends again to a peer linked later |
| **Streaming thread** | a thread of the pipeline that pushes buffers through the elements |
| **Stream output (VLC)** | Chain of modules given to --sout that converts and sends a stream. |
| **Stream specifier** | suffix such as :v:0 that selects the streams an option applies to. |
| **Stride** | Distance in bytes between two rows of a picture in memory; also linesize, pitch, bytesperline. |
| **Structured log** | Log made of records with named fields, usually one JSON object on each line. |
| **STUN** | Protocol with which a host discovers its public address. |
| **Subdevice** | In ALSA, one of the streams that a PCM device accepts at the same time. In V4L2, a block of the camera with its own node. |
| **SVC** | scalable video coding; one stream made of layers that can be removed. |

### T

| Term | Definition |
|---|---|
| **taprio** | Linux queueing discipline with a cyclic schedule, 802.1Qbv |
| **Tiling** | storage of pixels by small blocks, to make access to neighboring pixels faster. |
| **Time base** | Unit of a time stamp, written as a fraction of a second. |
| **Timeline editing** | activation of a filter during a period with the option enable. |
| **Tone mapping** | Reduction of the brightness range of an HDR picture for an SDR screen. |
| **Tracepoint** | Static event in the kernel source, more stable than a kprobe. |
| **Tracer** | a hook in the GStreamer core that measures a pipeline without changing it |
| **Transcoding** | Decoding and encoding again. |
| **Transit time** | In RTP, arrival time minus time stamp, in units of the media clock. Only its variation has a meaning. |
| **TSN** | Time-Sensitive Networking. IEEE 802.1 standards that guarantee time and bandwidth |
| **TURN** | Relay server for WebRTC peers that have no direct path. |
| **TWCC** | Transport-wide congestion control. Feedback with the arrival time of each packet. |

### U

| Term | Definition |
|---|---|
| **UAC** | USB Audio Class, the standard for USB microphones, headsets, and sound cards. |
| **UCM** | Use Case Manager; ALSA files that describe the profiles of complex sound cards. |
| **udev** | Service that receives the device events of the kernel, sets names and permissions, and informs the applications. |
| **udmabuf** | driver that turns the pages of a memfd into a DMA-BUF. |
| **uevent** | Message of the kernel about the creation, change, or removal of a device. |
| **Uprobe** | Dynamic probe on a function of a program or library in user space. |
| **USDT** | Static probe placed in the source of a user-space program. |
| **UVC** | USB Video Class, the standard for webcams. |

### V

| Term | Definition |
|---|---|
| **V4L2** | Video4Linux2, the kernel interface of cameras, capture cards, and SoC codecs. |
| **VBV** | Video buffering verifier, the model of the decoder buffer that limits bitrate peaks. |
| **VCN** | Video Core Next, codec block of recent AMD GPUs. |
| **VFR** | Variable frame rate. |
| **VLM** | VideoLAN Manager; scheduler of broadcasts in VLC 3, removed in VLC 4. |
| **VMAF** | Video quality metric of Netflix, trained on human scores, from 0 to 100. |
| **vout, aout** | Video output and audio output of VLC. |
| **VRXFULL** | Size of the virtual receiver buffer in ST 2110-21, in packets |

### W

| Term | Definition |
|---|---|
| **Warm-up run** | Execution that fills the caches before a benchmark and is not counted. |
| **Watchdog** | Periodic check that detects a stream which has stopped without an error. |
| **WebTransport** | Browser API and protocol for streams and datagrams over HTTP/3 |
| **WHEP** | WebRTC-HTTP Egress Protocol. Playback with one HTTP request; a draft in 2026. |
| **WHIP** | WebRTC-HTTP Ingestion Protocol (RFC 9725). Publication with one HTTP request. |
| **WirePlumber** | Session manager of PipeWire; it decides the links and the default devices. |

### X

| Term | Definition |
|---|---|
| **Xrun** | Underrun or overrun: the audio thread missed the deadline of the buffer. |

### Y

| Term | Definition |
|---|---|
| **Y4M** | Raw video format with a text header; carries the size and the frame rate. |
| **YCbCr** | Color representation with one luma and two chroma components; often called YUV. |

### Z

| Term | Definition |
|---|---|
| **Zero-copy** | processing in which the CPU never copies the pixels. |
