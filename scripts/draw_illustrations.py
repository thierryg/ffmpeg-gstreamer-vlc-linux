#!/usr/bin/env python3
"""Generate the hand-laid-out SVG illustrations in docs/img.

The SVG files are committed; run this only after changing a drawing.
"""
import html
import math
from pathlib import Path

IMG = Path(__file__).resolve().parent.parent / "docs" / "img"

F='font-family="Liberation Sans, Arimo, Arial, sans-serif"'
class S:
    def __init__(s,w,h): s.w,s.h,s.o=w,h,[]
    def r(s,x,y,w,h,f="#eef3f8",k="#5d7a96",rx=2,sw=1,d=""): s.o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{f}" stroke="{k}" stroke-width="{sw}"'+(f' stroke-dasharray="{d}"' if d else '')+'/>')
    def t(s,x,y,v,z=9,a="middle",c="#1b2733",b=0,mono=0):
        f='font-family="DejaVu Sans Mono, monospace"' if mono else F
        s.o.append(f'<text x="{x}" y="{y}" {f} font-size="{z}" text-anchor="{a}" fill="{c}"'+(' font-weight="bold"' if b else '')+f'>{html.escape(v)}</text>')
    def l(s,x1,y1,x2,y2,c="#44576a",w=1,d="",arrow=0):
        import math
        s.o.append(f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{c}" stroke-width="{w}"'+(f' stroke-dasharray="{d}"' if d else '')+'/>')
        if arrow:
            a=math.atan2(y2-y1,x2-x1);p=[(x2+1*math.cos(a),y2+1*math.sin(a))]+[(x2-7*math.cos(a+e),y2-7*math.sin(a+e)) for e in(.42,-.42)]
            s.o.append('<polygon points="'+' '.join(f'{x:.1f},{y:.1f}' for x,y in p)+f'" fill="{c}"/>')
    def save(s,n): (IMG / n).write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="{s.w}pt" height="{s.h}pt" viewBox="0 0 {s.w} {s.h}">\n'+'\n'.join(s.o)+'\n</svg>\n')
C=dict(user=("#fdf1dc","#c58a1e"),k=("#e3eefb","#2f6db3"),hw=("#e8e9ec","#5e6673"),g=("#e2f4e8","#2c8a4f"),b=("#fce6e4","#c0392b"),s=("#efe6fa","#7447b0"),n=("#dff3f4","#1c8088"))


def poly(s, pts, c, w=1.4, fill="none", op=1):
    s.o.append('<polyline points="' + " ".join(f"{x:.1f},{y:.1f}" for x, y in pts)
               + f'" fill="{fill}" stroke="{c}" stroke-width="{w}" opacity="{op}"/>')


def circ(s, x, y, r, f, k="#44576a", w=1):
    s.o.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{f}" stroke="{k}" stroke-width="{w}"/>')



# cover: the path of a frame through the stack
s = S(595, 842)
s.o.append('<rect width="595" height="842" fill="#12344f"/>')
for i in range(15):                       # film strip
    s.r(-10 + i * 42, 332, 30, 20, "#1c4a6b", "#2f6d94", 2)
for a, f, c, w in ((24, 1.6, "#7fd0d6", 1.6), (15, 3.1, "#c58a1e", 1.1), (8, 6.3, "#b58be8", .9)):
    poly(s, [(x, 385 + a * math.sin(x / 595 * math.pi * 2 * f) * math.sin(x / 595 * math.pi)) for x in range(0, 596, 3)], c, w, op=.85)
LAY = [("Applications", "players, servers, conferencing", "#c58a1e"), ("Frameworks", "GStreamer, FFmpeg, VLC", "#b5533c"),
       ("Media services", "PipeWire, libcamera", "#7447b0"), ("Driver APIs", "VA-API, NVENC, V4L2 M2M, Vulkan", "#2f6db3"),
       ("Kernel", "ALSA, V4L2, DRM, DMA-BUF", "#1c8088"), ("Hardware", "camera, GPU, codec engine, DAC", "#5e6673")]
for i, (n, d, c) in reversed(list(enumerate(LAY))):
    y = 468 + i * 48
    s.o.append(f'<polygon points="62,{y} 312,{y} 392,{y-32} 142,{y-32}" fill="{c}" fill-opacity=".94" stroke="white" stroke-opacity=".55" stroke-width=".8"/>'
               f'<polygon points="62,{y} 312,{y} 312,{y+7} 62,{y+7}" fill="{c}" fill-opacity=".6"/>'
               f'<polygon points="312,{y} 392,{y-32} 392,{y-25} 312,{y+7}" fill="{c}" fill-opacity=".45"/>')
    s.t(227, y - 11, n, 13, c="white", b=1)
    s.l(362, y - 15, 408, y - 15, "#7fd0d6", .8)
    s.t(413, y - 11.5, d, 9, "start", "#cfe3ec")
s.save("cover.svg")


def box(s, x, y, w, h, title, sub="", c="user", z=9):
    f, k = C[c]
    s.r(x, y, w, h, f, k, 3)
    s.t(x + w / 2, y + h / 2 + (3 if not sub else -1), title, z, b=1)
    if sub:
        s.t(x + w / 2, y + h / 2 + 10, sub, 7, c="#5b6b7a")


# chroma subsampling
s = S(482, 178)
for k, (name, note, sites) in enumerate((
        ("4:4:4", "24 bits per pixel", {(x, y) for x in range(4) for y in range(4)}),
        ("4:2:2", "16 bits per pixel", {(x, y) for x in (0, 2) for y in range(4)}),
        ("4:2:0", "12 bits per pixel", {(x, y) for x in (0, 2) for y in (0, 2)}))):
    ox = 20 + k * 160
    for y in range(4):
        for x in range(4):
            s.r(ox + x * 30, 10 + y * 30, 30, 30, "#f7f9fb", "#b8c6d2", 0, .7)
            circ(s, ox + x * 30 + 15, 10 + y * 30 + 15, 4, "#44576a")
    for x, y in sites:
        dy = 15 if name == "4:2:0" else 0
        circ(s, ox + x * 30 + 15, 10 + y * 30 + 15 + dy, 8.5, "none", "#c0392b", 1.8)
    s.t(ox + 60, 147, name, 11, b=1)
    s.t(ox + 60, 159, note + ", 8-bit samples", 7.5, c="#5b6b7a")
circ(s, 130, 170, 3.5, "#44576a"); s.t(138, 173, "luma sample (Y)", 7.5, "start")
circ(s, 250, 170, 4.5, "none", "#c0392b", 1.6); s.t(259, 173, "chroma pair (Cb, Cr)", 7.5, "start")
s.save("chroma-subsampling.svg")

# GOP: decode order and presentation order
s = S(482, 190)
order = [("I", 0, 0), ("B", 1, 2), ("B", 2, 3), ("P", 3, 1), ("B", 4, 5), ("B", 5, 6), ("P", 6, 4), ("I", 7, 7)]
col = {"I": C["b"], "P": C["k"], "B": C["g"]}
X = lambda i: 92 + i * 48
s.t(0, 52, "Presentation", 8.5, "start", b=1); s.t(0, 62, "order (PTS)", 7.5, "start", c="#5b6b7a")
s.t(0, 147, "Decoding", 8.5, "start", b=1); s.t(0, 157, "order (DTS)", 7.5, "start", c="#5b6b7a")
for t, p, d in order:
    f, k = col[t]
    s.r(X(p), 36, 36, 30, f, k, 3); s.t(X(p) + 18, 55, f"{t}{p}", 10, b=1)
    s.r(X(d), 130, 36, 30, f, k, 3); s.t(X(d) + 18, 149, f"{t}{p}", 10, b=1)
    s.l(X(p) + 18, 67, X(d) + 18, 128, k, .9, arrow=1)
s.t(X(0) + 18, 28, "random access point", 7, c="#c0392b"); s.t(X(7) + 18, 28, "next GOP", 7, c="#c0392b")
s.t(260, 180, "I: intra only     P: predicted from the past     B: predicted from both directions, decoded after its references", 7.5, c="#5b6b7a")
s.save("gop.svg")

# frame memory layout: stride and planes
s = S(482, 214)
s.r(40, 20, 260, 90, *C["k"], 0); s.r(300, 20, 44, 90, "#e8e9ec", "#5e6673", 0, d="3 2")
s.t(170, 62, "Plane 0: Y", 11, b=1); s.t(170, 75, "height rows", 7.5, c="#5b6b7a"); s.t(322, 67, "padding", 7.5, c="#5b6b7a")
s.r(40, 122, 260, 45, *C["s"], 0); s.r(300, 122, 44, 45, "#e8e9ec", "#5e6673", 0, d="3 2")
s.t(170, 143, "Plane 1: interleaved Cb Cr", 11, b=1); s.t(170, 156, "height / 2 rows", 7.5, c="#5b6b7a")
s.l(42, 12, 298, 12, "#2f6db3", 1, arrow=1); s.t(170, 9, "visible width in bytes", 7.5, c="#2f6db3")
s.l(42, 178, 342, 178, "#c0392b", 1, arrow=1); s.t(192, 190, "stride (linesize, bytesperline, pitch): the distance between two rows", 7.8, c="#c0392b")
for y, a, b in ((26, "data[0]", "offset 0"), (128, "data[1]", "offset = stride x rows")):
    s.l(400, y, 348, y, arrow=1); s.t(404, y + 3, a, 8, "start", mono=1); s.t(404, y + 13, b, 6.4, "start", c="#5b6b7a")
s.t(192, 206, "NV12 in memory. Never compute a plane address from the width: use the stride and the offset given by the API.", 7.5, c="#5b6b7a")
s.save("frame-memory.svg")

# element anatomy
s = S(482, 150)
for x, n, pads in ((10, "filesrc", "o"), (130, "qtdemux", "io2"), (270, "avdec_h264", "io"), (394, "videosink", "i")):
    h = 60
    s.r(x, 40, 80, h, *C["user"], 4); s.t(x + 40, 58, n, 8.5, b=1)
for a, b, ya, yb, col_ in ((90, 130, 78, 78, "#2f6db3"), (210, 270, 70, 78, "#2f6db3"), (350, 394, 78, 78, "#2f6db3")):
    s.r(a - 7, ya - 5, 9, 10, "#2f6db3", "#12344f", 1); s.r(b - 2, yb - 5, 9, 10, "#1c8088", "#12344f", 1)
    s.l(a + 3, ya, b - 4, yb, "#44576a", 1.4, arrow=1)
s.r(203, 85, 9, 10, "#fce6e4", "#c0392b", 1); s.t(208, 108, "sometimes pad", 7, c="#c0392b")
s.l(60, 24, 420, 24, "#2c8a4f", 1.1, arrow=1); s.t(240, 19, "downstream: buffers, CAPS, SEGMENT, EOS", 7.5, c="#2c8a4f")
s.l(420, 124, 60, 124, "#7447b0", 1.1, arrow=1); s.t(240, 136, "upstream: SEEK, QOS, RECONFIGURE events; ALLOCATION, LATENCY, CAPS queries", 7.5, c="#7447b0")
s.save("gst-elements.svg")

# copies: four ways to move a frame from camera to encoder
s = S(482, 262)
rows = [("Copy-based", ["camera DMA", "kernel buffer", "copy", "app memory", "copy", "driver surface", "encoder"], 2),
        ("mmap", ["camera DMA", "mapped buffer", "convert", "app memory", "upload", "driver surface", "encoder"], 2),
        ("GPU processing", ["camera DMA", "import", "GPU texture", "shader", "GPU surface", "", "encoder"], 0),
        ("Zero-copy DMA-BUF", ["camera DMA", "DMA-BUF", "", "same memory", "", "import", "encoder"], 0)]
for r_, (n, st, cp) in enumerate(rows):
    y = 14 + r_ * 62
    s.t(0, y + 4, n, 9, "start", b=1); s.t(482, y + 4, f"{cp} CPU passes over the pixels" if cp else "0 CPU passes over the pixels", 7.5, "end", c="#c0392b" if cp else "#2c8a4f")
    px = None
    for i, x in enumerate(st):
        if not x:
            continue
        bx = i * 69
        cc = "b" if x in ("copy", "convert", "upload") else "hw" if i in (0, 6) else "s" if r_ == 2 and i in (2, 3, 4) else "g" if r_ == 3 else "k"
        f, k = C[cc]
        s.r(bx, y + 11, 60, 26, f, k, 3); s.t(bx + 30, y + 27, x, 7.4)
        if px is not None:
            s.l(px, y + 24, bx - 1, y + 24, arrow=1)
        px = bx + 60
s.t(241, 258, "Red boxes read or write each pixel with the CPU. At 3840 x 2160, 60 frames/s, NV12, one pass moves 0.75 GB/s.", 7.5, c="#5b6b7a")
s.save("copies.svg")

# glass to glass latency
s = S(482, 118)
parts = [("exposure", 16.7, "hw"), ("readout, USB", 20, "hw"), ("queue", 16.7, "b"), ("encode", 8, "k"), ("network", 15, "n"), ("jitter buffer", 40, "b"), ("decode", 6, "k"), ("compositor, scan-out", 25, "s")]
tot = sum(p[1] for p in parts); x = 0
for i, (n, v, c) in enumerate(parts):
    w = v / tot * 480; f, k = C[c]
    s.r(x + 1, 40, w - 1, 30, f, k, 1); s.t(x + w / 2, 59, f"{v:g}", 8, b=1)
    ly = 30 if i % 2 == 0 else 82
    s.l(x + w / 2, 39 if i % 2 == 0 else 71, x + w / 2, ly + (2 if i % 2 == 0 else -4), "#9fb0c0", .7)
    s.t(max(24, min(440, x + w / 2)), ly - 1 if i % 2 == 0 else ly + 4, n, 7.6)
    x += w
s.t(241, 104, f"Example of a 60 frames/s video call, in milliseconds. Total: {tot:.0f} ms. The queues, not the codec, dominate.", 7.8, c="#5b6b7a")
s.save("latency.svg")
