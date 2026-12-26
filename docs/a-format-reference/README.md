# Format and Conversion Reference

This appendix describes each audio and video format, the codecs that it can carry, and the commands that convert it. [Chapter 3](../03-codecs-and-containers/README.md) explains the principles. The compatibility tables were **measured**, not copied from a document.

## Audio files and containers

| Format | Extensions | Codecs inside | Sample rate, depth, channels | Metadata | Main use |
|---|---|---|---|---|---|
| WAV | `.wav` | PCM 8–32 bits, float; also A-law, µ-law, ADPCM, MP3, AC-3 | Any; 4 GB maximum | `INFO` chunks, few | Recording, editing, exchange |
| RF64, BW64 | `.wav` | As WAV | No 4 GB limit | `bext`, `axml` (ADM) | Long or immersive broadcast files |
| BWF | `.wav` | PCM, MPEG audio | As WAV | `bext`: origin, time reference | Broadcast, location sound |
| AIFF, AIFF-C | `.aif .aiff` | PCM big-endian; some compressed | Any | ID3, markers | Apple tools |
| CAF | `.caf` | PCM, AAC, ALAC, Opus and others | No size limit | Text chunks | Apple, long recordings |
| AU | `.au .snd` | PCM, µ-law | Any | One text | Old Unix systems |
| FLAC | `.flac` | FLAC | 1 Hz–1 MHz, 4–32 bits, 8 channels | Vorbis comments, pictures, cue sheet | Lossless distribution, archive |
| Ogg | `.ogg .oga .opus .spx` | Vorbis, Opus, FLAC, Speex | Depends on the codec | Vorbis comments | Free formats, games |
| MP4 audio | `.m4a .m4b` | AAC, ALAC; also Opus, FLAC, AC-3 | Depends on the codec | iTunes atoms, chapters | Music, podcasts, audio books |
| ADTS | `.aac` | AAC only | 8–96 kHz, up to 7.1 | None | Radio streams, HLS audio |
| LOAS/LATM | `.loas`, inside TS | AAC, HE-AAC, xHE-AAC | | None | DVB, DAB+ |
| MP3 | `.mp3` | MPEG-1/2 Layer III | 8–48 kHz, 2 channels | ID3v1, ID3v2, APE | Compatibility |
| MP2 | `.mp2` | MPEG-1/2 Layer II | 16–48 kHz | None | Broadcast contribution |
| Matroska audio | `.mka .weba` | Any | Any | Tags, chapters | Archive, several tracks |
| WavPack | `.wv` | WavPack | Up to 32-bit float, DSD | APEv2 | Lossless and hybrid |
| Monkey's Audio | `.ape` | APE | Up to 32 bits | APEv2 | Lossless, decode only in FFmpeg |
| True Audio | `.tta` | TTA | Up to 24 bits | ID3, APE | Lossless |
| DSF, DFF | `.dsf .dff` | DSD 1 bit | 2.8–22.6 MHz | ID3 (DSF) | High-resolution music |
| AC-3, E-AC-3 | `.ac3 .eac3` | Dolby Digital, Plus | 48 kHz, 5.1 / 7.1 | Dialogue level | Television, cinema |
| DTS | `.dts` | DTS core, DTS-HD | 48–192 kHz | | Discs |
| AMR | `.amr .awb` | AMR-NB, AMR-WB | 8 or 16 kHz, mono | None | Mobile voice messages |
| WMA | `.wma` (ASF) | WMA v2, Pro, Lossless | up to 96 kHz | ASF | Old Windows files |
| RealAudio | `.ra .rm` | Cook, Sipro | up to 48 kHz | | Old web files, decode only |
| MIDI | `.mid` | Notes, **not sound** | — | Text events | Needs a synthesizer (FluidSynth) |
| Modules | `.mod .xm .it .s3m` | Samples and notes | — | | libopenmpt |

> [!NOTE]
> The extension of a WAV file does not say what is inside. `ffprobe` shows `pcm_s16le`, `pcm_f32le`, or `mp3` in files that all have the name `.wav`.

## Audio codecs in detail

| Codec | Type | Sample rates | Channels | Useful bitrates (stereo) | Block | FFmpeg encoder / decoder | GStreamer encoder / decoder |
|---|---|---|---|---|---|---|---|
| PCM | None | Any | Any | 1536 kbit/s (s16, 48 kHz) | 1 | `pcm_*` | raw caps |
| FLAC | Lossless | to 655 kHz | 8 | 50–70 % of PCM | 4096 | `flac` | `flacenc` / `flacdec` |
| ALAC | Lossless | to 384 kHz | 8 | 50–70 % | 4096 | `alac` | `avenc_alac` / `avdec_alac` |
| WavPack | Lossless, hybrid | to 192 kHz+ | many | 50–70 % | variable | `wavpack` | `wavpackenc` / `wavpackdec` |
| AAC-LC | Perceptual | 8–96 kHz | 48 | 128–256 | 1024 | `aac`, `libfdk_aac` | `avenc_aac`, `fdkaacenc`, `voaacenc` / `avdec_aac` |
| HE-AAC v1, v2 | + SBR, + PS | 16–48 kHz | 8 / 2 | 48–96 / 24–48 | 2048 | `libfdk_aac` / `aac` | `fdkaacenc` / `avdec_aac` |
| xHE-AAC | + speech | 12–48 kHz | 2 | 12–300 | variable | `libfdk_xhe_aac` (9.1) / `aac` | — |
| MP3 | Perceptual | 8–48 kHz | 2 | 128–320 | 1152 | `libmp3lame` / `mp3float` | `lamemp3enc` / `mpg123audiodec` |
| MP2 | Perceptual | 16–48 kHz | 2 | 192–384 | 1152 | `mp2`, `libtwolame` | `avenc_mp2`, `twolamemp2enc` / `mpg123audiodec` |
| Opus | Speech + music | 8–48 kHz (always decoded at 48) | 255 | 24–160 | 120–2880 | `libopus` / `opus`, `libopus` | `opusenc` / `opusdec` |
| Vorbis | Perceptual | 8–192 kHz | 255 | 96–320 | 256–8192 | `libvorbis` / `vorbis` | `vorbisenc` / `vorbisdec` |
| AC-3 | Perceptual | 32, 44.1, 48 kHz | 5.1 | 192 (2.0), 448 (5.1) | 1536 | `ac3` | `avenc_ac3` / `avdec_ac3` |
| E-AC-3 | Perceptual | 32–48 kHz | 5.1 (7.1) | 96–768 | 1536 | `eac3` | `avenc_eac3` / `avdec_eac3` |
| AC-4 | Perceptual | 48 kHz | objects | 64–320 | variable | — / — | — |
| DTS | Perceptual | 48 kHz | 5.1 | 768, 1536 | 512 | `dca` (experimental) | `avenc_dca` / `dtsdec` |
| G.711 | Companding | 8 kHz | 1 | 64 | 1 | `pcm_alaw`, `pcm_mulaw` | `alawenc`, `mulawenc` |
| G.722 | Sub-band ADPCM | 16 kHz | 1 | 64 | 2 | `g722` | `avenc_g722` / `avdec_g722` |
| G.726 | ADPCM | 8 kHz | 1 | 16–40 | 1 | `g726` | `avenc_g726` / `avdec_g726` |
| G.729 | Speech | 8 kHz | 1 | 8 | 80 | — / `g729` | — |
| AMR-NB, WB | Speech | 8, 16 kHz | 1 | 4.75–12.2, 6.6–23.85 | 160, 320 | `libopencore_amrnb`, `libvo_amrwbenc` | `amrnbenc`, `voamrwbenc` |
| Speex | Speech | 8, 16, 32 kHz | 2 | 4–44 | 160–640 | `libspeex` | `speexenc` / `speexdec` |
| SBC, aptX | Bluetooth | 16–48 kHz | 2 | 328, 352 | 128, 4 | `sbc`, `aptx` | `sbcenc`, `openaptxenc` |
| LC3 | Bluetooth LE | 8–48 kHz | 1 per stream | 64–320 | 7.5, 10 ms | `liblc3` | `lc3enc` / `lc3dec` |
| LDAC | Bluetooth | 44.1–96 kHz | 2 | 330, 660, 990 | 128 | — | `ldacenc` |

## Video containers

| Container | Video codecs in practice | Audio codecs in practice | Subtitles | Streaming | Use |
|---|---|---|---|---|---|
| MP4 | H.264, HEVC, AV1, VVC | AAC, AC-3, E-AC-3, Opus, ALAC, FLAC | `mov_text`, `stpp`, `wvtt` | Fragmented | Distribution |
| MOV | ProRes, DNxHR, H.264, HEVC, MJPEG | PCM, AAC, ALAC | `mov_text`, timecode track | No | Editing, cameras |
| 3GP | H.263, H.264, MPEG-4 | AMR, AAC | `tx3g` | — | Old phones |
| MKV | All | All | SRT, ASS, PGS, VobSub, WebVTT | Possible | Archive, desktop |
| WebM | VP8, VP9, AV1 | Vorbis, Opus | WebVTT | Yes | Web |
| MPEG-TS, M2TS | MPEG-2, H.264, HEVC | MP2, AAC, AC-3, E-AC-3 | DVB, teletext, PGS | Yes, continuous | Broadcast, HLS, Blu-ray |
| MPEG-PS, VOB | MPEG-1, MPEG-2 | MP2, AC-3, LPCM, DTS | VobSub | No | DVD |
| FLV | H.264; extended: HEVC, AV1, VP9 | AAC, MP3 | Script data | RTMP | Live ingest |
| AVI | MPEG-4, MJPEG, DV, HuffYUV | PCM, MP3, AC-3 | Poor | No | Old files, cameras |
| ASF, WMV | WMV, VC-1 | WMA | — | Old | Old Windows files |
| MXF | MPEG-2 HD422, AVC-Intra, DNxHR, JPEG 2000 | PCM | Ancillary data | Growing files | Television |
| GXF, LXF | MPEG-2, DV | PCM | — | — | Playout servers |
| Ogg | Theora | Vorbis, Opus, FLAC | Kate | Yes | Rare for video |
| IVF | VP8, VP9, AV1 | None | None | — | Encoder tests |
| NUT | All | All | — | Pipe | Exchange between programs |
| Y4M | Raw | None | None | Pipe | Exchange with encoders |
| AVIF, HEIF | AV1, HEVC pictures | — | — | — | Still pictures, sequences |

## Measured compatibility

`examples/conversion/matrix.py` encodes each codec in each container with FFmpeg 7.1, reads the codec name back, and decodes the stream. **Y** means that the three steps worked.

### Video codecs

| Codec | MP4 | MOV | MKV | WebM | TS | FLV | AVI | Ogg | MXF | ASF | IVF | NUT |
|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|
| MPEG-2 | Y | Y | Y | – | Y | – | Y | – | Y | Y | – | Y |
| MPEG-4 Part 2 | Y | Y | Y | – | Y | – | Y | – | – | Y | – | Y |
| H.264 | Y | Y | Y | – | Y | Y | Y | – | Y | Y | – | Y |
| HEVC | Y | Y | Y | – | Y | Y | – | – | – | – | – | Y |
| VP8 | – | – | Y | Y | – | – | Y | Y | – | Y | Y | Y |
| VP9 | Y | – | Y | Y | – | Y | Y | – | – | Y | Y | Y |
| AV1 | Y | – | Y | Y | – | Y | Y | – | – | Y | Y | Y |
| Theora | – | Y | Y | – | – | – | Y | Y | – | Y | – | Y |
| MJPEG | Y | Y | Y | – | – | – | Y | – | – | Y | – | Y |
| ProRes | – | Y | Y | – | – | – | Y | – | Y | – | – | Y |
| DNxHR | – | Y | Y | – | – | – | Y | – | Y | – | – | Y |
| FFV1 | – | Y | Y | – | – | – | Y | – | Y | Y | – | Y |

### Audio codecs

| Codec | MP4 | MOV | MKV | WebM | TS | FLV | AVI | Ogg | MXF | WAV | AIFF | CAF |
|---|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|
| PCM s16 | Y | Y | Y | – | – | – | Y | – | Y | Y | Y | Y |
| PCM s24 | Y | Y | Y | – | – | – | Y | – | Y | Y | Y | Y |
| AAC-LC | Y | Y | Y | – | Y | Y | Y | – | – | – | – | – |
| MP2 | – | Y | Y | – | Y | – | Y | – | – | Y | – | Y |
| MP3 | Y | Y | Y | – | Y | Y | Y | – | – | Y | – | Y |
| Opus | Y | – | Y | Y | Y | – | – | Y | – | – | – | Y |
| Vorbis | Y | Y | Y | Y | – | – | Y | Y | – | – | – | – |
| FLAC | Y | – | Y | – | – | – | Y | Y | – | Y | – | – |
| ALAC | Y | Y | Y | – | – | – | – | – | – | – | – | Y |
| AC-3 | Y | Y | Y | – | Y | – | Y | – | – | Y | – | Y |
| E-AC-3 | Y | Y | Y | – | Y | – | Y | – | – | Y | – | – |
| DTS | Y | Y | Y | – | Y | – | Y | – | – | Y | – | – |
| G.711 A-law | – | Y | Y | – | – | – | Y | – | – | Y | Y | Y |
| Speex | – | Y | Y | – | – | – | Y | Y | – | – | – | – |
| WavPack | – | – | Y | – | – | – | – | – | – | – | – | – |

> [!WARNING]
> Y means "FFmpeg writes and reads it". It does not mean that a television, a browser, or an editor accepts it. AVI and Matroska show this well: almost everything can be written in AVI, but only a few combinations play elsewhere. Use the tables "in practice" above to exchange files.

Some results need an explanation:

- **MXF** refuses a file without video, and the video stream must be the first one.
- **AIFF** and **CAF** keep PCM in big-endian or in both orders; FFmpeg selects `pcm_s16be` for AIFF.
- **HEVC in AVI** is refused on purpose; H.264 in AVI is accepted, but B-frames have no correct time stamps in this container.
- **AV1 in MPEG-TS** has no final standard mapping in FFmpeg 7.1.

## Conversion: which way?

```mermaid
---
title: Choose the type of conversion
---
flowchart TB
  A{{Is the codec accepted by the target?}} -->|Yes| B{{Only the container is wrong?}}
  B -->|Yes| C[Remux: copy, seconds, no loss]:::good
  B -->|Packaging of the stream| D[Bitstream filter or parser]:::good
  A -->|No| E{{Is the source lossless?}}
  E -->|Yes| F[Encode one time to the target]:::user
  E -->|No| G[Transcode: accept a second loss]:::bad
  G --> H[Use a higher bitrate than the source codec needs]:::user
```

| Conversion | Loss | Remark |
|---|---|---|
| PCM to FLAC, ALAC, WavPack, and back | None | Bit-exact if the sample format is kept |
| 24-bit to 16-bit | Small | Add dither: `-af aresample=osf=s16:dither_method=triangular_hp` |
| 44.1 to 48 kHz | Inaudible with a good resampler | `aresample=resampler=soxr` when available |
| MP3 to FLAC | None added | Useless: the loss of MP3 stays, and the file grows |
| MP3 to AAC, AAC to Opus | Second loss | Avoid at low bitrates |
| 5.1 to stereo | Definitive | Check the level: FFmpeg normalizes the mix, the result is quieter |
| 4:2:2 to 4:2:0, 10 bits to 8 bits | Definitive | Dither against banding: `scale=sws_dither=ed` |
| HDR to SDR | Definitive | Needs tone mapping, not a simple format change |

## Conversion commands

`examples/conversion/convert.sh TOOL TARGET INPUT OUTPUT` performs the same conversion with the three frameworks. `tests/conversions.sh` ran its 49 combinations and checked the codec and the duration of each result.

### With FFmpeg

```bash file=examples/conversion/convert.sh tag=ffmpeg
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
```

The complete command is `ffmpeg -i INPUT OPTIONS OUTPUT`.

### With GStreamer

```bash file=examples/conversion/convert.sh tag=gst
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
```

The branches are used in this pipeline:

```bash
gst-launch-1.0 uridecodebin3 uri=file:///path/input.mp4 name=d \
    MULTIPLEXER name=m ! filesink location=OUTPUT \
    d. ! queue ! VIDEO_BRANCH ! queue ! m.   d. ! queue ! AUDIO_BRANCH ! queue ! m.
```

### With VLC

```bash file=examples/conversion/convert.sh tag=vlc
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
```

These texts are placed in `cvlc INPUT --sout "#transcode{...,dst='OUTPUT'}" vlc://quit`. VLC is convenient for the usual targets. It has no simple way to select ProRes, FFV1, or the options of a modern encoder: use FFmpeg for them.

### Comparison of the three tools for conversion

| | FFmpeg | GStreamer | VLC |
|---|---|---|---|
| Targets tested here | 19 of 19 | 19 of 19 | 11 of 19 |
| Command for one file | Short | Long | Medium, difficult quoting |
| All tracks, metadata, chapters | `-map 0`, kept | Must be linked by hand | Mostly lost |
| Error status | Reliable exit code | Reliable exit code | Exit code 0 even after an error |
| Batch work | Best | Good | Avoid |
| Two outputs in one run | Yes | Yes (`tee`) | Yes (`duplicate`) |

## Special conversions

```bash
# Batch: all FLAC files of a tree to Opus, 4 at a time, tags included
find music -name '*.flac' -print0 | xargs -0 -P4 -I{} sh -c \
    'ffmpeg -nostdin -v error -i "$1" -c:a libopus -b:a 128k "${1%.flac}.opus"' _ {}

# Extract without encoding
ffmpeg -i in.mkv -map 0:a:0 -c copy audio.m4a
ffmpeg -i in.mkv -map 0:v:0 -c copy -bsf:v h264_mp4toannexb video.h264

# DSD to PCM: decimation needs a low-pass filter
ffmpeg -i in.dsf -af "lowpass=24000,volume=6dB" -sample_fmt s32 -ar 88200 out.flac

# Raw PCM has no header: describe it, on the input side
ffmpeg -f s24le -ar 48000 -ch_layout stereo -i capture.raw out.wav

# Raw video: same rule
ffmpeg -f rawvideo -pixel_format nv12 -video_size 1920x1080 -framerate 30 -i cam.yuv \
       -c:v ffv1 cam.mkv

# HDR10 to SDR on the CPU (needs a build with zimg)
ffmpeg -i hdr.mkv -vf "zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709,\
tonemap=hable:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p" -c:v libx264 -crf 20 sdr.mp4

# Pictures to video, and video to pictures
ffmpeg -framerate 25 -pattern_type glob -i 'img/*.png' -pix_fmt yuv420p slideshow.mp4
ffmpeg -i in.mp4 -vf fps=1 -q:v 2 thumb-%04d.jpg

# Good GIF: one palette for the clip
ffmpeg -i in.mp4 -vf "fps=12,scale=480:-1:flags=lanczos,split[a][b];[a]palettegen[p];\
[b][p]paletteuse" a.gif

# Subtitles
ffmpeg -i in.mkv -map 0:s:0 subs.srt                 # text formats only
ffmpeg -i in.mp4 -i subs.srt -map 0 -map 1 -c copy -c:s mov_text out.mp4
```

## Prove that a lossless conversion is lossless

```bash
ffmpeg -v error -i in.wav  -map 0:a -f md5 -        # MD5 of the decoded samples
ffmpeg -v error -i out.flac -map 0:a -f md5 -       # must be identical
flac -t out.flac                                    # compares with the MD5 stored in the file
ffmpeg -v error -i a.mkv -map 0:v -f framemd5 a.txt # one hash per picture
```

The default codec of the `md5` format is `pcm_s16le`. For a 24-bit source, add `-c:a pcm_s24le` to both commands; otherwise a loss of the low bits is not seen.
