# Project Progress

State on December 26, 2026. Results and limits are in [VALIDATION_REPORT.md](VALIDATION_REPORT.md).

| Request | Where | State |
|---|---|---|
| GStreamer, FFmpeg, VLC: command line, APIs, programming | Chapters 5–15 | Done |
| All language bindings | Chapter 16 | Done |
| Theory, practice, and code in six languages for each subject | Chapters 44–46, and the coverage tables in them | Done |
| Associated tools, complete inventory | Chapter 19, Appendix B, `tools/toolcheck` | Done |
| All audio and video formats, codecs, conversions | Chapter 3, Appendix A, `examples/conversion` | Done |
| Classification of the GStreamer modules | Chapter 9 | Done |
| GPU support: packages and activation | Appendix D, `tools/gpu-setup` | Done |
| Protocols with code: UDP, TCP, RTP, RTSP, SRT, RIST, WebRTC, QUIC | Chapters 17, 39, 42, 43 | Done |
| ST 2110, ST 2022, NDI, AES67, Dante, AVB/TSN, MoQ | Chapter 43 | Done; proprietary systems described, not tested |
| HLS, DASH, CMAF, low-latency variants | Chapter 40 | Done |
| Low latency, measurement, bottlenecks | Chapter 41 | Done |
| Glossary, bibliography, index, RFCs, repositories | Appendices E–H, index | Done |

## Modules of the addendum

| Module | Subject | Chapter |
|---|---|---|
| 21–23 | Linux, audio, and video hardware discovery | 21, 22, 23 |
| 24–27 | Acceleration: discovery, FFmpeg, GStreamer, VLC | 24, 25, 26, 27 |
| 28 | Zero-copy and memory | 28 |
| 29–31 | Introspection, logging and tracing, visualization | 29, 30, 31 |
| 32 | Benchmarks | 32, `tools/benchmark-suite` |
| 33–34 | Hotplug, compatibility | 33, 34 |
| 35–36 | Automated diagnostics, log analysis | 35, 36, `tools/` |
| 37–38 | Application debugging, troubleshooting playbook | 37, 38 |
| Laboratories | LAB-HW-01 to 16, LAB-DBG-01 to 15 | 47, `labs/` |
| Training curriculum | | 48 |

## Possible next steps

1. Run `tools/capability-detector` on AMD, Arc, Raspberry Pi, Rockchip, and Jetson, and add the results to Chapter 34.
2. Test PTP, ST 2110, and AES67 with a network card that has hardware time stamps.
3. Verify the examples again with GStreamer 1.28 and VLC 4.
