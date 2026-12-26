300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## decode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| h264 CPU, all threads | 1 | 399 | 10.98 | 4.4 | - | 26 % |
| h264 CPU, 1 thread | 1 | 95 | 10.09 | 0.9 | - | 17 % |
| h264 VA-API, stays on GPU | 1 | 565 | 0.79 | 0.5 | video 77 % | 28 % |
| h264 VA-API, copied back | 1 | 146 | 6.01 | 0.9 | video 37 % | 30 % |
| h264 QSV, stays on GPU | 1 | 599 | 0.62 | 0.4 | video 76 % | 12 % |
| h264 NVDEC, stays on GPU | 1 | 472 | 0.76 | 0.4 | enc 0 %, dec 61 %, 18 W | 8 % |
| h264 NVDEC, copied back | 1 | 318 | 1.33 | 0.4 | enc 0 %, dec 45 %, 17 W | 10 % |
| hevc CPU, all threads | 1 | 115 | 13.50 | 1.6 | - | 40 % |
| hevc VA-API, stays on GPU | 1 | 1124 | 0.60 | 0.6 | video 76 % | 12 % |
| hevc NVDEC, stays on GPU | 1 | 739 | 0.64 | 0.5 | enc 0 %, dec 43 %, 19 W | 21 % |
