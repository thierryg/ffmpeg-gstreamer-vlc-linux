# LAB-HW-06: Enumerate cameras using libcamera

## Objective

List cameras, properties, controls, and configurations with the C++ API, and capture 30 frames.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 23](../../docs/23-video-device-enumeration/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/video-enumeration/cam_enum.cpp`](../../examples/video-enumeration/cam_enum.cpp) | Enumeration and capture |
| [`labs/LAB-HW-06/run.vm.sh`](../../labs/LAB-HW-06/run.vm.sh) | Runs it on `vimc`, compares with `cam` |

## Procedure

```bash
tests/run.sh labs/LAB-HW-06/run.vm.sh
```

1. Run the lab.
2. Compare the output of `cam -l` with the output of the program.
3. Find the difference between a property and a control.
4. Change the size in the source to 641×481, and look at the answer `Adjusted`.
5. The last part starts a second program while `cam` captures.

## Expected results

```console
0: platform/vimc.0 Sensor B
   property PixelArraySize = 4096x2160
   control Brightness [-1.000000..1.000000]
   role 3: default 1920x1080-BGR888
capture 640x480-BGR888 stride 1920 size 921600
30 frames, 5.0 fps, 0 sequence gaps
PASS
```

## Validation

30 frames arrive without a gap in the sequence. The rate depends on the load, because `vimc` computes the pictures in software.

The second program fails. Depending on the moment, it finds the camera in use, or it cannot even configure the links and lists no camera. Both show that a camera has one owner.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| 0 cameras | No pipeline handler for this hardware, or the device is in use | `LIBCAMERA_LOG_LEVELS=*:DEBUG cam -l` |
| Crash at the end | A `shared_ptr<Camera>` is still alive | See the chapter: `ConnectionTypeDirect` |
| `acquire` fails | Another process uses the camera | Close it, or use PipeWire |
