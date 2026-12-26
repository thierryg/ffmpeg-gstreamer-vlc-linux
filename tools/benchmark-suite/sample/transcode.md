300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## transcode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| CPU only | 1 | 78 | 64.68 | 5.1 | - | 6 % |
| VA-API, frames copied twice | 1 | 168 | 8.74 | 1.5 | render 27 %, video 48 % | 2 % |
| VA-API, zero-copy | 1 | 280 | 1.59 | 0.5 | render 46 %, video 81 % | 0 % |
| NVIDIA, frames copied twice | 1 | 289 | 2.28 | 0.7 | enc 73 %, dec 46 %, 21 W | 10 % |
| NVIDIA, zero-copy | 1 | 308 | 0.86 | 0.3 | enc 74 %, dec 42 %, 22 W | 2 % |
