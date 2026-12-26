# The Linux Multimedia Encyclopedia

A reference and training book on audio and video under Linux: **FFmpeg, GStreamer, and VLC** on the command line, through their APIs, and in programs, with hardware discovery, acceleration, zero-copy, streaming, tracing, and diagnostics. Examples in **C, C++23, Go, Rust, Python 3, and Node.js**.

**Read the book:** [`pdf/linux-multimedia.pdf`](pdf/linux-multimedia.pdf). The sources are the Markdown files of [`docs/`](docs/), which are also readable on GitHub.

| I want to... | Go to |
|---|---|
| Start from zero | [Introduction](docs/01-introduction/README.md), then the [training curriculum](docs/48-training-curriculum/README.md) |
| Find a tool or a command | [Complete tool inventory](docs/b-command-reference/README.md) |
| Convert a file | [Format and conversion reference](docs/a-format-reference/README.md) |
| Know what my GPU can really do | [Compatibility matrix](docs/34-hardware-compatibility/README.md), `tools/capability-detector` |
| Install and activate the GPU support | [GPU setup](docs/d-gpu-setup/README.md), `tools/gpu-setup` |
| Stream with low latency | [Measure and reduce](docs/41-low-latency-streaming/README.md), [protocols in detail](docs/43-low-latency-protocols/README.md) |
| See the same task in six languages | [Media](docs/44-cookbook-media/README.md), [devices](docs/45-cookbook-devices/README.md), [network](docs/46-cookbook-network/README.md) |
| Find an RFC or a source repository | [RFC reference](docs/e-rfc-reference/README.md), [repositories](docs/f-repositories/README.md) |
| Repair something | [Troubleshooting playbook](docs/38-troubleshooting/README.md), `tools/multimedia-diagnostics` |

## Contents of the repository

| Path | Content |
|---|---|
| `docs/NN-name/README.md` | One directory per chapter |
| `docs/book.json`, `style.css`, `img/`, `reference-data/` | Structure, layout, illustrations, data of the glossary, bibliography, and index |
| `pdf/` | The generated book |
| `examples/` | Programs by framework and subject |
| `labs/` | 31 laboratories: 16 on hardware, 15 on debugging |
| `tools/` | `multimedia-diagnostics`, `log-analyzer`, `pipeline-visualizer`, `hardware-inventory`, `capability-detector`, `benchmark-suite`, `gpu-setup`, `toolcheck` |
| `diagrams/` | Each diagram of the book as Mermaid source and SVG |
| `docker/Dockerfile`, `Dockerfile.tools` | The laboratory image, and the one with additional tools |
| `tests/` | `run.sh` (runner), `vm.sh` (virtual machine), and the tests |
| `scripts/` | Markdown to PDF converter, diagram renderer, illustrations, reference generator |
| [`PROJECT_PROGRESS.md`](PROJECT_PROGRESS.md), [`VALIDATION_REPORT.md`](VALIDATION_REPORT.md) | State of the project, results of the tests, limits |

## Book outline

<!-- outline -->

### Part I. Foundations

What digital media is, and the Linux software that carries it from a device to a screen or a network.

- 1. **[Introduction](docs/01-introduction/README.md)**  
  The three frameworks in one page · Which one to choose · A first contact in five minutes · Organization · Conventions · The laboratory · Versions used
- 2. **[Media Fundamentals](docs/02-media-fundamentals/README.md)**  
  Video frames · Audio samples · Time · Quality · Summary
- 3. **[Codecs and Containers](docs/03-codecs-and-containers/README.md)**  
  How a video codec works · Video codecs · Audio codecs · Containers · A choice that is right in most cases · Summary
- 4. **[The Linux Multimedia Stack](docs/04-linux-multimedia-stack/README.md)**  
  The layers · Audio path · Video capture path · Hardware codec path · Display path · The kernel sources · A short history · Find what is running on this machine · Summary

### Part II. FFmpeg

The command line, filters, the libav* libraries, and complete programs.

- 5. **[The FFmpeg Command Line](docs/05-ffmpeg-cli/README.md)**  
  What happens in one command · The structure of the command · Learn what this build can do · Read the output · Inspect with ffprobe · Convert · Choose the rate control · Several outputs · Live inputs and outputs · Time stamps · Bitstream filters · Verify a result · See the graph of a command · Performance of the command · Changes between versions · Common errors · Summary
- 6. **[FFmpeg Filters](docs/06-ffmpeg-filters/README.md)**  
  Graphs · Sources for tests · Geometry · Time · Compose · Improve the picture · Color and HDR · Analysis · Audio filters · Control during execution · Speech to text · Performance rules · Write a filter · Summary
- 7. **[The FFmpeg API](docs/07-ffmpeg-api/README.md)**  
  The libraries · The structures · Errors · Demultiplex · Decode · Encode · Time · Seek · Filter graphs · Scale and convert directly · Options · Side data and metadata · Bitstream filters and parsers · Logs · What changed between the versions · Which level to choose · Summary
- 8. **[Programming with FFmpeg](docs/08-ffmpeg-programming/README.md)**  
  Decode · Encode · Transcode · Remux in memory · A program with several threads · The same application in six languages · Library or process · Find errors · Summary

### Part III. GStreamer

Pipelines from the shell, the object model, applications, and plug-ins.

- 9. **[GStreamer from the Command Line](docs/09-gstreamer-cli/README.md)**  
  Vocabulary · Installation and tools · Discover the elements · The syntax of a pipeline · Threads: where to put a queue · Converters and caps · Automatic elements · Recipes: files · Recipes: devices and screens · Recipes: network · Exchange with other programs · See what happens · Frequent errors · Summary
- 10. **[The GStreamer API](docs/10-gstreamer-api/README.md)**  
  GObject in five minutes · The pipeline · States · Data, events, queries, messages · Threads · Capabilities and negotiation · Buffers and memory · Time · Pads · Data from and to your program · Registry and devices · Errors, logs, graphs · What changed in the recent versions · Summary
- 11. **[GStreamer Applications](docs/11-gstreamer-applications/README.md)**  
  Architecture of an application · Transcode with a profile · Record while the preview continues · Compose pictures and mix sounds · Survive the loss of a source · An RTSP server · WebRTC · Measure your pipeline · C++23 with RAII · Rust · Go · Python · Node.js · From the prototype to production · Summary
- 12. **[Writing GStreamer Plug-ins](docs/12-gstreamer-plugins/README.md)**  
  Choose a language and a base class · A video analyzer in C · The same kind of filter in Rust · An element in Python · A bin as an element · Hardware memory in an element · Test · Distribution · Common errors · Summary

### Part IV. VLC and LibVLC

The player as a tool, the LibVLC API, and modules inside VLC.

- 13. **[VLC on the Command Line](docs/13-vlc-cli/README.md)**  
  One program, many names · Discover the modules and the options · Playback · Stream output · Remote control · Logs · Summary
- 14. **[The LibVLC API](docs/14-libvlc-api/README.md)**  
  The objects · A complete player · States and events · Media · Player control · Frames and samples in memory · Audio · Discovery and renderers · Logging · The same program in five other languages · LibVLC 4 · Summary
- 15. **[VLC Architecture and Modules](docs/15-vlc-programming/README.md)**  
  Core and modules · The path of the data · Write a video filter · Extend VLC, or embed it? · Debug the core · Summary

### Part V. Integration

Language bindings, network protocols, combined use of the frameworks, companion tools, quality, security.

- 16. **[Language Bindings](docs/16-language-bindings/README.md)**  
  Four techniques · FFmpeg · GStreamer · LibVLC · Devices and media services · The examples of this book by language · Selection by language · Summary
- 17. **[Streaming Protocols with the Three Frameworks](docs/17-streaming-protocols/README.md)**  
  The map · RTP and RTCP · RTSP · SRT · RIST · RTMP · WebRTC, WHIP, and WHEP · HLS and DASH in short · Multicast and professional networks · A media server in the middle · Diagnose a stream · Summary
- 18. **[Combining FFmpeg, GStreamer, and VLC](docs/18-interoperability/README.md)**  
  Choose a connection · Pipes · Shared memory and file descriptors · PipeWire · v4l2loopback: a virtual camera for all programs · Local network · In one process: GStreamer to libav · In one process: LibVLC to GStreamer · Memory and time rules · Summary
- 19. **[Companion Tools](docs/19-companion-tools/README.md)**  
  The map · Inspect · Package and repair · Encode · Play · Capture and record · Edit · Publish · Download and automate · Computer vision and machine learning · Audio processing and analysis · MIDI · Desktop capture on X11 and Wayland · Virtual cameras and virtual audio devices · Simulation and fault injection · Other frameworks and libraries · Summary
- 20. **[Quality, Security, and Deployment](docs/20-quality-security-deployment/README.md)**  
  Measure the quality · Automatic checks of the content · Security · Licenses and patents · Deployment · Summary

### Part VI. Hardware Discovery

How Linux finds devices, and how to enumerate audio and video hardware from the shell and from code.

- 21. **[Linux Hardware Discovery](docs/21-linux-hardware-discovery/README.md)**  
  The four levels of discovery · The device model of the kernel · Buses and descriptions · PCI and PCIe · USB · Buses for sensors and codecs · udev · Complete inventories · Who uses the device · A method in ten commands · Summary
- 22. **[Audio Device Enumeration](docs/22-audio-device-enumeration/README.md)**  
  One device, five names · ALSA from the shell · ALSA from C · PipeWire · PipeWire from C · The same list in other languages · Choosing a device in an application · Tests · Summary
- 23. **[Video Device Enumeration](docs/23-video-device-enumeration/README.md)**  
  Which subsystem owns the device · V4L2 nodes · Media Controller · libcamera · DRM and displays · PipeWire, GStreamer, and the desktop · Common failures · Tests · Summary

### Part VII. Hardware Acceleration

Detect codec engines, use them from each framework, prove that they are used, and avoid copies.

- 24. **[Hardware Acceleration Discovery](docs/24-hardware-acceleration-discovery/README.md)**  
  Kinds of acceleration · CPU features · Enumerating the GPUs · Comparison of the codec APIs · VA-API · NVIDIA · Intel · AMD · Vulkan Video · ARM and embedded SoCs · A complete check in ten commands · Common failures · Summary
- 25. **[Hardware Acceleration in FFmpeg](docs/25-ffmpeg-hardware-acceleration/README.md)**  
  Three different questions · The interfaces · Complete workflows · The cost of the copies · Hardware or software encoder · The hardware device API · Verify: the ten points · Errors · Summary
- 26. **[GStreamer Hardware Acceleration](docs/26-gstreamer-hardware-acceleration/README.md)**  
  The families of plug-ins · Discover what really works · Memory types in the caps · Measures · Pipelines · Choose at run time, with a fallback · Colors: a silent error · Observe the work of the GPU · Common failures · Summary
- 27. **[Hardware Acceleration in VLC](docs/27-vlc-hardware-acceleration/README.md)**  
  Architecture · How VLC decides · Prove that the GPU works · Video outputs · Audio outputs and devices · Transcode with the GPU · LibVLC · Problems and solutions · Summary
- 28. **[Zero-Copy and Memory Management](docs/28-zero-copy-and-memory-management/README.md)**  
  Memory domains · The cost of a copy · The building blocks of the kernel · Exporting and importing with VA-API · Camera to encoder without copy · Synchronization · Buffer pools and ownership · Why zero-copy fails · Finding hidden copies · Checklist for a zero-copy chain · Summary

### Part VIII. Observability

Introspection, logs, traces, graphs, and measurements.

- 29. **[Multimedia Introspection](docs/29-multimedia-introspection/README.md)**  
  Which command for which question · System · Kernel and drivers · Audio · Video · GStreamer · FFmpeg · VLC · The same question in three frameworks · Tests · Summary
- 30. **[Logging and Tracing](docs/30-logging-and-tracing/README.md)**  
  Choosing the instrument · Logs · GStreamer · FFmpeg · VLC · PipeWire · Kernel messages on demand · ftrace and trace-cmd · perf · eBPF, bpftrace, and BCC · strace · ltrace, GDB, and rr · One time axis · Tests · Summary
- 31. **[Pipeline Visualization](docs/31-pipeline-visualization/README.md)**  
  What to draw, with what · GStreamer · FFmpeg · Media Controller · PipeWire · Hardware and network · Graphviz layouts · Mermaid · The visualizer · Tests · Summary
- 32. **[Performance Benchmarking](docs/32-performance-benchmarking/README.md)**  
  What to measure · CPU tools · GPU tools · Benchmark method · The benchmark suite · Quality of hardware encoders · Video latency · Audio latency · Scheduling latency · Benchmark procedures · Summary

### Part IX. Operations

Hotplug, compatibility, automated diagnostics, log analysis, application debugging, troubleshooting.

- 33. **[Device Hotplug](docs/33-device-hotplug/README.md)**  
  Where the events come from · Six scenarios · Recognizing the same device · Programs in six languages · Recovery strategies · Testing without hands · Summary
- 34. **[Hardware Compatibility](docs/34-hardware-compatibility/README.md)**  
  Five levels of evidence · The compatibility record · The capability detector · Results for the laboratory machine · Devices that were not tested · Cameras and capture devices · Using the matrix in a product · Summary
- 35. **[Automated Diagnostics](docs/35-automated-diagnostics/README.md)**  
  The diagnostic system · Rules of the design · Modes · Collecting · Rules · Anonymization · Output formats · Using the report · Related tools · Tests · Summary
- 36. **[Log Analysis](docs/36-log-analysis/README.md)**  
  Method by hand · The tool · Formats · Filters · Duplicates · Correlation · Two examples · Other tools · Tests · Summary
- 37. **[Application Debugging and Introspection](docs/37-application-debugging/README.md)**  
  What an application should know about itself · The common design · C: a GStreamer application · C++: an FFmpeg decoder · Go: a V4L2 capture · Rust: an ALSA output · Python: a LibVLC player · Node.js: the PipeWire graph · Comparison of the six programs · Debugging the application itself · Reports for support · Tests · Summary
- 38. **[Troubleshooting](docs/38-troubleshooting/README.md)**  
  Method · From the message to the scenario · Audio capture and playback · Cameras and capture · GPU and codecs · Memory and performance · Streaming · Devices, drivers, and access · What was reproduced · Summary

### Part X. Streaming in Depth

Transport protocols with code, HLS and DASH in detail, low latency measured and reduced, conferencing with SIP and WebRTC.

- 39. **[Transport Protocols for Media](docs/39-transport-protocols/README.md)**  
  The family · The four numbers of a network path · UDP · TCP · RTP and RTCP · RTSP · RTMP · SRT · RIST · WebRTC transport · QUIC and Media over QUIC · HTTP and WebSocket · Professional media networks · Network diagnosis tools · Linux settings · Security · Summary
- 40. **[Adaptive Streaming: HLS, DASH, and CMAF](docs/40-adaptive-streaming/README.md)**  
  The complete chain · HLS · DASH · CMAF · The bit rate ladder · Analyze a manifest · How a player chooses the bit rate · Low latency · Encryption and DRM · Advertisements and events · Origin, cache, and CDN · Players · Diagnosis · Summary
- 41. **[Low-Latency Streaming: Measure, Then Reduce](docs/41-low-latency-streaming/README.md)**  
  How much is enough? · The latency budget · Measure · Reduce: the encoder · Reduce: queues and buffers · Reduce: receivers and players · Reduce: the protocol · Low-latency audio · Find the bottleneck · A complete tuned chain · Summary
- 42. **[Real-Time Communication](docs/42-real-time-communication/README.md)**  
  The parts of a call · SDP: the contract · SIP: the telephone network · ICE, STUN, and TURN · A complete call in Python · Topologies: mesh, MCU, SFU · One sender, many networks: simulcast and SVC · Congestion control · Repair a loss · Voice processing in a call · Encryption, and what the server sees · Professional audio and video on the local network · Monitor a call · Run the examples · Summary
- 43. **[Low-Latency Protocols in Detail](docs/43-low-latency-protocols/README.md)**  
  A map with precise words · ARQ: how SRT and RIST really work · Two networks at the same time: ST 2022-7 · The professional studio: SMPTE ST 2110 · Professional audio on IP · AVB and TSN: the network guarantees the time · Conversation: RTP, SRTP, DTLS, ICE · One protocol with streams: SCTP · The QUIC family · Large audiences: LL-HLS, LL-DASH, CMAF · Decide · Implementations on Linux · Summary

### Part XI. Six Languages, One Task

The same tasks in C, C++23, Go, Rust, Python 3, and Node.js: theory, practice, code, and comparison.

- 44. **[Six Languages, One Task: Media](docs/44-cookbook-media/README.md)**  
  Where to find each subject · Task 1: probe a file · Task 2: transcode with progress, cancellation, and errors · Task 3: a hardware encoder that really works · Task 4: a pipeline with messages, tags, and a clean end · Task 5: process frames between appsink and appsrc · Which language for which part? · Summary
- 45. **[Six Languages, One Task: Devices and Performance](docs/45-cookbook-devices/README.md)**  
  What is covered, and where · Enumerate the sound devices · Enumerate the cameras · Share frames between processes · Logs that a machine can read · A small benchmark harness · Which language for which task? · Summary
- 46. **[Six Languages, One Task: Network Media](docs/46-cookbook-network/README.md)**  
  RTP: send, receive, and count · SRT: caller and listener · HLS and DASH: choose and download · WHIP: publish with WebRTC · Latency: four time stamps · What the comparison shows · Summary

### Part XII. Practice

Laboratories and the training curriculum.

- 47. **[Laboratories](docs/47-laboratories/README.md)**  
  LAB-HW-01: Complete PCI and USB hardware inventory · LAB-HW-02: Enumerate all audio devices using the ALSA C API · LAB-HW-03: Enumerate PipeWire nodes and devices · LAB-HW-04: Enumerate all V4L2 devices · LAB-HW-05: Generate a Media Controller topology graph · LAB-HW-06: Enumerate cameras using libcamera · LAB-HW-07: Discover GPU Capabilities · LAB-HW-08: Enumerate VA-API Profiles and Entry Points · LAB-HW-09: Discover NVIDIA NVENC and NVDEC Capabilities · LAB-HW-10: Detect Intel Quick Sync Capabilities · LAB-HW-11: Hardware-accelerated FFmpeg pipeline · LAB-HW-12: A Hardware-Accelerated GStreamer Pipeline · LAB-HW-13: Compare hardware and software encoding · LAB-HW-14: Measure CPU and GPU Utilization · LAB-HW-15: Verify DMA-BUF Sharing · LAB-HW-16: Build a Zero-Copy Camera-to-Encoder Pipeline · LAB-DBG-01: Graphs of a GStreamer Pipeline · LAB-DBG-02: Debug the Negotiation of Caps · LAB-DBG-03: Generate and analyze FFmpeg filter graphs · LAB-DBG-04: Generate PipeWire graph visualizations · LAB-DBG-05: Trace V4L2 ioctls with strace · LAB-DBG-06: Trace multimedia system calls · LAB-DBG-07: Analyze kernel multimedia events with trace-cmd · LAB-DBG-08: Profile multimedia scheduling latency with perf · LAB-DBG-09: Capture and Filter GStreamer Logs · LAB-DBG-10: Custom FFmpeg log callback · LAB-DBG-11: Correlate multimedia logs · LAB-DBG-12: Create an automated hardware diagnostic report · LAB-DBG-13: USB microphone hotplug detection · LAB-DBG-14: Camera hotplug recovery · LAB-DBG-15: Generate a complete multimedia system report
- 48. **[Training Curriculum](docs/48-training-curriculum/README.md)**  
  Audience and prerequisites · Learning path · Program of ten days · Program of twelve weeks · Exercises and solutions · Final project · Summary

### Appendices

- A. **[Format and Conversion Reference](docs/a-format-reference/README.md)**  
  Audio files and containers · Audio codecs in detail · Video containers · Measured compatibility · Conversion: which way? · Conversion commands · Special conversions · Prove that a lossless conversion is lossless
- B. **[Command Reference and Tool Inventory](docs/b-command-reference/README.md)**  
  How to use this appendix · Names that cause confusion · The inventory · Indispensable tools by domain · Install the tools · The diagnostic architecture · Commands by task · Documentation pointers · Summary
- C. **[API Quick Reference](docs/c-api-reference/README.md)**  
  Six languages: media · Six languages: devices · Six languages: network · FFmpeg · GStreamer · LibVLC and VLC · Device enumeration · Acceleration and memory · Logging and diagnostics · Network protocols · Real-time communication and other libraries
- D. **[GPU Setup: Packages and Activation](docs/d-gpu-setup/README.md)**  
  The five layers · Start here: the assistant · Which support for which program · Intel · AMD · NVIDIA · Laptops with two GPUs · ARM boards · Activate in each program · Prove it · Problems · Summary
- E. **[RFC Reference](docs/e-rfc-reference/README.md)**  
  Transport: UDP, TCP, SCTP, DCCP · IP, multicast, quality of service · RTP: base · RTP: repair and congestion control · RTP: video payloads · RTP: audio payloads · Security of media · Sessions: SDP, SIP, RTSP, SAP · NAT traversal and WebRTC · QUIC and HTTP · Adaptive streaming and formats · Internet-Drafts · Standards that are not RFCs
- F. **[Source Repositories](docs/f-repositories/README.md)**  
  Frameworks · Codecs · Transport and streaming libraries · WebRTC · Media servers and packagers · Telephony · Professional media networks · Audio on Linux · Cameras and video devices · GPU: drivers and libraries · Bindings: FFmpeg · Bindings: GStreamer and LibVLC · Analysis, tracing, diagnostics
- G. **[Glossary](docs/g-glossary/README.md)**
- H. **[Bibliography](docs/h-bibliography/README.md)**  
  Standards and RFCs · Kernel · FFmpeg · GStreamer · VLC · Audio and device services · Hardware acceleration · Tools, bindings, and other projects
- Index and list of figures (in the PDF)

<!-- /outline -->

## Build the PDF

```bash
python3 scripts/build_pdf.py --deps      # shows the packages to install on your distribution
python3 scripts/build_reference.py       # glossary, bibliography, API reference, index, laboratories
python3 scripts/build_pdf.py --sync      # refreshes listings, this outline, and diagrams/
python3 scripts/build_pdf.py             # writes pdf/linux-multimedia.pdf
python3 scripts/build_pdf.py --check     # validates links, listings, and diagrams only
```

The converter needs Python 3, WeasyPrint, markdown-it-py, Pygments, Pillow, and Graphviz. It needs no browser, LaTeX, or network.

## Run the laboratory

```bash
docker build -t multimedia-lab docker                       # one time: compiles FFmpeg 9
tests/run.sh tests/ffmpeg-cli.sh                            # a test
tests/run.sh labs/LAB-DBG-01/run.sh                         # a laboratory
tests/run.sh -g -c 'vainfo'                                 # a command, with the GPUs of the host
```

Names ending in `.vm.sh` run in a disposable virtual machine, names ending in `.gpu.sh` use the GPUs of the host. Nothing is loaded in the kernel of the host, no camera is opened, and no microphone is recorded.
