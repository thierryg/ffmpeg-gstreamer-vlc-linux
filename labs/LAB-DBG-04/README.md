# LAB-DBG-04: Generate PipeWire graph visualizations

## Objective

Draw the graph of a sound session, then show what two applications added. Time: 20 minutes.

## Prerequisites

- The laboratory image: it contains PipeWire, WirePlumber, and Graphviz.
- [Chapter 31](../../docs/31-pipeline-visualization/README.md), section "PipeWire".

## Source code

[`run.sh`](run.sh) starts a private session with a virtual sink (`examples/logging/pw-session.sh`), a player, and a recorder. [`mmviz.py`](../../tools/pipeline-visualizer/mmviz.py) draws the graphs. No microphone is used.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-04/run.sh`.
2. Open `results/LAB-DBG-04/during.svg`. Find the player, the sink, and the recorder.
3. Open `pipewire-diff.svg`: the green objects appeared during the test.
4. Read the lines of `pw-top`: find the quantum and the driver of the graph.
5. On your desktop, run `pw-dump > a.json`, start a player, run `pw-dump > b.json`, and draw the difference.

## Expected results

```text
pw-play:output_FL
  |-> lab:playback_FL
lab:monitor_FL
  |-> parec:input_FL
R   49   2048  48000 126.0us  10.5us  0.00  0.00    0     F32P 2 48000 lab
R   42   4800  48000  19.0us  21.0us  0.00  0.00    0    S16LE 2 48000  + pw-play
links added by the two programs: 2
```

One arrow of the picture represents two links, one per channel. The recorder reads the *monitor* of the sink.

## Validation

- Two green arrows in the difference.
- You can say which node gives the rhythm, and the duration of a cycle: 2048 / 48000 = 42.7 ms.

## Troubleshooting

| Symptom | Action |
|---|---|
| `Failed to connect to system bus` in the log | Normal in a container: only the real-time priority is lost |
| The graph has no link | The player ended before the dump: use a longer sound |
| `dot` not found | Install `graphviz` |
