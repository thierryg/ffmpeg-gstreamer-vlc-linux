# LAB-DBG-01: Graphs of a GStreamer Pipeline

## Objective

Write the graph of a pipeline at each change of state, convert it to SVG, and find an error by comparing a good graph with a bad one.

## Prerequisites

GStreamer tools, the libav plug-ins, FFmpeg for the test file, and Graphviz. No device is necessary.

```bash
tests/run.sh labs/LAB-DBG-01/run.sh
```

## Source code

The good pipeline decodes a file into two branches:

```bash file=labs/LAB-DBG-01/run.sh tag=good
ffmpeg -v error -y -f lavfi -i testsrc2=size=640x360:rate=30 -f lavfi -i sine -t 2 \
       -c:v libx264 -pix_fmt yuv420p -c:a aac in.mp4
GST_DEBUG_DUMP_DOT_DIR=$O/good gst-launch-1.0 -q uridecodebin3 uri=file://$O/in.mp4 name=d \
    d. ! queue ! videoconvert ! fakesink   d. ! queue ! audioconvert ! fakesink
# the same pipeline, but the video branch asks for an impossible format
GST_DEBUG_DUMP_DOT_DIR=$O/bad gst-launch-1.0 -q uridecodebin3 uri=file://$O/in.mp4 name=d \
    d. ! queue ! video/x-raw,format=RGB ! fakesink \
    d. ! queue ! audioconvert ! fakesink > bad/log 2>&1 || true
for f in good/*.dot bad/*.dot; do
    dot -Tsvg "$f" -o "${f%.dot}.svg"
done
pads() {    # one line per element, and one line per set of caps
    grep -oE 'label="(Gst[A-Za-z0-9]+)\\n[a-z0-9_-]+' "$1" | sed 's/label="//; s/\\n/ /' | sort -u
    grep -oE '(video|audio)/x-raw[^"]*format: *[A-Z0-9_]+' "$1" | sed 's/\\l//g; s/  */ /g' | sort | uniq -c
}
```

The bad one asks for RGB pictures, but contains no converter:

```bash file=labs/LAB-DBG-01/run.sh tag=bad
# the same pipeline, but the video branch asks for an impossible format
GST_DEBUG_DUMP_DOT_DIR=$O/bad gst-launch-1.0 -q uridecodebin3 uri=file://$O/in.mp4 name=d \
    d. ! queue ! video/x-raw,format=RGB ! fakesink \
    d. ! queue ! audioconvert ! fakesink > bad/log 2>&1 || true
for f in good/*.dot bad/*.dot; do
    dot -Tsvg "$f" -o "${f%.dot}.svg"
done
pads() {    # one line per element, and one line per set of caps
    grep -oE 'label="(Gst[A-Za-z0-9]+)\\n[a-z0-9_-]+' "$1" | sed 's/label="//; s/\\n/ /' | sort -u
    grep -oE '(video|audio)/x-raw[^"]*format: *[A-Z0-9_]+' "$1" | sed 's/\\l//g; s/  */ /g' | sort | uniq -c
}
```

## Procedure

1. **Enable**: set `GST_DEBUG_DUMP_DOT_DIR` to a directory that exists. GStreamer does not create it.
2. **Run** the two pipelines.
3. **Convert** the files:

```bash file=labs/LAB-DBG-01/run.sh tag=convert
for f in good/*.dot bad/*.dot; do
    dot -Tsvg "$f" -o "${f%.dot}.svg"
done
pads() {    # one line per element, and one line per set of caps
    grep -oE 'label="(Gst[A-Za-z0-9]+)\\n[a-z0-9_-]+' "$1" | sed 's/label="//; s/\\n/ /' | sort -u
    grep -oE '(video|audio)/x-raw[^"]*format: *[A-Z0-9_]+' "$1" | sed 's/\\l//g; s/  */ /g' | sort | uniq -c
}
```

4. **Open** `PAUSED_PLAYING.svg` in a browser. Find the pads that `decodebin3` created (dashed borders for `sometimes` pads), the caps on the arrows, and the state `[>]` of each element.
5. **Compare** with the graph of the error. For large graphs, compare text:

```bash file=labs/LAB-DBG-01/run.sh tag=compare
pads() {    # one line per element, and one line per set of caps
    grep -oE 'label="(Gst[A-Za-z0-9]+)\\n[a-z0-9_-]+' "$1" | sed 's/label="//; s/\\n/ /' | sort -u
    grep -oE '(video|audio)/x-raw[^"]*format: *[A-Z0-9_]+' "$1" | sed 's/\\l//g; s/  */ /g' | sort | uniq -c
}
```

6. **Diagnose**: follow the caps from the source. The last arrow with caps is before the element that refuses.

## Expected results

```text
graphs of the good run:            graphs of the bad run:
gst-launch.NULL_READY.dot          gst-launch.NULL_READY.dot
gst-launch.READY_PAUSED.dot        gst-launch.error.dot
gst-launch.PAUSED_PLAYING.dot
error: ERROR: from element .../GstQTDemux:qtdemux0: Internal data stream error.
elements and formats, good (<) and bad (>):
> GstCapsFilter capsfilter1
< GstVideoConvert videoconvert0
<       5 video/x-raw format: I420
>       1 video/x-raw format: I420
```

The error message names the demultiplexer, which is innocent. The graph shows the truth: `I420` leaves the decoder, and stops before a filter that wants `RGB`. The bad run never reaches `PAUSED`: the preroll failed.

## Validation

- The script prints `PASS LAB-DBG-01`.
- You can say, from the SVG only, which element is missing.
- `dot` gives the readable layout. The script also runs `neato`, `fdp`, `sfdp`, `circo`, and `twopi`, so that you can compare.

## Troubleshooting

| Problem | Solution |
|---|---|
| No file | The directory does not exist, or the variable is not exported |
| No `PAUSED_PLAYING` file | The pipeline blocks in the preroll. Use the graph of the error, or `READY_PAUSED` |
| Your own program writes nothing | It must call `GST_DEBUG_BIN_TO_DOT_FILE()`; only `gst-launch-1.0` does it automatically |
| Very large picture | Generate the graph of one bin, or use `GST_DEBUG_GRAPH_SHOW_MEDIA_TYPE` |
