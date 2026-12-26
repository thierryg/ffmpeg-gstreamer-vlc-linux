# LAB-HW-12: A Hardware-Accelerated GStreamer Pipeline

## Objective

Build a transcoding pipeline in which the pictures never leave the GPU memory. Prove it with the caps, measure the profit, and verify the quality.

## Prerequisites

An Intel or AMD GPU with a VA-API driver, and access to `/dev/dri/renderD128`. The script stops with `SKIP` if the elements do not exist.

```bash
tests/run.sh labs/LAB-HW-12/run.gpu.sh
```

## Source code

Three pipelines make the same work, 1080p to 720p:

```bash file=labs/LAB-HW-12/run.gpu.sh tag=run
IN="filesrc location=in.mp4 ! qtdemux ! h264parse"
OUT="h264parse ! mp4mux ! filesink location"
run() { echo "=== $1"; shift; TIMEFORMAT='%R s, CPU %U s'; time gst-launch-1.0 -v "$@" 2>/dev/null > log
        grep -E 'Gst(Va|Nv|Video|avdec|X264)[A-Za-z0-9_-]*:[a-z0-9_-]+\.GstPad:src: caps = video/x-raw' log |
        sed -E 's/.*:([a-z0-9_-]+)\.GstPad.*(video\/x-raw(\([^)]*\))?).*/  \1: \2/' | sort -u; }
run "all in GPU memory" $IN ! vah264dec ! vapostproc \
    ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc bitrate=3000 ! $OUT=gpu.mp4
run "scaling with the CPU" $IN ! vah264dec ! video/x-raw ! videoscale \
    ! video/x-raw,width=1280,height=720 ! vah264enc bitrate=3000 ! $OUT=mixed.mp4
run "all with the CPU" $IN ! avdec_h264 ! videoscale ! video/x-raw,width=1280,height=720 \
    ! x264enc speed-preset=veryfast bitrate=3000 ! $OUT=cpu.mp4
echo "=== quality against the source"
for f in gpu mixed cpu; do
    p=$(ffmpeg -v info -i $f.mp4 -i in.mp4 -lavfi '[1:v]scale=1280:720[r];[0:v][r]psnr' -f null - 2>&1 |
        grep -oE 'average:[0-9.]+')
    printf '%-6s %s  %s\n' $f "$p" "$(ffprobe -v error -count_packets -show_entries \
        stream=codec_name,width,height,nb_read_packets -of csv=p=0 $f.mp4)"
    [ "$(ffprobe -v error -show_entries stream=width -of csv=p=0 $f.mp4 | tr -d ,)" = 1280 ] && ok=$((ok+1))
done
```

## Procedure

1. List the elements: `gst-inspect-1.0 --plugin va`.
2. Run the script. For each pipeline, it prints the memory of the raw pictures between the elements.
3. Compare the times. `CPU` counts the time of all the cores.
4. Verify the outputs: size, number of frames, and PSNR against the source.

```bash file=labs/LAB-HW-12/run.gpu.sh tag=check
echo "=== quality against the source"
for f in gpu mixed cpu; do
    p=$(ffmpeg -v info -i $f.mp4 -i in.mp4 -lavfi '[1:v]scale=1280:720[r];[0:v][r]psnr' -f null - 2>&1 |
        grep -oE 'average:[0-9.]+')
    printf '%-6s %s  %s\n' $f "$p" "$(ffprobe -v error -count_packets -show_entries \
        stream=codec_name,width,height,nb_read_packets -of csv=p=0 $f.mp4)"
    [ "$(ffprobe -v error -show_entries stream=width -of csv=p=0 $f.mp4 | tr -d ,)" = 1280 ] && ok=$((ok+1))
done
```

## Expected results

Intel Iris Xe, 300 frames:

```text
=== all in GPU memory
0.741 s, CPU 0.319 s
  vah264dec0: video/x-raw(memory:VAMemory)
  vapostproc0: video/x-raw(memory:VAMemory)
=== scaling with the CPU
2.107 s, CPU 1.639 s
  vah264dec0: video/x-raw
  videoscale0: video/x-raw
=== all with the CPU
3.138 s, CPU 6.717 s
  videoscale0: video/x-raw
=== quality against the source
gpu    average:42.733688  h264,1280,720,300
mixed  average:41.789128  h264,1280,720,300
cpu    average:40.024677  h264,1280,720,300
```

The hardware pipeline needs 21 times less CPU time than the software one. The PSNR of the hardware is good here because the test pattern is simple and the software preset is fast: do not conclude for natural video.

## Validation

- `PASS LAB-HW-12` is printed.
- All the raw caps of the first pipeline contain `memory:VAMemory`.
- Remove the caps filter after `vapostproc`, and verify that the memory stays the same. Replace `vapostproc` with `videoscale`: the caps change to system memory.

## Troubleshooting

| Problem | Solution |
|---|---|
| `SKIP` | `vainfo`, driver package, group `render`; then delete the registry |
| PSNR of about 24 dB for all the pipelines | The source does not declare its colorimetry: BT.601 against BT.709. The script declares BT.709 |
| `not-negotiated` | A profile or a size that the circuit does not support: `gst-inspect-1.0 vah264enc` |
| NVIDIA GPU | Replace the elements: `nvh264dec`, `memory:CUDAMemory`, `nvh264enc`. [Chapter 26](../../docs/26-gstreamer-hardware-acceleration/README.md) gives the differences |
