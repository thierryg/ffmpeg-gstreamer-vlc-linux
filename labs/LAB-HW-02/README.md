# LAB-HW-02: Enumerate all audio devices using the ALSA C API

## Objective

List the cards, the PCM devices, and their real capabilities with alsa-lib, and see what changes while a device is busy.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 22](../../docs/22-audio-device-enumeration/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/audio-enumeration/alsa_enum.c`](../../examples/audio-enumeration/alsa_enum.c) | Enumeration program |
| [`labs/LAB-HW-02/run.vm.sh`](../../labs/LAB-HW-02/run.vm.sh) | Loads `snd-aloop`, runs, compares with `aplay -l` |

## Procedure

```bash
VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" \
    tests/run.sh labs/LAB-HW-02/run.vm.sh
```

1. Run the lab. The option `VM_QEMU` adds a USB sound card; without it, only the loopback card is present.
2. Compare the capabilities of the two cards: the USB card has one format and one rate.
3. In the second part, two programs play on the loopback. Look at the free subdevices.
4. Run the program on your own machine **without** `--open`: this reads the control devices only.

## Expected results

```console
card 0: id=Audio driver=USB-Audio name="QEMU USB Audio"
  hw:0,0   play    "USB Audio" (USB Audio), subdevice #0: 1 free of 1
      formats : S16_LE
      rates   : 48000  (range 48000-48000)
--- busy device
  hw:1,0   play    "Loopback PCM" (Loopback PCM), subdevice #0: 0 free of 2
aplay + arecord: 5, program: 5
PASS
```

## Validation

The number of PCM streams is equal to the number of lines of `aplay -l` and `arecord -l` together.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| `cannot open: Device or resource busy` | The sound server holds the device | Normal on a desktop; the list is still complete |
| No card | No permission on `/dev/snd` | Group `audio`, or local session |
| The capabilities are "everything" | Test on `plughw:` or `default` | Use `hw:` |
