# Pipeline Visualization

A graph shows in one second what a page of log hides: a missing link, a conversion that nobody asked for, a queue in the wrong place. This chapter produces the graphs of GStreamer, FFmpeg, PipeWire, and the Media Controller, and one tool that draws them all.

## What to draw, with what

```mermaid
---
title: From the raw description to the picture
---
flowchart LR
  G["GStreamer: DOT files"]:::user --> V["mmviz.py"]:::good
  F["FFmpeg: JSON graph"]:::user --> V
  P["PipeWire: pw-dump"]:::user --> V
  M["media-ctl --print-dot"]:::kernel --> V
  H["mmdiag report, sysfs"]:::hw --> V
  N["text: from -> to"]:::net --> V
  V --> D["DOT"]:::sec --> E["Graphviz"]:::sec --> S["SVG and PNG"]:::good
  V --> R["raw input, kept"]:::sec
```

| Source | Raw format | Contains | Ready-made graphical tool |
|---|---|---|---|
| GStreamer | DOT | elements, pads, negotiated caps, properties, states | `gst-dots-viewer` (recent versions), `xdot` |
| FFmpeg 8 and later | JSON, XML, Mermaid, HTML | filters, formats, encoders, decoders | the HTML page itself |
| FFmpeg 7 and older | `graph2dot`, in the source tree of FFmpeg | one filter graph, without encoders | none |
| VLC | none | read the log `-vv`, lines "using ... module" | none |
| PipeWire | JSON | nodes, ports, links, properties | `qpwgraph`, Helvum |
| Media Controller | DOT, text | entities, pads, links | none |
| DRM | text | connectors, CRTC, planes | `drm_info`, compositor overlays |

Keep the raw file beside the picture. The picture is for people; two raw files can be compared by a program, months later.

## GStreamer

### The seven steps

1. Create a directory: `mkdir -p dots`.
2. Export the variable *before* the program starts: `GST_DEBUG_DUMP_DOT_DIR=$PWD/dots`.
3. Run the pipeline until the state that interests you.
4. List the files. The name gives the time and the transition.
5. Choose the graph: `PAUSED_PLAYING` for a pipeline that works, `READY_PAUSED` for a negotiation, the `error` file after a failure.
6. Convert: `dot -Tsvg FILE.dot -o FILE.svg`.
7. Read the caps on the links from the source to the sink.

```bash
mkdir -p dots
GST_DEBUG_DUMP_DOT_DIR=$PWD/dots gst-launch-1.0 -q videotestsrc num-buffers=5 \
    ! video/x-raw,width=320,height=240 ! x264enc ! fakesink
ls dots
dot -Tsvg dots/*PAUSED_PLAYING.dot -o pipeline.svg
```

```text
0.00.01.189799239-gst-launch.NULL_READY.dot
0.00.01.542383607-gst-launch.READY_PAUSED.dot
0.00.01.543297923-gst-launch.PAUSED_PLAYING.dot
0.00.01.546165766-gst-launch.PLAYING_PAUSED.dot
0.00.01.549695956-gst-launch.PAUSED_READY.dot
```

`gst-launch-1.0` writes these files alone. Your application must call `GST_DEBUG_BIN_TO_DOT_FILE()`, and the variable must be set, otherwise the call does nothing. Call it in the handler of the `ERROR` message: this is the graph that you will need.

![Real graph of the pipeline in the state PLAYING, drawn from top to bottom](../img/obs-gst-graph.svg)

The files are drawn from left to right. For a page, replace the direction before the conversion: `sed -i "s/rankdir=LR/rankdir=TB/" FILE.dot`.

### Reading the graph

| Element of the picture | Meaning |
|---|---|
| Red box, green box, blue box | source, filter, sink |
| `[>]`, `[=]`, `[-]`, `[0]` | PLAYING, PAUSED, READY, NULL |
| `[T]` on a source pad | a thread starts here |
| Text on the link | negotiated caps; `ANY` or a long list means "not negotiated yet" |
| Dashed frame | ghost pad of a bin |
| `(memory:DMABuf)`, `(memory:VAMemory)` in the caps | no copy to system memory on this link |

The graph above contains a real surprise. The command did not specify a pixel format. `videotestsrc` offers everything, `x264enc` accepts everything, and they agree on `Y444_10LE`: the profile is `high-4:4:4`, which no phone and no browser decodes in hardware. The program reports no error. The correction is a caps filter: `video/x-raw,format=I420`.

```mermaid
---
title: What to search in a GStreamer graph
---
flowchart TB
  A{"Is an element absent?"} -->|yes| A1["pad never added: demuxer, decodebin"]:::bad
  A -->|no| B{"Are all the links labeled with fixed caps?"}
  B -->|no| B1["negotiation stopped at this link"]:::bad
  B -->|yes| C{"videoconvert between two hardware elements?"}
  C -->|yes| C1["hidden copy and CPU load"]:::bad
  C -->|no| D{"A queue after each tee branch?"}
  D -->|no| D1["risk of deadlock"]:::bad
  D -->|yes| E["look at the states and at the properties"]:::good
```

A large pipeline gives an unreadable picture. Reduce the details with the flags of the function: `GST_DEBUG_GRAPH_SHOW_MEDIA_TYPE` for the names only, `SHOW_CAPS_DETAILS`, `SHOW_NON_DEFAULT_PARAMS`, `SHOW_STATES`.

## FFmpeg

FFmpeg 8 and later describe the complete graph, with the format that was really negotiated on each link:

```bash
ffmpeg -i in.mp4 -i logo.png -filter_complex "[1]scale=320:-1[l];[0][l]overlay" \
    -print_graphs_file graph.json -print_graphs_format json out.mp4
python3 tools/pipeline-visualizer/mmviz.py ffmpeg -o out graph.json
```

![Graph of an overlay with audio, drawn from the JSON output of FFmpeg 9.1](../img/obs-ffmpeg-graph.svg)

The red boxes are filters that FFmpeg inserted. In the video, `scale` converts `rgb24` to `yuva420p`: the second input was RGB. In the audio, the `aresample` before `volume` changes the sample format. An inserted filter costs CPU time and can reduce the precision; LAB-DBG-03 has an example.

| Format | Use |
|---|---|
| `json`, `xml` | programs |
| `csv`, `flat`, `ini`, `compact`, `default` | shell scripts, `grep` |
| `mermaid` | a Markdown document |
| `mermaidhtml` | a page for a browser; loads Mermaid from the Internet |

With FFmpeg 7, the option does not exist. Use `-v verbose` and search the lines `auto-inserting` and `w:... h:... pixfmt:...`. The JSON structure of version 9 is not documented as stable: check the program after an upgrade.

The conversion is short, because the JSON already contains the links:

```python file=tools/pipeline-visualizer/mmviz.py tag=ffmpeg
def ffmpeg_dot(g):
    """FFmpeg JSON graph: filters are nodes, negotiated formats are edge labels."""
    out = [HEAD.format(dir="LR")]
    node = lambda name: re.sub(r"^G\d+_", "", name)  # the graph prefix is not on every end
    for gr in g["graphs"]:
        for f in gr["filters"]:
            i = node((f.get("filter_outputs") or f.get("filter_inputs"))[0]["filter_id"])
            name = f["filter_name"]
            auto = "auto_" in i
            c = (
                "src"
                if "buffer" == name.lstrip("a")
                else (
                    "sink"
                    if "buffersink" in name
                    else (
                        "gpu"
                        if any(x in name for x in ("vaapi", "cuda", "vulkan", "qsv", "hw"))
                        else "bad" if auto else "filter"
                    )
                )
            )
            label = name + ("\ninserted automatically" if auto else "")
            out.append(f'{q(i)} [label={q(label)}, fillcolor="{COLORS[c]}"];')
            for o in f.get("filter_outputs") or []:
                if o.get("media_type") == "video":
                    t = f"{o.get('format')}\n{o.get('width')}x{o.get('height')}"
                else:
                    rate = str(o.get("time_base") or o.get("sample_rate")).split("/")[-1]
                    t = f"{rate} Hz\n{o.get('channel_layout', '')}"
                out.append(f"{q(i)} -> {q(node(o['dest_filter_id']))} [label={q(t)}];")
    return "\n".join(dict.fromkeys(out)) + "\n}\n"
```

## Media Controller

```bash
media-ctl -d /dev/media0 --print-dot > camera.dot
dot -Tsvg camera.dot -o camera.svg
python3 tools/pipeline-visualizer/mmviz.py media -o out /dev/media0      # the same, in one step
```

![Topology of the virtual camera vimc](../img/obs-vimc-topology.svg)

| In the picture | Meaning |
|---|---|
| Rounded box | sub-device: sensor, debayer, scaler, bridge |
| Rectangular box | video node, where a program reads |
| Bold arrow | link enabled and immutable |
| Normal arrow | link enabled; it can be changed |
| Dashed arrow | link possible, not enabled |

*Reading.* `/dev/video2` gives pictures only if a continuous path of solid arrows reaches it. Here the path starts at Sensor A. To use Sensor B, disable the first link and enable the second. The graph has no format: check that both ends of a link agree with `media-ctl -p`. If they do not, `VIDIOC_STREAMON` returns `EPIPE`.

## PipeWire

`pw-dump` prints all the objects as JSON. A link is an object that names two nodes and two ports.

```mermaid
---
title: PipeWire objects used to draw the graph
---
classDiagram
  class Node {
    id
    node.name
    media.class
    state
  }
  class Port {
    id
    node.id
    audio.channel
    direction
  }
  class Link {
    output-node-id
    output-port-id
    input-node-id
    input-port-id
    state
  }
  Node "1" --> "many" Port
  Link --> Port : output
  Link --> Port : input
```

```python file=tools/pipeline-visualizer/mmviz.py tag=pipewire
def pipewire_model(objs):
    """Nodes, ports and links of a pw-dump, links keyed by (output node, input node)."""
    nodes, ports, links = {}, {}, {}
    for o in objs:
        info = o.get("info") or {}
        p = info.get("props") or {}
        kind = o.get("type", "").rsplit(":", 1)[-1]
        if kind == "Node":
            nodes[o["id"]] = {
                "name": p.get("node.name", "?"),
                "class": p.get("media.class", ""),
                "state": info.get("state", ""),
                "driver": p.get("node.driver") is True,
                "desc": p.get("node.nick")
                or p.get("node.description")
                or p.get("node.name", "?"),
            }
        elif kind == "Port":
            ports[o["id"]] = p.get("audio.channel") or p.get("port.name", "")
        elif kind == "Link":
            k = (info["output-node-id"], info["input-node-id"])
            links.setdefault(k, []).append(
                (info["output-port-id"], info["input-port-id"], info.get("state"))
            )
    return nodes, ports, links


def pipewire_dot(objs, before=None):
    nodes, ports, links = pipewire_model(objs)
    old, _, olinks = pipewire_model(before) if before is not None else (nodes, ports, links)
    out = [HEAD.format(dir="LR")]
    used = {i for k in {**olinks, **links} for i in k}
    for i in sorted({**old, **nodes}):
        if i not in used and "Driver" in (nodes.get(i) or old[i])["name"]:
            continue  # idle Dummy-Driver and Freewheel-Driver
        n = nodes.get(i) or old[i]
        c = (
            "sink"
            if "Sink" in n["class"]
            else (
                "src"
                if "Source" in n["class"]
                else "stream" if n["class"].startswith("Stream") else "hw"
            )
        )
        edge = (
            ""
            if i in nodes and i in old
            else (
                ', penwidth=2.5, color="#2c8a4f"'
                if i in nodes
                else ', penwidth=2.5, color="#c0392b", style="dashed,rounded"'
            )
        )
        label = f"{n['desc'][:34]}\n{n['class'] or 'driver'}, {n['state']}, id {i}"
        out.append(f'n{i} [label={q(label)}, fillcolor="{COLORS[c]}"{edge}];')
    for k in sorted({**olinks, **links}):
        ps = links.get(k) or olinks[k]
        names = ", ".join(sorted(f"{ports.get(x, x)}" for x, _, _ in ps))
        col = (
            ""
            if k in links and k in olinks
            else (
                ', color="#2c8a4f", penwidth=2'
                if k in links
                else ', color="#c0392b", style=dashed'
            )
        )
        out.append(f"n{k[0]} -> n{k[1]} [label={q(names)}{col}];")
    return "\n".join(out) + "\n}\n"
```

The most useful picture is often a *difference*. Save a dump before and during the problem:

```bash
pw-dump > before.json
# start the application
pw-dump > after.json
python3 tools/pipeline-visualizer/mmviz.py diff -o out before.json after.json
```

![Difference of two dumps: a player and a recorder were added](../img/obs-pipewire-diff.svg)

Green means added, dashed red removed. If the recorder is green but no link reaches it, the session manager did not find a source for it: look at `wpctl status` and at the property `target.object`.

`pw-dump` contains the names of the applications, of the devices, and sometimes of the documents that are played. Read it before you send it.

## Hardware and network

`mmviz.py hardware` draws the path from the device to the driver and to the node, from sysfs or from a report of `mmdiag`. A device without an arrow has no driver.

![Audio and video hardware of the test laptop](../img/obs-hardware-graph.svg)

*Reading.* The webcam C920 gives two drivers, `snd-usb-audio` and `uvcvideo`, thus one sound card and two video nodes. Both share the 480 Mbit/s of one USB port.

A network path has no universal description. A text file is enough:

```text
camera -> encoder -> MediaMTX : SRT 6 Mbit/s
MediaMTX -> browser : WebRTC
MediaMTX -> CDN : HLS
```

```bash
python3 tools/pipeline-visualizer/mmviz.py network -o out path.txt
```

Write the measured rate and delay on each hop. The picture then becomes the latency budget of [chapter 41](../41-low-latency-streaming/README.md).

## Graphviz layouts

| Engine | Principle | Good for |
|---|---|---|
| `dot` | layers, in the direction of the arrows | pipelines: the default choice |
| `neato` | springs | small graphs without direction |
| `fdp` | springs, with groups | nodes in clusters |
| `sfdp` | multiscale version of `fdp` | more than 1000 nodes |
| `circo` | circles | rings, cyclic structures |
| `twopi` | concentric circles around a root | star networks: one server, many clients |

| Need | Option |
|---|---|
| Left to right | `-Grankdir=LR` |
| Sharp PNG | `-Gdpi=150` |
| Very wide graph | SVG, and zoom in a browser; or `unflatten -l 3` |
| Same page as text | `-Tpdf` |
| Interactive | `xdot FILE.dot` |

SVG remains sharp, contains searchable text, and weighs 15 KiB for the pictures of this chapter. PNG is for the tools that do not accept SVG.

## Mermaid

Mermaid is a text format that GitHub, GitLab, and many wikis draw. The diagrams of this book are written in it. It is good for a *designed* diagram, and less good for a dump of a hundred nodes: it has fewer controls of the layout, and its parser rejects many characters. Put the labels in quotes.

```text
flowchart LR
  A["v4l2src: YUY2 1280x720"] --> B["videoconvert"] --> C["vah264enc"]
```

| Criterion | Graphviz | Mermaid |
|---|---|---|
| Source | DOT | text in Markdown |
| Large graphs | yes | difficult |
| Rendering | command line, library | JavaScript, in the browser |
| Sequence, state, Gantt | no | yes |
| In a merge request | picture | text, drawn by the site |

## The visualizer

`tools/pipeline-visualizer/mmviz.py` has seven kinds of input and writes four files for each graph: the raw data, DOT, SVG, and PNG.

| Command | Input |
|---|---|
| `mmviz.py gst -o DIR FILE.dot...` | DOT files |
| `mmviz.py gst -o DIR --launch "PIPELINE"` | runs the pipeline and draws the five transitions |
| `mmviz.py ffmpeg -o DIR graph.json` | `-print_graphs_format json` |
| `mmviz.py pipewire -o DIR [dump.json]` | `pw-dump` |
| `mmviz.py diff -o DIR a.json b.json` | two dumps |
| `mmviz.py media -o DIR /dev/mediaN` | Media Controller |
| `mmviz.py hardware -o DIR [report.json]` | sysfs or report |
| `mmviz.py network -o DIR path.txt` | text |

```python file=tools/pipeline-visualizer/mmviz.py tag=save
def save(outdir, name, dot, raw, ext, engine="dot"):
    """Write NAME.<raw ext> (the original data), NAME.dot, NAME.svg and NAME.png."""
    outdir.mkdir(parents=True, exist_ok=True)
    base = outdir / name
    if ext != "dot":
        base.with_name(name + "." + ext).write_text(raw, encoding="utf-8")
    base.with_name(name + ".dot").write_text(dot, encoding="utf-8")
    for fmt in ("svg", "png"):
        opt = ["-Gdpi=110"] if fmt == "png" else []
        p = subprocess.run(
            [engine, f"-T{fmt}", *opt, "-o", f"{base}.{fmt}"],
            input=dot,
            text=True,
            capture_output=True,
            timeout=120,
        )
        if p.returncode:
            sys.exit(f"mmviz: {engine} failed: {p.stderr.strip()[:300]}")
    print(f"{base}.svg")
```

The names of the nodes come from devices and applications. The function `q()` of the program escapes them: without it, a device named `a"]; x -> y` would change the graph. The programs are started with a list of arguments, never through a shell.

## Tests

`tests/tools-viz.sh` creates ten graphs in the container (GStreamer, FFmpeg, PipeWire, difference, network, hardware) and counts them. `tests/tools-media.vm.sh` draws the topology of vimc in the virtual machine. `gst-dots-viewer`, `qpwgraph`, and Helvum were not run.

- LAB-DBG-01 and 02: GStreamer graphs. LAB-DBG-03: FFmpeg graphs. LAB-DBG-04: PipeWire graphs.

## Summary

- Export `GST_DEBUG_DUMP_DOT_DIR` before the start, and dump the graph in the error handler.
- Read the caps on the links: format, memory type, frame rate. A graph can work and still be wrong.
- FFmpeg 8 and later show the filters that were inserted automatically.
- A Media Controller path must be solid from the sensor to the video node.
- Two PipeWire dumps and a difference show what an application changed.
- `dot` for pipelines, SVG for the result, and the raw file kept beside it.
