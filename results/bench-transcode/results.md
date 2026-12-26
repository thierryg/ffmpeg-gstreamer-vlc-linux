300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## transcode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| CPU only | 1 | 134 | 59.80 | 7.9 | - | 5 % |
| VA-API, frames copied twice | 1 | 235 | 6.31 | 1.5 | render 37 %, video 64 % | 39 % |
| VA-API, zero-copy | 1 | 328 | 1.02 | 0.3 | render 49 %, video 83 % | 2 % |
| NVIDIA, frames copied twice | 1 | 312 | 1.84 | 0.5 | enc 73 %, dec 45 %, 22 W | 9 % |
| NVIDIA, zero-copy | 1 | 314 | 0.81 | 0.2 | enc 74 %, dec 42 %, 22 W | 2 % |
