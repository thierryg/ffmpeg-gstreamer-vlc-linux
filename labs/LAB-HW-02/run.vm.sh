#!/bin/bash
set -u; B=/dev/shm/alsa_enum
gcc -O2 -Wall -Werror -o $B examples/audio-enumeration/alsa_enum.c -lasound || exit 1
modprobe snd-aloop pcm_substreams=2; modprobe -q snd-usb-audio; sleep 1
$B --open | tee /tmp/a.txt; echo; $B --hints | tail -n +8 | grep -m6 CARD=
echo "--- busy device"
sleep 3 | aplay -q -D hw:Loopback,0,0 -f S16_LE -r 48000 -c 2 -t raw - & sleep 1
aplay -q -D hw:Loopback,0,1 -f S16_LE -r 48000 -c 2 -t raw -d 2 /dev/zero & sleep 0.5
$B --open | grep -A1 'hw:.*,0 .*play.*Loopback'; cat /proc/asound/Loopback/pcm0p/sub1/status | head -3; wait
n=$(aplay -l | grep -c '^card'); m=$(arecord -l | grep -c '^card'); s=$(sed -n 's/ PCM streams//p' /tmp/a.txt)
echo "aplay + arecord: $((n + m)), program: $s"; [ $((n + m)) = "$s" ] && echo PASS || { echo FAIL; exit 1; }
