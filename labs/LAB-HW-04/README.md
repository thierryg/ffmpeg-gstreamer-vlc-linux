# LAB-HW-04: Enumerate all V4L2 devices

## Objective

List the V4L2 nodes with their role, formats, sizes, rates, and controls. Observe that a busy camera can be enumerated but not started.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 23](../../docs/23-video-device-enumeration/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/video-enumeration/v4l2_enum.c`](../../examples/video-enumeration/v4l2_enum.c) | Enumeration program |
| [`labs/LAB-HW-04/run.vm.sh`](../../labs/LAB-HW-04/run.vm.sh) | Loads `vivid` and `vicodec`, runs, compares |

## Procedure

```bash
tests/run.sh labs/LAB-HW-04/run.vm.sh
```

1. Run the lab.
2. Find the role of each node: capture, output, memory-to-memory.
3. Find the highest rate for 1920×1080.
4. Read the last part: a second program receives `EBUSY` in `REQBUFS`, and not in `open`.
5. On your own machine, the program opens the camera nodes, but it does not start the camera: the light stays off.

## Expected results

```console
/dev/video0: "vivid" driver=vivid bus=platform:vivid-000 role=capture streaming=yes
/dev/video2: "vicodec" driver=vicodec bus=platform:vicodec role=memory-to-memory streaming=yes
  produces 'YUYV' YUYV 4:2:2
     640x480   fps: 1 2 4 5 10 12.5 15 25 30 40 50 60 120
--- two applications on one camera
        VIDIOC_REQBUFS returned -1 (Device or resource busy)
nodes: 5, program: 5
PASS
```

## Validation

The program lists as many devices as there are `/dev/video*` nodes.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| `Permission denied` | Group `video` | See Chapter 21, permissions |
| Two nodes for one webcam | The second is for metadata | Use the node with the role `capture` |
| A size without rates | The driver does not implement `ENUM_FRAMEINTERVALS` | `v4l2-ctl --get-parm` |
