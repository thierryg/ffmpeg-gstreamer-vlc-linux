#!/bin/bash
# convert.sh TOOL TARGET INPUT OUTPUT: the same conversion with three tools.
#   TOOL    ffmpeg, gst, vlc
#   TARGET  audio: wav16 wav24 flac alac mp3 aac opus vorbis ac3 g711
#           video: h264 hevc av1 vp9 prores ffv1 mpeg2ts mjpeg    container only: remux
set -euo pipefail
[ $# = 4 ] || { sed -n '2,5p' "$0"; exit 2; }
tool=$1 target=$2 in=$3 out=$4

with_ffmpeg() {
    local o
    case $target in
        # BOOK:ffmpeg
        # Audio targets: -vn removes the video
        wav16)   o=(-vn -c:a pcm_s16le);;
        wav24)   o=(-vn -c:a pcm_s24le);;
        flac)    o=(-vn -c:a flac -compression_level 8);;
        alac)    o=(-vn -c:a alac);;
        mp3)     o=(-vn -c:a libmp3lame -q:a 2);;                    # VBR, about 190 kbit/s
        aac)     o=(-vn -c:a aac -b:a 160k -movflags +faststart);;
        opus)    o=(-vn -c:a libopus -b:a 128k);;
        vorbis)  o=(-vn -c:a libvorbis -q:a 5);;
        ac3)     o=(-vn -c:a ac3 -b:a 448k);;
        g711)    o=(-vn -c:a pcm_alaw -ar 8000 -ac 1);;
        # Video targets
        h264)    o=(-c:v libx264 -crf 21 -preset medium -pix_fmt yuv420p
                    -c:a aac -b:a 160k -movflags +faststart);;
        hevc)    o=(-c:v libx265 -crf 24 -preset medium -pix_fmt yuv420p10le -tag:v hvc1
                    -c:a aac -b:a 160k);;
        av1)     o=(-c:v libsvtav1 -crf 32 -preset 6 -pix_fmt yuv420p10le -c:a libopus -b:a 128k);;
        vp9)     o=(-c:v libvpx-vp9 -crf 32 -b:v 0 -row-mt 1 -cpu-used 4 -pix_fmt yuv420p
                    -c:a libopus -b:a 128k);;
        prores)  o=(-c:v prores_ks -profile:v hq -pix_fmt yuv422p10le -c:a pcm_s24le);;
        ffv1)    o=(-c:v ffv1 -level 3 -g 1 -slices 16 -slicecrc 1 -c:a flac);;
        mpeg2ts) o=(-c:v mpeg2video -b:v 8M -maxrate 9M -bufsize 4M -g 12 -pix_fmt yuv420p
                    -c:a mp2 -b:a 256k);;
        mjpeg)   o=(-c:v mjpeg -q:v 3 -pix_fmt yuvj422p -c:a pcm_s16le);;
        remux)   o=(-map 0 -c copy);;
        # BOOK:end
        *) echo "unknown target: $target" >&2; exit 2;;
    esac
    ffmpeg -nostdin -v error -y -i "$in" "${o[@]}" "$out"
}

with_gst() {
    local a v m
    a="audioconvert ! audioresample"
    v="videoconvert"
    case $target in
        # BOOK:gst
        # Audio targets: a = audio branch; the file is decoded by uridecodebin3
        wav16)   a+=" ! audio/x-raw,format=S16LE ! wavenc";;
        wav24)   a+=" ! audio/x-raw,format=S24LE ! wavenc";;
        flac)    a+=" ! flacenc quality=8";;
        alac)    a+=" ! avenc_alac ! mp4mux";;
        mp3)     a+=" ! lamemp3enc target=quality quality=2 ! xingmux ! id3v2mux";;
        aac)     a+=" ! avenc_aac bitrate=160000 ! aacparse ! mp4mux faststart=true";;
        opus)    a+=" ! opusenc bitrate=128000 ! oggmux";;
        vorbis)  a+=" ! vorbisenc quality=0.5 ! oggmux";;
        ac3)     a+=" ! avenc_ac3 bitrate=448000";;
        g711)    a+=" ! audio/x-raw,rate=8000,channels=1 ! alawenc ! wavenc";;
        # Video targets: v = video branch, a = audio branch, m = multiplexer
        h264)    v+=" ! video/x-raw,format=I420 ! x264enc pass=qual quantizer=21 ! h264parse"
                 a+=" ! avenc_aac bitrate=160000 ! aacparse"; m="mp4mux faststart=true";;
        hevc)    v+=" ! video/x-raw,format=I420_10LE ! x265enc option-string=crf=24 ! h265parse"
                 a+=" ! avenc_aac bitrate=160000 ! aacparse"; m="mp4mux";;
        av1)     v+=" ! video/x-raw,format=I420_10LE ! svtav1enc preset=6 crf=32 ! av1parse"
                 a+=" ! opusenc bitrate=128000"; m="webmmux";;
        vp9)     v+=" ! video/x-raw,format=I420"
                 v+=" ! vp9enc end-usage=cq cq-level=32 target-bitrate=0 deadline=1 cpu-used=4"
                 a+=" ! opusenc bitrate=128000"; m="webmmux";;
        prores)  v+=" ! avenc_prores_ks profile=hq"
                 a+=" ! audio/x-raw,format=S24LE"; m="qtmux";;
        ffv1)    v+=" ! avenc_ffv1"; a+=" ! flacenc"; m="matroskamux";;
        mpeg2ts) v+=" ! video/x-raw,format=I420 ! avenc_mpeg2video bitrate=8000000 ! mpegvideoparse"
                 a+=" ! avenc_mp2 bitrate=256000 ! mpegaudioparse"; m="mpegtsmux";;
        mjpeg)   v+=" ! video/x-raw,format=Y42B ! jpegenc quality=90"
                 a+=" ! audio/x-raw,format=S16LE"; m="avimux";;
        # BOOK:end
        remux)   gst-launch-1.0 -q -e filesrc location="$in" ! parsebin name=p \
                     matroskamux name=m ! filesink location="$out" \
                     p. ! queue ! m.video_0  p. ! queue ! m.audio_0
                 return;;
        *) echo "unknown target: $target" >&2; exit 2;;
    esac
    # shellcheck disable=SC2086
    if [ -z "${m:-}" ]; then
        gst-launch-1.0 -q uridecodebin3 uri="file://$(realpath "$in")" caps="audio/x-raw" \
            ! $a ! filesink location="$out"
    else
        gst-launch-1.0 -q uridecodebin3 uri="file://$(realpath "$in")" name=d \
            $m name=m ! filesink location="$out" \
            d. ! queue ! $v ! queue ! m.  d. ! queue ! $a ! queue ! m.
    fi
}

with_vlc() {
    local t
    case $target in
        # BOOK:vlc
        # vcodec/acodec take a FourCC; vb and ab are in kbit/s; mux is the module or its shortcut
        wav16)   t="acodec=s16l,channels=2,samplerate=48000}:std{access=file,mux=wav";;
        flac)    t="acodec=flac}:std{access=file,mux=raw";;
        mp3)     t="acodec=mp3,ab=192,channels=2,samplerate=48000}:std{access=file,mux=raw";;
        aac)     t="acodec=mp4a,ab=160,channels=2,samplerate=48000}:std{access=file,mux=mp4";;
        opus)    t="acodec=opus,ab=128,channels=2,samplerate=48000}:std{access=file,mux=ogg";;
        vorbis)  t="acodec=vorb,ab=160,channels=2,samplerate=48000}:std{access=file,mux=ogg";;
        ac3)     t="acodec=a52,ab=448,channels=2,samplerate=48000}:std{access=file,mux=raw";;
        h264)    t="venc=x264{crf=21,preset=medium},vcodec=h264,acodec=mp4a,ab=160"
                 t+=",channels=2,samplerate=48000}:std{access=file,mux=mp4";;
        hevc)    t="vcodec=hevc,vb=2000,acodec=mp4a,ab=160,channels=2,samplerate=48000"
                 t+="}:std{access=file,mux=mp4";;
        mpeg2ts) t="vcodec=mp2v,vb=8000,acodec=mpga,ab=256,channels=2,samplerate=48000"
                 t+="}:std{access=file,mux=ts";;
        remux)   t="";;
        # BOOK:end
        *) echo "not available with vlc: $target" >&2; exit 3;;
    esac
    local novideo=() chain="#std{access=file,mux=mkv,dst='$out'}"
    case $target in wav16|flac|mp3|aac|opus|vorbis|ac3) novideo=(--no-sout-video);; esac
    [ -n "$t" ] && chain="#transcode{$t,dst='$out'}"
    cvlc -q --play-and-exit "${novideo[@]}" "$in" --sout "$chain" vlc://quit 2>/dev/null
}

"with_$tool"
