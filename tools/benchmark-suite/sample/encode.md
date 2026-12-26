300 frames 1920x1080 (compressed input: 4 times longer), median of 3 runs, ffmpeg version 7.1.6-0+deb13u1

## encode

| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |
|---|--:|--:|--:|--:|---|--:|
| x264 veryfast | 1 | 51 | 68.65 | 3.5 | - | 10 % |
| x264 medium | 1 | 18 | 173.99 | 2.9 | - | 23 % |
| h264_vaapi | 1 | 178 | 5.69 | 1.0 | render 34 %, video 33 % | 32 % |
| h264_qsv medium | 1 | 184 | 7.10 | 1.3 | render 35 %, video 31 % | 22 % |
| h264_nvenc p4 | 1 | 199 | 3.27 | 0.7 | enc 31 %, dec 0 %, 19 W | 15 % |
| x265 fast | 1 | 5 | 302.22 | 1.4 | - | 21 % |
| hevc_vaapi | 1 | 99 | 6.58 | 0.7 | render 76 %, video 11 % | 7 % |
| hevc_nvenc p4 | 1 | 185 | 3.46 | 0.6 | enc 53 %, dec 0 %, 18 W | 2 % |
| SVT-AV1 preset 8 | 1 | 19 | 281.33 | 5.3 | - | 30 % |
