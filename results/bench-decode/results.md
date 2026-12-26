300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## decode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| h264 CPU, all threads | 1 | 937 | 9.44 | 8.8 | - | 4 % |
| h264 CPU, 1 thread | 1 | 175 | 5.82 | 1.0 | - | 13 % |
| h264 VA-API, stays on GPU | 1 | 787 | 0.43 | 0.3 | video 89 % | 4 % |
| h264 VA-API, copied back | 1 | 284 | 3.82 | 1.1 | video 43 % | 1 % |
| h264 QSV, stays on GPU | 1 | 743 | 0.39 | 0.3 | video 84 % | 0 % |
| h264 NVDEC, stays on GPU | 1 | 504 | 0.59 | 0.3 | enc 0 %, dec 70 %, 18 W | 1 % |
| h264 NVDEC, copied back | 1 | 509 | 1.04 | 0.5 | enc 0 %, dec 70 %, 19 W | 16 % |
| hevc CPU, all threads | 1 | 306 | 11.53 | 3.7 | - | 26 % |
| hevc VA-API, stays on GPU | 1 | 1336 | 0.48 | 0.6 | video 81 % | 9 % |
| hevc NVDEC, stays on GPU | 1 | 877 | 0.67 | 0.6 | enc 0 %, dec 67 %, 20 W | 5 % |
