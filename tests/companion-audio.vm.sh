#!/bin/bash
# Tools of chapter 19: audio analysis, MIDI, portable audio on virtual cards. Root in the VM.
#   IMAGE=multimedia-lab-tools tests/run.sh tests/companion-audio.vm.sh
set -u
export HOME=/root TERM=xterm; SRC=$PWD; rc=0; ok() { echo "PASS $1"; }; ko() { echo "FAIL $1"; rc=1; }
ip link set lo up
cd "$(mktemp -d)" || exit 1
echo "== analysis"
sox -n -r 48000 -c 1 beat.wav synth 0.05 sine 880 fade 0 0.05 0.04 pad 0 0.45 repeat 15
sox -n -r 48000 -c 1 -b 16 a4.wav synth 3 pluck A4 gain -3
soxi beat.wav | sed -n '3,8p'
aubio pitch a4.wav | sed -n '60p'
aubio onset beat.wav | wc -l
sndfile-info a4.wav | grep -E 'Sample Rate|Frames|Format|Signal Max'
rubberband -q -t 1.5 -p 12 a4.wav up.wav && echo "after: $(soxi -D up.wav) s, $(aubio pitch up.wav | sed -n 90p)"
ecasound -i:a4.wav -efl:1000 -o:out.wav > eca.log 2>&1; [ -s out.wav ] && ok ecasound || { ko ecasound; tail -5 eca.log; }
echo "== MIDI"
python3 - <<'P'
import struct
ev = b"\x00\xff\x51\x03\x07\xa1\x20" + b"\x00\xc0\x00"              # tempo 120, piano
for n in (60, 64, 67, 72):
    ev += bytes([0, 0x90, n, 100, 0x60, 0x80, n, 0])                # note on, 96 ticks, note off
ev += b"\x00\xff\x2f\x00"
open("c.mid", "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 96) + b"MTrk" + struct.pack(">I", len(ev)) + ev)
P
midicsv c.mid | head -7
fluidsynth -qni -F c.wav -r 48000 /usr/share/sounds/sf2/TimGM6mb.sf2 c.mid > fs.log 2>&1
soxi -D c.wav; aubio pitch c.wav | sed -n '20p;70p'
modprobe snd-virmidi 2>/dev/null; modprobe snd-seq
aconnect -l | head -6
P=$(aconnect -l | sed -n "s/^client \([0-9]*\): 'Virtual Raw MIDI.*/\1/p" | head -1)
timeout 3 aseqdump -p "$P:0" > seq.txt & sleep .5; amidi -l | head -2
amidi -p "$(amidi -l | awk 'NR==2{print $2}')" -S '90 3C 64 80 3C 00'; aplaymidi -p "$P:0" c.mid; wait
head -5 seq.txt; grep -q 'Note on' seq.txt && ok midi || ko midi
echo "== portable audio on snd-aloop and snd-dummy"
modprobe snd-aloop; modprobe snd-dummy; aplay -l | grep ^card | cut -c1-70
gcc -O0 "$SRC/examples/companion/portable_audio.c" -o pa -lpthread -lm -ldl && (timeout 6 arecord -q -D hw:Loopback,1 -f S16_LE -r 48000 -c 2 -d 2 cap.wav &
    sleep .3; printf 'pcm.!default {\n type plug\n slave.pcm "hw:Loopback,0"\n}\n' > ~/.asoundrc; ./pa 3 | grep -vE "Plugin|: .*(Server|Kit|System)$" ; wait)
sox cap.wav -n remix 1 stat 2>&1 | grep -E 'Maximum amp|Rough'
echo "== alsabat"
timeout 40 alsabat -P plughw:Loopback,0 -C plughw:Loopback,1 -r 48000 -c 2 -F 997 2>&1 | tail -8
exit $rc
