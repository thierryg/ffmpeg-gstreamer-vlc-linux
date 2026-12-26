#!/bin/bash
# The VLC command line of chapter 13: conversion, stream output, snapshots, remote interfaces.
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; rc=0; cd "$(mktemp -d)" || exit 1
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
codecs() { ffprobe -v error -show_entries stream=codec_name -of csv=p=0 "$1" 2>/dev/null | sort -u | grep . | paste -sd,; }
want() { local c; c=$(codecs "$1"); [ "$c" = "$2" ]; ok $? "$3 ($c)"; }
V() { timeout 40 cvlc -q "$@" vlc://quit 2>/dev/null; }
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=25 -f lavfi -i sine=440:r=48000 -t 6 -c:v libx264 -pix_fmt yuv420p -g 25 -c:a aac in.mp4
ffmpeg -v error -f lavfi -i testsrc=size=160x90:rate=25 -t 6 -c:v libx264 -pix_fmt yuv420p logo.mp4; ffmpeg -v error -i logo.mp4 -frames:v 1 -pix_fmt rgba logo.png
V in.mp4 --sout '#std{access=file,mux=ts,dst=o.ts}'; want o.ts aac,h264 "remux"
V in.mp4 --sout '#transcode{vcodec=VP80,vb=800,scale=0.5,acodec=vorb,ab=128,channels=2}:std{access=file,mux=webm,dst=o.webm}'; want o.webm vorbis,vp8 "transcode to WebM"
V in.mp4 --sout '#transcode{vcodec=h264,venc=x264{preset=veryfast,profile=main,keyint=50},vb=1000,acodec=mp4a,ab=128}:std{access=file,mux=mp4,dst=o.mp4}'; want o.mp4 aac,h264 "transcode with x264 options"
V in.mp4 --no-sout-video --sout '#transcode{acodec=s16l,samplerate=16000,channels=1}:std{access=file,mux=wav,dst=o.wav}'; want o.wav pcm_s16le "extract the audio"
V in.mp4 --sout '#duplicate{dst=std{access=file,mux=ts,dst=a.ts},dst="transcode{vcodec=none,acodec=mp3,ab=128}:std{access=file,mux=raw,dst=b.mp3}"}'; want b.mp3 mp3 "duplicate, second branch"
V in.mp4 --sout '#transcode{vcodec=h264,vb=1500,acodec=none,sfilter="marq{marquee=ENCYCLOPEDIA,position=9,size=24}:logo{file=logo.png,position=6}"}:std{access=file,mux=mp4,dst=m.mp4}'; want m.mp4 h264 "text and logo"
ffmpeg -v error -i m.mp4 -vf 'select=eq(n\,60)' -frames:v 1 "$OLDPWD/results/vlc-marq.png"
V in.mp4 --start-time=2 --stop-time=4 --sout '#std{access=file,mux=mkv,dst=c.mkv}'; ffprobe -v error -show_entries format=duration -of csv=p=0 c.mkv; want c.mkv aac,h264 "cut without encoding"
mkdir s; V in.mp4 --vout=vdummy --aout=adummy --video-filter=scene --scene-format=png --scene-ratio=25 --scene-path=s --scene-prefix=f-; [ "$(ls s | wc -l)" -ge 5 ]; ok $? "scene: $(ls s | paste -sd' ')"
echo "== rc"
timeout 9 cvlc -q -I oldrc --rc-fake-tty --rc-host 127.0.0.1:4212 --aout=adummy --vout=vdummy in.mp4 2>/dev/null & sleep 1.5
exec 3<>/dev/tcp/127.0.0.1/4212; for c in status get_length "seek 4" get_time pause status info shutdown; do echo "> $c" >> rc.log; echo "$c" >&3; timeout .4 cat <&3 >> rc.log; done; exec 3>&-; wait
sed 's/^/  /' rc.log | head -50; grep -q '^4' rc.log && grep -q 'pause state: 4' rc.log; ok $? "rc interface"
echo "== http"
timeout 7 cvlc -q -I http --http-host 127.0.0.1 --http-port 8080 --http-password secret --aout=adummy --vout=vdummy --loop in.mp4 2>/dev/null & sleep 2.5
curl -s -u :secret http://127.0.0.1:8080/requests/status.json | jq -c '{state,length,version}'
S=$(curl -s -u :secret 'http://127.0.0.1:8080/requests/status.json?command=pl_pause' | jq -r .state); [ "$S" = paused ]; ok $? "http interface: $S"
curl -s -o /dev/null -w '%{http_code}\n' http://127.0.0.1:8080/requests/status.json | grep -q 401; ok $? "http refuses a request without a password"; wait
echo "== D-Bus"
dbus-run-session -- bash -c 'timeout 8 cvlc -q --control dbus --aout=adummy --vout=vdummy in.mp4 2>/dev/null & sleep 2.5
  N=org.mpris.MediaPlayer2.vlc; O="gdbus call --session -d $N -o /org/mpris/MediaPlayer2 -m"
  $O org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2.Player PlaybackStatus; $O $N.PlayPause 2>/dev/null || $O org.mpris.MediaPlayer2.Player.PlayPause; sleep .3
  $O org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2.Player PlaybackStatus; $O org.mpris.MediaPlayer2.Quit' | tee dbus.log; grep -q Paused dbus.log; ok $? "MPRIS interface"
echo "== logs"
timeout 20 cvlc -vv --no-color --aout=adummy --vout=vdummy --file-logging --logfile=v.log --logmode=text in.mp4 vlc://quit >/dev/null 2>&1; wc -l < v.log; head -3 v.log | cut -c1-110; grep -c avcodec v.log >/dev/null; ok $? "log file"
echo "== modules"; vlc --list 2>/dev/null | grep -cE '^  '; vlc --list-verbose 2>/dev/null | grep -A2 -E '^  (avcodec|vaapi_drm) ' | head -12
echo "== vlm"
cat > demo.vlm <<'X'
new cam1 broadcast enabled loop
setup cam1 input in.mp4
setup cam1 output #std{access=http,mux=ts,dst=127.0.0.1:8081/cam1}
control cam1 play
X
timeout 8 cvlc -q --vlm-conf demo.vlm 2>/dev/null & sleep 2; timeout 6 ffprobe -v fatal -show_entries stream=codec_name -of csv=p=0 http://127.0.0.1:8081/cam1 | grep -q h264; ok $? "VLM broadcast"; wait
exit $rc
