300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## filter

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| scale 720p CPU bicubic | 1 | 469 | 7.68 | 3.5 | - | 26 % |
| scale 720p VA-API, with transfers | 1 | 176 | 5.74 | 1.0 | render 3 % | 16 % |
| scale 720p VA-API, inside GPU chain | 1 | 689 | 0.86 | 0.6 | render 11 %, video 87 % | 11 % |
| scale 720p CUDA, inside GPU chain | 1 | 518 | 0.60 | 0.3 | enc 0 %, dec 59 %, 22 W | 74 % |
