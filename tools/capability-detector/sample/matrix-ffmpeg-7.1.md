FFmpeg: ffmpeg version 7.1.6-0+deb13u1

## Intel Raptor Lake-P [Iris Xe Graphics]

PCI 8086:a7a0, kernel driver `i915` (6.8.0-149-generic), user-space driver: Intel iHD driver for Intel(R) Gen Graphics - 25.2.3 ()

| api | codec | profile | bits | direction | max size | theory | driver | library | application | tested | detail |
|---|---|---|---|---|---|---|---|---|---|---|---|
| vaapi | MPEG-2 | Main | 8 | decode | 2048x2048 | yes | yes | yes | yes | yes | PSNR 64.2 dB |
| vaapi | MPEG-2 | Main | 8 | encode | 2048x2048 | yes | yes | yes | no | yes | PSNR 37.3 dB |
| vaapi | H.264 | High | 8 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | H.264 | High | 8 | encode | 4096x4096 | yes | yes | yes | yes | yes | PSNR 39.6 dB |
| vaapi | H.264 | High 10 | 10 | decode |  | no | no | yes | yes | no | Task finished with error code: -22 (Invalid argument) |
| vaapi | H.264 | High 10 | 10 | encode |  | no | no | yes | yes | no | No usable encoding profile found. |
| vaapi | HEVC | Main | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | HEVC | Main | 8 | encode | 16384x12288 | yes | yes | yes | yes | yes | PSNR 39.4 dB |
| vaapi | HEVC | Main 10 | 10 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | HEVC | Main 10 | 10 | encode | 16384x12288 | yes | yes | yes | yes | yes | PSNR 39.4 dB |
| vaapi | VP8 | 0 | 8 | decode | 4096x4096 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | VP8 | 0 | 8 | encode |  | no | no | yes | no | no | No usable encoding entrypoint found for profile VAProfileVP8Version0_3 (14). |
| vaapi | VP9 | 0 | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | VP9 | 0 | 8 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 39.1 dB |
| vaapi | VP9 | 2 | 10 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | VP9 | 2 | 10 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 39.1 dB |
| vaapi | AV1 | Main | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | AV1 | Main | 8 | encode |  | no | no | yes | no | no | No usable encoding entrypoint found for profile VAProfileAV1Profile0 (32). |
| vaapi | AV1 | Main 10 | 10 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| vaapi | AV1 | Main 10 | 10 | encode |  | no | no | yes | no | no | No usable encoding entrypoint found for profile VAProfileAV1Profile0 (32). |
| vaapi | JPEG | Baseline | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | PSNR 66.1 dB |
| vaapi | JPEG | Baseline | 8 | encode | 16384x16384 | yes | yes | yes | yes | yes | PSNR 37.0 dB |
| qsv | MPEG-2 | Main | 8 | decode | 2048x2048 | yes | yes | yes | no | yes | PSNR 64.2 dB |
| qsv | MPEG-2 | Main | 8 | encode | 2048x2048 | yes | yes | yes | no | yes | PSNR 36.7 dB |
| qsv | H.264 | High | 8 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| qsv | H.264 | High | 8 | encode | 4096x4096 | yes | yes | yes | yes | yes | PSNR 39.0 dB |
| qsv | H.264 | High 10 | 10 | decode |  | no | no | yes | yes | no | video_get_buffer: image parameters invalid |
| qsv | H.264 | High 10 | 10 | encode |  | no | no | yes | yes | no | some encoding parameters are not supported by the QSV runtime. Please double check the input parameters. |
| qsv | HEVC | Main | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| qsv | HEVC | Main | 8 | encode | 16384x12288 | yes | yes | yes | yes | yes | PSNR 39.4 dB |
| qsv | HEVC | Main 10 | 10 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| qsv | HEVC | Main 10 | 10 | encode | 16384x12288 | yes | yes | yes | yes | yes | PSNR 39.5 dB |
| qsv | VP8 | 0 | 8 | decode | 4096x4096 | yes | yes | yes | no | yes | bit-exact |
| qsv | VP9 | 0 | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| qsv | VP9 | 0 | 8 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 39.1 dB |
| qsv | VP9 | 2 | 10 | decode | 16384x16384 | yes | yes | yes | yes | yes | bit-exact |
| qsv | VP9 | 2 | 10 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 39.1 dB |
| qsv | AV1 | Main | 8 | decode | 16384x16384 | yes | yes | yes | no | yes | bit-exact |
| qsv | AV1 | Main | 8 | encode |  | no | no | yes | no | no | some encoding parameters are not supported by the QSV runtime. Please double check the input parameters. |
| qsv | AV1 | Main 10 | 10 | decode | 16384x16384 | yes | yes | yes | no | yes | bit-exact |
| qsv | AV1 | Main 10 | 10 | encode |  | no | no | yes | no | no | some encoding parameters are not supported by the QSV runtime. Please double check the input parameters. |
| qsv | JPEG | Baseline | 8 | decode | 16384x16384 | yes | yes | yes | yes | yes | PSNR 66.1 dB |
| qsv | JPEG | Baseline | 8 | encode | 16384x16384 | yes | yes | yes | yes | yes | PSNR 36.9 dB |
| vulkan | MPEG-2 | Main | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | MPEG-2 | Main | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | H.264 | High | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | H.264 | High | 8 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | H.264 | High 10 | 10 | decode |  | no | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | H.264 | High 10 | 10 | encode |  | no | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | HEVC | Main | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | HEVC | Main | 8 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | HEVC | Main 10 | 10 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | HEVC | Main 10 | 10 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | VP8 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | VP9 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | VP9 | 0 | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | VP9 | 2 | 10 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | VP9 | 2 | 10 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | AV1 | Main | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | AV1 | Main 10 | 10 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | JPEG | Baseline | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | JPEG | Baseline | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |

## NVIDIA GA107GLM [RTX A500 Laptop GPU]

PCI 10de:25bb, kernel driver `nvidia` (6.8.0-149-generic), user-space driver: NVIDIA 580.196.07

| api | codec | profile | bits | direction | max size | theory | driver | library | application | tested | detail |
|---|---|---|---|---|---|---|---|---|---|---|---|
| nvidia | MPEG-2 | Main | 8 | decode | 4080x4080 | yes | yes | yes | yes | yes | PSNR 60.8 dB |
| nvidia | H.264 | High | 8 | decode | 4096x4096 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | H.264 | High | 8 | encode | 4096x4096 | yes | yes | yes | yes | yes | PSNR 40.4 dB |
| nvidia | H.264 | High 10 | 10 | decode |  | no | no | yes | yes | no | Task finished with error code: -22 (Invalid argument) |
| nvidia | H.264 | High 10 | 10 | encode |  | no | no | yes | yes | no | Provided device doesn't support required NVENC features |
| nvidia | HEVC | Main | 8 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | HEVC | Main | 8 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 40.5 dB |
| nvidia | HEVC | Main 10 | 10 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | HEVC | Main 10 | 10 | encode | 8192x8192 | yes | yes | yes | yes | yes | PSNR 40.6 dB |
| nvidia | VP8 | 0 | 8 | decode | 4096x4096 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | VP9 | 0 | 8 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | VP9 | 2 | 10 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | AV1 | Main | 8 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | AV1 | Main | 8 | encode |  | no | no | yes | no | no | Provided device doesn't support required NVENC features |
| nvidia | AV1 | Main 10 | 10 | decode | 8192x8192 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | AV1 | Main 10 | 10 | encode |  | no | no | yes | no | no | Provided device doesn't support required NVENC features |
| nvidia | JPEG | Baseline | 8 | decode | 32768x16384 | yes | yes | yes | yes | yes | PSNR 66.0 dB |
| vulkan | MPEG-2 | Main | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | H.264 | High | 8 | decode |  | yes | yes | yes | no | no | PSNR 21.5 dB |
| vulkan | H.264 | High | 8 | encode |  | yes | yes | yes | no | no | Error sending frames to consumers: Invalid argument |
| vulkan | H.264 | High 10 | 10 | decode |  | no | ? | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | H.264 | High 10 | 10 | encode |  | no | ? | yes | no | no | No supported profiles for given format |
| vulkan | HEVC | Main | 8 | decode |  | yes | yes | yes | no | yes | bit-exact |
| vulkan | HEVC | Main | 8 | encode |  | yes | yes | yes | no | no | Error sending frames to consumers: Invalid argument |
| vulkan | HEVC | Main 10 | 10 | decode |  | yes | ? | yes | no | yes | bit-exact |
| vulkan | HEVC | Main 10 | 10 | encode |  | yes | ? | yes | no | no | Error sending frames to consumers: Invalid argument |
| vulkan | VP8 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | VP9 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | VP9 | 2 | 10 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |
| vulkan | AV1 | Main | 8 | decode |  | yes | yes | yes | no | yes | bit-exact |
| vulkan | AV1 | Main 10 | 10 | decode |  | yes | ? | yes | no | yes | bit-exact |
| vulkan | JPEG | Baseline | 8 | decode |  | yes | no | yes | no | no | Task finished with error code: -22 (Invalid argument) |

