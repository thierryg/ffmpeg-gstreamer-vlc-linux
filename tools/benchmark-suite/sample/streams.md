300 frames 1920x1080 (compressed input: 2 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## streams

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| VA-API, zero-copy | 1 | 246 | 1.95 | 0.5 | render 42 %, video 76 % | 8 % |
| VA-API, zero-copy | 2 | 436 | 1.92 | 0.8 | render 76 %, video 136 % | 17 % |
| VA-API, zero-copy | 4 | 424 | 2.04 | 0.9 | render 74 %, video 133 % | 12 % |
| VA-API, zero-copy | 8 | 439 | 2.09 | 0.9 | render 81 %, video 142 % | 14 % |
| NVIDIA, zero-copy | 1 | 294 | 1.17 | 0.3 | enc 47 %, dec 28 %, 21 W | 2 % |
| NVIDIA, zero-copy | 2 | 300 | 1.46 | 0.4 | enc 74 %, dec 60 %, 22 W | 11 % |
| NVIDIA, zero-copy | 4 | 309 | 1.64 | 0.5 | enc 79 %, dec 52 %, 23 W | 0 % |
| NVIDIA, zero-copy | 8 | 318 | 1.81 | 0.6 | enc 87 %, dec 48 %, 24 W | 2 % |
| CPU only | 1 | 122 | 62.89 | 7.7 | - | 13 % |
| CPU only | 2 | 144 | 73.77 | 10.5 | - | 6 % |
| CPU only | 4 | 176 | 71.87 | 12.6 | - | 4 % |
| CPU only | 8 | 158 | 72.95 | 11.6 | - | 19 % |
