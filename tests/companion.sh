#!/bin/bash
# Tools of chapter 19 that need no virtual machine: libmpv, OpenCV with GStreamer, stress-ng, noise reduction.
#   IMAGE=multimedia-lab-tools tests/run.sh tests/companion.sh
set -u
SRC=$PWD; rc=0; ok() { echo "PASS $1"; }; ko() { echo "FAIL $1"; rc=1; }
cd "$(mktemp -d)" || exit 1
echo "== libmpv, OpenCV"
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=30:duration=2 -f lavfi -i sine=440:d=2 -pix_fmt yuv420p v.mp4
# shellcheck disable=SC2046
gcc -Wall "$SRC/examples/companion/mpv_probe.c" -o mp $(pkg-config --cflags --libs mpv) && ./mp v.mp4 && ok libmpv || ko libmpv
python3 "$SRC/examples/companion/cv_gst.py" ball.mp4 2>&1 | tail -2; [ -s ball.mp4 ] && ok opencv || ko opencv
echo "== noise reduction and echo cancellation"
level() { sox "$1" -n trim "$2" 0.5 stat 2>&1 | awk '/RMS     amp/{printf "%.1f dBFS\n", 20*log($3+1e-9)/log(10)}'; }
sox -n -r 48000 -c 1 noise.wav synth 6 whitenoise gain -30
sox -n -r 48000 -c 1 tone.wav synth 3 sine 440 gain -12 pad 3 0
sox -m -v 1 noise.wav -v 1 tone.wav noisy.wav
ffmpeg -v error -y -i noisy.wav -af afftdn=nr=20:nf=-35 fft.wav
gst-launch-1.0 -q filesrc location=noisy.wav ! wavparse ! audioconvert ! audioresample \
    ! audio/x-raw,format=S16LE,rate=48000,channels=1 ! webrtcdsp echo-cancel=false gain-control=false \
      noise-suppression-level=very-high high-pass-filter=false ! wavenc ! filesink location=rtc.wav
for f in noisy fft rtc; do echo "$f: noise alone $(level $f.wav 2), tone + noise $(level $f.wav 4.5)"; done
python3 - <<'P'
# far.wav: what the loudspeaker plays; near.wav: the same, delayed by 40 ms and 12 dB lower
import wave, numpy as np
r = np.random.default_rng(1); n = 48000 * 8
x = np.convolve(r.standard_normal(n), np.ones(12) / 12, "same")
x *= np.repeat(r.uniform(.2, 1, n // 4800), 4800) * .25 / np.abs(x).max()
y = np.concatenate([np.zeros(1920), x[:-1920]]) * .25
for name, s in (("far", x), ("near", y)):
    with wave.open(name + ".wav", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000); w.writeframes((s * 32767).astype("<i2").tobytes())
P
C="audioconvert ! audioresample ! audio/x-raw,format=S16LE,rate=48000,channels=1"
timeout 30 gst-launch-1.0 -q filesrc location=far.wav ! wavparse ! $C ! webrtcechoprobe name=p ! fakesink sync=true \
    filesrc location=near.wav ! wavparse ! $C ! identity sync=true ! webrtcdsp probe=p noise-suppression=false gain-control=false ! wavenc \
    ! filesink location=aec.wav
echo "echo at the microphone $(level near.wav 6), after webrtcdsp $(level aec.wav 6)"
echo "== stress"
stress-ng --cpu 2 --vm 1 --vm-bytes 128M -t 3s --metrics-brief 2>&1 | tail -4
exit $rc
