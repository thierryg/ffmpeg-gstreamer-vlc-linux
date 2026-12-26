FFmpeg: ffmpeg version 9.1

## Intel Raptor Lake-P [Iris Xe Graphics]

PCI 8086:a7a0, kernel driver `i915` (6.8.0-149-generic), user-space driver: none

| api | codec | profile | bits | direction | max size | theory | driver | library | application | tested | detail |
|---|---|---|---|---|---|---|---|---|---|---|---|
| vulkan | MPEG-2 | Main | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | MPEG-2 | Main | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | H.264 | High | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | H.264 | High | 8 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | H.264 | High 10 | 10 | decode |  | no | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | H.264 | High 10 | 10 | encode |  | no | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | HEVC | Main | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | HEVC | Main | 8 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | HEVC | Main 10 | 10 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | HEVC | Main 10 | 10 | encode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_encode_queue extension! |
| vulkan | VP8 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | VP9 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | VP9 | 0 | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | VP9 | 2 | 10 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | VP9 | 2 | 10 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |
| vulkan | AV1 | Main | 8 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | AV1 | Main 10 | 10 | decode |  | yes | no | yes | no | no | Device does not support the VK_KHR_video_decode_queue extension! |
| vulkan | JPEG | Baseline | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | JPEG | Baseline | 8 | encode |  | yes | no | no | no | no | not in this build of FFmpeg |

## NVIDIA GA107GLM [RTX A500 Laptop GPU]

PCI 10de:25bb, kernel driver `nvidia` (6.8.0-149-generic), user-space driver: NVIDIA 580.196.07

| api | codec | profile | bits | direction | max size | theory | driver | library | application | tested | detail |
|---|---|---|---|---|---|---|---|---|---|---|---|
| nvidia | MPEG-2 | Main | 8 | decode | 4080x4080 | yes | yes | yes | yes | yes | PSNR 60.8 dB |
| nvidia | H.264 | High | 8 | decode | 4096x4096 | yes | yes | yes | yes | yes | bit-exact |
| nvidia | H.264 | High | 8 | encode | 4096x4096 | yes | yes | yes | yes | yes | PSNR 40.2 dB |
| nvidia | H.264 | High 10 | 10 | decode |  | no | no | yes | yes | no | Hardware is lacking required capabilities |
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
| vulkan | MPEG-2 | Main | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | H.264 | High | 8 | decode |  | yes | yes | yes | no | yes | bit-exact |
| vulkan | H.264 | High | 8 | encode |  | yes | yes | yes | no | yes | PSNR 39.4 dB |
| vulkan | H.264 | High 10 | 10 | decode |  | no | ? | yes | no | no | Task finished with error: Invalid argument |
| vulkan | H.264 | High 10 | 10 | encode |  | no | ? | yes | no | no | No supported profiles for given format |
| vulkan | HEVC | Main | 8 | decode |  | yes | yes | yes | no | yes | bit-exact |
| vulkan | HEVC | Main | 8 | encode |  | yes | yes | yes | no | yes | PSNR 40.2 dB |
| vulkan | HEVC | Main 10 | 10 | decode |  | yes | ? | yes | no | yes | bit-exact |
| vulkan | HEVC | Main 10 | 10 | encode |  | yes | ? | yes | no | yes | PSNR 40.3 dB |
| vulkan | VP8 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | VP9 | 0 | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | VP9 | 2 | 10 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |
| vulkan | AV1 | Main | 8 | decode |  | yes | yes | yes | no | yes | bit-exact |
| vulkan | AV1 | Main 10 | 10 | decode |  | yes | ? | yes | no | yes | bit-exact |
| vulkan | JPEG | Baseline | 8 | decode |  | yes | no | yes | no | no | Task finished with error: Invalid argument |

