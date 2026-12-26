300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## encode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| x264 veryfast | 1 | 74 | 66.46 | 5.3 | - | 27 % |
| x264 medium | 1 | 44 | 157.29 | 6.9 | - | 14 % |
| h264_vaapi | 1 | 169 | 7.85 | 1.3 | render 44 %, video 40 % | 65 % |
| h264_qsv medium | 1 | 261 | 6.70 | 1.8 | render 46 %, video 38 % | 8 % |
| h264_nvenc p4 | 1 | 245 | 3.04 | 0.8 | enc 74 %, dec 0 %, 19 W | 2 % |
| x265 fast | 1 | 12 | 156.21 | 1.8 | - | 12 % |
| hevc_vaapi | 1 | 127 | 6.93 | 0.9 | render 82 %, video 11 % | 3 % |
| hevc_nvenc p4 | 1 | 190 | 3.09 | 0.6 | enc 40 %, dec 0 %, 17 W | 2 % |
| SVT-AV1 preset 8 | 1 | 31 | 271.74 | 8.4 | - | 21 % |
