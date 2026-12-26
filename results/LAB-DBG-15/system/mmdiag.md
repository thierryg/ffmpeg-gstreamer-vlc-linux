# Multimedia diagnostic report

Mode: comprehensive. Anonymized: yes.

Discovery levels. **hardware**: pci, usb; **kernel**: system, gpu; **media**: audio, video, acceleration, network; **application**: ffmpeg, gstreamer, vlc, libraries, streaming.

## 1. System overview

| Item | Value |
|---|---|
| distribution | Debian GNU/Linux 13 (trixie) |
| kernel | 6.8.0-149-generic |
| architecture | x86_64 |
| hostname | HOST |
| session | - |
| cpu | 13th Gen Intel(R) Core(TM) i7-1360P |
| cpus | 16 |
| simd | sse2, ssse3, sse4_1, sse4_2, avx, avx2, avx_vnni |
| ram mib | 39766 |
| available mib | 12219 |
| groups | 110, audio, USER, render, video |

## 2. Hardware inventory

| Address | Kind | Class | Id | Name | Driver | Iommu group |
|---|---|---|---|---|---|---|
| 0000:00:02.0 | display | 0300 | 8086:a7a0 | Intel Corporation Raptor Lake-P [Iris Xe Graphics] (rev 04) | i915 | 0 |
| 0000:00:1f.3 | multimedia | 0403 | 8086:51ca | Intel Corporation Raptor Lake-P/U/H cAVS (rev 01) | snd_hda_intel | 15 |
| 0000:02:00.0 | display | 0302 | 10de:25bb | NVIDIA Corporation GA107GLM [RTX A500 Laptop GPU] (rev a1) | nvidia | 17 |

| Path | Interface | Class | Driver | Id | Name | Speed mbps | Serial |
|---|---|---|---|---|---|---|---|
| 3-2.1.1.4 | 3-2.1.1.4:1.0 | audio | snd-usb-audio | 0b0e:245e | Jabra Link 370 | 12 | SERIAL |
| 3-2.1.1.4 | 3-2.1.1.4:1.1 | audio | snd-usb-audio | 0b0e:245e | Jabra Link 370 | 12 | SERIAL |
| 3-2.1.1.4 | 3-2.1.1.4:1.2 | audio | snd-usb-audio | 0b0e:245e | Jabra Link 370 | 12 | SERIAL |
| 3-2.1.3 | 3-2.1.3:1.0 | audio | snd-usb-audio | 0b0e:0306 | Jabra EVOLVE LINK | 12 | SERIAL |
| 3-2.1.3 | 3-2.1.3:1.1 | audio | snd-usb-audio | 0b0e:0306 | Jabra EVOLVE LINK | 12 | SERIAL |
| 3-2.1.3 | 3-2.1.3:1.2 | audio | snd-usb-audio | 0b0e:0306 | Jabra EVOLVE LINK | 12 | SERIAL |
| 3-2.4 | 3-2.4:1.0 | video | uvcvideo | 046d:082d | HD Pro Webcam C920 | 480 | SERIAL |
| 3-2.4 | 3-2.4:1.1 | video | uvcvideo | 046d:082d | HD Pro Webcam C920 | 480 | SERIAL |
| 3-2.4 | 3-2.4:1.2 | audio | snd-usb-audio | 046d:082d | HD Pro Webcam C920 | 480 | SERIAL |
| 3-2.4 | 3-2.4:1.3 | audio | snd-usb-audio | 046d:082d | HD Pro Webcam C920 | 480 | SERIAL |
| 3-6 | 3-6:1.0 | video | uvcvideo | 0c45:6d22 | Integrated_Webcam_FHD | 480 | SERIAL |
| 3-6 | 3-6:1.1 | video | uvcvideo | 0c45:6d22 | Integrated_Webcam_FHD | 480 | SERIAL |

## 3. Driver inventory

| Driver | Devices |
|---|---|
| (none or virtual) | /dev/video0 |
| i915 | /dev/dri/renderD128, 0000:00:02.0 |
| nvidia | /dev/dri/renderD129, 0000:02:00.0 |
| snd-usb-audio | 3-2.1.1.4:1.0, 3-2.1.1.4:1.1, 3-2.1.1.4:1.2, 3-2.1.3:1.0, 3-2.1.3:1.1, 3-2.1.3:1.2, 3-2.4:1.2, 3-2.4:1.3 |
| snd_hda_intel | 0000:00:1f.3 |
| uvcvideo | /dev/video1, /dev/video2, /dev/video3, /dev/video4, 3-2.4:1.0, 3-2.4:1.1, 3-6:1.0, 3-6:1.1 |

## 4. Audio device inventory

Sound server: none. Streams now running in ALSA: 0.

| Card | Id | Driver | Playback | Capture |
|---|---|---|---|---|
| 0 | PCH | snd_hda_intel | pcmC0D0p, pcmC0D3p, pcmC0D7p, pcmC0D8p, pcmC0D9p | pcmC0D0c |
| 1 | LINK | snd-usb-audio | pcmC1D0p | pcmC1D0c |
| 2 | J370 | snd-usb-audio | pcmC2D0p | pcmC2D0c |
| 3 | C920 | snd-usb-audio | - | pcmC3D0c |

None.

## 5. Video device inventory

| Node | Name | Driver | Index | Accessible |
|---|---|---|---|---|
| /dev/video0 | Virtual Camera | - | 0 | no |
| /dev/video1 | Integrated_Webcam_FHD: Integrat | uvcvideo | 0 | no |
| /dev/video2 | Integrated_Webcam_FHD: Integrat | uvcvideo | 1 | no |
| /dev/video3 | HD Pro Webcam C920 | uvcvideo | 0 | no |
| /dev/video4 | HD Pro Webcam C920 | uvcvideo | 1 | no |

| Node | Model | Driver |
|---|---|---|
| /dev/media0 | Integrated_Webcam_FHD: Integrat | uvcvideo |
| /dev/media1 | HD Pro Webcam C920 | uvcvideo |

## 6. GPU capabilities

| Node | Driver | Id | Pci | Accessible |
|---|---|---|---|---|
| /dev/dri/renderD128 | i915 | 8086:a7a0 | 0000:00:02.0 | yes |
| /dev/dri/renderD129 | nvidia | 10de:25bb | 0000:02:00.0 | yes |

| Name | Driver | Memory | Uuid |
|---|---|---|---|
| NVIDIA RTX A500 Laptop GPU | 580.196.07 | 4096 MiB | UUID |

| Name | Driver |
|---|---|
| Intel(R) Iris(R) Xe Graphics (RPL-P) | Intel open-source Mesa driver |
| llvmpipe (LLVM 19.1.7, 256 bits) | llvmpipe |

## 7. Hardware acceleration capabilities

| Node | Driver | State | Decode | Encode |
|---|---|---|---|---|
| /dev/dri/renderD128 | Intel iHD driver for Intel(R) Gen Graphics - 25.2.3 () | initialized | AV1Profile0, H264ConstrainedBaseline, H264High, H264Main, HEVCMain, HEVCMain10, HEVCMain12, HEVCMain422_10, HEVCMain422_12, HEVCMain444, HEVCMain444_10, HEVCMain444_12, HEVCSccMain, HEVCSccMain10, HEVCSccMain444, HEVCSccMain444_10, JPEGBaseline, MPEG2Main, MPEG2Simple, VC1Advanced, VC1Main, VC1Simple, VP8Version0_3, VP9Profile0, VP9Profile1, VP9Profile2, VP9Profile3 | H264ConstrainedBaseline, H264High, H264Main, HEVCMain, HEVCMain10, HEVCMain12, HEVCMain422_10, HEVCMain422_12, HEVCMain444, HEVCMain444_10, HEVCSccMain, HEVCSccMain10, HEVCSccMain444, HEVCSccMain444_10, MPEG2Main, MPEG2Simple, VP9Profile0, VP9Profile1, VP9Profile2, VP9Profile3 |
| /dev/dri/renderD129 | - | failed | - | - |

Tests executed:

| Device | Api | Codec | Operation | Status | Reason |
|---|---|---|---|---|---|
| /dev/dri/renderD128 | VA-API | h264 | encode | tested | - |
| /dev/dri/renderD128 | VA-API | hevc | encode | tested | - |
| /dev/dri/renderD128 | VA-API | av1 | encode | failed | [av1_vaapi] No usable encoding entrypoint found for profile VAProfileAV1Profile0 (32). |
| /dev/dri/renderD128 | VA-API | vp9 | encode | tested | - |
| /dev/dri/renderD129 | VA-API | all | encode | failed | [AVHWDeviceContext] Failed to initialise VAAPI connection: -1 (unknown libva error). |
| /dev/nvidia0 | NVENC | h264 | encode | tested | - |
| /dev/nvidia0 | NVENC | hevc | encode | tested | - |
| /dev/nvidia0 | NVENC | av1 | encode | failed | [av1_nvenc] No capable devices found |

## 8. Codec compatibility

*exposed*: announced by the driver. *tested*: executed in this run.

| Device | Api | Codec | Decode | Encode |
|---|---|---|---|---|
| /dev/dri/renderD128 | VA-API | av1 | exposed | - |
| /dev/dri/renderD128 | VA-API | h264 | exposed | tested |
| /dev/dri/renderD128 | VA-API | hevc | exposed | tested |
| /dev/dri/renderD128 | VA-API | jpeg | exposed | - |
| /dev/dri/renderD128 | VA-API | mpeg2 | exposed | exposed |
| /dev/dri/renderD128 | VA-API | vc1 | exposed | - |
| /dev/dri/renderD128 | VA-API | vp8 | exposed | - |
| /dev/dri/renderD128 | VA-API | vp9 | exposed | tested |
| /dev/nvidia0 | NVENC | h264 | - | tested |
| /dev/nvidia0 | NVENC | hevc | - | tested |

## 9. GStreamer capabilities

| Item | Value |
|---|---|
| version | 1.26.2 |
| plugins | 279 |
| features | 1432 |
| hw elements | nvautogpuh264enc, nvautogpuh265enc, nvav1dec, nvh264dec, nvh264enc, nvh265dec, nvh265enc, nvjpegdec, nvmpeg2videodec, nvmpeg4videodec, nvmpegvideodec, nvvp8dec, nvvp9dec, qsvh264dec, qsvh264enc, qsvh265dec, qsvh265enc, qsvjpegdec, qsvjpegenc, qsvvp9dec, qsvvp9enc, vaav1dec, vah264dec, vah264enc, vah264lpenc, vah265dec, vah265enc, vah265lpenc, vajpegdec, vajpegenc, vampeg2dec, vapostproc, vavp8alphadecodebin, vavp8dec, vavp9alphadecodebin, vavp9dec, vavp9lpenc |
| missing common | - |

## 10. FFmpeg capabilities

| Item | Value |
|---|---|
| version | 7.1.6-0+deb13u1 |
| hwaccels | vdpau, cuda, vaapi, qsv, drm, opencl, vulkan |
| encoders | 225 |
| hw encoders | av1_nvenc, av1_qsv, av1_vaapi, h263_v4l2m2m, h264_nvenc, h264_qsv, h264_v4l2m2m, h264_vaapi, h264_vulkan, hevc_nvenc, hevc_qsv, hevc_v4l2m2m, hevc_vaapi, hevc_vulkan, mjpeg_qsv, mjpeg_vaapi, mpeg2_qsv, mpeg2_vaapi, mpeg4_v4l2m2m, vp8_v4l2m2m, vp8_vaapi, vp9_vaapi, vp9_qsv |
| decoders | 537 |
| hw decoders | av1_cuvid, av1_qsv, h263_v4l2m2m, h264_v4l2m2m, h264_qsv, h264_cuvid, hevc_qsv, hevc_v4l2m2m, hevc_cuvid, mjpeg_cuvid, mjpeg_qsv, mpeg1_v4l2m2m, mpeg1_cuvid, mpeg2_v4l2m2m, mpeg2_qsv, mpeg2_cuvid, mpeg4_v4l2m2m, mpeg4_cuvid, vc1_qsv, vc1_v4l2m2m, vc1_cuvid, vp8_v4l2m2m, vp8_cuvid, vp8_qsv, vp9_v4l2m2m, vp9_cuvid, vp9_qsv, vvc_qsv |
| filters | 555 |

## 11. VLC capabilities

| Item | Value |
|---|---|
| version | 3.0.24 |
| modules | 504 |
| hw modules | glconv_vaapi_drm, glconv_vaapi_wl, glconv_vaapi_x11, glconv_vdpau, vaapi, vaapi_drm, vaapi_filters, vdpau_adjust, vdpau_avcodec, vdpau_chroma, vdpau_deinterlace, vdpau_display, vdpau_sharpen |

## 12. Missing dependencies

| Command | Package |
|---|---|
| tcpdump | tcpdump |
| tshark | tshark |

Libraries found: alsa 1.2.14, libpipewire-0.3 1.4.2, libpulse 17.0, libcamera 0.4.0, libdrm 2.4.124, libva 1.22.0, vpl 2.14, vulkan 1.4.309, libavcodec 61.19.101, gstreamer-1.0 1.26.2, libvlc 3.0.24, x264 0.164.3108, x265 4.1, SvtAv1Enc 2.3.0, dav1d 1.5.1, opus 1.5.2, srt 1.5.4.

## 13. Detected problems

Hypotheses are starting points, not proofs.

| Severity | Area | Evidence | Hypothesis |
|---|---|---|---|
| error | permission | video node /dev/video0 is not accessible for this user | user not in the render or video group, or no active seat (ACL) |
| error | permission | video node /dev/video1 is not accessible for this user | user not in the render or video group, or no active seat (ACL) |
| error | permission | video node /dev/video2 is not accessible for this user | user not in the render or video group, or no active seat (ACL) |
| error | permission | video node /dev/video3 is not accessible for this user | user not in the render or video group, or no active seat (ACL) |
| error | permission | video node /dev/video4 is not accessible for this user | user not in the render or video group, or no active seat (ACL) |
| warning | audio | ALSA cards exist but no sound server answers | PipeWire is not running in this session, or the report runs in another session |
| warning | acceleration | VA-API does not initialize on /dev/dri/renderD129 | media driver missing, wrong LIBVA_DRIVER_NAME, or GPU without VA-API driver |
| info | bandwidth | camera HD Pro Webcam C920 is connected at 480 Mbit/s | raw formats are limited in size and rate; HD needs a compressed format |
| info | bandwidth | camera Integrated_Webcam_FHD is connected at 480 Mbit/s | raw formats are limited in size and rate; HD needs a compressed format |
| info | acceleration | VA-API av1 encode failed on /dev/dri/renderD128: [av1_vaapi] No usable encoding entrypoint found for profile VAProfileAV1Profile0 (32). | codec absent from this GPU, or driver and library versions do not match |
| info | acceleration | VA-API all encode failed on /dev/dri/renderD129: [AVHWDeviceContext] Failed to initialise VAAPI connection: -1 (unknown libva error). | codec absent from this GPU, or driver and library versions do not match |
| info | acceleration | NVENC av1 encode failed on /dev/nvidia0: [av1_nvenc] No capable devices found | codec absent from this GPU, or driver and library versions do not match |
| info | permission | 'dmesg --level=err,warn' was refused | this information needs more privileges |

## 14. Potential bottlenecks

| Severity | Evidence | Hypothesis |
|---|---|---|
| info | camera HD Pro Webcam C920 is connected at 480 Mbit/s | raw formats are limited in size and rate; HD needs a compressed format |
| info | camera Integrated_Webcam_FHD is connected at 480 Mbit/s | raw formats are limited in size and rate; HD needs a compressed format |

## 15. Recommended diagnostic commands

| Command | Needs root | Because |
|---|---|---|
| getfacl /dev/video0 | no | video node /dev/video0 is not accessible for this user |
| id | no | video node /dev/video0 is not accessible for this user |
| getfacl /dev/video1 | no | video node /dev/video1 is not accessible for this user |
| id | no | video node /dev/video1 is not accessible for this user |
| getfacl /dev/video2 | no | video node /dev/video2 is not accessible for this user |
| id | no | video node /dev/video2 is not accessible for this user |
| getfacl /dev/video3 | no | video node /dev/video3 is not accessible for this user |
| id | no | video node /dev/video3 is not accessible for this user |
| getfacl /dev/video4 | no | video node /dev/video4 is not accessible for this user |
| id | no | video node /dev/video4 is not accessible for this user |
| systemctl --user status pipewire wireplumber pipewire-pulse | no | ALSA cards exist but no sound server answers |
| vainfo --display drm --device /dev/dri/renderD129 | no | VA-API does not initialize on /dev/dri/renderD129 |
| lsusb -t | no | camera HD Pro Webcam C920 is connected at 480 Mbit/s |
| v4l2-ctl --list-formats-ext | no | camera HD Pro Webcam C920 is connected at 480 Mbit/s |
| lsusb -t | no | camera Integrated_Webcam_FHD is connected at 480 Mbit/s |
| v4l2-ctl --list-formats-ext | no | camera Integrated_Webcam_FHD is connected at 480 Mbit/s |
| sudo dmesg --level=err,warn | yes | 'dmesg --level=err,warn' was refused |

## 16. Graphs

See the SVG file of this report.

## 17. Raw data

See the JSON file of this report. Commands with problems:

| Argv | Status | Error |
|---|---|---|
| pw-dump | error | can't connect: Host is down |
| pactl, info | error | Connection failure: Connection refused pa_context_connect() failed: Connection refused |
| pactl, list, short, sources | error | Connection failure: Connection refused pa_context_connect() failed: Connection refused |
| pactl, list, short, sinks | error | Connection failure: Connection refused pa_context_connect() failed: Connection refused |
| jack_lsp | error | Cannot connect to server socket err = No such file or directory Cannot connect to server request channel jack server is not running or cannot be started JackShmReadWritePtr::~JackShmReadWritePtr - Ini |
| vainfo, --display, drm, --device, /dev/dri/renderD129 | error | libva info: VA-API version 1.22.0 libva info: Trying to open /usr/lib/x86_64-linux-gnu/dri/nvidia_drv_video.so libva info: va_openDriver() returns -1 vaInitialize failed with error code -1 (unknown li |
| dmesg, --level=err,warn | denied | dmesg: read kernel buffer failed: Operation not permitted |
