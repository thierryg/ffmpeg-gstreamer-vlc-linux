# Source Repositories

The 211 repositories of the tools, libraries, bindings, servers, and drivers that this book describes. Every address was opened on December 26, 2026. When the address has no host name, it is on GitHub. "Mirror" means that the development happens elsewhere: send your patches there. "Archived" means read-only: do not start a new project with it.

## Frameworks

| Project | Description | Repository |
|---|---|---|
| **FFmpeg** | Libraries and tools for audio and video. Mirror of git.ffmpeg.org | [FFmpeg/FFmpeg](https://github.com/FFmpeg/FFmpeg) |
| **FFmpeg, new forge** | Development, issues, and pull requests of FFmpeg | [code.ffmpeg.org/FFmpeg/FFmpeg](https://code.ffmpeg.org/FFmpeg/FFmpeg) |
| **GStreamer** | Core, base, good, bad, ugly, libav, RTSP server, editing services: one repository since 1.20 | [gitlab.freedesktop.org/gstreamer/gstreamer](https://gitlab.freedesktop.org/gstreamer/gstreamer) |
| **GStreamer mirror** | Mirror on GitHub | [GStreamer/gstreamer](https://github.com/GStreamer/gstreamer) |
| **gst-plugins-rs** | Plug-ins in Rust: WebRTC, NDI, HLS, fMP4, fallback, transcription | [gitlab.freedesktop.org/gstreamer/gst-plugins-rs](https://gitlab.freedesktop.org/gstreamer/gst-plugins-rs) |
| **Cerbero** | Builds the binary packages of GStreamer | [gitlab.freedesktop.org/gstreamer/cerbero](https://gitlab.freedesktop.org/gstreamer/cerbero) |
| **VLC** | Player, streaming server, and LibVLC | [code.videolan.org/videolan/vlc](https://code.videolan.org/videolan/vlc) |
| **VLC mirror** | Mirror on GitHub | [videolan/vlc](https://github.com/videolan/vlc) |
| **mpv** | Player based on FFmpeg, with the library libmpv | [mpv-player/mpv](https://github.com/mpv-player/mpv) |
| **Libav fork, history** | The fork of 2011, stopped. Historical interest | [libav/libav](https://github.com/libav/libav) |

## Codecs

| Project | Description | Repository |
|---|---|---|
| **x264** | H.264 encoder | [code.videolan.org/videolan/x264](https://code.videolan.org/videolan/x264) |
| **x265** | HEVC encoder | [bitbucket.org/multicoreware/x265_git](https://bitbucket.org/multicoreware/x265_git) |
| **OpenH264** | H.264 encoder and decoder, binary license paid by Cisco | [cisco/openh264](https://github.com/cisco/openh264) |
| **SVT-AV1** | Fast AV1 encoder | [gitlab.com/AOMediaCodec/SVT-AV1](https://gitlab.com/AOMediaCodec/SVT-AV1) |
| **libaom** | Reference AV1 encoder and decoder | [aomedia.googlesource.com/aom](https://aomedia.googlesource.com/aom) |
| **dav1d** | Fast AV1 decoder | [code.videolan.org/videolan/dav1d](https://code.videolan.org/videolan/dav1d) |
| **rav1e** | AV1 encoder in Rust | [xiph/rav1e](https://github.com/xiph/rav1e) |
| **libvpx** | VP8 and VP9 | [chromium.googlesource.com/webm/libvpx](https://chromium.googlesource.com/webm/libvpx) |
| **vvenc** | H.266 encoder | [fraunhoferhhi/vvenc](https://github.com/fraunhoferhhi/vvenc) |
| **vvdec** | H.266 decoder | [fraunhoferhhi/vvdec](https://github.com/fraunhoferhhi/vvdec) |
| **SVT-JPEG-XS** | JPEG XS encoder and decoder | [OpenVisualCloud/SVT-JPEG-XS](https://github.com/OpenVisualCloud/SVT-JPEG-XS) |
| **kvazaar** | HEVC encoder of a university | [ultravideo/kvazaar](https://github.com/ultravideo/kvazaar) |
| **libde265** | HEVC decoder | [strukturag/libde265](https://github.com/strukturag/libde265) |
| **Opus** | Speech and music codec. Mirror of gitlab.xiph.org | [xiph/opus](https://github.com/xiph/opus) |
| **FLAC** | Lossless audio | [xiph/flac](https://github.com/xiph/flac) |
| **WavPack** | Lossless and hybrid audio | [dbry/WavPack](https://github.com/dbry/WavPack) |
| **fdk-aac** | AAC encoder of Fraunhofer, special license | [mstorsjo/fdk-aac](https://github.com/mstorsjo/fdk-aac) |
| **LC3 (liblc3)** | Codec of Bluetooth LE Audio | [google/liblc3](https://github.com/google/liblc3) |
| **libldac** | LDAC encoder for Bluetooth | [EHfive/ldacBT](https://github.com/EHfive/ldacBT) |
| **libvmaf** | Perceptual quality measurement | [Netflix/vmaf](https://github.com/Netflix/vmaf) |

## Transport and streaming libraries

| Project | Description | Repository |
|---|---|---|
| **libsrt** | Reference implementation of SRT | [Haivision/srt](https://github.com/Haivision/srt) |
| **librist** | RIST, simple and main profiles | [code.videolan.org/rist/librist](https://code.videolan.org/rist/librist) |
| **rist-cpp** | C++ wrapper of librist | [OwnZones/rist-cpp](https://github.com/OwnZones/rist-cpp) |
| **srtgo** | Go binding of libsrt | [Haivision/srtgo](https://github.com/Haivision/srtgo) |
| **gosrt** | SRT in pure Go | [datarhei/gosrt](https://github.com/datarhei/gosrt) |
| **srt-rs** | SRT in pure Rust | [rosalyntg/srt-rs](https://github.com/rosalyntg/srt-rs) |
| **libsrtp** | SRTP, used by most WebRTC stacks | [cisco/libsrtp](https://github.com/cisco/libsrtp) |
| **live555** | RTSP and RTP in C++. Unofficial mirror | [rgaufman/live555](https://github.com/rgaufman/live555) |
| **gortsplib** | RTSP client and server in Go | [bluenviron/gortsplib](https://github.com/bluenviron/gortsplib) |
| **retina** | RTSP client in Rust | [scottlamb/retina](https://github.com/scottlamb/retina) |
| **usrsctp** | SCTP in user space, for data channels | [sctplab/usrsctp](https://github.com/sctplab/usrsctp) |
| **librtmp** | RTMP library and rtmpdump | [git.ffmpeg.org/rtmpdump.git](https://git.ffmpeg.org/rtmpdump.git) |
| **aioquic** | QUIC and HTTP/3 in Python | [aiortc/aioquic](https://github.com/aiortc/aioquic) |
| **quiche** | QUIC and HTTP/3 in Rust, with a C API | [cloudflare/quiche](https://github.com/cloudflare/quiche) |
| **quic-go** | QUIC and HTTP/3 in Go | [quic-go/quic-go](https://github.com/quic-go/quic-go) |
| **webtransport-go** | WebTransport in Go | [quic-go/webtransport-go](https://github.com/quic-go/webtransport-go) |
| **quinn** | QUIC in Rust | [quinn-rs/quinn](https://github.com/quinn-rs/quinn) |
| **MsQuic** | QUIC in C | [microsoft/msquic](https://github.com/microsoft/msquic) |
| **moq-rs** | Media over QUIC in Rust and TypeScript, simplified profile | [moq-dev/moq](https://github.com/moq-dev/moq) |
| **moqtransport** | Media over QUIC Transport in Go | [mengelbart/moqtransport](https://github.com/mengelbart/moqtransport) |
| **moxygen** | Media over QUIC in C++ | [facebookexperimental/moxygen](https://github.com/facebookexperimental/moxygen) |
| **Enhanced RTMP** | Specification: HEVC, AV1, multitrack in RTMP | [veovera/enhanced-rtmp](https://github.com/veovera/enhanced-rtmp) |

## WebRTC

| Project | Description | Repository |
|---|---|---|
| **libwebrtc** | Google implementation, used by the browsers | [webrtc.googlesource.com/src](https://webrtc.googlesource.com/src) |
| **Pion WebRTC** | WebRTC in pure Go | [pion/webrtc](https://github.com/pion/webrtc) |
| **aiortc** | WebRTC in Python | [aiortc/aiortc](https://github.com/aiortc/aiortc) |
| **webrtc-rs** | WebRTC in Rust | [webrtc-rs/webrtc](https://github.com/webrtc-rs/webrtc) |
| **str0m** | WebRTC in Rust without its own threads | [algesten/str0m](https://github.com/algesten/str0m) |
| **libdatachannel** | Small WebRTC library, C and C++ | [paullouisageneau/libdatachannel](https://github.com/paullouisageneau/libdatachannel) |
| **node-datachannel** | Node.js binding of libdatachannel | [murat-dogan/node-datachannel](https://github.com/murat-dogan/node-datachannel) |
| **werift** | WebRTC in TypeScript | [shinyoshiaki/werift-webrtc](https://github.com/shinyoshiaki/werift-webrtc) |
| **libnice** | ICE library of GStreamer | [gitlab.freedesktop.org/libnice/libnice](https://gitlab.freedesktop.org/libnice/libnice) |
| **coturn** | STUN and TURN server | [coturn/coturn](https://github.com/coturn/coturn) |
| **mediasoup** | SFU library for Node.js and Rust | [versatica/mediasoup](https://github.com/versatica/mediasoup) |
| **Janus** | WebRTC server with plug-ins, SIP gateway | [meetecho/janus-gateway](https://github.com/meetecho/janus-gateway) |
| **LiveKit** | SFU with clients, recording, ingestion | [livekit/livekit](https://github.com/livekit/livekit) |
| **Jitsi Videobridge** | SFU of Jitsi Meet | [jitsi/jitsi-videobridge](https://github.com/jitsi/jitsi-videobridge) |
| **ion-sfu** | SFU in Go | [ionorg/ion-sfu](https://github.com/ionorg/ion-sfu) |

## Media servers and packagers

| Project | Description | Repository |
|---|---|---|
| **MediaMTX** | One program: RTSP, RTMP, SRT, WebRTC, HLS | [bluenviron/mediamtx](https://github.com/bluenviron/mediamtx) |
| **OvenMediaEngine** | WebRTC and LL-HLS server with transcoder | [OvenMediaLabs/OvenMediaEngine](https://github.com/OvenMediaLabs/OvenMediaEngine) |
| **SRS** | RTMP, WebRTC, SRT, HLS server | [ossrs/srs](https://github.com/ossrs/srs) |
| **nginx-rtmp-module** | RTMP and HLS for nginx, little maintained | [arut/nginx-rtmp-module](https://github.com/arut/nginx-rtmp-module) |
| **Shaka Packager** | HLS and DASH packager with encryption | [shaka-project/shaka-packager](https://github.com/shaka-project/shaka-packager) |
| **GPAC** | MP4Box, packager, filters | [gpac/gpac](https://github.com/gpac/gpac) |
| **Bento4** | MP4 tools | [axiomatic-systems/Bento4](https://github.com/axiomatic-systems/Bento4) |
| **TSDuck** | Analysis and modification of MPEG-TS | [tsduck/tsduck](https://github.com/tsduck/tsduck) |
| **Owncast** | Personal live server | [owncast/owncast](https://github.com/owncast/owncast) |
| **go2rtc** | Cameras to WebRTC, RTSP, HLS | [AlexxIT/go2rtc](https://github.com/AlexxIT/go2rtc) |
| **hls.js** | HLS player in JavaScript | [video-dev/hls.js](https://github.com/video-dev/hls.js) |
| **dash.js** | Reference DASH player | [Dash-Industry-Forum/dash.js](https://github.com/Dash-Industry-Forum/dash.js) |
| **Shaka Player** | DASH and HLS player with DRM | [shaka-project/shaka-player](https://github.com/shaka-project/shaka-player) |
| **OBS Studio** | Recording and streaming studio | [obsproject/obs-studio](https://github.com/obsproject/obs-studio) |
| **DistroAV** | NDI for OBS (previously obs-ndi) | [DistroAV/DistroAV](https://github.com/DistroAV/DistroAV) |

## Telephony

| Project | Description | Repository |
|---|---|---|
| **baresip** | Modular SIP client for the terminal | [baresip/baresip](https://github.com/baresip/baresip) |
| **PJSIP** | SIP library and pjsua | [pjsip/pjproject](https://github.com/pjsip/pjproject) |
| **SIPp** | SIP traffic generator | [SIPp/sipp](https://github.com/SIPp/sipp) |
| **sngrep** | SIP dialogs in the terminal | [irontec/sngrep](https://github.com/irontec/sngrep) |
| **rtpengine** | Media relay for SIP, WebRTC gateway | [sipwise/rtpengine](https://github.com/sipwise/rtpengine) |
| **Asterisk** | Telephone exchange | [asterisk/asterisk](https://github.com/asterisk/asterisk) |
| **FreeSWITCH** | Telephone exchange and conferences | [signalwire/freeswitch](https://github.com/signalwire/freeswitch) |
| **Kamailio** | SIP proxy | [kamailio/kamailio](https://github.com/kamailio/kamailio) |

## Professional media networks

| Project | Description | Repository |
|---|---|---|
| **Media Transport Library (MTL)** | ST 2110 with DPDK, plug-ins for FFmpeg and GStreamer | [OpenVisualCloud/Media-Transport-Library](https://github.com/OpenVisualCloud/Media-Transport-Library) |
| **aes67-linux-daemon** | AES67 on Linux with web interface | [bondagit/aes67-linux-daemon](https://github.com/bondagit/aes67-linux-daemon) |
| **Inferno** | Independent implementation of Dante receivers and senders | [gitlab.com/lumifaza/inferno](https://gitlab.com/lumifaza/inferno) |
| **libavtp** | IEEE 1722 packets | [Avnu/libavtp](https://github.com/Avnu/libavtp) |
| **OpenAvnu** | AVB: gPTP, stream reservation | [Avnu/OpenAvnu](https://github.com/Avnu/OpenAvnu) |
| **linuxptp** | ptp4l, phc2sys, pmc. Mirror | [richardcochran/linuxptp](https://github.com/richardcochran/linuxptp) |
| **statime** | PTP in Rust | [pendulum-project/statime](https://github.com/pendulum-project/statime) |
| **nmos-cpp** | NMOS IS-04, IS-05 in C++ | [sony/nmos-cpp](https://github.com/sony/nmos-cpp) |
| **ST 2110 tools (EBU LIST)** | Analysis of ST 2110 captures | [ebu/pi-list](https://github.com/ebu/pi-list) |

## Audio on Linux

| Project | Description | Repository |
|---|---|---|
| **PipeWire** | Audio and video server | [gitlab.freedesktop.org/pipewire/pipewire](https://gitlab.freedesktop.org/pipewire/pipewire) |
| **WirePlumber** | Session manager of PipeWire | [gitlab.freedesktop.org/pipewire/wireplumber](https://gitlab.freedesktop.org/pipewire/wireplumber) |
| **ALSA library** | User-space ALSA | [alsa-project/alsa-lib](https://github.com/alsa-project/alsa-lib) |
| **ALSA tools** | aplay, arecord, amixer, alsabat | [alsa-project/alsa-utils](https://github.com/alsa-project/alsa-utils) |
| **ALSA UCM** | Profiles of the sound cards | [alsa-project/alsa-ucm-conf](https://github.com/alsa-project/alsa-ucm-conf) |
| **JACK 2** | Low-latency audio server | [jackaudio/jack2](https://github.com/jackaudio/jack2) |
| **PulseAudio** | Older sound server | [gitlab.freedesktop.org/pulseaudio/pulseaudio](https://gitlab.freedesktop.org/pulseaudio/pulseaudio) |
| **SoX** | Maintained fork of SoX | [codeberg.org/sox_ng/sox_ng](https://codeberg.org/sox_ng/sox_ng) |
| **Sound Open Firmware** | Firmware of the audio DSPs | [thesofproject/sof](https://github.com/thesofproject/sof) |
| **EasyEffects** | Effects for PipeWire | [wwmm/easyeffects](https://github.com/wwmm/easyeffects) |
| **RNNoise** | Noise suppression by a neural network | [xiph/rnnoise](https://github.com/xiph/rnnoise) |
| **qpwgraph** | Graph of PipeWire | [rncbc/qpwgraph](https://github.com/rncbc/qpwgraph) |
| **miniaudio** | Audio library in one C file | [mackron/miniaudio](https://github.com/mackron/miniaudio) |
| **PortAudio** | Portable audio library | [PortAudio/portaudio](https://github.com/PortAudio/portaudio) |

## Cameras and video devices

| Project | Description | Repository |
|---|---|---|
| **v4l-utils** | v4l2-ctl, media-ctl, v4l2-compliance | [git.linuxtv.org/v4l-utils.git](https://git.linuxtv.org/v4l-utils.git) |
| **libcamera** | Cameras with an ISP | [gitlab.freedesktop.org/camera/libcamera](https://gitlab.freedesktop.org/camera/libcamera) |
| **Picamera2** | Python library for Raspberry Pi cameras | [raspberrypi/picamera2](https://github.com/raspberrypi/picamera2) |
| **v4l2loopback** | Virtual camera | [v4l2loopback/v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) |
| **wf-recorder** | Screen recording for Wayland | [ammen99/wf-recorder](https://github.com/ammen99/wf-recorder) |
| **gpu-screen-recorder** | Screen recording with the GPU encoder | [git.dec05eba.com/gpu-screen-recorder](https://git.dec05eba.com/gpu-screen-recorder) |
| **scrcpy** | Screen of an Android device | [Genymobile/scrcpy](https://github.com/Genymobile/scrcpy) |
| **OpenCV** | Computer vision | [opencv/opencv](https://github.com/opencv/opencv) |

## GPU: drivers and libraries

| Project | Description | Repository |
|---|---|---|
| **libva** | VA-API | [intel/libva](https://github.com/intel/libva) |
| **libva-utils** | vainfo and examples | [intel/libva-utils](https://github.com/intel/libva-utils) |
| **Intel Media Driver** | VA-API driver iHD | [intel/media-driver](https://github.com/intel/media-driver) |
| **Intel VAAPI driver** | VA-API driver i965, old GPUs. Archived | [intel/intel-vaapi-driver](https://github.com/intel/intel-vaapi-driver) |
| **libvpl** | Dispatcher of Intel VPL | [intel/libvpl](https://github.com/intel/libvpl) |
| **libvpl-tools** | vpl-inspect, sample_encode | [intel/libvpl-tools](https://github.com/intel/libvpl-tools) |
| **VPL GPU Runtime** | Runtime for recent Intel GPUs | [intel/vpl-gpu-rt](https://github.com/intel/vpl-gpu-rt) |
| **Intel Media SDK** | Runtime for older Intel GPUs. Archived | [Intel-Media-SDK/MediaSDK](https://github.com/Intel-Media-SDK/MediaSDK) |
| **Intel Compute Runtime** | OpenCL and Level Zero | [intel/compute-runtime](https://github.com/intel/compute-runtime) |
| **IGT GPU Tools** | intel_gpu_top and tests | [gitlab.freedesktop.org/drm/igt-gpu-tools](https://gitlab.freedesktop.org/drm/igt-gpu-tools) |
| **Mesa** | OpenGL, Vulkan, VA-API for most GPUs | [gitlab.freedesktop.org/mesa/mesa](https://gitlab.freedesktop.org/mesa/mesa) |
| **NVIDIA open kernel modules** | Kernel part of the NVIDIA driver | [NVIDIA/open-gpu-kernel-modules](https://github.com/NVIDIA/open-gpu-kernel-modules) |
| **nv-codec-headers** | Headers of NVENC and NVDEC for FFmpeg | [FFmpeg/nv-codec-headers](https://github.com/FFmpeg/nv-codec-headers) |
| **nvidia-vaapi-driver** | VA-API decoding on NVDEC | [elFarto/nvidia-vaapi-driver](https://github.com/elFarto/nvidia-vaapi-driver) |
| **NVIDIA Container Toolkit** | GPUs in containers | [NVIDIA/nvidia-container-toolkit](https://github.com/NVIDIA/nvidia-container-toolkit) |
| **VPF** | Python and NVDEC, replaced by PyNvVideoCodec. Archived | [NVIDIA/VideoProcessingFramework](https://github.com/NVIDIA/VideoProcessingFramework) |
| **AMF** | Encoder and decoder API of AMD | [GPUOpen-LibrariesAndSDKs/AMF](https://github.com/GPUOpen-LibrariesAndSDKs/AMF) |
| **ROCm** | GPU computing of AMD: documentation and build. Archived; each library has its repository | [ROCm/legacy-rocm-build](https://github.com/ROCm/legacy-rocm-build) |
| **rocDecode** | Video decoding for ROCm | [ROCm/rocDecode](https://github.com/ROCm/rocDecode) |
| **libplacebo** | Scaling and tone mapping on the GPU | [code.videolan.org/videolan/libplacebo](https://code.videolan.org/videolan/libplacebo) |
| **Vulkan-Tools** | vulkaninfo | [KhronosGroup/Vulkan-Tools](https://github.com/KhronosGroup/Vulkan-Tools) |
| **Vulkan Video samples** | Decoder and encoder examples | [KhronosGroup/Vulkan-Video-Samples](https://github.com/KhronosGroup/Vulkan-Video-Samples) |
| **clinfo** | OpenCL platforms | [Oblomov/clinfo](https://github.com/Oblomov/clinfo) |
| **nvtop** | Load of all GPUs | [Syllo/nvtop](https://github.com/Syllo/nvtop) |
| **amdgpu_top** | Load of AMD GPUs | [Umio-Yasuno/amdgpu_top](https://github.com/Umio-Yasuno/amdgpu_top) |
| **radeontop** | Load of AMD GPUs, older | [clbr/radeontop](https://github.com/clbr/radeontop) |
| **Fluster** | Conformance tests of decoders | [fluendo/fluster](https://github.com/fluendo/fluster) |
| **Rockchip MPP** | Codecs of Rockchip SoCs | [rockchip-linux/mpp](https://github.com/rockchip-linux/mpp) |
| **jetson-ffmpeg** | FFmpeg codecs for Jetson | [Keylost/jetson-ffmpeg](https://github.com/Keylost/jetson-ffmpeg) |

## Bindings: FFmpeg

| Project | Description | Repository |
|---|---|---|
| **PyAV** | Python | [PyAV-Org/PyAV](https://github.com/PyAV-Org/PyAV) |
| **TorchCodec** | Python, frames as tensors | [meta-pytorch/torchcodec](https://github.com/meta-pytorch/torchcodec) |
| **typed-ffmpeg** | Python, command builder | [lucemia/typed-ffmpeg](https://github.com/lucemia/typed-ffmpeg) |
| **ffmpeg-python** | Python, command builder, dormant | [kkroening/ffmpeg-python](https://github.com/kkroening/ffmpeg-python) |
| **go-astiav** | Go | [asticode/go-astiav](https://github.com/asticode/go-astiav) |
| **ffmpeg-go** | Go, command builder | [u2takey/ffmpeg-go](https://github.com/u2takey/ffmpeg-go) |
| **rust-ffmpeg (ffmpeg-next)** | Rust | [zmwangx/rust-ffmpeg](https://github.com/zmwangx/rust-ffmpeg) |
| **rsmpeg** | Rust | [larksuite/rsmpeg](https://github.com/larksuite/rsmpeg) |
| **ffmpeg-sidecar** | Rust, subprocess | [nathanbabcock/ffmpeg-sidecar](https://github.com/nathanbabcock/ffmpeg-sidecar) |
| **node-av** | Node.js, complete N-API binding | [seydx/node-av](https://github.com/seydx/node-av) |
| **beamcoder** | Node.js, dormant | [Streampunk/beamcoder](https://github.com/Streampunk/beamcoder) |
| **fluent-ffmpeg** | Node.js, command builder. Archived | [fluent-ffmpeg/node-fluent-ffmpeg](https://github.com/fluent-ffmpeg/node-fluent-ffmpeg) |
| **ffmpeg.wasm** | Browser, WebAssembly | [ffmpegwasm/ffmpeg.wasm](https://github.com/ffmpegwasm/ffmpeg.wasm) |
| **libav.js** | Browser, WebAssembly | [Yahweasel/libav.js](https://github.com/Yahweasel/libav.js) |
| **JavaCPP Presets** | Java, C API | [bytedeco/javacpp-presets](https://github.com/bytedeco/javacpp-presets) |
| **JavaCV** | Java, high level | [bytedeco/javacv](https://github.com/bytedeco/javacv) |
| **FFmpeg.AutoGen** | C# | [Ruslan-B/FFmpeg.AutoGen](https://github.com/Ruslan-B/FFmpeg.AutoGen) |
| **FFMpegCore** | C#, subprocess | [rosenbjerg/FFMpegCore](https://github.com/rosenbjerg/FFMpegCore) |
| **FFmpegKit** | Android, iOS. Archived | [arthenica/ffmpeg-kit](https://github.com/arthenica/ffmpeg-kit) |
| **VideoIO.jl** | Julia | [JuliaIO/VideoIO.jl](https://github.com/JuliaIO/VideoIO.jl) |
| **PHP-FFMpeg** | PHP | [PHP-FFMpeg/PHP-FFMpeg](https://github.com/PHP-FFMpeg/PHP-FFMpeg) |
| **Membrane** | Elixir, media framework | [membraneframework/membrane_core](https://github.com/membraneframework/membrane_core) |

## Bindings: GStreamer and LibVLC

| Project | Description | Repository |
|---|---|---|
| **gstreamer-rs** | Rust, official | [gitlab.freedesktop.org/gstreamer/gstreamer-rs](https://gitlab.freedesktop.org/gstreamer/gstreamer-rs) |
| **go-gst** | Go | [go-gst/go-gst](https://github.com/go-gst/go-gst) |
| **PyGObject** | Python | [gitlab.gnome.org/GNOME/pygobject](https://gitlab.gnome.org/GNOME/pygobject) |
| **node-gtk** | Node.js, introspection | [romgrk/node-gtk](https://github.com/romgrk/node-gtk) |
| **Gir.Core** | C# | [gircore/gir.core](https://github.com/gircore/gir.core) |
| **gst1-java-core** | Java | [gstreamer-java/gst1-java-core](https://github.com/gstreamer-java/gst1-java-core) |
| **haskell-gi** | Haskell | [haskell-gi/haskell-gi](https://github.com/haskell-gi/haskell-gi) |
| **ruby-gnome** | Ruby | [ruby-gnome/ruby-gnome](https://github.com/ruby-gnome/ruby-gnome) |
| **libvlcpp** | C++ | [code.videolan.org/videolan/libvlcpp](https://code.videolan.org/videolan/libvlcpp) |
| **LibVLCSharp** | C# | [code.videolan.org/videolan/LibVLCSharp](https://code.videolan.org/videolan/LibVLCSharp) |
| **VLCKit** | Swift, Objective-C | [code.videolan.org/videolan/VLCKit](https://code.videolan.org/videolan/VLCKit) |
| **vlcj** | Java | [caprica/vlcj](https://github.com/caprica/vlcj) |
| **python-vlc** | Python | [oaubert/python-vlc](https://github.com/oaubert/python-vlc) |
| **libvlc-go** | Go | [adrg/libvlc-go](https://github.com/adrg/libvlc-go) |
| **vlc-rs** | Rust, dormant | [garkimasera/vlc-rs](https://github.com/garkimasera/vlc-rs) |
| **koffi** | Node.js, dynamic FFI used in our examples | [Koromix/koffi](https://github.com/Koromix/koffi) |
| **go4vl** | Go, V4L2 | [vladimirvivien/go4vl](https://github.com/vladimirvivien/go4vl) |
| **cpal** | Rust, audio devices | [RustAudio/cpal](https://github.com/RustAudio/cpal) |
| **pipewire-rs** | Rust, PipeWire | [gitlab.freedesktop.org/pipewire/pipewire-rs](https://gitlab.freedesktop.org/pipewire/pipewire-rs) |

## Analysis, tracing, diagnostics

| Project | Description | Repository |
|---|---|---|
| **MediaInfo** | Description of files | [MediaArea/MediaInfo](https://github.com/MediaArea/MediaInfo) |
| **MediaConch** | Conformance of files | [MediaArea/MediaConch_SourceCode](https://github.com/MediaArea/MediaConch_SourceCode) |
| **MKVToolNix** | Matroska tools | [codeberg.org/mbunkus/mkvtoolnix](https://codeberg.org/mbunkus/mkvtoolnix) |
| **ExifTool** | Metadata | [exiftool/exiftool](https://github.com/exiftool/exiftool) |
| **Wireshark** | Network analysis | [gitlab.com/wireshark/wireshark](https://gitlab.com/wireshark/wireshark) |
| **tcpdump** | Packet capture | [the-tcpdump-group/tcpdump](https://github.com/the-tcpdump-group/tcpdump) |
| **iperf3** | Network capacity | [esnet/iperf](https://github.com/esnet/iperf) |
| **bpftrace** | Scripts for eBPF | [bpftrace/bpftrace](https://github.com/bpftrace/bpftrace) |
| **BCC** | eBPF tools | [iovisor/bcc](https://github.com/iovisor/bcc) |
| **trace-cmd** | Front end of ftrace | [git.kernel.org/pub/scm/utils/trace-cmd/trace-cmd.git](https://git.kernel.org/pub/scm/utils/trace-cmd/trace-cmd.git) |
| **KernelShark** | Graphs of kernel traces | [git.kernel.org/pub/scm/utils/trace-cmd/kernel-shark.git](https://git.kernel.org/pub/scm/utils/trace-cmd/kernel-shark.git) |
| **Perfetto** | Traces of the complete system | [google/perfetto](https://github.com/google/perfetto) |
| **Hotspot** | Graphical view of perf | [KDAB/hotspot](https://github.com/KDAB/hotspot) |
| **FlameGraph** | Flame graphs | [brendangregg/FlameGraph](https://github.com/brendangregg/FlameGraph) |
| **Heaptrack** | Memory allocations | [KDE/heaptrack](https://github.com/KDE/heaptrack) |
| **Tracy** | Frame profiler | [wolfpld/tracy](https://github.com/wolfpld/tracy) |
| **RenderDoc** | Graphics debugger | [baldurk/renderdoc](https://github.com/baldurk/renderdoc) |
| **rtptools** | Record and replay RTP | [irtlab/rtptools](https://github.com/irtlab/rtptools) |
| **Graphviz** | Drawing of pipeline graphs | [gitlab.com/graphviz/graphviz](https://gitlab.com/graphviz/graphviz) |
| **virtme-ng** | Kernel tests in a virtual machine, used by our laboratory | [arighi/virtme-ng](https://github.com/arighi/virtme-ng) |
