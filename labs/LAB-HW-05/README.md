# LAB-HW-05: Generate a Media Controller topology graph

## Objective

Read the graph of a complex camera, draw it with Graphviz, configure all its pads, and capture frames.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 23](../../docs/23-video-device-enumeration/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/video-enumeration/media_graph.c`](../../examples/video-enumeration/media_graph.c) | Topology as text or DOT |
| [`labs/LAB-HW-05/run.vm.sh`](../../labs/LAB-HW-05/run.vm.sh) | Loads `vimc`, draws, configures, captures |

## Procedure

```bash
tests/run.sh labs/LAB-HW-05/run.vm.sh
```

1. Run the lab. It writes `results/hw/vimc.dot`, `vimc.svg`, and `vimc-media-ctl.svg`.
2. Open the two pictures and find the active path from the sensor to `/dev/video2`.
3. Follow the script: it sets the format of each pad, from the sensor to the output.
4. Explain the first `Broken pipe`: which branch has another format?
5. The script then breaks the format of the debayer. The start fails again.

## Expected results

```console
entity 1   Sensor A                 camera sensor              /dev/v4l-subdev0
entity 24  RGB/YUV Capture          video node                 /dev/video2
link   1:0 -> 5:0 enabled immutable
link   5:1 -> 21:0 enabled
without the raw branch:
        VIDIOC_STREAMON returned -1 (Broken pipe)
<<<<<
4608000
media-ctl: 11 entities, program: 11
PASS
```

## Validation

The program and `media-ctl` count the same entities. The file contains exactly 5 frames of 640 × 480 × 3 bytes.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| `Broken pipe` at `STREAMON` | The formats of two connected pads differ | `media-ctl -p`: compare both ends of each enabled link |
| `Entity not found` | Another `/dev/mediaN` | Select the device by its driver, as the script does |
| `Device or resource busy` | A stream is active | Stop it before you change a link |
