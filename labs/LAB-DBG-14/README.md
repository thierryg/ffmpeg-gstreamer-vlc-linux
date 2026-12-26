# LAB-DBG-14: Camera hotplug recovery

## Objective

Build a camera pipeline that survives two disconnections, and measure the time without images.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 33](../../docs/33-device-hotplug/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/hotplug/hotplug_recover.py`](../../examples/hotplug/hotplug_recover.py) | Supervisor: udev, bus, backoff, watchdog |
| [`labs/LAB-DBG-14/run.vm.sh`](../../labs/LAB-DBG-14/run.vm.sh) | Removes and returns the camera twice |

## Procedure

```bash
tests/run.sh labs/LAB-DBG-14/run.vm.sh
```

1. Run the lab. The camera is the virtual driver `vivid`.
2. In the log, find for each cycle: the error of the stream, the udev removal, the return, the first frame.
3. Compute the time between the udev event `added` and the first frame.
4. Remove the call `set_state(NULL)` from `stop()`, and look at the number of the node after the return.
5. With your own webcam: `./hotplug_recover.py ID_SERIAL=...`. This starts the camera.

## Expected results

```console
 44.460 start #1 on /dev/video0
 45.634 stop: Could not read from resource., 95 frames from /dev/video0
 45.741 camera absent, waiting for udev
 46.873 udev: /dev/video0 added
 46.897 start #2 on /dev/video0
 46.970 first frame, 1.331 s without images
 ...
 50.545 total: 273 frames, 3 starts
PASS
```

## Validation

The log contains two lines `without images`, one for each disconnection. The time from the udev event to the first frame was 97 ms in the first cycle.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| The node returns as `/dev/video1` | A descriptor was still open | State `NULL` before you wait |
| Endless retries | Wrong property | `udevadm info -q property -n /dev/video0` |
| No recovery after a USB reset | The device did not leave, only the stream failed | The watchdog and the backoff cover this case |
