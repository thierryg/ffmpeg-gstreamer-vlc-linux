#!/bin/bash
# Run the filter chains of chapter 6, and produce its pictures in results/ffmpeg/.
set -u; R=$PWD/results/ffmpeg; mkdir -p "$R"; W=$(mktemp -d); cd "$W"; rc=0
q="ffmpeg -hide_banner -v error -nostdin -y"
t() { local n=$1; shift; if bash -c "$*" > log 2>&1; then echo "PASS $n"; else echo "FAIL $n: $(tail -2 log | tr '\n' ' ')"; rc=1; fi; }
$q -f lavfi -i testsrc2=s=1280x720:r=30:d=4 -f lavfi -i "sine=440:d=4" -c:v libx264 -g 30 -pix_fmt yuv420p -c:a aac in.mp4
$q -f lavfi -i color=red@0.8:s=200x80,format=rgba -frames:v 1 logo.png; printf '1\n00:00:00,000 --> 00:00:03,000\nHello, filters\n' > s.srt
v() { t "$1" "$q -i in.mp4 -vf '$2' -frames:v 30 -f null -"; }
a() { t "$1" "$q -i in.mp4 -vn -af '$2' -f null -"; }
v scale-fit "scale=640:640:force_original_aspect_ratio=decrease,pad=640:640:(ow-iw)/2:(oh-ih)/2"
v crop "crop=ih*9/16:ih"
v fps-interp "minterpolate=fps=60:mi_mode=mci"
v deint "bwdif=mode=send_frame:deint=interlaced"
v ivtc "fieldmatch,decimate"
v denoise "hqdn3d=4:3:6:4.5"
v nlmeans "scale=320:-2,nlmeans=s=3"
v sharpen "unsharp=5:5:0.8"
v lut "eq=contrast=1.1:saturation=1.2,curves=preset=lighter"
v tonemap-chain "setparams=color_primaries=bt2020:color_trc=smpte2084:colorspace=bt2020nc,format=yuv420p10le,zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p"
v drawtext "drawtext=text=%{pts\\\\:hms} %{n}:x=20:y=20:fontsize=36:fontcolor=white:box=1:boxcolor=black@0.5"
v subtitles "subtitles=s.srt:force_style=FontSize=30"
v select-scene "select=gt(scene\\,0.3),showinfo"
v freeze "freezedetect=n=-60dB:d=0.5"
v black "blackdetect=d=0.1:pix_th=0.10"
v stab-detect "vidstabdetect=result=t.trf"
v stab-apply "vidstabtransform=input=t.trf:smoothing=20"
v speed "setpts=PTS/2"
v reverse "trim=duration=1,reverse"
t overlay "$q -i in.mp4 -i logo.png -filter_complex '[0:v][1:v]overlay=W-w-20:20:enable=between(t\,1\,3)' -frames:v 60 -f null -"
t pip "$q -i in.mp4 -i in.mp4 -filter_complex '[1:v]scale=iw/4:-2[s];[0:v][s]overlay=W-w-20:H-h-20[v]' -map '[v]' -frames:v 30 -f null -"
t xfade "$q -i in.mp4 -i in.mp4 -filter_complex '[0:v][1:v]xfade=transition=wipeleft:duration=1:offset=3[v];[0:a][1:a]acrossfade=d=1[a]' -map '[v]' -map '[a]' -f null -"
t mosaic "$q -i in.mp4 -i in.mp4 -i in.mp4 -i in.mp4 -filter_complex '[0:v]scale=320:180[a];[1:v]scale=320:180[b];[2:v]scale=320:180[c];[3:v]scale=320:180[d];[a][b][c][d]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0[v]' -map '[v]' -frames:v 30 -f null -"
t chromakey "$q -f lavfi -i color=0x00ff00:s=320x240:d=1 -i in.mp4 -filter_complex '[1:v]scale=320:240[b];[0:v]chromakey=0x00ff00:0.15:0.05[k];[b][k]overlay=shortest=1[v]' -map '[v]' -f null -"
t gif "$q -t 1 -i in.mp4 -vf 'fps=10,scale=320:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse' o.gif"
t contact-sheet "$q -skip_frame nokey -i in.mp4 -vf 'scale=320:-1,tile=2x2' -frames:v 1 sheet.png"
a volume "volume=-6dB"; a eq "highpass=f=80,equalizer=f=3000:t=q:w=1:g=3,lowpass=f=12000"
a comp "acompressor=threshold=-20dB:ratio=4:attack=5:release=100:makeup=2"; a limit "alimiter=limit=-1dB"
a tempo "atempo=1.25"; a loudnorm "loudnorm=I=-16:TP=-1.5:LRA=11"; a silence "silencedetect=n=-50dB:d=0.3"; a pan "pan=stereo|c0=c0|c1=-1*c0"
a denoise-audio "afftdn=nf=-25"; a gate "agate=threshold=0.02"; a drift "aresample=async=1000:first_pts=0"
t amix "$q -i in.mp4 -f lavfi -i sine=880:d=4 -filter_complex '[0:a][1:a]amix=inputs=2:duration=first:weights=1 0.3:normalize=0[a]' -map '[a]' -f null -"
t duck "$q -i in.mp4 -f lavfi -i sine=100:d=4 -filter_complex '[0:a]asplit[v][k];[1:a][k]sidechaincompress=threshold=0.03:ratio=8[m];[v][m]amix=normalize=0[a]' -map '[a]' -f null -"
echo "--- loudnorm first pass"; ffmpeg -hide_banner -nostdin -i in.mp4 -vn -af loudnorm=I=-16:TP=-1.5:LRA=11:print_format=json -f null - 2>&1 | sed -n '/^{/,/^}/p'
echo "--- showinfo"; ffmpeg -hide_banner -nostdin -i in.mp4 -vf showinfo -frames:v 1 -f null - 2>&1 | grep -E ' n: +0' | cut -c1-260
echo "--- negotiation"; ffmpeg -hide_banner -nostdin -v verbose -i in.mp4 -vf "hflip,negate,scale=640:-2" -pix_fmt nv12 -c:v rawvideo -frames:v 1 -f null - 2>&1 | grep -E "auto-inserting|w:|auto_scale|query" | cut -c1-200
echo "--- graph dump"; ffmpeg -hide_banner -v error -f lavfi -i "testsrc2=s=640x360[a];color=red:s=100x50[b];[a][b]overlay=10:10,hflip,format=nv12[out0]" -dumpgraph 1 -frames:v 1 -f null - 2>/dev/null | cut -c1-120 | head -40
# pictures
$q -f lavfi -i "testsrc2=s=640x360" -frames:v 1 "$R/src-testsrc2.png"; $q -f lavfi -i "smptehdbars=s=640x360" -frames:v 1 "$R/src-bars.png"
$q -f lavfi -i "mandelbrot=s=640x360:start_scale=0.01:end_scale=0.001" -frames:v 1 "$R/src-mandelbrot.png"; $q -f lavfi -i "zoneplate=s=640x360:ku=512:kv=0:kt2=0:kx2=256:ky2=256" -frames:v 1 "$R/src-zone.png" || $q -f lavfi -i "gradients=s=640x360" -frames:v 1 "$R/src-zone.png"
$q -f lavfi -i "smptehdbars=s=640x360" -vf "format=yuv422p,split=3[a][b][c];[b]waveform=mode=column:components=7:display=overlay:graticule=green:flags=numbers+dots,scale=640:360[w];[c]vectorscope=mode=color4:graticule=color:flags=name,scale=360:360,pad=640:360:140:0[s];[a][w][s]hstack=3" -frames:v 1 "$R/scopes.png"
$q -f lavfi -i "aevalsrc='0.4*sin(2*PI*(200+400*t)*t)*between(mod(t,1),0,0.7)|0.2*sin(2*PI*880*t)':d=4:s=48000" -filter_complex "asplit[a][b];[a]showwavespic=s=900x200:split_channels=1:colors=0x2f6db3|0xc58a1e[w];[b]showspectrumpic=s=772x220:mode=combined:color=viridis:scale=log:legend=1,scale=900:-1[p];[w][p]vstack" -frames:v 1 "$R/audio-pictures.png"
S="mandelbrot=s=480x270:start_scale=0.01"
$q -f lavfi -i "$S" -vf "split=6[a][b][c][d][e][f];[b]hqdn3d=8:6[b1];[c]unsharp=7:7:2.5[c1];[d]edgedetect[d1];[e]hue=h=120:s=1.5[e1];[f]boxblur=8:2[f1];[a][b1][c1][d1][e1][f1]xstack=inputs=6:layout=0_0|w0_0|w0+w1_0|0_h0|w0_h0|w0+w1_h0" -frames:v 1 "$R/effects.png"
$q -f lavfi -i "$S" -vf "scale=60:34:flags=area,split=3[a][b][c];[a]scale=480:272:flags=neighbor[x];[b]scale=480:272:flags=bilinear[y];[c]scale=480:272:flags=lanczos[z];[x][y][z]hstack=3" -frames:v 1 "$R/scalers.png"
ls "$R" | tr '\n' ' '; exit $rc
