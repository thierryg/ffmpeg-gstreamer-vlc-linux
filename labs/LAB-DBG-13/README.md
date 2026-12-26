# LAB-DBG-13: USB microphone hotplug detection

## Objective

Follow the events of a sound card that leaves and returns, keep the useful ones, and see the numbers of the cards change.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 33](../../docs/33-device-hotplug/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/hotplug/hotplug_udev.c`](../../examples/hotplug/hotplug_udev.c) | libudev monitor with a stable identity |
| [`examples/hotplug/hotplug_alsa.rs`](../../examples/hotplug/hotplug_alsa.rs) | Jack events of a card, for comparison |
| [`labs/LAB-DBG-13/run.vm.sh`](../../labs/LAB-DBG-13/run.vm.sh) | Unbinds and binds two cards |

## Procedure

```bash
VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" \
    tests/run.sh labs/LAB-DBG-13/run.vm.sh
```

1. Run the lab with the USB card of QEMU. This card has only an output, so the loopback card plays the part of the microphone.
2. Compare the number of raw events with the number of kept events.
3. Compare the two listings of `/proc/asound/cards`.
4. On your machine, run `./hotplug_udev`, then plug a real headset.

## Expected results

```console
ready
remove  sound        card1     id=- port=platform-snd_aloop.0
remove  sound        card0     id=QEMU_QEMU_USB_Audio_SERIAL port=pci-0000:00:0a.0-usb-0:1:1.0
change  sound        card1     id=QEMU_QEMU_USB_Audio_SERIAL port=pci-0000:00:0a.0-usb-0:1:1.0
change  sound        card0     id=- port=platform-snd_aloop.0
        microphone or line input available
raw events: 22, kept: 4
PASS
```

## Validation

The program reports the removal and the return, and it says that the returned card has an input. The two cards have exchanged their numbers; their identities did not change.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| Only the loopback card appears | `VM_QEMU` is not set | Copy the complete command |
| No event for a headset jack | The card did not leave: only a control changed | Use `hotplug_alsa` |
| `playback only` for a headset | Test before the end of the rules | React to `change` with `SOUND_INITIALIZED` |
