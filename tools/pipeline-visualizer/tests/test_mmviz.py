"""Tests of mmviz: conversion to DOT, without the media programs."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import mmviz  # noqa: E402


def node(i, name, cls):
    return {"id": i, "type": "PipeWire:Interface:Node",
            "info": {"state": "running", "props": {"node.name": name, "media.class": cls}}}


def link(i, a, b):
    return {"id": i, "type": "PipeWire:Interface:Link",
            "info": {"output-node-id": a, "input-node-id": b, "output-port-id": 90, "input-port-id": 91,
                     "state": "active"}}


def test_quote_prevents_injection():
    assert mmviz.q('a"]; x -> y').count('"') == 2


def test_pipewire_link_and_difference():
    sink = node(1, "sink", "Audio/Sink")
    dot = mmviz.pipewire_dot([sink, node(2, "player", "Stream/Output/Audio"), link(3, 2, 1)], [sink])
    assert "n2 -> n1" in dot and dot.count("#2c8a4f") == 2
    gone = mmviz.pipewire_dot([sink], [sink, node(2, "player", "Stream/Output/Audio"), link(3, 2, 1)])
    assert gone.count("#c0392b") == 2


def test_ffmpeg_inserted_filter_is_marked():
    out = {"media_type": "video", "format": "yuv420p", "width": 2, "height": 2}
    g = {"graphs": [{"filters": [
        {"filter_name": "scale", "filter_outputs": [
            {**out, "filter_id": "auto_scale_0", "dest_filter_id": "G0_out__0_0"}]},
        {"filter_name": "buffersink", "filter_inputs": [{"filter_id": "out__0_0"}]}]}]}
    dot = mmviz.ffmpeg_dot(g)
    assert "inserted automatically" in dot and '-> "out__0_0"' in dot
