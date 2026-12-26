#!/bin/bash
# Commands of chapter 20 and appendix A that need no special file.
set -u; cd "$(mktemp -d)" || exit 1; rc=0
ok() { local n=$1; shift; if "$@" > log 2>&1; then echo "PASS $n"; else echo "FAIL $n: $(tail -n 2 log)"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=1280x720:rate=25 -f lavfi -i "sine=440:r=48000" -t 3 -ac 2 \
    -c:v libx264 -pix_fmt yuv420p -c:a aac in.mp4; cp in.mp4 in.mkv.mp4; ffmpeg -v error -i in.mp4 -c copy in.mkv
ffmpeg -v error -i in.mp4 -c:a pcm_s24le in.wav
ok xerror ffmpeg -nostdin -v error -xerror -i in.mp4 -map 0 -f null -
ok loudnorm ffmpeg -i in.wav -af loudnorm=I=-16:TP=-1.5:LRA=11:print_format=json -f null -
ok detect ffmpeg -i in.mp4 -vf "blackdetect=d=0.5,freezedetect=n=-60dB:d=2,cropdetect,idet,signalstats" -af silencedetect=n=-50dB:d=2 -f null -
ok whitelist ffmpeg -nostdin -protocol_whitelist file,pipe -max_pixels 33177600 -i in.mp4 -t 1 -f null -
printf '#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:1\n#EXTINF:1,\nhttp://127.0.0.1/x.ts\n#EXT-X-ENDLIST\n' > evil.m3u8
if ffmpeg -v error -protocol_whitelist file,pipe -i evil.m3u8 -f null - > log 2>&1 || ! grep -q "not on whitelist" log; then echo "FAIL evil accepted"; rc=1; else echo "PASS evil playlist refused: $(grep -o "Protocol .*" log)"; fi
ok capped ffmpeg -v error -y -i in.mp4 -c:v libx264 -crf 21 -maxrate 5M -bufsize 10M c.mp4
ok cbr ffmpeg -v error -y -i in.mp4 -c:v libx264 -b:v 4M -minrate 4M -maxrate 4M -bufsize 4M -nal-hrd cbr c.ts
ok lossless bash -c 'ffmpeg -v error -y -i in.wav out.flac; a=$(ffmpeg -v error -i in.wav -map 0:a -c:a pcm_s24le -f md5 -); b=$(ffmpeg -v error -i out.flac -map 0:a -c:a pcm_s24le -f md5 -); echo $a $b; [ "$a" = "$b" ] && flac -s -t out.flac'
ok extract ffmpeg -v error -y -i in.mkv -map 0:v:0 -c copy -bsf:v h264_mp4toannexb video.h264
ok dither ffmpeg -v error -y -i in.wav -af aresample=osf=s16:dither_method=triangular_hp d.wav
ffmpeg -v error -y -i in.wav -f s24le c.raw; ok raw-pcm ffmpeg -v error -y -f s24le -ar 48000 -ch_layout stereo -i c.raw r.wav
ffmpeg -v error -y -i in.mp4 -pix_fmt nv12 -f rawvideo cam.yuv; ok raw-video ffmpeg -v error -y -f rawvideo -pixel_format nv12 -video_size 1280x720 -framerate 25 -i cam.yuv -c:v ffv1 cam.mkv
ffmpeg -v error -y -f lavfi -i testsrc2=size=640x360:rate=24:d=1 -vf "format=yuv420p10le,setparams=color_primaries=bt2020:color_trc=smpte2084:colorspace=bt2020nc:range=tv" -c:v libx265 -x265-params log-level=none hdr.mkv
ok tonemap ffmpeg -v error -y -i hdr.mkv -vf "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p" -c:v libx264 -crf 20 sdr.mp4
ok gif ffmpeg -v error -y -i in.mp4 -vf "fps=12,scale=480:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse" a.gif
ok thumbs ffmpeg -v error -y -i in.mp4 -vf fps=1 -q:v 2 thumb-%04d.jpg
ok glob ffmpeg -v error -y -framerate 25 -pattern_type glob -i 'thumb-*.jpg' -pix_fmt yuv420p slideshow.mp4
printf '1\n00:00:00,500 --> 00:00:02,000\nHello\n' > subs.srt
ok mov_text ffmpeg -v error -y -i in.mp4 -i subs.srt -map 0 -map 1 -c copy -c:s mov_text s.mp4
ok srt-out ffmpeg -v error -y -i s.mp4 -map 0:s:0 o.srt
ok sox sox in.wav out.wav highpass 80 compand 0.01,0.2 6:-40,-20,-12 -3 norm -1
ok mkvmerge mkvmerge -q -o movie.mkv in.mp4 subs.srt
ok mkvpropedit mkvpropedit movie.mkv --edit track:a1 --set flag-default=1
ok x264-pipe bash -c 'ffmpeg -v error -i in.mp4 -pix_fmt yuv420p -f yuv4mpegpipe - | x264 --quiet --demuxer y4m --crf 21 -o v.264 -'
ok svt-pipe bash -c 'ffmpeg -v error -i in.mp4 -pix_fmt yuv420p10le -strict -1 -f yuv4mpegpipe - | SvtAv1EncApp -i stdin --preset 10 --crf 30 -b v.ivf'
ok mpv mpv --vo=null --ao=null --untimed --hwdec=no in.mp4
ok mediainfo mediainfo '--Inform=Video;%Format% %Format_Profile% %BitDepth% bit, %FrameRate% fps' in.mp4
exit $rc
