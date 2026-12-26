# FFmpeg Filters

A filter receives decoded frames and produces decoded frames. FFmpeg has more than 500 of them. This chapter teaches the grammar, the negotiation of formats, and the filters that solve most tasks, with a comparison when several filters do the same work. The chains were executed in the laboratory by `tests/ffmpeg-filters.sh`, except those that use `libplacebo`, `zmq`, and `whisper`, which our builds do not contain or could not run.

## Graphs

```mermaid
---
title: Simple graph and complex graph
---
flowchart LR
  subgraph S["-vf: one input, one output"]
    A1[decoder]:::hw --> A2[scale]:::sec --> A3[fps]:::sec --> A4[encoder]:::user
  end
  subgraph C["-filter_complex: any number"]
    B1["[0:v]"]:::hw --> B3[overlay]:::sec
    B2["[1:v]"]:::hw --> B4[scale]:::sec --> B3
    B3 --> B5[split]:::sec
    B5 --> B6["[hi]"]:::user
    B5 --> B7["[lo]"]:::user
  end
```

| Symbol | Meaning | Example |
|---|---|---|
| `,` | Next filter of the same chain | `scale=640:-2,hflip` |
| `;` | End of a chain | `[0:v]split[a][b];[a]hflip[c]` |
| `[name]` | Label of a link; used one time as output and one time as input | `[0:v][logo]overlay` |
| `=` | Start of the options | `crop=w=640:h=360` |
| `:` | Separator of options | `scale=640:360:flags=lanczos` |
| `@id` | Name of an instance, for commands and logs | `volume@mic=0.5` |
| `\` and `'` | Protection of special characters | `drawtext=text='10\:30'` |

`[0:v]` names an input stream of the command: file 0, first video. An input stream can feed one graph only one time; use `split` (video) or `asplit` (audio) to use it twice.

> [!WARNING]
> Three programs interpret the text: the shell, the graph parser, and the filter. A comma inside an expression must reach the second one protected: `select='gt(scene\,0.3)'`. For long graphs, write the text to a file and use `-filter_complex_script FILE`, or `-/filter_complex FILE` (the only form in FFmpeg 9): the shell problem disappears.

### Expressions

Many options accept an expression that is evaluated for each frame or at the start.

| Variable | Meaning |
|---|---|
| `iw`, `ih`, `ow`, `oh` (`W`, `H`, `w`, `h` in `overlay`) | Sizes of input and output |
| `n`, `t`, `pts` | Frame number, time in seconds, time stamp |
| `a`, `sar`, `dar` | Aspect ratios |
| `between(t,1,3)`, `if(a,b,c)`, `mod(n,2)` | Functions |

`enable='between(t\,1\,3)'` works with every filter that shows `T` in `ffmpeg -filters` (*timeline support*). `S` means threads by slice, and the letters around the arrow (`V->V`, `VV->V`, `A->N`) give the type of the inputs and outputs.

### Negotiation of formats

Each filter accepts a list of pixel formats. FFmpeg chooses one format for each link and, if no common format exists, inserts a `scale` filter named `auto_scale_0`. This conversion is hidden, costs time, and can lose precision.

```mermaid
---
title: What avfilter_graph_config does
---
sequenceDiagram
  participant G as Graph
  participant A as Filter A
  participant B as Filter B
  G->>A: query_formats
  A-->>G: yuv420p, nv12
  G->>B: query_formats
  B-->>G: rgb24, gbrp
  G->>G: intersection is empty: insert auto_scale
  G->>G: choose one format, one matrix, one range per link
  G->>A: config_props: 1280x720, time base 1/15360
  G->>B: config_props
```

```bash
ffmpeg -v verbose -i in.mp4 -vf "hflip,negate,scale=640:-2" -pix_fmt nv12 -f null - 2>&1 \
  | grep -E 'auto-inserting|w:'
```

```text
[format_out_#0:1] auto-inserting filter 'auto_aresample_0' between the filter 'Parsed_anull_0' ...
[graph -1 input from stream 0:0] w:1280 h:720 pixfmt:yuv420p tb:1/15360 fr:30/1 sar:1/1 ...
[Parsed_scale_2] w:1280 h:720 fmt:yuv420p ... -> w:640 h:360 fmt:nv12 ... flags:0x00000004
```

Put `format=yuv420p` at the place where you want the conversion. In a 10-bit chain, search the log for an 8-bit format: this is a frequent reason of banding.

## Sources for tests

![Test sources: testsrc2, smptehdbars, mandelbrot, zoneplate](../img/ffmpeg-sources.jpg)

| Source | Use |
|---|---|
| `testsrc2=s=1280x720:r=30:d=10` | Moving picture with a time counter |
| `smptebars`, `smptehdbars`, `pal75bars` | Color control with a scope |
| `mandelbrot`, `life`, `cellauto` | Complex content for encoders |
| `zoneplate`, `gradients` | Aliasing, banding |
| `color=c=black`, `nullsrc` | Background |
| `sine=440`, `aevalsrc`, `anoisesrc=c=pink`, `anullsrc` | Tone, any function, noise, silence |

```bash
ffplay -f lavfi "testsrc2=s=1280x720:r=60,drawtext=text='%{pts\:hms}':fontsize=40:x=20:y=60"
```

## Geometry

```bash
# Fit into 1280x720 and keep the proportions, with black borders
-vf "scale=1280:720:force_original_aspect_ratio=decrease,\
pad=1280:720:(ow-iw)/2:(oh-ih)/2,setsar=1"
# Fill 1280x720 and cut what is outside
-vf "scale=1280:720:force_original_aspect_ratio=increase,crop=1280:720"
# Vertical crop in the center for a phone
-vf "crop=ih*9/16:ih"
# Rotate the pixels, or only the label
-vf "transpose=clock"            |      -display_rotation 90 -i in.mp4 -c copy out.mp4
```

`-2` in `scale=640:-2` computes the other side and makes it even, which 4:2:0 needs.

![The same 60x34 picture enlarged: neighbor, bilinear, lanczos](../img/ffmpeg-scalers.jpg)

| Scaling filter | Strong points | Weak points | Use it for |
|---|---|---|---|
| `scale` (libswscale) | Always present, fast, SIMD; `flags=` neighbor, bilinear, bicubic (default), area, lanczos, spline | Color conversions less exact without `accurate_rnd+full_chroma_int` | Most work |
| `zscale` (zimg) | Exact color, transfer, and dithering | Not in every build; width restrictions | HDR, mastering |
| `libplacebo` | High quality scalers, tone mapping, on Vulkan | Needs a Vulkan device | HDR to SDR |
| `scale_vaapi`, `scale_cuda`, `scale_qsv`, `scale_vulkan` | On the GPU, no copy | Fewer algorithms | Hardware chains, [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) |

| Scaling algorithm | Upscale | Downscale | Artifacts |
|---|---|---|---|
| `neighbor` | Pixel art only | No | Blocks |
| `bilinear` | Soft | Good | Blur |
| `area` | — | Very good, fast | — |
| `bicubic` | Good | Good | Light halo |
| `lanczos`, `spline` | Sharpest | Very good | Halo on text |

## Time

| Task | Filter |
|---|---|
| Constant frame rate by repeating or removing | `fps=30` |
| Intermediate pictures by blending | `framerate=60` |
| Intermediate pictures by motion estimation (slow) | `minterpolate=fps=60:mi_mode=mci` |
| Faster ×2, video and audio | `setpts=PTS/2` with `atempo=2` |
| Restart the time stamps at zero | `setpts=PTS-STARTPTS`, `asetpts=PTS-STARTPTS` |
| Keep a part | `trim=10:20,setpts=PTS-STARTPTS`, `atrim=10:20,asetpts=PTS-STARTPTS` |
| Hold the last picture for 3 s | `tpad=stop_mode=clone:stop_duration=3` |
| Backward | `reverse`, `areverse` (the complete clip is in memory) |
| Transition of 1 s | `xfade=transition=wipeleft:duration=1:offset=3` with `acrossfade=d=1` |

> [!NOTE]
> After `trim`, the time stamps keep their old values. Without `setpts=PTS-STARTPTS`, the output begins with an empty period, and `concat` or `overlay` waits.

### Interlaced sources

| Filter | Quality | Speed | Remark |
|---|---|---|---|
| `bwdif` | Very good | Fast | Default choice; also `bwdif_cuda`, `bwdif_vulkan` |
| `yadif` | Good | Fast | Historical standard; `yadif_cuda` |
| `estdif`, `w3fdif` | Good | Fast | |
| `nnedi` | Best for still parts | Very slow | Needs a file of weights |
| `deinterlace_vaapi`, `deinterlace_qsv` | Depends on the driver | GPU | |
| `fieldmatch,decimate` | Exact | Medium | Film in 29.97 frames/s with *telecine*: recovers 23.976 |

`idet` counts the types of frames. Run it first: `ffmpeg -i in.ts -vf idet -frames:v 1000 -an -f null -`.

## Compose

```bash
# Logo at the top right, between 1 s and 3 s
ffmpeg -i in.mp4 -i logo.png -filter_complex \
  "[0:v][1:v]overlay=W-w-20:20:enable='between(t,1,3)'" -c:a copy out.mp4

# Picture in picture
ffmpeg -i main.mp4 -i cam.mp4 -filter_complex \
  "[1:v]scale=iw/4:-2[s];[0:v][s]overlay=W-w-20:H-h-20[v]" -map "[v]" -map 0:a out.mp4

# Mosaic of four cameras
ffmpeg -i 1.mp4 -i 2.mp4 -i 3.mp4 -i 4.mp4 -filter_complex \
  "[0:v]scale=640:360[a];[1:v]scale=640:360[b];[2:v]scale=640:360[c];[3:v]scale=640:360[d];
   [a][b][c][d]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0[v]" -map "[v]" mosaic.mp4

# Green background
ffmpeg -i background.mp4 -i actor.mp4 -filter_complex \
  "[1:v]chromakey=0x00ff00:0.15:0.05,despill=green[k];[0:v][k]overlay=shortest=1" out.mp4
```

| Filter | Result | Condition |
|---|---|---|
| `overlay` | One picture on another, with transparency and position | Any size |
| `hstack`, `vstack` | Side by side | Same height, or same width |
| `xstack` | Grid | Free layout |
| `blend` | Mathematical mix: difference, screen, multiply | Same size |
| `alphamerge`, `maskedmerge` | Transparency from another video | Same size |

`blend=all_mode=difference` between the source and the encoded file shows where the encoder lost information.

### Text and subtitles

| Filter | Input | Remark |
|---|---|---|
| `drawtext` | Text, file, expansion of variables | `reload=1` reads the file again: live titles |
| `subtitles` | SRT, ASS, or a video file with subtitles | libass: styles, positions |
| `ass` | ASS files only | |
| `overlay` | Picture subtitles | `-filter_complex "[0:v][0:s:0]overlay"` |

```bash
-vf "drawtext=text='%{pts\:hms} %{n}':x=20:y=20:fontsize=36:fontcolor=white:\
box=1:boxcolor=black@0.5"
-vf "subtitles=s.srt:force_style='FontSize=30,Outline=2'"
```

## Improve the picture

![Original, hqdn3d, unsharp, edgedetect, hue, boxblur](../img/ffmpeg-effects.jpg)

| Denoiser | Quality | Relative cost | Typical setting |
|---|---|---|---|
| `hqdn3d` | Good for light noise, can leave trails | 1 | `hqdn3d=2:1.5:3:3` |
| `atadenoise` | Good on static scenes | 2 | default |
| `nlmeans` | Very good | 50 and more | `nlmeans=s=3` |
| `bm3d` | Very good | 100 and more | `bm3d=sigma=5` |
| `denoise_vaapi`, `nlmeans_opencl`, `nlmeans_vulkan` | Driver, or same as `nlmeans` | GPU | |

The relative cost is an order of magnitude. Removing noise before the encoder also reduces the bitrate, because noise is the most expensive content to code.

| Task | Filter |
|---|---|
| Sharpness | `unsharp=5:5:0.8`, `cas=0.4` |
| Brightness, contrast, saturation | `eq=contrast=1.1:saturation=1.2` |
| Curves, 3D table | `curves=preset=lighter`, `lut3d=look.cube` |
| White balance | `colortemperature=5000`, `colorbalance` |
| Lens | `lenscorrection`, `v360=fisheye:flat` |
| Stabilization, two passes | `vidstabdetect=result=t.trf`, then `vidstabtransform=input=t.trf:smoothing=20` |
| Hide a zone | `delogo=x=10:y=10:w=100:h=40`, `boxblur` |

## Color and HDR

Changing a label and converting pixels are two operations:

| | Filter | Effect on pixels |
|---|---|---|
| Declare | `setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709`, `setrange=tv` | None |
| Convert matrix and range | `scale=out_color_matrix=bt709:out_range=tv` | Yes |
| Convert everything | `zscale=p=bt709:t=bt709:m=bt709:r=tv`, `colorspace=all=bt709` | Yes |

```bash
# HDR10 to SDR with zimg: linear light, change of primaries, tone mapping, BT.709
-vf "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,tonemap=hable:desat=0,\
zscale=t=bt709:m=bt709:r=tv,format=yuv420p"

# The same on the GPU with libplacebo (Vulkan)
-vf "libplacebo=tonemapping=bt.2390:colorspace=bt709:color_primaries=bt709:color_trc=bt709:\
format=yuv420p"
```

## Analysis

![Color bars with a waveform monitor and a vectorscope](../img/ffmpeg-scopes.png)

| Question | Filter |
|---|---|
| Are blacks and whites legal? | `waveform`, `signalstats` |
| Are the colors correct? | `vectorscope=graticule=color` |
| Is there a black or frozen period? | `blackdetect=d=0.5`, `freezedetect=n=-60dB:d=2` |
| Where are the cuts? | `select='gt(scene,0.3)',showinfo`, `scdet` |
| What is the useful area? | `cropdetect` |
| How good is the encode? | `psnr`, `ssim`, `libvmaf`, `xpsnr` ([Chapter 20](../20-quality-security-deployment/README.md)) |
| What is in each frame? | `showinfo`, `metadata=print:file=-` |

```bash
ffmpeg -i in.mp4 -vf "select='gt(scene,0.3)',metadata=print:file=-" -an -f null - 2>/dev/null
ffmpeg -i in.mp4 -vf "blackdetect=d=0.5,freezedetect=n=-60dB:d=2" -af silencedetect=n=-50dB:d=1 \
       -f null - 2>&1 | grep -E 'black_start|freeze|silence'
```

The second command is a complete supervision of a television channel: black, frozen picture, and silence.

![Waveform and spectrogram made by showwavespic and showspectrumpic](../img/ffmpeg-audio.png)

```bash
ffmpeg -i in.wav -lavfi showwavespic=s=1200x240 -frames:v 1 wave.png
ffmpeg -i in.wav -lavfi showspectrumpic=s=1024x512:scale=log -frames:v 1 spectrum.png
```

## Audio filters

| Task | Filter |
|---|---|
| Level | `volume=-6dB` |
| Equalizer | `highpass=f=80`, `lowpass=f=12000`, `equalizer=f=3000:t=q:w=1:g=3` |
| Compressor, limiter, gate | `acompressor=threshold=-20dB:ratio=4`, `alimiter=limit=-1dB`, `agate` |
| Channels | `pan`, `channelsplit`, `amerge`, `join` |
| Noise | `afftdn=nf=-25`, `arnndn=m=model.rnnn`, `anlmdn` |
| Speed without change of pitch | `atempo=1.25`, `rubberband` |
| Drift and gaps | `aresample=async=1000:first_pts=0` |
| Silence | `silencedetect`, `silenceremove` |
| Convolution | `afir` (room, cabinet, headphone correction) |

`pan` describes each output channel as a sum of input channels: `-af "pan=stereo|c0=c0|c1=-1*c0"` inverts the right channel, `-af "pan=mono|c0=0.5*c0+0.5*c1"` makes a correct mono.

### Mix

```bash
# amix divides the level by the number of inputs unless normalize=0
ffmpeg -i voice.wav -i music.mp3 -filter_complex \
  "[0:a][1:a]amix=inputs=2:duration=first:weights='1 0.3':normalize=0[a]" -map "[a]" out.m4a

# Ducking: the voice lowers the music
ffmpeg -i voice.wav -i music.mp3 -filter_complex \
  "[0:a]asplit[v][key];[1:a][key]sidechaincompress=threshold=0.03:ratio=8:release=400[m];
   [v][m]amix=normalize=0[a]" -map "[a]" out.m4a
```

| Filter | Inputs | Output |
|---|---|---|
| `amix` | Several signals | Sum, same channels |
| `amerge` | Several signals | One stream with all channels |
| `concat` | Several signals | One after the other |
| `acrossfade` | Two signals | One after the other with a crossfade |

### Loudness

`loudnorm` implements EBU R 128. One pass changes the gain during the program; two passes apply one constant gain when it is possible, which keeps the dynamics.

```mermaid
---
title: Loudness normalization in two passes
---
sequenceDiagram
  participant S as Script
  participant F as ffmpeg
  S->>F: pass 1: loudnorm, print_format=json, output null
  F-->>S: input_i -21.81, input_tp -17.69, input_lra 0.10, target_offset
  S->>F: pass 2: the same targets + measured values + linear=true
  F-->>S: file at -16 LUFS
```

```bash
T=I=-16:TP=-1.5:LRA=11
M=$(ffmpeg -nostdin -i in.wav -af loudnorm=$T:print_format=json -f null - 2>&1 \
  | sed -n '/^{/,/^}/p')
v() { jq -r ".$1" <<< "$M"; }
ffmpeg -i in.wav -af "loudnorm=$T:measured_I=$(v input_i):measured_TP=$(v input_tp)\
:measured_LRA=$(v input_lra):measured_thresh=$(v input_thresh):offset=$(v target_offset)\
:linear=true" -ar 48000 out.wav
```

`loudnorm` works at 192 kHz: always add `-ar 48000`. `ebur128=peak=true` measures without changing the signal.

| Filter | Method | Use |
|---|---|---|
| `loudnorm` | EBU R 128 with true peak | Delivery |
| `dynaudnorm` | Moving window | Speech with large differences |
| `speechnorm` | Per half-wave | Speech, simple |
| `volumedetect` + `volume` | Peak and mean | Technical alignment |

## Control during execution

Filters with the flag `C` accept commands. With `ffplay` or `ffmpeg`, the key `c` sends one. Programs use `avfilter_graph_send_command()`. With the ZeroMQ filter, another process can do it:

```bash
ffmpeg -re -i in.mp4 -vf "zmq,drawtext@t=text=Start:fontsize=40" -c:a copy \
       -f mpegts udp://127.0.0.1:1234 &
echo "drawtext@t reinit text=Breaking" | zmqsend      # from tools/ of the FFmpeg sources
sendcmd="2.0 eq@e contrast 1.5; 4.0 eq@e contrast 1.0"            # or a schedule, with sendcmd
ffmpeg -i in.mp4 -vf "sendcmd=c='$sendcmd',eq@e" out.mp4
```

## Speech to text

FFmpeg 8 and later contain the `whisper` filter, when `whisper.cpp` was present at compilation (not in our laboratory build, therefore not tested):

```bash
ffmpeg -i in.mp4 -vn -af "whisper=model=ggml-base.bin:language=en:queue=3:\
destination=out.srt:format=srt" -f null -
```

## Performance rules

```mermaid
---
title: Order of the filters
---
flowchart LR
  A[trim, crop]:::good --> B[deinterlace]:::user --> C[downscale]:::good --> D[denoise, color]:::sec --> E[text, logo]:::user --> F[format]:::hw --> G[encoder]:::user
```

1. Remove pixels and time first. A filter on 1280×720 costs 2.25 times less than on 1920×1080.
2. Deinterlace before any scaling. Draw text last, at the final size, so that it stays sharp.
3. Avoid round trips between YUV and RGB, and between 8 and 10 bits.
4. Look for `S` (slice threads) in `ffmpeg -filters`; a filter without it uses one core.
5. Measure: `ffmpeg -benchmark -i in.mp4 -vf CHAIN -f null -` with and without each filter.

## Write a filter

An FFmpeg filter is C code compiled inside libavfilter; there is no plug-in interface. The alternatives, from the simplest to the most powerful:

| Method | Language | Speed |
|---|---|---|
| `geq`, `lutyuv`, `aeval` | Expression | Slow (`geq`) to fast (`lutyuv`) |
| `frei0r`, `ladspa`, `lv2` | Shared library in C | Fast |
| `dnn_processing` | Neural network (OpenVINO, TensorFlow, Torch) | GPU possible |
| `libplacebo=custom_shader_path=` | GLSL shader | GPU |
| Pipe of raw frames to a program | Any | One copy each way |
| Your program with libavfilter before and after your code | C and all the bindings | No copy |
| Patch in `libavfilter/vf_NAME.c` | C | Fast |

The last-but-one is the best for an application: [Chapter 8](../08-ffmpeg-programming/README.md) shows a program with a filter graph.

## Summary

- `,` continues a chain, `;` begins another, labels connect them.
- Formats are negotiated; find the conversions inserted automatically with `-v verbose`.
- Declaring a color space is not converting it.
- Crop and downscale first, draw text last, measure each filter with the `null` output.
