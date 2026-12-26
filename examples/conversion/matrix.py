#!/usr/bin/env python3
"""Measure which codec each container accepts with the installed FFmpeg.

    matrix.py [-o DIR]

For each pair: encode one second into the container, read the file back, compare the codec name,
and decode it. A pair is accepted only if everything works.
Result: Markdown tables on standard output, and DIR/matrix.json.
  Y = written, read back and decoded    E = needs "-strict experimental"    - = refused
"""
import argparse
import json
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

VIDEO = {  # name: (FFmpeg encoder options, codec name reported by ffprobe)
    "MPEG-2": (["mpeg2video", "-b:v", "2M"], "mpeg2video"),
    "MPEG-4 Part 2": (["mpeg4", "-b:v", "1M"], "mpeg4"),
    "H.264": (["libx264", "-preset", "ultrafast"], "h264"),
    "HEVC": (["libx265", "-preset", "ultrafast", "-x265-params", "log-level=none"], "hevc"),
    "VP8": (["libvpx", "-b:v", "1M", "-deadline", "realtime"], "vp8"),
    "VP9": (["libvpx-vp9", "-b:v", "1M", "-deadline", "realtime", "-cpu-used", "8"], "vp9"),
    "AV1": (["libsvtav1", "-preset", "12"], "av1"),
    "Theora": (["libtheora", "-b:v", "1M"], "theora"),
    "MJPEG": (["mjpeg", "-q:v", "5", "-pix_fmt", "yuvj420p"], "mjpeg"),
    "ProRes": (["prores_ks", "-profile:v", "2"], "prores"),
    "DNxHR": (["dnxhd", "-profile:v", "dnxhr_sq", "-pix_fmt", "yuv422p"], "dnxhd"),
    "FFV1": (["ffv1", "-level", "3"], "ffv1"),
}
AUDIO = {
    "PCM s16": (["pcm_s16le"], "pcm_s16"), "PCM s24": (["pcm_s24le"], "pcm_s24"),
    "AAC-LC": (["aac", "-b:a", "128k"], "aac"), "MP2": (["mp2", "-b:a", "192k"], "mp2"),
    "MP3": (["libmp3lame", "-b:a", "128k"], "mp3"), "Opus": (["libopus", "-b:a", "96k"], "opus"),
    "Vorbis": (["libvorbis"], "vorbis"), "FLAC": (["flac"], "flac"), "ALAC": (["alac"], "alac"),
    "AC-3": (["ac3", "-b:a", "192k"], "ac3"), "E-AC-3": (["eac3", "-b:a", "192k"], "eac3"),
    "DTS": (["dca", "-strict", "-2"], "dts"), "G.711 A-law": (["pcm_alaw"], "pcm_alaw"),
    "Speex": (["libspeex", "-ar", "16000"], "speex"), "WavPack": (["wavpack"], "wavpack"),
}
VBOX = {"mp4": "MP4", "mov": "MOV", "matroska": "MKV", "webm": "WebM", "mpegts": "TS", "flv": "FLV",
        "avi": "AVI", "ogg": "Ogg", "mxf": "MXF", "asf": "ASF", "ivf": "IVF", "nut": "NUT"}
ABOX = {"mp4": "MP4", "mov": "MOV", "matroska": "MKV", "webm": "WebM", "mpegts": "TS", "flv": "FLV",
        "avi": "AVI", "ogg": "Ogg", "mxf": "MXF", "wav": "WAV", "aiff": "AIFF", "caf": "CAF"}
TMP = Path(tempfile.mkdtemp())


def run(*cmd):
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=60)


def check(kind, name, opt, want, box):
    """Encode directly into the container, so that the encoder knows its requirements."""
    out = TMP / f"{kind}-{''.join(filter(str.isalnum, name))}.{box}"
    src = "testsrc2=size=1280x720:rate=25:duration=1" if kind == "v" else "sine=440:duration=1:r=48000"
    video = []
    if kind == "a":
        opt = [*opt, "-ac", "2"]
        if box == "mxf":                               # MXF OP1a refuses a file without video
            video = ["-f", "lavfi", "-i", "color=size=1280x720:rate=25:duration=1", "-map", "1", "-map", "0",
                     "-c:v", "mpeg2video", "-pix_fmt", "yuv422p"]
        if box == "aiff" and name.startswith("PCM"):   # big-endian container
            opt[0] = opt[0].replace("le", "be")
    elif "-pix_fmt" not in opt and name != "ProRes":
        opt = [*opt, "-pix_fmt", "yuv420p"]
    for flag, strict in (("Y", []), ("E", ["-strict", "experimental"])):
        r = run("ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", src, *video, f"-c:{kind}", *opt,
                *strict, "-f", box, out)
        if r.returncode:
            continue
        p = run("ffprobe", "-v", "error", "-select_streams", kind, "-show_entries", "stream=codec_name",
                "-of", "default=nw=1:nk=1", out)
        d = run("ffmpeg", "-v", "error", "-xerror", "-i", out, "-map", f"0:{kind}", "-f", "framemd5", "-")
        frames = [x for x in d.stdout.splitlines() if x and x[0] != "#"]
        if p.stdout.strip().startswith(want) and d.returncode == 0 and len(frames) >= (5 if kind == "v" else 1):
            return flag
    return "–"


def table(rows, boxes, res, kind):
    print("| Codec | " + " | ".join(boxes.values()) + " |\n|---|" + ":-:|" * len(boxes))
    for name in rows:
        print(f"| {name} | " + " | ".join(res.get(f"{kind}/{name}/{b}", "?") for b in boxes) + " |")
    print()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", type=Path, default=Path("results"))
    a = ap.parse_args()
    with ThreadPoolExecutor(6) as ex:
        jobs = {f"{kind}/{name}/{box}": ex.submit(check, kind, name, opt, want, box)
                for kind, codecs, boxes in (("v", VIDEO, VBOX), ("a", AUDIO, ABOX))
                for name, (opt, want) in codecs.items() for box in boxes}
        res = {k: f.result() for k, f in jobs.items()}
    table(VIDEO, VBOX, res, "v")
    table(AUDIO, ABOX, res, "a")
    a.output.mkdir(exist_ok=True)
    (a.output / "matrix.json").write_text(json.dumps(res, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
