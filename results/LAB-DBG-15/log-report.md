
## Timeline

| Time | Severity | Component | Filter | Count | Message | Source |
|---|---|---|---|---|---|---|
| 12:01:28.000 | error   | AVHWDeviceContext | device-initialization,hardware-acceleration | x1 | No VA display found for device /dev/dri/renderD190. | output.log:1 |
| 12:01:28.000 | error   | ffmpeg | device-initialization | x1 | Device creation failed: -22. | output.log:2 |
| 12:01:28.000 | error   | ffmpeg | - | x1 | Failed to set value '/dev/dri/renderD190' for option 'vaapi_device': Invalid argument | output.log:3 |
| 12:01:28.000 | fatal   | ffmpeg | - | x1 | Error parsing global options: Invalid argument | output.log:4 |

## Problems

| Filter | Count | Hypothesis | Next commands |
|---|---|---|---|
| device-initialization | x2 | the device node, the driver, or the user-space library is not ready | ls -l /dev/dri /dev/video* /dev/snd; journalctl -k -b -p warning |
| hardware-acceleration | x1 | the hardware path is not usable; software processing can hide the problem | vainfo; nvidia-smi; mmdiag acceleration-only |

## Possible relations (close in time, not proven)

| Earlier | Later | Delay | Hypothesis | Evidence |
|---|---|---|---|---|
| device-initialization | hardware-acceleration | 0.000 s | the hardware device could not be created | output.log:1, output.log:1 |
