#!/bin/bash
# Chapter 40: packaging, validation, and playback of HLS and DASH.
set -u; A=$PWD/examples/adaptive; D=$(mktemp -d); cd "$D" || exit 1; rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=1280x720:rate=30:duration=16 -f lavfi -i sine=duration=16 \
    -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p -c:a aac src.mp4
LADDER=(-filter_complex "[0:v]split=3[a][b][c];[a]scale=1280:720[v0];[b]scale=960:540[v1];[c]scale=640:360[v2]"
  -map '[v0]' -map '[v1]' -map '[v2]' -map 0:a
  -c:v libx264 -preset veryfast -pix_fmt yuv420p -g 60 -keyint_min 60 -sc_threshold 0
  -b:v:0 3000k -maxrate:v:0 3300k -bufsize:v:0 6000k -b:v:1 1600k -maxrate:v:1 1760k -bufsize:v:1 3200k
  -b:v:2 700k -maxrate:v:2 770k -bufsize:v:2 1400k -c:a aac -b:a 128k)
echo "--- HLS, fMP4, 3 variants + audio group"; mkdir h
ffmpeg -v error -i src.mp4 "${LADDER[@]}" -f hls -hls_time 4 -hls_playlist_type vod -hls_segment_type fmp4 \
  -hls_flags independent_segments -master_pl_name main.m3u8 \
  -var_stream_map "v:0,agroup:aud,name:720p v:1,agroup:aud,name:540p v:2,agroup:aud,name:360p a:0,agroup:aud,default:yes,name:audio" \
  -hls_fmp4_init_filename init_%v.mp4 -hls_segment_filename 'h/%v_%03d.m4s' h/%v.m3u8
cat h/main.m3u8; echo; cat h/720p.m3u8; python3 "$A/python/playlist_check.py" h/main.m3u8 --media; ok $? "HLS ladder"
echo "--- misaligned key frames are detected"; mkdir bad
for i in 0 1; do ffmpeg -v error -i src.mp4 -an -c:v libx264 -preset ultrafast -pix_fmt yuv420p -vf scale=$((640-i*160)):-2 -g $((60+i*15)) -sc_threshold 0 -f hls -hls_time 4 -hls_list_size 0 bad/$i.m3u8; done
printf '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,CODECS="avc1.64001f"\n0.m3u8\n#EXT-X-STREAM-INF:BANDWIDTH=500000,RESOLUTION=480x270,CODECS="avc1.64001f"\n1.m3u8\n' > bad/main.m3u8
python3 "$A/python/playlist_check.py" bad/main.m3u8 --media; [ $? = 1 ]; ok $? "misalignment reported"
echo "--- DASH"; mkdir d
ffmpeg -v error -i src.mp4 "${LADDER[@]}" -f dash -seg_duration 4 -use_template 1 -use_timeline 1 -adaptation_sets "id=0,streams=v id=1,streams=a" d/live.mpd
head -32 d/live.mpd; python3 "$A/python/playlist_check.py" d/live.mpd; ok $? "DASH"
echo "--- one set of CMAF segments, two manifests"; mkdir c
ffmpeg -v error -i src.mp4 "${LADDER[@]}" -f dash -seg_duration 4 -hls_playlist 1 -adaptation_sets "id=0,streams=v id=1,streams=a" c/live.mpd; ls c | head -20
python3 "$A/python/playlist_check.py" c/master.m3u8 --media; ok $? "HLS + DASH"
echo "--- AES-128"; mkdir e; openssl rand 16 > e/key.bin; printf 'key.bin\ne/key.bin\n%s\n' "$(openssl rand -hex 16)" > e/info
ffmpeg -v error -i src.mp4 -c copy -f hls -hls_time 4 -hls_list_size 0 -hls_key_info_file e/info e/x.m3u8; grep -m1 KEY e/x.m3u8
ffmpeg -v error -allowed_extensions ALL -i e/x.m3u8 -c copy -f null -; ok $? "AES-128 playback"; ffprobe -v error e/x0.ts 2>&1 | head -2
echo "--- CENC / cbcs"; ffmpeg -v error -i src.mp4 -c copy -encryption_scheme cenc-aes-ctr -encryption_key 00112233445566778899aabbccddeeff -encryption_kid 112233445566778899aabbccddeeff00 e/cenc.mp4
ffmpeg -v error -decryption_key 00112233445566778899aabbccddeeff -i e/cenc.mp4 -f null - ; ok $? "CENC playback"
echo "--- playback over HTTP"; python3 -m http.server 8000 >/dev/null 2>&1 & H=$!; sleep .7
play() { local n; n=$(ffmpeg -hide_banner -i "$1" -map 0:v:0 -map 0:a:0 -f null - 2>&1 | grep -o 'frame= *[0-9]*' | tail -1); echo "$n"; [ "${n##*[= ]}" -ge 479 ]; }
play http://127.0.0.1:8000/h/main.m3u8; ok $? "ffmpeg plays HLS"; play http://127.0.0.1:8000/d/live.mpd; ok $? "ffmpeg plays DASH"
for u in h/main.m3u8 d/live.mpd; do timeout 25 gst-launch-1.0 -q playbin3 uri=http://127.0.0.1:8000/$u video-sink="fakesink sync=false" audio-sink="fakesink sync=false"; ok $? "GStreamer plays $u"; done
timeout 40 cvlc -q --play-and-exit --vout dummy --aout dummy --stop-time 6 http://127.0.0.1:8000/h/main.m3u8 >/dev/null 2>&1; ok $? "VLC plays HLS"
kill $H
echo "--- low-latency DASH manifest"; mkdir l; ffmpeg -v error -re -i src.mp4 -map 0:v:0 -t 6 -c:v libx264 -preset veryfast -tune zerolatency -g 60 -f dash -seg_duration 2 -frag_type duration \
  -frag_duration 0.2 -streaming 1 -ldash 1 -use_template 1 -use_timeline 0 -target_latency 3 -utc_timing_url 'https://time.akamai.com/?iso' l/live.mpd & sleep 4.5
grep -E '<MPD|type=|availability|Latency|UTCTiming|SegmentTemplate' l/live.mpd; wait $!; python3 - <<'P'; ok $? "LL-DASH: several chunks in each segment"
d = open("l/chunk-stream0-00001.m4s", "rb").read(); n = d.count(b"moof"); print("moof boxes in one segment:", n); raise SystemExit(n < 5)
P
echo "--- rate adaptation, simulation"; rustc -O --edition 2021 "$A/rust/abr_sim.rs" -o abr_sim && ./abr_sim; ok $? "ABR simulation"
exit $rc
