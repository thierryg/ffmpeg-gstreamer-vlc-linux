# LAB-DBG-02: Debug the Negotiation of Caps

## Objective

Recognize three kinds of negotiation problems: refused at construction, refused at run time, and accepted with an unwanted format. Find the pad and the field that cause each one.

## Prerequisites

GStreamer with the plug-ins base, good, ugly, and libav. No device is necessary.

```bash
tests/run.sh labs/LAB-DBG-02/run.sh
```

## Source code

The three cases and the repair are in `run.sh`. The second one, the most frequent in reality, appears only when the file is read:

```bash file=labs/LAB-DBG-02/run.sh tag=runtime
case_ "2. compatible templates, impossible caps: refused at run time"
gst-launch-1.0 -q videotestsrc num-buffers=30 ! video/x-raw,format=I420 ! x264enc ! h264parse \
    ! matroskamux ! filesink location=in.mkv
GST_DEBUG=GST_CAPS:4,GST_PADS:4,basetransform:4,parsebin:2,decodebin3:4 GST_DEBUG_FILE=2.log \
    gst-launch-1.0 -v filesrc location=in.mkv ! decodebin3 ! video/x-raw,format=RGB ! fakesink \
    > 2.out 2>&1 || n=$((n+1))
grep -E '^(ERROR|WARNING|streaming stopped|Delayed)|reason' 2.out | cut -c1-160
echo "--- the last caps offered, and the pad link that failed"
grep -E 'src: caps = video/x-raw' 2.out | tail -1 | cut -c1-150
grep -m2 -iE 'link.*(failed|no common)|could not link' 2.log | cut -c1-190
case_ "3. the pipeline runs, but the format is not the one you think"
gst-launch-1.0 -v videotestsrc num-buffers=5 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/'
gst-launch-1.0 -v videotestsrc num-buffers=5 ! video/x-raw,format=I420 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/' && n=$((n+1))
case_ "repair of case 2: an element that converts"
gst-launch-1.0 -q videotestsrc num-buffers=5 ! video/x-raw,format=NV12,width=640 ! videoconvert \
    ! video/x-raw,format=RGB ! fakesink && echo "runs" && n=$((n+1))
```

## Procedure

1. Run the first case. The message comes before the start: the **templates** have nothing in common. Compare them with `gst-inspect-1.0`.
2. Run the second case. The message is `reason not-negotiated (-4)`. Read the last caps printed by `-v`: they were accepted by all the elements before the failure. The next element is the one that refuses.
3. Compare each field: media type, memory feature, format, size, frame rate, `stream-format`, `alignment`, `profile`.
4. Run the third case. There is no error. Look at the profile after `x264enc`:

```bash file=labs/LAB-DBG-02/run.sh tag=profile
case_ "3. the pipeline runs, but the format is not the one you think"
gst-launch-1.0 -v videotestsrc num-buffers=5 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/'
gst-launch-1.0 -v videotestsrc num-buffers=5 ! video/x-raw,format=I420 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/' && n=$((n+1))
case_ "repair of case 2: an element that converts"
gst-launch-1.0 -q videotestsrc num-buffers=5 ! video/x-raw,format=NV12,width=640 ! videoconvert \
    ! video/x-raw,format=RGB ! fakesink && echo "runs" && n=$((n+1))
```

5. Repair the second case with an element that converts:

```bash file=labs/LAB-DBG-02/run.sh tag=repair
case_ "repair of case 2: an element that converts"
gst-launch-1.0 -q videotestsrc num-buffers=5 ! video/x-raw,format=NV12,width=640 ! videoconvert \
    ! video/x-raw,format=RGB ! fakesink && echo "runs" && n=$((n+1))
```

## Expected results

```text
=== 1. incompatible templates: refused before the start
WARNING: erroneous pipeline: could not link videotestsrc0 to audioconvert0
=== 2. compatible templates, impossible caps: refused at run time
ERROR: from element .../GstDecodebin3:decodebin3-0/GstMultiQueue:multiqueue0: Internal data stream error.
streaming stopped, reason not-negotiated (-4)
--- the last caps offered, and the pad link that failed
.../avdec_h264:avdec_h264-0.GstPad:src: caps = video/x-raw, format=(string)I420, width=(int)320, ...
=== 3. the pipeline runs, but the format is not the one you think
x264enc0.GstPad:src: ... profile=(string)high-4:4:4
x264enc0.GstPad:src: ... profile=(string)high
```

## Validation

- The script prints `PASS LAB-DBG-02`.
- You can explain why the third case is the most dangerous: the file is valid, and most of the players cannot show it.

## Troubleshooting

| Symptom | Field to look at | Usual repair |
|---|---|---|
| Raw video refused | `format` | `videoconvert` |
| H.264 refused by a muxer or a decoder | `stream-format`, `alignment` | `h264parse` |
| Refused after a hardware decoder | `memory:...` | `vapostproc`, `cudadownload`, `gldownload` |
| Refused after a camera | `framerate`, `width` | The list of `gst-device-monitor-1.0` |
| Refused only in RTP | `payload`, `encoding-name`, `clock-rate` | Complete caps on `udpsrc` |
| Nothing visible | | `GST_DEBUG=GST_CAPS:5,GST_PADS:5,basetransform:5` |
