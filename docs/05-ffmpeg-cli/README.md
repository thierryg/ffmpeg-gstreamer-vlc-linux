# The FFmpeg Command Line

`ffmpeg` converts, `ffprobe` describes, and `ffplay` shows. The three programs are small; the work is done by the libraries of [Chapter 7](../07-ffmpeg-api/README.md). This chapter explains the logic of the command, then gives a tested command for each usual task.

## What happens in one command

```mermaid
---
title: The components of an ffmpeg process
---
flowchart LR
  I[Input file]:::hw --> D[Demuxer]:::good
  D -->|packets| DE[Decoder]:::user
  DE -->|frames| F[Filter graph]:::sec
  F -->|frames| EN[Encoder]:::user
  EN -->|packets| M[Muxer]:::good
  D -->|packets, -c copy| M
  M --> O[Output file]:::hw
```

Since FFmpeg 7.0, each box runs in its own thread, connected to the next one by a queue. A slow box fills the queue before it, and the boxes before it wait. This is why the slowest component gives the speed of the whole command.

```mermaid
---
title: Start, run, and stop of a transcoding
---
sequenceDiagram
  participant U as Shell
  participant S as Scheduler
  participant D as Demuxer
  participant C as Decoder
  participant F as Filters
  participant E as Encoder
  participant M as Muxer
  U->>S: parse the options, open the inputs, map the streams
  S->>D: start
  D->>C: packet
  C->>F: first frame: the format is now known
  F->>E: filtered frame: the encoder opens
  E->>M: all encoders are open: write the header
  loop until the end of the input or -t
    D->>C: packets
    C->>F: frames
    F->>E: frames
    E->>M: packets, sorted by DTS
  end
  D->>C: end of stream
  C->>F: delayed frames, then end
  F->>E: end
  E->>M: delayed packets, then end
  M->>S: trailer (index) written
```

## The structure of the command

```text
ffmpeg [global options] {[input options] -i INPUT} ... {[output options] OUTPUT} ...
```

> [!IMPORTANT]
> An option applies to the **next** file on the command line, then it is forgotten. `-t 5 -i a.mp4` reads 5 seconds; `-i a.mp4 -t 5 out.mp4` writes 5 seconds. Almost every surprise with `ffmpeg` is an option at the wrong place.

| Position | Typical options |
|---|---|
| Global (anywhere, by habit first) | `-y`, `-n`, `-hide_banner`, `-v LEVEL`, `-nostdin`, `-stats_period 5`, `-filter_complex`, `-init_hw_device` |
| Before `-i` | `-ss`, `-t`, `-f`, `-framerate`, `-video_size`, `-pix_fmt`, `-stream_loop`, `-re`, `-readrate`, `-itsoffset`, `-hwaccel`, `-c:v DECODER` |
| Before an output | `-map`, `-c`, `-b`, `-crf`, `-vf`, `-af`, `-r`, `-s`, `-t`, `-to`, `-metadata`, `-disposition`, `-f`, `-movflags` |

### Stream specifiers

Options accept a suffix that selects streams: `-c:v:0`, `-b:a:1`, `-metadata:s:a:0`.

| Specifier | Selects |
|---|---|
| `v`, `a`, `s`, `d`, `t` | Video, audio, subtitles, data, attachments |
| `V` | Video that is not a cover picture |
| `v:1` | The second video stream |
| `p:3` | All streams of program 3 (MPEG-TS) |
| `i:0x101`, `#0x101` | The stream with this identifier (PID) |
| `m:language:fra` | Streams with this metadata value |
| `disp:default` | Streams with this disposition (FFmpeg 7.1 and later) |
| `u` | Streams with a usable configuration |

### Stream selection

Without `-map`, `ffmpeg` keeps **one** stream of each type: the video with the highest resolution, the audio with the most channels, the first subtitle that the container accepts. All others are silently lost.

```mermaid
---
title: How output streams are chosen
---
flowchart TB
  A{{Is there a -map option?}} -->|No| B[Best video + best audio + first subtitle]:::user
  A -->|Yes| C[Exactly the streams named by -map, in this order]:::good
  C --> D{{-map with a minus sign?}}
  D -->|"-map -0:s"| E[Remove these streams from the selection]:::user
  B --> F{{-c given for the stream?}}
  D -->|No| F
  E --> F
  F -->|copy| G[Packets are copied]:::good
  F -->|NAME| H[This encoder]:::user
  F -->|Nothing| I[Default encoder of the container]:::bad
```

```bash
ffmpeg -i in.mkv -map 0 -c copy out.mkv                         # every stream
ffmpeg -i in.mkv -map 0:v -map 0:a:m:language:fra -c copy o.mkv # video + French audio
ffmpeg -i in.mkv -map 0:v -map '0:s?' -c copy o.mkv             # subtitles if they exist
ffmpeg -i v.mp4 -i a.wav -map 0:v -map 1:a -c:v copy -c:a aac -shortest o.mp4
```

## Learn what this build can do

A build of FFmpeg contains what its packager enabled. The number of components differs in the two versions of our laboratory:

| Command | Lists | FFmpeg 7.1 (Debian) | FFmpeg 9.1 (lab build) |
|---|---|--:|--:|
| `ffmpeg -encoders` | Encoders | 225 | 208 |
| `ffmpeg -decoders` | Decoders | 537 | 545 |
| `ffmpeg -filters` | Filters | 555 | 530 |
| `ffmpeg -muxers`, `-demuxers` | Containers | 180 / 372 | 187 / 371 |
| `ffmpeg -protocols` | Protocols (both directions) | 72 | 63 |

| Command | Use |
|---|---|
| `ffmpeg -buildconf` | Options of `configure`; explains a missing encoder |
| `ffmpeg -h encoder=libx264` | Options, pixel formats, threading of one encoder |
| `ffmpeg -h filter=scale`, `-h muxer=mp4`, `-h bsf=h264_metadata`, `-h protocol=srt` | The same for other components |
| `ffmpeg -h full` | Everything (about 16,000 lines): use with `grep` |
| `ffmpeg -pix_fmts`, `-sample_fmts`, `-layouts`, `-colors` | Names of formats |
| `ffmpeg -devices`, `-sources pulse`, `-sinks pulse` | Capture and playback devices |
| `ffmpeg -hwaccels` | Hardware methods **compiled in**, see [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) |

```text
Encoder libx264 [libx264 H.264 / AVC / MPEG-4 AVC / MPEG-4 part 10]:
    General capabilities: dr1 delay threads
    Threading capabilities: other
    Supported pixel formats: yuv420p yuvj420p yuv422p yuvj422p yuv444p ... nv12 yuv420p10le ...
libx264 AVOptions:
  -preset            <string>     E..V....... Set the encoding preset (default "medium")
  -tune              <string>     E..V....... Tune the encoding params
```

The letters say where an option is valid: `E` encoding, `D` decoding, `F` filtering, `V` video, `A` audio, `S` subtitles, `X` exported value, `R` read-only, `B` bitstream filter, `T` changeable at run time.

## Read the output

```text
Input #0, mov,mp4,m4a,3gp,3g2,mj2, from 'in.mp4':
  Duration: 00:00:08.00, start: 0.000000, bitrate: 3449 kb/s
  Stream #0:0[0x1](und): Video: h264 (High) (avc1 / 0x31637661), yuv420p(progressive), ...
  Stream #0:1[0x2](eng): Audio: aac (LC) (mp4a / 0x6134706D), 44100 Hz, stereo, fltp, 128 kb/s
Stream mapping:
  Stream #0:0 -> #0:0 (h264 (native) -> h264 (libx264))
  Stream #0:1 -> #0:1 (aac (native) -> aac (native))
frame=  240 fps=120 q=-1.0 Lsize=    3068KiB time=00:00:07.93 bitrate=3168.0kbits/s speed=3.97x
```

| Field | Meaning | Look at it when |
|---|---|---|
| `Stream mapping` | Decoder and encoder that are really used; `(copy)` without transcoding | A stream is missing, or hardware is not used |
| `fps` | Frames processed per second of real time | Performance |
| `q` | Quantizer of the last frame; -1 = copy or end | Quality falls: `q` rises |
| `speed` | Media time ÷ real time | Live work needs `speed` ≥ 1.0 at all times |
| `dup=`, `drop=` | Frames repeated or removed to obtain the output rate | Judder, wrong `-r` |
| `Lsize` | Final size | |

### Log levels

| Level | Number | Shows |
|---|--:|---|
| `quiet` | -8 | Nothing |
| `panic`, `fatal` | 0, 8 | Reasons of an immediate stop |
| `error` | 16 | Errors, including those that are corrected |
| `warning` | 24 | Suspicious facts: the best level for scripts |
| `info` | 32 | Default |
| `verbose`, `debug`, `trace` | 40, 48, 56 | Negotiation, opened files, every operation |

`-v repeat+level+datetime+verbose` adds flags: `repeat` shows repeated lines, `level` writes the severity, `time` and `datetime` add the time of day (FFmpeg 8 and later for the last two). `-report` writes a complete debug log in a file `ffmpeg-DATE.log`; the variable `FFREPORT=file=run.log:level=32` does the same without a change of the command. [Chapter 30](../30-logging-and-tracing/README.md) correlates these logs with those of the system.

> [!CAUTION]
> `-report` and `-v debug` write the complete command line and URLs. Remove passwords and stream keys before you send such a file to someone.

### Machine-readable progress

```bash
ffmpeg -v error -nostats -progress pipe:1 -i in.mp4 out.mkv
```

The program writes blocks of `key=value` lines (`frame`, `fps`, `out_time_us`, `dup_frames`, `drop_frames`, `speed`) that finish with `progress=continue` or `progress=end`. Percent done = `out_time_us` ÷ duration given by `ffprobe`. Never parse the human line: it changes between versions.

## Inspect with ffprobe

```bash
ffprobe -v error -show_format -show_streams -of json in.mp4                # everything, JSON
ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,width -of csv=p=0 in.mp4
ffprobe -v error -count_frames -select_streams v:0 \
        -show_entries stream=nb_read_frames -of default=nw=1:nk=1 in.mp4    # exact number
ffprobe -v error -skip_frame nokey -select_streams v:0 \
        -show_entries frame=pts_time -of csv=p=0 in.mp4                     # key frames
```

| Section | Option | Cost |
|---|---|---|
| Container, tags | `-show_format` | Header only |
| Streams, side data | `-show_streams` | Header and probing |
| Packets: size, PTS, DTS, flags | `-show_packets` | Reads the file |
| Frames: type, side data | `-show_frames` | Decodes the file |
| Chapters, programs | `-show_chapters`, `-show_programs` | Header |

The packets of our test file show the reordering of B-frames. The columns are PTS, DTS, size, and flags (`K` = key frame):

```text
0.000000,-0.066667,24347,K__
0.100000,-0.033333,15917,___
0.033333,0.000000,11626,___
0.066667,0.033333,10705,___
```

`-read_intervals 3%+#4` seeks to 3 s and reads 4 packets. It avoids reading a complete movie. In the test file, the answer starts at the key frame of 2.0 s, which is the seek point before 3 s.

| Output format | Good for |
|---|---|
| `-of json` | Programs, `jq` |
| `-of csv=p=0` | Shell; careful, a comma can follow the last field |
| `-of default=nw=1:nk=1` | One value in a shell variable |
| `-of compact` | Reading many frames |
| `-of flat`, `-of ini`, `-of xml` | Shell variables, configuration, validation with a schema |

## Convert

### Remux

```bash
ffmpeg -i in.mp4 -map 0 -c copy out.mkv
ffmpeg -i in.mkv -map 0:v -map 0:a -c copy -movflags +faststart out.mp4
ffmpeg -i in.mov -c copy -tag:v hvc1 out.mp4         # HEVC that Apple players accept
```

If the container refuses the codec, the message is `codec not currently supported in container`. [Appendix A](../a-format-reference/README.md) contains the tested matrix of codecs and containers.

### Cut

| | Copy | Transcode |
|---|---|---|
| Command | `ffmpeg -ss 3 -i in.mp4 -t 2 -c copy out.mp4` | `ffmpeg -ss 3 -i in.mp4 -t 2 -c:v libx264 -crf 20 -c:a aac out.mp4` |
| Precision | Starts at the key frame before the point | Exact |
| Speed, quality | Speed of the disk, no loss | Speed of the encoder, small loss |
| Video packets written for 2 s at 30 frames/s, GOP of 2 s | 92 | 60 |

The copied file contains one second too much: the 30 packets between the key frame at 2 s and the requested point at 3 s are necessary to decode. MP4 hides them with an *edit list*, but some players and editors ignore this list and show them. With `-ss` before `-i`, the time stamps of the output restart at zero; `-to` is then a position in the input. With `-ss` after `-i`, FFmpeg decodes and discards everything before the point: exact but slow.

### Join

| Method | Condition | Command |
|---|---|---|
| `concat` demuxer | Same codecs, size, and time base | `ffmpeg -f concat -safe 0 -i list.txt -c copy out.mp4` |
| `concat` filter | None: the filter graph makes them equal | See below |
| `concat:` protocol | MPEG-TS, MPEG-PS, raw streams | See below |

```bash
ffmpeg -i "concat:a.ts|b.ts" -c copy out.ts
printf "file '%s'\n" part1.mp4 part2.mp4 > list.txt
ffmpeg -i a.mp4 -i b.mp4 -filter_complex \
  "[0:v]scale=1280:720,setsar=1[v0];[1:v]scale=1280:720,setsar=1[v1];
   [v0][0:a][v1][1:a]concat=n=2:v=1:a=1[v][a]" -map "[v]" -map "[a]" out.mp4
```

### Pictures

```bash
ffmpeg -i in.mp4 -vf fps=1 -q:v 2 f-%03d.jpg                       # one picture per second
ffmpeg -ss 12.5 -i in.mp4 -frames:v 1 -update 1 shot.png            # one picture
ffmpeg -framerate 24 -i f-%03d.jpg -c:v libx264 -pix_fmt yuv420p o.mp4
ffmpeg -framerate 24 -pattern_type glob -i '*.png' -c:v libx264 -pix_fmt yuv420p o.mp4
ffmpeg -loop 1 -framerate 25 -i cover.png -i song.flac -c:v libx264 -tune stillimage \
       -pix_fmt yuv420p -c:a aac -shortest song.mp4
```

> [!TIP]
> For numbered pictures, use `-framerate` before `-i`. `-r` after the input repeats or drops pictures to change the output rate, which is a different operation.

### Subtitles

| Need | Command |
|---|---|
| Add a track to MP4 | `ffmpeg -i in.mp4 -i s.srt -map 0 -map 1 -c copy -c:s mov_text -metadata:s:s:0 language=eng o.mp4` |
| Add a track to MKV | the same with `-c:s srt` or `-c:s ass` |
| Extract | `ffmpeg -i in.mkv -map 0:s:0 out.srt` |
| Draw in the picture | `-vf subtitles=s.srt` (transcoding) |
| Shift by 2 s | `ffmpeg -itsoffset 2 -i s.srt -c copy s2.srt` |

Picture subtitles (DVD, Blu-ray, DVB) cannot become text without character recognition. They can be copied, or drawn with `overlay`.

## Choose the rate control

This is the most important decision of an encode.

```mermaid
---
title: Which rate control
---
flowchart TB
  Q{{What is fixed?}} -->|The quality, file storage| C[CRF / CQ]:::good
  Q -->|A maximum for streaming| V[CRF + maxrate + bufsize]:::good
  Q -->|The size of the file| P[Two passes, average bitrate]:::good
  Q -->|The channel: broadcast, SDI modem| B[CBR]:::user
  Q -->|Scientific comparison only| K[Constant QP]:::bad
```

| Mode | Options for x264 | Quality | Bitrate |
|---|---|---|---|
| Constant quality | `-crf 21` | Constant | Free |
| Capped quality | `-crf 21 -maxrate 3M -bufsize 6M` | Constant below the cap | Limited |
| Average | `-b:v 4M` | Variable | Average reached at the end |
| Two passes | `-b:v 4M -pass 1 -an -f null /dev/null`, then `-b:v 4M -pass 2` | Better distribution | Average, exact |
| Constant | `-b:v 4M -minrate 4M -maxrate 4M -bufsize 4M`, with `-x264-params nal-hrd=cbr` for filling data | Variable | Constant |

`bufsize` is the size of the buffer of the receiver. `bufsize` ÷ `maxrate` is the time that the decoder needs to fill it: 2 s for a download, 0.5 to 1 frame for a conversation. See [Chapter 41](../41-low-latency-streaming/README.md) for low latency.

### Presets measured

The source has 6 seconds at 1280×720 and 30 frames/s: a synthetic pattern, then a fractal, with noise. CPU time is the sum of all cores, and includes the reading of the source. `tests/ffmpeg-encode-bench.sh` repeats the measurement; with your own content, the values are different.

| Encoder and setting | kbit/s | Peak second, kbit/s | CPU time, s | VMAF |
|---|--:|--:|--:|--:|
| x264 ultrafast crf 23 | 9189 | 13350 | 9.5 | 95.1 |
| x264 veryfast crf 23 | 4265 | 6325 | 12.7 | 90.1 |
| x264 fast crf 23 | 4819 | 7167 | 18.4 | 92.6 |
| x264 medium crf 23 | 4656 | 6771 | 22.1 | 93.0 |
| x264 slow crf 23 | 4472 | 6455 | 33.8 | 93.0 |
| x264 veryslow crf 23 | 4001 | 5903 | 78.0 | 93.1 |
| x264 CRF 23 + maxrate | 3976 | 5333 | 20.4 | 90.6 |
| x264 ABR 4M | 4936 | 7788 | 25.1 | 92.0 |
| x264 CBR 4M | 3841 | 4710 | 22.9 | 88.3 |
| x264 2-pass 4M | 4302 | 5912 | 18.4 | 91.9 |
| x264 QP 26 | 6735 | 10112 | 20.2 | 96.3 |
| x265 medium crf 26 | 3171 | 4684 | 32.7 | 90.1 |
| SVT-AV1 p8 crf 35 | 4630 | 7502 | 26.0 | 94.0 |
| VP9 cpu-used 4 crf 33 | 5815 | 9900 | 45.6 | 95.2 |


What to conclude:

- From `medium` to `veryslow`, the file is 14% smaller for the same quality, and the CPU time is 3.5 times longer. `veryfast` has a lower quality for the same CRF: the CRF scale is **not** the same between presets. Compare the pair (bitrate, VMAF), not one of the two.
- At the same average bitrate, CBR has the lowest quality: easy scenes receive bits that they do not need. This is the price of a constant rate.
- On such a short clip, the average bitrate of one pass is not reached (4,936 instead of 4,000 kbit/s). Two passes come closer.
- `ultrafast` disables most tools: it is only for lossless intermediates and very weak processors.
- The CRF scale is different in each encoder: x264 23 ≈ x265 28 ≈ SVT-AV1 35.
- The peak second shows why a file with "4 Mbit/s" can stop on a 5 Mbit/s line without `maxrate`.

| Encoder | Good start | Range of quality | Speed option |
|---|---|---|---|
| `libx264` | `-crf 21 -preset slow` | 0 (lossless) – 51 | `-preset` ultrafast … placebo |
| `libx265` | `-crf 25 -preset medium` | 0 – 51 | `-preset` |
| `libsvtav1` | `-crf 32 -preset 6 -pix_fmt yuv420p10le` | 1 – 63 | `-preset` 0 (slow) … 13 |
| `libvpx-vp9` | `-crf 32 -b:v 0 -row-mt 1 -cpu-used 3` | 0 – 63 | `-cpu-used` 0 … 8 |
| `libopus` | `-b:a 128k` | bitrate | `-compression_level` 0 … 10 |
| `aac` | `-b:a 160k` | bitrate | `-aac_coder` |

> [!NOTE]
> `-b:v 0` is necessary for constant quality with `libvpx-vp9`. Without it, the CRF is only a limit of quality.

### GOP and compatibility

```bash
ffmpeg -i in.mp4 -c:v libx264 -crf 21 -preset slow -profile:v high -level 4.1 -pix_fmt yuv420p \
       -g 60 -keyint_min 60 -sc_threshold 0 -c:a aac -b:a 160k -movflags +faststart out.mp4
```

`-g 60 -keyint_min 60 -sc_threshold 0` produces a key frame exactly every 60 frames, which HLS and DASH need so that all variants can be cut at the same place ([Chapter 40](../40-adaptive-streaming/README.md)).

## Several outputs

```bash
# One decode, one filter graph, two encodes
ffmpeg -i in.mp4 -filter_complex "[0:v]split=2[a][b];[a]scale=-2:480[lo];[b]null[hi]" \
       -map "[hi]" -map 0:a -c:v libx264 -crf 21 hi.mp4 \
       -map "[lo]" -map 0:a -c:v libx264 -crf 24 lo.mp4

# One encode, three containers: the tee muxer
ffmpeg -i in.mp4 -map 0:v -map 0:a -c:v libx264 -c:a aac -flags +global_header -f tee \
       "rec.mkv|[f=mpegts:onfail=ignore]udp://239.0.0.1:1234|[f=hls:hls_time=2]live.m3u8"
```

With `onfail=ignore`, a broken network output does not stop the recording. Each `tee` branch can have its own bitstream filters and stream selection: `[select=\'v,a:0\':f=mpegts]`.

FFmpeg 7.0 and later can also decode their own output, which gives a side-by-side comparison in one command:

```bash
ffmpeg -i in.mp4 -map 0:v:0 -c:v libx264 -crf 30 -f null - \
       -dec 0:0 -filter_complex "[0:v][dec:0]hstack[s]" -map "[s]" -c:v libx264 compare.mkv
```

## Live inputs and outputs

| Source | Input options |
|---|---|
| Camera | `-f v4l2 -input_format mjpeg -video_size 1280x720 -framerate 30 -i /dev/video0` |
| Microphone (PulseAudio, PipeWire) | `-f pulse -i default` |
| Microphone (ALSA) | `-f alsa -channels 2 -sample_rate 48000 -i hw:1` |
| X11 screen | `-f x11grab -framerate 30 -video_size 1920x1080 -i :0.0+0,0` |
| Console, any session (root) | `-f kmsgrab -device /dev/dri/card0 -i -` |
| Test sources | `-f lavfi -i testsrc2=s=1280x720:r=30`, `-f lavfi -i sine=440` |
| Raw frames from a program | `-f rawvideo -pixel_format bgr24 -video_size 640x480 -framerate 30 -i pipe:0` |

```bash
ffmpeg -f v4l2 -framerate 30 -video_size 1280x720 -thread_queue_size 512 -i /dev/video0 \
       -f pulse -thread_queue_size 512 -i default \
       -c:v libx264 -preset veryfast -tune zerolatency -pix_fmt yuv420p -g 60 -c:a aac \
       -af aresample=async=1 recording.mkv
```

- `-re` (or `-readrate 1`) reads a **file** at natural speed. Do not use it with a camera: the device already gives the rhythm, and packets would be lost.
- `-thread_queue_size` prevents `Thread message queue blocking` when one input waits for another.
- `aresample=async=1` corrects the drift between the clock of the camera and that of the sound card.
- `-use_wallclock_as_timestamps 1` replaces the time stamps of a source that has none.

The protocols (UDP, RTP, RTSP, RTMP, SRT, WebRTC) and their options are in [Chapter 39](../39-transport-protocols/README.md).

## Time stamps

| Problem | Option |
|---|---|
| Missing PTS | `-fflags +genpts` (input) |
| `Non-monotonous DTS` after a join | `-fflags +igndts`, or transcode, or `setpts` in a filter |
| The output starts at 10 s | `-avoid_negative_ts make_zero`, or remove `-copyts` |
| Keep the original time stamps | `-copyts` |
| Variable to constant frame rate | `-fps_mode cfr -r 30` (or the `fps` filter) |
| Keep a variable rate | `-fps_mode vfr` or `passthrough` |
| Follow a stamp through all the components | `-debug_ts` |

```text
demuxer -> ist_index:0:0 type:video pkt_pts:0 pkt_pts_time:0 pkt_dts:-1024 pkt_dts_time:-0.0666667
demuxer -> ist_index:0:0 type:video pkt_pts:1536 pkt_pts_time:0.1 pkt_dts:-512 ...
```

## Bitstream filters

A bitstream filter modifies packets without decoding them. List them with `ffmpeg -bsfs`.

| Filter | Effect |
|---|---|
| `h264_mp4toannexb`, `hevc_mp4toannexb` | Length-prefixed units to start codes |
| `h264_metadata`, `hevc_metadata`, `av1_metadata` | Correct the level, color description, or aspect ratio without loss |
| `dump_extra=freq=keyframe` | Repeat SPS and PPS before each key frame, for receivers that join late |
| `extract_extradata`, `remove_extra` | Move the headers |
| `filter_units=remove_types=6` | Remove NAL units, here SEI messages |
| `setts` | Rewrite PTS and DTS with an expression |
| `aac_adtstoasc` | AAC from MPEG-TS to MP4 (automatic) |
| `noise=amount=20000` | Damage packets, to test the robustness of a player |

```bash
# Repair a wrong level and color label in one second, without a new encode
ffmpeg -i in.mp4 -c copy -bsf:v h264_metadata=level=4.1:colour_primaries=1 out.mp4
```

## Verify a result

```bash
ffmpeg -v error -i out.mp4 -f null -                       # silent = every packet decodes
ffmpeg -v error -i in.mp4  -map 0:v -f streamhash -hash md5 -   # hash of the decoded pictures
ffmpeg -v error -i out.mkv -map 0:v -f streamhash -hash md5 -   # same value = no loss
ffmpeg -v error -i in.mp4 -map 0:v -c copy -f framecrc - | head # one checksum per packet
```

The exit status of `ffmpeg` is 0 even when packets were damaged and concealed. Add `-xerror` to stop at the first error, or test that standard error is empty.

## See the graph of a command

FFmpeg 8 and later draw the complete process: inputs, decoders, filters with their negotiated formats, encoders, and outputs.

```bash
ffmpeg9 -i in.mp4 -vf scale=640:-2 -c:v libx264 -print_graphs_file graph.html \
        -print_graphs_format mermaidhtml out.mp4
```

| Option | Values |
|---|---|
| `-print_graphs` | Print on standard error at the end |
| `-print_graphs_file FILE` | Write to a file |
| `-print_graphs_format` | `default`, `compact`, `csv`, `flat`, `ini`, `json`, `xml`, `mermaid`, `mermaidhtml` |
| `-sg` | Open the graph in the browser |

[Chapter 31](../31-pipeline-visualization/README.md) compares these graphs with those of GStreamer, and [LAB-DBG-03](../../labs/LAB-DBG-03/README.md) is an exercise.

## Performance of the command

| Setting | Effect |
|---|---|
| `-threads N` before `-i` | Threads of the decoder; before the output: threads of the encoder |
| `-filter_threads`, `-filter_complex_threads` | Threads of the filters |
| `-benchmark`, `-benchmark_all` | User, system, and real time; maximum memory |
| `-an`, `-sn` | Do not process what you do not need |
| `-vf` with fewer pixels first | Crop and downscale before a slow filter |
| `-hwaccel` | [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) |

To find the slow component, measure the decoder alone, `ffmpeg -i in.mp4 -map 0:v -f null -`, then add the filter, then the encoder. [Chapter 32](../32-performance-benchmarking/README.md) gives a complete procedure.

## Changes between versions

| Version | Date | What changes for the command line |
|---|---|---|
| 5.0 | January 2022 | New channel layout API begins in 5.1; many old options deprecated |
| 5.1 | July 2022 | `-fps_mode` replaces `-vsync` |
| 6.0 | February 2023 | Each output muxer runs in its own thread |
| 6.1 | November 2023 | `-readrate_initial_burst`, Vulkan decoding, playlist improvements |
| 7.0 | April 2024 | All components in parallel; loopback decoders (`-dec`); native VVC decoder |
| 7.1 | September 2024 | Full VVC decoder, stream specifiers `disp:` |
| 8.0 | August 2025 | `whisper` filter, `-print_graphs`, TLS certificates verified by default at the next major step |
| 8.1 | 2026 | `ffprobe -codec`, tiled HEIF, `drawvg` |
| 9.0, 9.1 | 2026 | Old NVENC options removed (SDK 11.1 or later), animated WebP, improved AAC encoder |

Scripts that must work everywhere should avoid `-vsync`, `-ab`, `-vcodec`, `-acodec`, and named NVENC presets such as `llhq`.

## Common errors

| Message | Cause | Action |
|---|---|---|
| `Unknown encoder 'libfdk_aac'` | Not in this build (license) | `aac`, or another build |
| `width not divisible by 2` | 4:2:0 needs even sizes | `scale=-2:480`, or `pad=ceil(iw/2)*2:ceil(ih/2)*2` |
| `moov atom not found` | The recording was interrupted | [Chapter 19](../19-companion-tools/README.md), damaged files |
| `Could not find tag for codec` | The container does not accept the codec | Other container, or transcode |
| `Too many packets buffered for output stream` | One output stream receives nothing for a long time | `-max_muxing_queue_size 1024`, check the mapping |
| `Past duration too large`, many `dup` | Variable rate source | `-fps_mode vfr` |
| `Invalid data found when processing input` | Damaged, encrypted, or wrong format | `ffprobe -v debug`, force `-f` |
| `Immediate exit requested` on a list | `ffmpeg` read the keyboard input of the loop | `-nostdin` |

## Summary

- Options apply to the next file. `-map` decides what is kept, `-c copy` avoids an encode.
- Choose constant quality for files, capped quality for streaming, two passes for a fixed size.
- Use `ffprobe` with `-show_entries` and `-of` in scripts, and `-progress` for progress.
- Check the decoded result with `-f null -` and `streamhash`, not only the exit status.
