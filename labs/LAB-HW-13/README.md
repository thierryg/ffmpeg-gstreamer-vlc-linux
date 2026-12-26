# LAB-HW-13: Compare hardware and software encoding

## Objective

Compare encoders at the same bitrate with three measures: quality (VMAF), speed, and CPU time. Time: 30 minutes.

## Prerequisites

- One GPU with an encoder, FFmpeg with libvmaf, and Internet access for the VMAF model.

## Source code

[`run.gpu.sh`](run.gpu.sh) creates a lossless source, encodes it with each encoder, and prints a Markdown table.

## Procedure

1. Run `tests/run.sh labs/LAB-HW-13/run.gpu.sh`.
2. Replace the source with 10 seconds of your own content.
3. Change the bitrate to 2 and 8 Mbit/s. Draw VMAF against bitrate for two encoders.
4. Add `-preset p7 -multipass fullres` to NVENC, and `-preset slow` to `libx264`.

## Expected results

| Encoder | kbit/s | VMAF | Frames/s | CPU time, s |
|---|--:|--:|--:|--:|
| libx264 veryfast | 4689 | 89.5 | 19 | 14.0 |
| libx264 medium | 4735 | 91.9 | 17 | 25.6 |
| h264_vaapi (Intel) | 4402 | 91.0 | 51 | 8.9 |
| h264_qsv (Intel) | 4138 | 90.7 | 54 | 10.1 |
| h264_nvenc p5 hq | 4952 | 92.0 | 43 | 8.3 |
| libx265 medium | 5194 | 93.9 | 8 | 38.6 |
| hevc_vaapi (Intel) | 4203 | 84.9 | 55 | 9.6 |
| hevc_nvenc p5 hq | 4975 | 91.6 | 48 | 8.8 |
| libsvtav1 preset 8 | 5462 | 94.1 | 15 | 30.9 |

`av1_nvenc` fails with `No capable devices found` on the GPU of the laboratory. This is a correct result: the encoder is compiled, but the chip does not have it.

## Validation

- Compare only lines with nearly the same bitrate.
- The hardware lines use less CPU time. The rest of this time is the decoding of the FFV1 source.

## Troubleshooting

| Symptom | Action |
|---|---|
| Empty VMAF column | The model was not found: `no such built-in model` means that libvmaf was built without models; give `model=path=FILE` |
| VMAF near 60 with a good picture | The two files are not aligned: compare the number of frames and use `setpts=PTS-STARTPTS` |
| Frames per second vary | Another program uses the machine: repeat three times and keep the median |
