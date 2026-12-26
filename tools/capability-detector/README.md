# capability-detector

Builds the codec capability matrix of a machine and separates five levels of evidence: theory, driver, library, application, tested. See chapter 34 of the encyclopedia.

```bash
python3 tools/capability-detector/capdetect.py                      # Markdown on the terminal
python3 tools/capability-detector/capdetect.py -o out               # matrix.md, matrix.json, matrix.csv
python3 tools/capability-detector/capdetect.py --no-test            # no engine is started
python3 tools/capability-detector/capdetect.py --ffmpeg ffmpeg9 --api vulkan nvidia
tests/run.sh tests/accel-tools.gpu.sh                               # in the laboratory
```

| Need | Used for | If missing |
|---|---|---|
| FFmpeg with software encoders | Library level and tests | No result |
| C compiler, libva, ffnvcodec, Vulkan headers | Driver level (programs of `examples/gpu-detection`) | `?` in the driver column |
| GStreamer | Application level | `no` in the application column |
| numpy | PSNR of streams that are not bit-exact | Only bit-exact results pass |

- The user must be able to open the render node (`render` group). Root is not needed.
- A test passes only if the engine produced correct pictures: decoders are compared with a software decoder (at least 38 dB), encoders with the source (at least 28 dB).
- The theory table covers a few Intel and NVIDIA generations. An unknown GPU gives `?`.
- `sample/` contains the result of the laboratory machine with FFmpeg 7.1 and 9.1.
