#!/bin/bash
# Chapter 43: ST 2110-20, AES67, SRTP, RTP over QUIC, WebTransport on the loopback interface.
# aioquic and cryptography come from PyPI.
set -u; P=$PWD/examples/low-latency-protocols; W=$(mktemp -d); cd "$W" || exit 1; rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
(python3 -m venv v && v/bin/pip -q install aioquic cryptography) & pip=$!
gcc -std=gnu17 -O2 -Wall -Wextra -o st "$P/c/st2110_20.c" || exit 1
g++ -std=c++23 -O2 -Wall -Wextra -o aes67 "$P/cpp/aes67.cpp" || exit 1
echo "--- ST 2110-20: numbers of ST 2110-21"
./st plan 1920 1080 59.94; ./st plan 3840 2160 59.94
echo "--- ST 2110-20 received by GStreamer"
CAPS="video/x-raw,format=UYVP,width=640,height=360,framerate=30/1"
gst-launch-1.0 -q videotestsrc num-buffers=30 ! $CAPS ! filesink location=in.uyvp
gst-launch-1.0 -q udpsrc port=5020 buffer-size=8000000 ! "application/x-rtp,media=video,clock-rate=90000,encoding-name=RAW,sampling=(string)YCbCr-4:2:2,depth=(string)10,width=(string)640,height=(string)360,colorimetry=(string)BT709-2,payload=112" \
    ! rtpvrawdepay ! filesink location=out.uyvp & g=$!
sleep 1; ./st 640 360 30 30 127.0.0.1 5020 < in.uyvp; sleep 1; kill -INT $g; wait $g 2>/dev/null
ls -l in.uyvp out.uyvp | awk '{print $5,$9}'
python3 - <<'S'
a,b=open("in.uyvp","rb").read(),open("out.uyvp","rb").read(); n=len(a)//30; fa=[a[i*n:i*n+n] for i in range(30)]
good=sum(b[i:i+n] in fa for i in range(0,len(b),n)); print("identical frames:",good); raise SystemExit(good<27)
S
ok $? "ST 2110-20 sender: GStreamer rebuilds the pixels"
echo "--- AES67"
for us in 1000 125; do
    n=$((4 * 1000000 / us))
    timeout 7 gst-launch-1.0 -q udpsrc port=5030 ! "application/x-rtp,media=audio,clock-rate=48000,encoding-name=L24,channels=2,payload=97" \
        ! rtpjitterbuffer latency=5 ! rtpL24depay ! audioconvert ! audio/x-raw,format=S16LE ! wavenc ! filesink location=a$us.wav & g=$!
    sleep .7; ./aes67 127.0.0.1 5030 4 $us > a.sdp; sleep .5; kill -INT $g; wait $g 2>/dev/null
    [ $us = 1000 ] && cat a.sdp
    f=$(sox a$us.wav -n remix 1 stat 2>&1 | awk '/Rough/{print $3}')
    echo "packet time $us us: $n packets, frequency $f Hz"
    [ "${f:-0}" -ge 995 ] && [ "$f" -le 1005 ]; ok $? "AES67 $us us"
done
echo "--- SRTP"; wait $pip
v/bin/python "$P/python/srtp.py" test; ok $? "SRTP key derivation vectors"
KEY=$(openssl rand -base64 30)
v/bin/python "$P/python/srtp.py" 5040 "$KEY" 15 out.ul & r=$!; sleep .7
ffmpeg -v error -re -f lavfi -i sine=440:r=8000:d=3 -c:a pcm_mulaw -f rtp -srtp_out_suite AES_CM_128_HMAC_SHA1_80 \
    -srtp_out_params "$KEY" "srtp://127.0.0.1:5040" > /dev/null; wait $r; ok $? "SRTP packets of FFmpeg decrypted"
f=$(sox -t ul -r 8000 -c 1 out.ul -n stat 2>&1 | awk '/Rough/{print $3}'); echo "decrypted tone: $f Hz"
[ "${f:-0}" -ge 435 ] && [ "$f" -le 445 ]; ok $? "decrypted audio is correct"
echo "--- RTP over QUIC and WebTransport"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout k.pem -out c.pem -days 2 -subj /CN=localhost 2>/dev/null
v/bin/python "$P/python/roq_webtransport.py" c.pem k.pem; ok $? "RoQ and WebTransport"
echo "--- cost of the headers"; node "$P/nodejs/audio-cost.mjs"; ok $? "audio-cost"
exit $rc
