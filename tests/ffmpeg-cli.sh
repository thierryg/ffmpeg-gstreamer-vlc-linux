#!/bin/bash
# Run the commands of chapter 5 on generated media. Each line: PASS or FAIL.
set -u; W=$(mktemp -d); cd "$W"; rc=0
t() { local n=$1; shift; if bash -c "$*" > log 2>&1; then echo "PASS $n"; else echo "FAIL $n: $(tail -2 log | tr '\n' ' ')"; rc=1; fi; }
q="ffmpeg -hide_banner -v error -nostdin -y"
$q -f lavfi -i testsrc2=s=1280x720:r=30:d=8 -f lavfi -i "sine=440:d=8" -f lavfi -i "sine=880:d=8" -map 0 -map 1 -map 2 \
   -c:v libx264 -g 60 -pix_fmt yuv420p -c:a aac -ac 2 -metadata:s:a:0 language=eng -metadata:s:a:1 language=fra in.mp4
printf '1\n00:00:01,000 --> 00:00:03,000\nHello\n' > s.srt; $q -f lavfi -i testsrc2=s=200x100 -frames:v 1 logo.png
t remux "$q -i in.mp4 -map 0 -c copy a.mkv"
t select-language "$q -i in.mp4 -map 0:v -map 0:a:m:language:fra -c copy b.mkv && [ \$(ffprobe -v error -show_entries stream=index -of csv=p=0 b.mkv | wc -l) = 2 ]"
t optional-map "$q -i in.mp4 -map 0:v -map '0:s?' -c copy c.mkv"
t cut-copy "$q -ss 3 -i in.mp4 -t 2 -c copy d.mp4"
t cut-exact "$q -ss 3 -i in.mp4 -t 2 -c:v libx264 -crf 20 -c:a aac e.mp4"
echo "  cut copy:  $(ffprobe -v error -show_entries format=start_time,duration -of csv=p=0 d.mp4), packets $(ffprobe -v error -count_packets -select_streams v -show_entries stream=nb_read_packets -of csv=p=0 d.mp4)"
echo "  cut exact: $(ffprobe -v error -show_entries format=start_time,duration -of csv=p=0 e.mp4), packets $(ffprobe -v error -count_packets -select_streams v -show_entries stream=nb_read_packets -of csv=p=0 e.mp4)"
printf "file 'd.mp4'\nfile 'e.mp4'\n" > list.txt
t concat-demuxer "$q -f concat -safe 0 -i list.txt -c copy f.mp4"
t concat-filter "$q -i d.mp4 -i e.mp4 -filter_complex '[0:v][0:a:0][1:v][1:a:0]concat=n=2:v=1:a=1[v][a]' -map '[v]' -map '[a]' g.mp4"
t subtitles-soft "$q -i in.mp4 -i s.srt -map 0 -map 1 -c copy -c:s mov_text -metadata:s:s:0 language=eng h.mp4"
t extract-audio "$q -i in.mp4 -vn -map 0:a:0 -c copy a.m4a"
t frames "$q -i in.mp4 -vf fps=1 -q:v 2 f-%03d.jpg && [ \$(ls f-*.jpg | wc -l) = 8 ]"
t images-to-video "$q -framerate 2 -i f-%03d.jpg -c:v libx264 -r 30 -pix_fmt yuv420p i.mp4"
t two-pass "$q -i in.mp4 -c:v libx264 -b:v 1M -pass 1 -an -f null /dev/null && $q -i in.mp4 -c:v libx264 -b:v 1M -pass 2 -an j.mp4"
t capped-crf "$q -i in.mp4 -c:v libx264 -crf 21 -maxrate 3M -bufsize 6M k.mp4"
t cbr-ts "$q -i in.mp4 -map 0:v -c:v libx264 -x264-params nal-hrd=cbr -b:v 2M -minrate 2M -maxrate 2M -bufsize 2M -muxrate 2.4M l.ts"
t tee "$q -i in.mp4 -map 0:v -map 0:a:0 -c:v libx264 -c:a aac -flags +global_header -f tee 'm.mkv|[f=mpegts]m.ts|[f=hls:hls_time=2]m.m3u8'"
t several-outputs "$q -i in.mp4 -filter_complex '[0:v]split=2[a][b];[a]scale=-2:480[lo];[b]null[hi]' -map '[hi]' -c:v libx264 hi.mp4 -map '[lo]' -c:v libx264 lo.mp4"
t fragmented "$q -i in.mp4 -map 0:v -c copy -movflags +frag_keyframe+empty_moov+default_base_moof n.mp4"
t segment "$q -i in.mp4 -map 0:v -c copy -f segment -segment_time 2 -reset_timestamps 1 seg-%03d.mp4"
t streamhash "ffmpeg -v error -i in.mp4 -map 0:v -c copy -f streamhash -hash md5 -"
t bsf "$q -i in.mp4 -map 0:v -c copy -bsf:v h264_metadata=level=4.1:colour_primaries=1 o.mp4 && ffprobe -v error -select_streams v -show_entries stream=level -of csv=p=0 o.mp4 | grep -qx 41"
t attach-metadata "$q -i in.mp4 -map 0 -c copy -metadata title=Demo -metadata:s:a:1 title=French -disposition:a:1 default p.mkv"
t loop-image "$q -loop 1 -framerate 25 -i logo.png -t 2 -c:v libx264 -tune stillimage -pix_fmt yuv420p q.mp4"
t readrate "$q -readrate 4 -i in.mp4 -map 0:v -c copy -f null -"
t loopback-decoder "$q -i in.mp4 -map 0:v:0 -c:v libx264 -crf 30 -f null - -dec 0:0 -filter_complex '[0:v][dec:0]hstack[s]' -map '[s]' -c:v libx264 cmp.mkv"
t progress "ffmpeg -v error -i in.mp4 -progress pipe:1 -nostats -f null - | grep -q progress=end"
t v9-print-graphs "ffmpeg9 -v error -y -i in.mp4 -map 0:v -vf scale=640:-2 -c:v libx264 -print_graphs_file g.html -print_graphs_format mermaidhtml z.mp4 && grep -qi mermaid g.html"
echo "--- probe"; ffprobe -v error -show_entries stream=index,codec_name,codec_type,time_base,avg_frame_rate:stream_tags=language -of compact in.mp4
ffprobe -v error -select_streams v:0 -show_packets -show_entries packet=pts_time,dts_time,size,flags -of csv=p=0 -read_intervals %+#6 in.mp4
ffprobe -v error -select_streams v:0 -show_entries frame=pts_time,pict_type,key_frame -of csv=p=0 -read_intervals 3%+#4 in.mp4
ffprobe -v error -skip_frame nokey -select_streams v:0 -show_entries frame=pts_time -of csv=p=0 in.mp4 | tr '\n' ' '; echo
echo "--- default output"; ffmpeg -hide_banner -y -i in.mp4 -c:v libx264 -preset fast r.mp4 2>&1 | grep -vE '^\[libx264|^\[aac|handler|vendor|major|minor|compat' | cut -c1-110
echo "--- debug_ts"; ffmpeg -hide_banner -v info -debug_ts -y -i in.mp4 -frames:v 1 -map 0:v -c:v mpeg4 x.mp4 2>&1 | grep -E 'demuxer ->|decoder ->|filter ->|encoder|muxer <-' | head -8 | cut -c1-200
echo "--- help"; for k in encoders decoders filters muxers demuxers protocols bsfs; do echo "$k 7.1: $(ffmpeg -hide_banner -$k | grep -cE '^ ?[A-Z.D ]* +[a-z0-9_]') 9.1: $(ffmpeg9 -hide_banner -$k | grep -cE '^ ?[A-Z.D ]* +[a-z0-9_]')"; done
ffmpeg -hide_banner -h encoder=libx264 | sed -n 1,14p
exit $rc
