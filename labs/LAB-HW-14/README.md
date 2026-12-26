# LAB-HW-14: Measure CPU and GPU Utilization

## Objective

Measure, for one process, the CPU time, the memory, and the busy time of each GPU engine. Recognize a software decode, a hardware decode, and a zero-copy transcode from these numbers only.

## Prerequisites

- The laboratory image, or a PC with `ffmpeg`, `libva-dev`, `vainfo`, `pkg-config`, `gcc`.
- Read and write access to the render node (group `render`). No root.
- Kernel 5.19 or later for the engine counters of `i915`; no root is needed for your own processes.

## Source code

- `loadwatch.py`: reads `/proc/PID/stat` and `/proc/PID/fdinfo`, and `nvidia-smi` for NVIDIA.
- `run.gpu.sh`: creates a stream and runs the cases.

## Procedure

1. Run:

```bash
tests/run.sh labs/LAB-HW-14/run.gpu.sh
```

2. For each case, note the CPU cores and the busiest engine.
3. Remove `-hwaccel_output_format vaapi` in the script and run it again. Explain the change of the CPU column.
4. Use the tool on your own command: `python3 labs/LAB-HW-14/loadwatch.py ffmpeg ...`

## Expected results

```text
--- software decode
    s CPU cores    MiB  engines
  0.5      3.60    192  -
  1.0      7.37    198  -
--- VA-API decode
    s CPU cores    MiB  engines
  0.5      0.60    130  video 78 %
  1.0      0.34    130  video 101 %
  1.5      0.40    130  video 99 %
  2.0      0.42    130  video 100 %
  2.5      0.52    130  video 99 %
--- VA-API transcode
    s CPU cores    MiB  engines
  0.5      0.62    133  render 35 %, video 60 %
  1.0      0.34    134  render 51 %, video 78 %
  1.5      0.38    134  render 49 %, video 76 %
  2.0      0.38    134  render 51 %, video 76 %
  2.5      0.32    134  render 49 %, video 77 %
  3.0      0.34    134  render 52 %, video 77 %
  3.5      0.36    134  render 50 %, video 78 %
--- NVIDIA transcode
    s CPU cores    MiB  engines
  0.5      0.84    341  sm 0 %, dec 0 %, enc 0 %, 8.08 W
  1.0      0.15    341  sm 9 %, dec 49 %, enc 100 %, 14.84 W
  1.6      0.21    341  sm 9 %, dec 49 %, enc 100 %, 20.83 W
  2.1      0.17    341  sm 9 %, dec 52 %, enc 100 %, 21.51 W
  2.6      0.15    341  sm 9 %, dec 52 %, enc 100 %, 21.56 W
  3.1      0.17    341  sm 9 %, dec 51 %, enc 100 %, 21.60 W
  3.7      0.21    226  sm 9 %, dec 51 %, enc 100 %, 21.39 W
PASS
```

The engine `video` near 100 % means that the codec engine is the bottleneck: a faster CPU changes nothing. The engine `render` works during the encode because this entry point runs a part of the mode decision on the shaders.

## Validation

- Software decode: several cores, no engine.
- Hardware decode: less than one core, `video` active.
- Transcode: `video` and `render` active, CPU still below one core.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| No engine line on Intel | Old kernel, or driver without fdinfo | `intel_gpu_top` as root |
| `video` is 0 % but `-hwaccel` is given | FFmpeg returned to software | `-v verbose`; test the profile |
| More than 100 % | Two engines (`vcs0`, `vcs1`) are added | Normal |
