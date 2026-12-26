# LAB-DBG-03: Generate and analyze FFmpeg filter graphs

## Objective

Find a hidden conversion that reduces a 10-bit video to 8 bits, then remove it. Time: 20 minutes.

## Prerequisites

- FFmpeg 8 or later for `-print_graphs` (`ffmpeg9` in the laboratory image), `jq`, and a browser.
- [Chapter 6](../../docs/06-ffmpeg-filters/README.md), section "Negotiation of formats".

## Source code

[`run.sh`](run.sh) runs the same picture-in-picture graph before and after the correction.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-03/run.sh`.
2. Open `results/LAB-DBG-03/before.html` in a browser. Follow the pixel format on each link.
3. Find the same information in the log: search for `auto-inserting`.
4. Open `after.html` and compare.

```mermaid
---
title: The graph before the correction
---
flowchart LR
  I["[0:v] yuv420p10le"]:::good --> SP[split]:::sec
  SP --> N[negate]:::sec --> AS["auto_scale_0: to yuva420p"]:::bad --> O[overlay]:::sec
  SP --> SC["scale 320: to yuva420p"]:::bad --> O
  O --> E["encoder: 8 bits"]:::bad
```

## Expected results

```text
== before: output yuva420p, CPU 7.698 s
   inserted: auto_scale_0 between the filter Parsed_negate_2 and the filter Parsed_overlay_3
   conversion: yuv420p10le -> yuva420p
== after: output yuv420p10le, CPU 8.253 s
   conversion: yuv420p10le -> yuva420p10le
PASS: the 10 bits are preserved
```

The default of `overlay` is `format=yuv420`: 8 bits. No message says that precision was lost. The option `format=yuv420p10` keeps the 10 bits.

## Validation

- The output is `yuv420p10le`.
- Your explanation names the filter that imposed the format, not the one that converted.

## Troubleshooting

| Symptom | Action |
|---|---|
| `Unrecognized option 'print_graphs_file'` | Use `ffmpeg9`; with version 7.1, use the verbose log |
| The HTML page is empty | It loads Mermaid from the Internet: use `-print_graphs_format mermaid` offline |
| `Unable to choose output format` | Use an extension that FFmpeg knows, or `-f` |
