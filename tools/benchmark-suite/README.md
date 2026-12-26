# benchmark-suite

Compares software and hardware decoding, encoding, scaling, transcoding with and without copies, and several streams at the same time. Chapter 32 of the encyclopedia explains the method and the results.

```bash
python3 tools/benchmark-suite/bench.py --list
python3 tools/benchmark-suite/bench.py -o out -r 5                    # everything that works here
python3 tools/benchmark-suite/bench.py --group streams --streams 1 4 8
python3 tools/benchmark-suite/bench.py --input my-video.mp4 --group encode
LAB_TIMEOUT=2400 tests/run.sh tests/accel-bench.gpu.sh                 # in the laboratory
```

| Column | Source | Remark |
|---|---|---|
| frames/s | Wall time, with the start of the process | `--loop` makes the input longer, to hide the start |
| CPU ms/frame | `getrusage` of the child | The best value on a shared machine: it depends little on the other processes |
| GPU engines | `/proc/PID/fdinfo` (Intel, AMD), `nvidia-smi` (NVIDIA) | fdinfo counts only this process; nvidia-smi counts the whole GPU |
| spread | (max − min) / median of the frames/s | Above 10 %: repeat on a quiet machine |

The default picture is a zoom in a fractal with light noise. It is reproducible, but it is not a film: use `--input` with your own content before a decision.
