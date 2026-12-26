# LAB-HW-03: Enumerate PipeWire nodes and devices

## Objective

Read the PipeWire registry with the C API, find the physical microphones, and measure the format that a stream really gets.

## Prerequisites

The image `multimedia-lab` ([Dockerfile](../../docker/Dockerfile)) and `/dev/kvm`. The lab runs in a disposable virtual machine: no module is loaded on the host. Reading: [Chapter 22](../../docs/22-audio-device-enumeration/README.md). The lab starts its own PipeWire, WirePlumber, and pipewire-pulse.

## Source code

| File | Role |
|---|---|
| [`examples/audio-enumeration/pw_enum.c`](../../examples/audio-enumeration/pw_enum.c) | Registry, bound proxies, formats |
| [`examples/audio-enumeration/pw_mic_probe.c`](../../examples/audio-enumeration/pw_mic_probe.c) | Negotiated format of a capture stream |
| [`tests/audio-session.sh`](../../tests/audio-session.sh) | Private audio session |
| [`labs/LAB-HW-03/run.vm.sh`](../../labs/LAB-HW-03/run.vm.sh) | Test |

## Procedure

```bash
VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" \
    tests/run.sh labs/LAB-HW-03/run.vm.sh
```

1. Run the lab.
2. In the output of `pw_enum`, follow one card: device, nodes, ports.
3. Compare the formats of the USB sink with those of LAB-HW-02.
4. Read the filter `jq` for the physical microphones, and explain each condition.
5. On your desktop, run `./pw_enum --monitor`, then plug a headset. `pw_mic_probe` opens a microphone: do not run it on a machine that is not yours.

## Expected results

```console
+  50 Device    alsa_card.platform-snd_aloop.0   Audio/Device
+  46 Node      alsa_input.platform-snd_aloop.0.analog-stereo Audio/Source
    node 48 EnumFormat audio/raw formats: S16LE rate: 48000 channels: 2
--- effective format
format: 2 channels, 48000 Hz, node 59
buffer 0: 2048 samples, peak -inf dBFS, delay 1056 ticks of 1/48000 s
pw-dump: 3 nodes, program: 3
PASS
```

## Validation

`pw_enum` and `pw-dump` count the same audio nodes. The level is −∞ dBFS because nothing plays into the loopback.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| `cannot connect to PipeWire` | `XDG_RUNTIME_DIR` is not set | Run as the user of the session, without `sudo` |
| Devices without nodes | WirePlumber is not running, or the profile is `off` | `wpctl status`, `wpctl set-profile` |
| The list is incomplete | Missing `pw_core_sync` round | See the chapter: three rounds |
