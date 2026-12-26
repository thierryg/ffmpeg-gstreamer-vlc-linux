#!/bin/bash
# Every conversion of examples/conversion/convert.sh, checked with ffprobe: codec and duration.
cd "$(dirname "$0")/.." || exit 1
W=$(mktemp -d); C=examples/conversion/convert.sh; fail=0
ffmpeg -v error -f lavfi -i testsrc2=size=1280x720:rate=25 -f lavfi -i "sine=440:r=48000" -t 3 -ac 2 \
    -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac "$W/in.mp4"
E='wav16 wav pcm_s16le
wav24 wav pcm_s24le
flac flac flac
alac m4a alac
mp3 mp3 mp3
aac m4a aac
opus opus opus
vorbis ogg vorbis
ac3 ac3 ac3
g711 wav pcm_alaw
h264 mp4 h264,aac
hevc mp4 hevc,aac
av1 webm av1,opus
vp9 webm vp9,opus
prores mov prores,pcm_s24le
ffv1 mkv ffv1,flac
mpeg2ts ts mpeg2video,mp2
mjpeg avi mjpeg,pcm_s16le
remux mkv h264,aac'
one() {
    local tool=$1 target=$2 ext=$3 want=$4 o="$W/$1-$2.$3" got d rc
    timeout 60 bash $C "$tool" "$target" "$W/in.mp4" "$o" 2> "$o.err"; rc=$?
    [ $rc = 3 ] && { echo "$tool $target n/a"; return; }
    got=$(ffprobe -v error -show_entries stream=codec_name -of default=nw=1:nk=1 "$o" 2>/dev/null | sort -u | paste -sd,)
    want=$(echo "$want" | tr , '\n' | sort -u | paste -sd,)
    d=$(ffmpeg -nostdin -v error -i "$o" -map 0:a -f s16le -ar 8000 -ac 1 - 2>/dev/null | wc -c)
    if [ "$got" = "$want" ] && [ "$d" -gt 44000 ] && [ "$d" -lt 52000 ]; then echo "$tool $target ok"
    else echo "$tool $target FAIL rc=$rc got=$got want=$want bytes=$d $(tail -n 2 "$o.err" | cut -c1-200)"; fi
}
export -f one; export W C
for t in ffmpeg gst vlc; do echo "$E" | sed "s/^/$t /"; done | xargs -P 4 -L 1 bash -c 'one "$@"' _ | sort > "$W/log"
grep -v ' ok$' "$W/log"; echo "$(grep -c ' ok$' "$W/log") conversions ok"
grep -q FAIL "$W/log" && fail=1
exit $fail
