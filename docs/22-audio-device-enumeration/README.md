# Audio Device Enumeration

"Which microphones does this machine have?" has five correct answers on Linux: one from ALSA, one from PipeWire, one from PulseAudio, one from JACK, and one from the framework. This chapter explains what each of them counts, how to list it from the shell and from C, and how to connect the five answers to one physical device.

## One device, five names

The same headset appears under different names:

| View | Object | Example of a name | Exists without the layer above? |
|---|---|---|---|
| Hardware | USB interface, HDA codec, I2S codec | `3-2.1.1.4:1.1` | Yes |
| ALSA kernel | Card, PCM device, subdevice | `hw:CARD=J370,DEV=0` | Yes |
| ALSA library | Configured PCM, plug-ins included | `plughw:CARD=J370`, `default`, `dmix:J370` | Yes |
| PipeWire | Device, node, ports | `alsa_input.usb-GN_Netcom-SERIAL.mono-fallback` | Needs ALSA |
| PulseAudio | Card, source or sink, ports | The same string as the PipeWire node name | Needs ALSA |
| JACK | Client and ports | `Jabra Link 370 Mono:capture_MONO` | Needs a server |

```mermaid
---
title: Where each view takes its information
---
flowchart BT
  HW[Sound hardware]:::hw --> K["ALSA kernel: /dev/snd"]:::kernel
  K --> AL[alsa-lib: hw, plughw, dmix]:::user
  K --> PW[PipeWire and WirePlumber: devices and nodes]:::good
  PW --> PP[pipewire-pulse: sources and sinks]:::user
  PW --> PJ[pipewire-jack: clients and ports]:::user
  PW --> PA[ALSA plug-in: default]:::user
  AL --> APP1[aplay, direct ALSA programs]:::user
  PW --> APP2[Native PipeWire programs]:::user
  PP --> APP3[Browsers, VLC, pactl]:::user
  PJ --> APP4[Ardour, audio workstations]:::user
  PA --> APP1
```

| Question | ALSA | PipeWire | PulseAudio | JACK |
|---|---|---|---|---|
| Unit | PCM stream of a card | Node | Source, sink | Port (one channel) |
| Sees unused cards | Yes | Yes, as a device; no node if the profile is `off` | Same | No |
| Sees the monitor of an output | No | Yes: ports of the sink | Yes: `*.monitor` source | Yes: ports |
| Sees virtual devices | Only `snd-aloop` and plug-ins | Yes | Yes | Yes |
| Sees applications | No | Yes: `Stream/*` nodes | Yes: sink inputs, source outputs | Yes: clients |
| Sees Bluetooth headsets | No | Yes | Yes | Through the server |
| Several users at once | No on `hw:` | Yes | Yes | Yes |
| Gives the real hardware limits | Yes | Mostly | No: only the current format | No |
| Events | Control events, udev | Registry | Subscription | Callbacks |

### Types of devices

| Type | How it appears in ALSA | How to recognize it |
|---|---|---|
| Built-in analog (HDA codec) | Card `PCH`, device 0 | Driver `snd_hda_intel`; one PCM, several jacks behind a mixer |
| Digital microphone (DMIC) on the board | Card `sof-hda-dsp`, device 6 or 7 | Driver SOF; needs UCM profiles and firmware |
| HDMI, DisplayPort | Devices 3, 7, 8, 9... of the HDA card | Playback only; the content depends on the monitor (ELD) |
| S/PDIF | `iec958:` names | Can carry AC-3; status bits with `iecset` |
| USB headset, webcam, interface | One card for each USB device | Driver `USB-Audio`; formats in `/proc/asound/cardN/stream0` |
| Bluetooth headset | Not in ALSA | PipeWire node with `device.api=bluez5`; A2DP without microphone, HFP with |
| Loopback | Card `Loopback`, 2 devices | Module `snd-aloop`: what is played on device 0 is captured on device 1 |
| Virtual sink, echo canceller | Not in ALSA | PipeWire node without `device.id` |
| Network (RTP, ROC, AES67) | Not in ALSA | PipeWire node created by a module |
| MIDI port | Raw MIDI and sequencer clients | `amidi -l`, `aconnect -l` |
| Monitor of an output | Not in ALSA | `.monitor` in PulseAudio, `monitor_*` ports in PipeWire |

## ALSA from the shell

### Cards, devices, subdevices

A **card** is one driver instance. A **device** is one converter or one digital output of the card. A **subdevice** is one stream that the device can accept at the same time: most devices have one, and this is why direct ALSA access is exclusive.

```console
$ cat /proc/asound/cards
 0 [PCH            ]: HDA-Intel - HDA Intel PCH
 1 [LINK           ]: USB-Audio - Jabra EVOLVE LINK
 2 [J370           ]: USB-Audio - Jabra Link 370
 3 [C920           ]: USB-Audio - HD Pro Webcam C920
$ arecord -l
card 3: C920 [HD Pro Webcam C920], device 0: USB Audio [USB Audio]
  Subdevices: 1/1
  Subdevice #0: subdevice #0
```

`Subdevices: 1/1` means one free of one. `0/1` means busy. The word between brackets in `/proc/asound/cards` is the card id, and `hw:CARD=C920` is more stable than `hw:3`.

| Command | Lists | Note |
|---|---|---|
| `aplay -l`, `arecord -l` | Hardware PCM devices, one direction | Reads the control devices; opens no PCM |
| `aplay -L`, `arecord -L` | Names of the configuration, with plug-ins | `default`, `plughw:`, `dmix:`, `hdmi:`, `surround51:` |
| `amixer -c C920` | Simple mixer controls (volume with its switch) | `sget`, `sset Mic 80%` |
| `amixer -c C920 controls` | Raw controls, one line each | Names, interfaces, `numid` |
| `amixer -c C920 contents` | Raw controls with type, range, value, dB | Shows the jacks: `iface=CARD,name='Mic Jack'` |
| `alsamixer -c 3` | The same, on the full screen | F4 for the capture |
| `alsactl info` | Cards, PCM devices, and controls in one report | For scripts |
| `alsactl store`, `alsactl restore` | Saves and loads the state of the controls | `-f FILE CARD`; done by the system at each boot |
| `alsaucm listcards`, `alsaucm -c CARD list _verbs` | Use Case Manager: profiles of complex cards | Necessary for SOF, many ARM boards |
| `alsatplg` | Compiles DSP topologies | For SOF developers |
| `iecset -c 0` | S/PDIF and HDMI status bits | "non-audio" bit for AC-3 passthrough |
| `speaker-test -c 2 -t wav` | Plays each channel | The order of the channels is audible |
| `alsabat -P PLAY -C CAPTURE -F 1000` | Plays a tone, records it, checks the frequency | Automatic test with a cable or `snd-aloop` |

The names of `aplay -L` are recipes and not devices:

| Name | Conversion | Sharing | Use |
|---|---|---|---|
| `hw:CARD=X,DEV=0` | None: refuses other formats | Exclusive | Measurements, bit-exact playback |
| `plughw:` | Rate, format, channels | Exclusive | Tests: "does the device work at all?" |
| `sysdefault:` | Yes | Depends on the card | Without a sound server |
| `dmix:`, `dsnoop:` | Fixed rate | Several programs | Embedded systems without a server |
| `front:`, `surround51:`, `hdmi:`, `iec958:` | None, but with the right device and channels | Exclusive | Multichannel |
| `default` | By the server | Shared | Applications |

### What the hardware really accepts

`/proc/asound` gives the limits of a USB card without opening it:

```console
$ cat /proc/asound/card3/stream0
HD Pro Webcam C920 at usb-PORT, high speed : USB Audio
Capture:
  Status: Stop
  Interface 3
    Altset 1
    Format: S16_LE
    Channels: 2
    Endpoint: 0x82 (2 IN) (ASYNC)
    Rates: 16000
  Interface 3
    Altset 2
    ...
    Rates: 24000
  Interface 3
    Altset 3
    ...
    Rates: 32000
```

This webcam microphone never samples at 48 kHz. The server converts, and a recording "at 48 kHz" contains nothing above 16 kHz. This is normal, and only this file says it.

| File | Content |
|---|---|
| `/proc/asound/cards`, `devices`, `modules`, `pcm`, `version` | Global lists |
| `/proc/asound/cardN/stream0` | USB formats, alternates, momentary frequency during a stream |
| `/proc/asound/cardN/codec#0` | HDA codec: pins, connections, power states |
| `/proc/asound/cardN/eld#0.*` | HDMI: name of the monitor, formats, channels |
| `/proc/asound/cardN/pcm0c/sub0/status`, `hw_params` | State, owner, format in use |
| `/proc/asound/cardN/usbid`, `usbbus` | Vendor and product; bus and device number |

`aplay -D hw:... --dump-hw-params` prints the complete configuration space, but it opens the device.

> [!WARNING]
> `arecord` records people. On a machine that is not yours, list the devices, read `/proc`, and ask before you capture a single second.

### MIDI

```bash
amidi -l                        # raw MIDI ports: hw:1,0,0
aconnect -l                     # sequencer clients and connections; -i readable, -o writable
aconnect 20:0 128:0             # connect a keyboard to a synthesizer
aseqdump -p 20:0                # print the events: keys, controllers, clock
aseqnet -s 5555                 # share the sequencer over the network
```

ALSA has two MIDI interfaces. **Raw MIDI** (`/dev/snd/midiC1D0`) moves bytes, for one program at a time. The **sequencer** (`/dev/snd/seq`) routes time-stamped events between clients. If `aconnect` says "can't open sequencer", the module `snd-seq` is not loaded: this happened in the test virtual machine.

## ALSA from C

### Cards and PCM devices

The control interface lists everything without opening a stream, so it works while the device is busy:

```c file=examples/audio-enumeration/alsa_enum.c tag=cards
static int list_card(int card, int open_devices)
{
    char ctl_name[16], hw_name[32], *name = NULL, *longname = NULL;
    snd_ctl_t *ctl;
    snd_ctl_card_info_t *ci;
    snd_pcm_info_t *pi;
    int dev = -1, found = 0, err;

    snprintf(ctl_name, sizeof ctl_name, "hw:%d", card);
    if ((err = snd_ctl_open(&ctl, ctl_name, 0)) < 0) {       /* /dev/snd/controlC<card> */
        fprintf(stderr, "card %d: %s\n", card, snd_strerror(err));
        return 0;
    }
    snd_ctl_card_info_alloca(&ci);
    snd_ctl_card_info(ctl, ci);
    snd_card_get_name(card, &name);
    snd_card_get_longname(card, &longname);
    printf("card %d: id=%s driver=%s name=\"%s\"\n        long=\"%s\" mixer=\"%s\"\n", card,
           snd_ctl_card_info_get_id(ci), snd_ctl_card_info_get_driver(ci), name, longname,
           snd_ctl_card_info_get_mixername(ci));
    free(name);
    free(longname);

    if (snd_pcm_info_malloc(&pi) < 0)
        return 0;
    while (snd_ctl_pcm_next_device(ctl, &dev) == 0 && dev >= 0) {
        for (int dir = SND_PCM_STREAM_PLAYBACK; dir <= SND_PCM_STREAM_CAPTURE; dir++) {
            snd_pcm_info_set_device(pi, dev);
            snd_pcm_info_set_subdevice(pi, 0);
            snd_pcm_info_set_stream(pi, dir);
            if ((err = snd_ctl_pcm_info(ctl, pi)) < 0) {
                if (err != -ENOENT)                          /* ENOENT: no such direction */
                    printf("  pcm %d: %s\n", dev, snd_strerror(err));
                continue;
            }
            snprintf(hw_name, sizeof hw_name, "hw:%d,%d", card, dev);
            printf("  %-8s %-7s \"%s\" (%s), %s: %u free of %u\n", hw_name,
                   dir ? "capture" : "play", snd_pcm_info_get_name(pi), snd_pcm_info_get_id(pi),
                   snd_pcm_info_get_subdevice_name(pi),
                   snd_pcm_info_get_subdevices_avail(pi), snd_pcm_info_get_subdevices_count(pi));
            if (open_devices)
                print_capabilities(hw_name, dir);
            found++;
        }
    }
    snd_pcm_info_free(pi);
    snd_ctl_close(ctl);
    return found;
}
```

```mermaid
---
title: Enumeration with alsa-lib
---
sequenceDiagram
  participant P as Program
  participant L as alsa-lib
  participant K as Kernel
  loop until card = -1
    P->>L: snd_card_next
    L->>K: test of controlC0, controlC1...
  end
  P->>L: snd_ctl_open "hw:0"
  L->>K: open controlC0
  P->>L: snd_ctl_card_info
  loop until device = -1
    P->>L: snd_ctl_pcm_next_device
    P->>L: snd_ctl_pcm_info, playback then capture
    L-->>P: name, subdevices, or ENOENT
  end
  P->>L: snd_pcm_open with NONBLOCK, optional
  L->>K: open pcmC0D0p, or EBUSY
  P->>L: snd_pcm_hw_params_any and tests
```

| Function | Role |
|---|---|
| `snd_card_next(&card)` | Next card number; start with −1; −1 at the end |
| `snd_card_get_name`, `snd_card_get_longname` | Allocated strings: free them |
| `snd_ctl_open`, `snd_ctl_card_info` | Id, driver, mixer name |
| `snd_ctl_pcm_next_device`, `snd_ctl_pcm_info` | PCM devices; `ENOENT` = no such direction |
| `snd_pcm_info_malloc`, `snd_pcm_info_get_name`, `..._get_subdevice_name` | Container and its fields |
| `snd_pcm_info` | The same information from an open PCM |
| `snd_device_name_hint`, `..._get_hint`, `..._free_hint` | Names of the configuration (`aplay -L`) |
| `snd_pcm_open` | Opens the stream; `SND_PCM_NONBLOCK` returns `EBUSY` at once |
| `snd_pcm_hw_params_any` | Fills the space of all the possible configurations |
| `snd_pcm_hw_params_test_format`, `_rate`, `_channels` | One question to this space, without a change |

### Capabilities

A `hw_params` structure does not contain one format. It contains the *set* of the configurations that remain possible. Each `set` reduces the set; each `test` asks without reducing it.

```c file=examples/audio-enumeration/alsa_enum.c tag=caps
static void print_capabilities(const char *name, snd_pcm_stream_t dir)
{
    static const snd_pcm_format_t formats[] = {
        SND_PCM_FORMAT_S16_LE, SND_PCM_FORMAT_S24_3LE, SND_PCM_FORMAT_S24_LE,
        SND_PCM_FORMAT_S32_LE, SND_PCM_FORMAT_FLOAT_LE, SND_PCM_FORMAT_IEC958_SUBFRAME_LE };
    static const unsigned rates[] = { 8000, 16000, 32000, 44100, 48000, 96000, 192000 };
    snd_pcm_t *pcm;
    snd_pcm_hw_params_t *hw;
    unsigned lo, hi;
    snd_pcm_uframes_t blo, bhi;

    /* NONBLOCK: a device in use returns -EBUSY at once in place of waiting for its release */
    int err = snd_pcm_open(&pcm, name, dir, SND_PCM_NONBLOCK);
    if (err < 0) {
        printf("      cannot open: %s\n", snd_strerror(err));
        return;
    }
    snd_pcm_hw_params_alloca(&hw);
    if ((err = snd_pcm_hw_params_any(pcm, hw)) < 0) { /* the complete configuration space */
        printf("      no configuration: %s\n", snd_strerror(err));
        snd_pcm_close(pcm);
        return;
    }
    printf("      formats :");
    for (size_t i = 0; i < sizeof formats / sizeof *formats; i++)
        if (snd_pcm_hw_params_test_format(pcm, hw, formats[i]) == 0)
            printf(" %s", snd_pcm_format_name(formats[i]));
    printf("\n      rates   :");
    for (size_t i = 0; i < sizeof rates / sizeof *rates; i++)
        if (snd_pcm_hw_params_test_rate(pcm, hw, rates[i], 0) == 0)
            printf(" %u", rates[i]);
    snd_pcm_hw_params_get_rate_min(hw, &lo, NULL);
    snd_pcm_hw_params_get_rate_max(hw, &hi, NULL);
    printf("  (range %u-%u)\n      channels:", lo, hi);
    snd_pcm_hw_params_get_channels_min(hw, &lo);
    snd_pcm_hw_params_get_channels_max(hw, &hi);
    for (unsigned c = lo; c <= hi && c <= 32; c++)
        if (snd_pcm_hw_params_test_channels(pcm, hw, c) == 0)
            printf(" %u", c);
    snd_pcm_hw_params_get_buffer_size_min(hw, &blo);
    snd_pcm_hw_params_get_buffer_size_max(hw, &bhi);
    printf("\n      buffer  : %lu-%lu frames, mmap %s, pause %s\n", blo, bhi,
           snd_pcm_hw_params_test_access(pcm, hw, SND_PCM_ACCESS_MMAP_INTERLEAVED) ? "no" : "yes",
           snd_pcm_hw_params_can_pause(hw) ? "yes" : "no");
    snd_pcm_close(pcm);
}
```

```console
$ ./alsa_enum --open
card 0: id=Audio driver=USB-Audio name="QEMU USB Audio"
  hw:0,0   play    "USB Audio" (USB Audio), subdevice #0: 1 free of 1
      formats : S16_LE
      rates   : 48000  (range 48000-48000)
      channels: 2
      buffer  : 96-96000 frames, mmap yes, pause yes
card 1: id=Loopback driver=Loopback name="Loopback"
  hw:1,0   capture "Loopback PCM" (Loopback PCM), subdevice #0: 2 free of 2
      formats : S16_LE S24_3LE S24_LE S32_LE FLOAT_LE
      rates   : 8000 16000 32000 44100 48000 96000 192000  (range 8000-768000)
```

Two traps. First, the capabilities are not independent: a card can accept 192 kHz, and 8 channels, but not both. Set one parameter, then test the next one on the reduced space. Second, test on `hw:`. The answer of `plughw:` or `default` is always "everything", because the plug-in converts.

### Names of the configuration

```c file=examples/audio-enumeration/alsa_enum.c tag=hints
static void list_hints(void)
{
    void **hints;
    if (snd_device_name_hint(-1, "pcm", &hints) < 0)         /* -1: all the cards */
        return;
    for (void **h = hints; *h; h++) {
        char *name = snd_device_name_get_hint(*h, "NAME");
        char *desc = snd_device_name_get_hint(*h, "DESC");
        char *ioid = snd_device_name_get_hint(*h, "IOID");   /* NULL: both directions */
        if (desc)
            for (char *p = desc; (p = strchr(p, '\n')); )
                *p = ' ';
        printf("%-34s %-6s %s\n", name, ioid ? ioid : "both", desc ? desc : "");
        free(name); free(desc); free(ioid);
    }
    snd_device_name_free_hint(hints);
}
```

`IOID` is `Input`, `Output`, or absent for both. An application that shows a list to the user should show the hints, because they include `default` and the `pipewire` plug-in. A test program should use the cards. LAB-HW-02 compares the program with `aplay -l`, also while a device is busy.

## PipeWire

### Objects

PipeWire is a graph. Its server keeps a list of global objects, the **registry**, and each object has a type, an id, and properties.

```mermaid
---
title: PipeWire object types and their relations
---
classDiagram
  class Core {
    info, sync, error
  }
  class Registry {
    global, global_remove
  }
  class Device {
    profiles, routes
  }
  class Node {
    media.class, formats, state
  }
  class Port {
    one channel, direction
  }
  class Link {
    output port, input port, state
  }
  class Client {
    pid, permissions
  }
  Core --> Registry : gives
  Registry --> Client : lists
  Registry --> Device : lists
  Device --> Node : creates by profile
  Node --> Port : has
  Port --> Link : joined by
  Client --> Node : owns streams
```

| Type | What it is | Remark |
|---|---|---|
| Core | The server itself; id 0 | Gives `sync`, errors |
| Registry | List of the globals | Not an object of the list: an interface obtained from the core |
| Client | A connected program | `application.name`, `application.process.id` |
| Device | A card, a camera, a Bluetooth headset | Has **profiles** and **routes** |
| Node | Something that produces or consumes: sink, source, stream, filter | Has formats, a state, and ports |
| Port | One channel of a node, or a complete stream in some modes | `capture_FL`, `monitor_FR` |
| Link | Connection between two ports | State `active`, `paused`, `error` |
| Module | Loaded extension of the server | `libpipewire-module-rt` |
| Factory | Creates objects on demand | `adapter`, `link-factory` |

`media.class` gives the role of a node:

| `media.class` | Meaning |
|---|---|
| `Audio/Source` | Microphone or line input |
| `Audio/Sink` | Output; its `monitor_*` ports give what is played |
| `Audio/Duplex` | Both, as in JACK or pro-audio setups |
| `Audio/Source/Virtual` | Virtual microphone, output of a filter |
| `Stream/Output/Audio`, `Stream/Input/Audio` | An application that plays, or records |
| `Audio/Device` | On a device object: the card |
| `Video/Source` | Camera |
| `Midi/Bridge` | MIDI |

### Commands

| Command | Shows |
|---|---|
| `wpctl status` | Tree of devices, sinks, sources, filters, streams; `*` marks the defaults |
| `wpctl inspect ID` | All the properties; `@DEFAULT_AUDIO_SOURCE@` is accepted as an id |
| `wpctl get-volume ID` | Volume and mute |
| `pw-cli ls Node`, `pw-cli info ID`, `pw-cli enum-params ID EnumFormat` | Objects, properties, parameters |
| `pw-dump [ID]` | Everything in JSON: the source for scripts |
| `pw-mon` | Everything, then the changes |
| `pw-top` | Live nodes: quantum, rate, times, XRUN, format |
| `pw-link -o`, `-i`, `-l` | Output ports, input ports, links |
| `pw-metadata`, `pw-metadata -n settings` | Default devices; clock settings |
| `pw-cat`, `pw-record`, `pw-play` | Streams from the shell, `--target NODE` |
| `pw-loopback` | Creates a virtual source and sink pair |
| `qpwgraph`, `pavucontrol` | Graphical views (not in the test image) |

```console
$ wpctl status
Audio
 ├─ Devices:
 │      49. QEMU USB Audio                      [alsa]
 │      50. Loopback                            [alsa]
 ├─ Sinks:
 │      34. Loopback Analog Stereo              [vol: 0.40]
 │  *   48. QEMU USB Audio Analog Stereo        [vol: 0.40]
 ├─ Sources:
 │  *   46. Loopback Analog Stereo              [vol: 1.00]
```

To keep only the **physical** microphones, filter on the class and on the presence of a hardware API:

```bash
pw-dump | jq -r '.[] | select(.info.props["media.class"] == "Audio/Source")
  | .info.props | [."node.name", ."device.api", ."api.alsa.path", ."audio.channels"] | @tsv'
```

```console
alsa_input.platform-snd_aloop.0.analog-stereo   alsa   front:1   2
```

| To find | Test on the properties |
|---|---|
| A physical microphone | `media.class=Audio/Source` and `device.api` is `alsa` or `bluez5` |
| A virtual node | No `device.id`, or `node.virtual=true` |
| The monitor of an output | Record from the sink, with the stream property `stream.capture.sink=true` |
| The hardware behind a node | `device.id`, then on the device: `device.bus-path`, `device.serial`, `api.alsa.card` |
| The usable formats | `pw-cli enum-params ID EnumFormat` |
| The current format | `pw-cli enum-params ID Format`: empty when the node is suspended |

### Profiles and routes

A card that supports several uses cannot offer all of them at once. A **profile** is one combination: "analog stereo duplex", "HDMI output", "off". A **route** (a *port* in PulseAudio) is the physical path inside a profile: internal microphone or headset jack. The nodes exist only for the active profile. A microphone that ALSA shows and PipeWire does not is nearly always a profile problem:

```bash
pw-cli enum-params 49 EnumProfile          # possible profiles, with their availability
wpctl set-profile 49 1                     # choose one by its index
pactl list cards | grep -A20 Profiles      # the same with the PulseAudio tools
pw-cli enum-params 49 EnumRoute            # internal microphone, jack: "available: no"
```

```mermaid
---
title: Why a microphone is not in the list
---
flowchart TB
  S{"arecord -l shows it?"}:::user
  S -->|no| K["Kernel level: lsusb, dmesg, Chapter 21"]:::bad
  S -->|yes| D{Device in wpctl status?}:::user
  D -->|no| R[Reserved by another server, or no permission: WirePlumber log]:::bad
  D -->|yes| P{Profile with an input?}:::user
  P -->|no| C[wpctl set-profile]:::good
  P -->|yes| T{Route available?}:::user
  T -->|no| J[Jack detected as unplugged: alsa controls, UCM]:::bad
  T -->|yes| M[Muted, or volume at 0: wpctl get-volume]:::good
```

### The PulseAudio tools

`pipewire-pulse` implements the PulseAudio protocol, so `pactl` works on both servers.

```bash
pactl info                          # server name, default sink and source
pactl list short sources            # index, name, driver, format, state
pactl list short sinks
pactl list cards                    # profiles and ports, with their availability
pactl list source-outputs           # who records now
parec -d SOURCE --format=s16le | head -c 100000 > /tmp/x.raw
```

A sink `X` always has a source `X.monitor`. A program that takes "the first source" often records the speakers in place of the microphone. In C, `pa_context_get_source_info_list` returns the list. The field `monitor_of_sink` is `PA_INVALID_INDEX` for a real source: test it.

### JACK

JACK clients see ports and no devices. With PipeWire, `pw-jack jack_lsp -t -p` lists them, with types and properties. The flag `JackPortIsPhysical` in `jack_get_ports()` selects the ports of the hardware. `jack_control` drives the D-Bus service of the original JACK2 server and has no effect on PipeWire.

## PipeWire from C

### Listening to the registry

Nothing is synchronous in this API. A request returns immediately, and the answer comes as an event on the main loop. The program needs one listener for the registry, then one for each object it wants to know better.

```c file=examples/audio-enumeration/pw_enum.c tag=registry
static void on_proxy_removed(void *data) { pw_proxy_destroy(((struct object *)data)->proxy); }
static void on_proxy_destroy(void *data)
{
    struct object *o = data;
    spa_hook_remove(&o->object_listener);
    spa_hook_remove(&o->proxy_listener);
    spa_list_remove(&o->link);                /* the memory itself belongs to the proxy */
}
static const struct pw_proxy_events proxy_events = {
    PW_VERSION_PROXY_EVENTS, .removed = on_proxy_removed, .destroy = on_proxy_destroy };

static void on_global(void *data, uint32_t id, uint32_t permissions, const char *type,
                      uint32_t version, const struct spa_dict *props)
{
    struct app *app = data;
    const char *kind = strrchr(type, ':');
    const char *name = props ? spa_dict_lookup(props, PW_KEY_NODE_NAME) ?:
        spa_dict_lookup(props, PW_KEY_DEVICE_NAME) ?: spa_dict_lookup(props, PW_KEY_PORT_NAME) ?:
        spa_dict_lookup(props, PW_KEY_APP_NAME) ?: spa_dict_lookup(props, PW_KEY_MODULE_NAME) ?:
        spa_dict_lookup(props, PW_KEY_FACTORY_NAME) ?:
        spa_dict_lookup(props, PW_KEY_CORE_NAME) : NULL;
    printf("+ %3u %-9s %-32s %s\n", id, kind ? kind + 1 : type, name ? name : "",
           (props ? spa_dict_lookup(props, PW_KEY_MEDIA_CLASS) : NULL) ?: "");

    int is_node = !strcmp(type, PW_TYPE_INTERFACE_Node);
    if (!is_node && strcmp(type, PW_TYPE_INTERFACE_Device))
        return;
    /* The registry gives a summary. Binding creates a proxy that gives all the details. */
    struct pw_proxy *px = pw_registry_bind(app->registry, id, type,
                                           is_node ? PW_VERSION_NODE : PW_VERSION_DEVICE,
                                           sizeof(struct object));
    if (!px)
        return;
    struct object *o = pw_proxy_get_user_data(px);
    *o = (struct object){ .app = app, .id = id, .proxy = px };
    spa_list_append(&app->objects, &o->link);
    pw_proxy_add_listener(px, &o->proxy_listener, &proxy_events, o);
    if (is_node)
        pw_node_add_listener((struct pw_node *)px, &o->object_listener, &node_events, o);
    else
        pw_device_add_listener((struct pw_device *)px, &o->object_listener, &device_events, o);
}
static void on_global_remove(void *data, uint32_t id) { printf("- %3u\n", id); }
static const struct pw_registry_events registry_events = {
    PW_VERSION_REGISTRY_EVENTS, .global = on_global, .global_remove = on_global_remove };
```

```mermaid
---
title: Asynchronous enumeration, with three synchronization points
---
sequenceDiagram
  participant P as Program
  participant C as Core
  participant R as Registry
  participant N as Node proxy
  P->>C: pw_context_connect
  P->>R: pw_core_get_registry, add listener
  P->>C: sync 1
  R-->>P: global: devices, nodes, ports...
  P->>N: pw_registry_bind for each node
  C-->>P: done 1
  P->>C: sync 2
  N-->>P: info: properties, list of parameters
  P->>N: pw_node_enum_params EnumFormat
  C-->>P: done 2
  P->>C: sync 3
  N-->>P: param: one SPA POD per format
  C-->>P: done 3: the list is complete
```

The global event contains only a few properties. **Binding** creates a proxy, and the proxy receives an `info` event with everything. The registry itself never says "this is the end". The solution is `pw_core_sync()`: the server answers `done` after it has processed all the earlier requests.

```c file=examples/audio-enumeration/pw_enum.c tag=sync
/* Everything is asynchronous. pw_core_sync() asks the server to answer "done" after all the
 * earlier requests. Round 0: globals received. Round 1: infos. Round 2: params. */
static void on_core_done(void *data, uint32_t id, int seq)
{
    struct app *app = data;
    if (id != PW_ID_CORE || seq != app->sync_seq)
        return;
    if (++app->round < 3)
        app->sync_seq = pw_core_sync(app->core, PW_ID_CORE, 0);
    else if (!app->monitor)
        pw_main_loop_quit(app->loop);
    else
        printf("-- initial list complete, waiting for changes --\n");
    fflush(stdout);
}
static void on_core_error(void *data, uint32_t id, int seq, int res, const char *message)
{
    fprintf(stderr, "error on object %u: %s (%s)\n", id, message, spa_strerror(res));
    if (id == PW_ID_CORE && res == -EPIPE)                   /* the daemon is gone */
        pw_main_loop_quit(((struct app *)data)->loop);
}
static const struct pw_core_events core_events = {
    PW_VERSION_CORE_EVENTS, .done = on_core_done, .error = on_core_error };

int main(int argc, char **argv)
{
    struct app app = { .monitor = argc > 1 && !strcmp(argv[1], "--monitor") };
    setvbuf(stdout, NULL, _IOLBF, 0);
    pw_init(&argc, &argv);
    spa_list_init(&app.objects);
    app.loop = pw_main_loop_new(NULL);
    struct pw_context *ctx = pw_context_new(pw_main_loop_get_loop(app.loop), NULL, 0);
    app.core = pw_context_connect(ctx, NULL, 0);
    if (!app.core) {
        perror("cannot connect to PipeWire");
        return 1;
    }
    pw_core_add_listener(app.core, &app.core_listener, &core_events, &app);
    app.registry = pw_core_get_registry(app.core, PW_VERSION_REGISTRY, 0);
    pw_registry_add_listener(app.registry, &app.registry_listener, &registry_events, &app);
    app.sync_seq = pw_core_sync(app.core, PW_ID_CORE, 0);
    pw_main_loop_run(app.loop);

    struct object *o, *tmp;
    spa_list_for_each_safe(o, tmp, &app.objects, link)
        pw_proxy_destroy(o->proxy);
    pw_proxy_destroy((struct pw_proxy *)app.registry);
    pw_core_disconnect(app.core);
    pw_context_destroy(ctx);
    pw_main_loop_destroy(app.loop);
    pw_deinit();
    return 0;
}
```

| Mistake | Effect |
|---|---|
| Quit after the first `done` | The nodes are known, their formats are not |
| Use an object after its removal | Crash: destroy the proxy in the `removed` event |
| Store the numeric id | Ids are reused; store `node.name` or `object.serial` |
| Call the API from another thread | Data race: use `pw_thread_loop` and its lock |
| Ignore the error `-EPIPE` on id 0 | The program waits forever after a restart of the server |

### Formats of a node

A parameter is a **SPA POD**: a small binary value that describes itself. A property is a fixed value or a *choice*: an enumeration, a range, or a step. In an enumeration, the first value is the default and it is then repeated in the list.

```c file=examples/audio-enumeration/pw_enum.c tag=node
static void on_node_info(void *data, const struct pw_node_info *info)
{
    struct object *o = data;
    if (!(info->change_mask & PW_NODE_CHANGE_MASK_PARAMS))
        return;
    for (uint32_t i = 0; i < info->n_params; i++)            /* struct spa_param_info */
        if (info->params[i].id == SPA_PARAM_EnumFormat &&
            (info->params[i].flags & SPA_PARAM_INFO_READ))
            pw_node_enum_params((struct pw_node *)o->proxy, 0, SPA_PARAM_EnumFormat, 0, 16, NULL);
}
static void on_node_param(void *data, int seq, uint32_t id, uint32_t index, uint32_t next,
                          const struct spa_pod *param)
{
    struct object *o = data;
    if (id == SPA_PARAM_EnumFormat && param)
        print_format(o->id, param);
}
static const struct pw_node_events node_events = {
    PW_VERSION_NODE_EVENTS, .info = on_node_info, .param = on_node_param };

static void on_device_info(void *data, const struct pw_device_info *info)
{
    struct object *o = data;
    if (info->props && (info->change_mask & PW_DEVICE_CHANGE_MASK_PROPS))
        printf("    device %u api=%s path=%s\n", o->id,
               spa_dict_lookup(info->props, PW_KEY_DEVICE_API) ?: "-",
               spa_dict_lookup(info->props, "api.alsa.path") ?:
               spa_dict_lookup(info->props, "api.v4l2.path") ?: "-");
}
static const struct pw_device_events device_events = {
    PW_VERSION_DEVICE_EVENTS, .info = on_device_info };
```

```c file=examples/audio-enumeration/pw_enum.c tag=param
static const char *id_name(const struct spa_type_info *table, uint32_t id)
{
    const char *s = spa_debug_type_find_short_name(table, id);
    return s ? s : "?";
}

/* A SPA POD is a self-describing binary value. A Format object holds properties, and each
 * property is a fixed value or a choice (enumeration, range). */
static void print_format(uint32_t node, const struct spa_pod *pod)
{
    uint32_t type, subtype, n, choice;
    if (spa_format_parse(pod, &type, &subtype) < 0)
        return;
    printf("    node %u EnumFormat %s/%s", node, id_name(spa_type_media_type, type),
           id_name(spa_type_media_subtype, subtype));
    const struct spa_pod_prop *p;
    SPA_POD_OBJECT_FOREACH((const struct spa_pod_object *)pod, p) {
        const struct spa_pod *v = spa_pod_get_values(&p->value, &n, &choice);
        if (p->key == SPA_FORMAT_AUDIO_format && n > 0) {
            const uint32_t *ids = SPA_POD_BODY_CONST(v);
            printf(" formats:");
            for (uint32_t i = choice == SPA_CHOICE_None ? 0 : 1; i < n; i++)   /* 0 = default */
                printf(" %s", id_name(spa_type_audio_format, ids[i]));
        } else if (p->key == SPA_FORMAT_AUDIO_rate || p->key == SPA_FORMAT_AUDIO_channels) {
            const int32_t *i = SPA_POD_BODY_CONST(v);
            printf(p->key == SPA_FORMAT_AUDIO_rate ? " rate:" : " channels:");
            if (choice == SPA_CHOICE_Range && n >= 3)
                printf(" %d-%d", i[1], i[2]);
            else
                printf(" %d", i[0]);
        }
    }
    printf("\n");
}
```

```console
$ ./pw_enum
+  49 Device    alsa_card.usb-QEMU_QEMU_USB_Audio_SERIAL-00 Audio/Device
+  48 Node      alsa_output.usb-QEMU_QEMU_USB_Audio_SERIAL-00.analog-stereo Audio/Sink
+  46 Node      alsa_input.platform-snd_aloop.0.analog-stereo Audio/Source
+  56 Port      capture_FL
+  57 Port      capture_FR
    device 49 api=alsa path=hw:0
    node 48 EnumFormat audio/raw formats: S16LE rate: 48000 channels: 2
    node 46 EnumFormat audio/raw formats: S32LE S24_32LE S24LE S16LE rate: 8000-768000 channels: 2
```

### The format that you really get

The list says what is possible. Only an open stream says what was negotiated. `pw_mic_probe` opens a `pw_stream` on a node, prints the negotiated format and the delay, throws the samples away, and leaves:

```console
$ ./pw_mic_probe alsa_input.platform-snd_aloop.0.analog-stereo
state: connecting -> paused
format: 2 channels, 48000 Hz, node 59
state: paused -> streaming
buffer 0: 2048 samples, peak -inf dBFS, delay 1056 ticks of 1/48000 s
```

A peak of −∞ dBFS is a precise diagnosis: the stream runs, but it contains digital silence. A real microphone always has some noise. Digital silence means a mute switch, a wrong route, or, here, a loopback into which nobody plays. The delay of 1056 frames at 48 kHz is 22 ms.

## The same list in other languages

| Language | ALSA | PipeWire | PulseAudio | Remark |
|---|---|---|---|---|
| C | alsa-lib | libpipewire | libpulse | Complete |
| C++ | alsa-lib, RtAudio, PortAudio | libpipewire | libpulse | PortAudio shows ALSA and JACK names |
| Python | `pyalsaaudio`, `sounddevice` | `pw-dump` and `json` | `pulsectl` | `pulsectl` is the simplest for servers |
| Go | `/proc/asound`, cgo | `pw-dump` | `jfreymuth/pulse` | — |
| Rust | `alsa` crate, `cpal` | `pipewire` crate | `libpulse-binding` | `cpal` uses ALSA by default |
| Node.js | — | `pw-dump` | `pactl -f json list` | No maintained native module: start the tools |
| Any, with GStreamer | `GstDeviceMonitor` | Same | Same | One API for audio and video |

```bash
pactl -f json list sources | jq -r '.[] | select(.monitor_source == "") | .name'   # not monitors
```

[Chapter 33](../33-device-hotplug/README.md) and [Chapter 37](../37-application-debugging/README.md) contain complete programs in six languages.

## Choosing a device in an application

1. Use the default device of the server. The user has already chosen it, in one place, for all programs.
2. If the application has its own choice, store `node.name` and show `node.description`.
3. If the stored device is absent, use the default, and say so in the interface. Return to the preferred device when it comes back.
4. Never open `hw:` in a desktop application. It blocks the device for all other programs.
5. In an embedded or measuring system without a server, use `hw:CARD=id` and set each parameter explicitly.

| Failure | Message | Cause |
|---|---|---|
| Device busy | `EBUSY`, "Device or resource busy" | Another process has the only subdevice: `fuser -v /dev/snd/*` |
| Unknown name | `ENOENT`, "Unknown PCM" | Card absent, or mistake in the name |
| Refused format | `EINVAL`, "Sample format non available" | `hw:` does not convert: use `plughw:` to confirm |
| No card | "no soundcards found" | No driver, no permission on `/dev/snd`, or a container |
| No server | "Connection refused" | `XDG_RUNTIME_DIR` not set: `sudo`, SSH, a service |

## Tests

The programs of this chapter run in a virtual machine with a USB sound card emulated by QEMU (playback only) and with `snd-aloop` for the capture. LAB-HW-02 covers ALSA, and LAB-HW-03 covers PipeWire. `alsabat` found its 1000 Hz tone through the loopback. No microphone of a real machine was recorded. Bluetooth, SOF microphones, and HDMI audio were not tested.

## Summary

- ALSA counts converters, PipeWire counts nodes, PulseAudio counts sources and sinks, and JACK counts ports. The lists differ for good reasons.
- `/proc/asound/cardN/stream0` gives the real rates of a USB microphone without opening it.
- In C, use the control interface to list, and `snd_pcm_hw_params_test_*` on `hw:` to know the limits.
- In PipeWire, a missing microphone is usually a profile or a route, not a driver.
- The PipeWire API is asynchronous. `pw_core_sync` marks the end of each step.
- Store names, never numbers. Prefer the default device of the server.
