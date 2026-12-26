# hardware-inventory

Lists the CPU instruction sets, GPUs, codec engines, display outputs, V4L2 nodes, sound cards, and USB audio and video devices of a machine. It reads sysfs and procfs only: no root, no external program, no device is opened.

```bash
python3 tools/hardware-inventory/hwinventory.py                       # text
python3 tools/hardware-inventory/hwinventory.py --format markdown     # also json, csv
python3 tools/hardware-inventory/hwinventory.py --only gpu,video
python3 -m pytest -q tools/hardware-inventory/tests
```

Serial numbers are omitted unless `--serials` is given. This tool says which hardware is present and which driver is bound to it. It does not say what the hardware can do: use `capability-detector` for that.
