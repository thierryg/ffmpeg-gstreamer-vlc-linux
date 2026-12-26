300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## filter

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| scale 720p CPU bicubic | 1 | 772 | 6.25 | 4.8 | - | 10 % |
| scale 720p VA-API, with transfers | 1 | 332 | 4.05 | 1.4 | render 6 % | 43 % |
| scale 720p VA-API, inside GPU chain | 1 | 767 | 0.62 | 0.5 | render 12 %, video 87 % | 2 % |
| scale 720p CUDA, inside GPU chain | 1 | 515 | 0.69 | 0.4 | enc 0 %, dec 53 %, 21 W | 69 % |
