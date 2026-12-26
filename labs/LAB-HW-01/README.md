# LAB-HW-01: Complete PCI and USB hardware inventory

## Objective

Produce a machine-readable inventory of the PCI and USB devices, with their drivers, from sysfs only, and check it against `lspci`.

## Prerequisites

The image `multimedia-lab`, or any Linux machine with Python 3 and `pciutils`. No root. The lab only reads. Reading: [Chapter 21](../../docs/21-linux-hardware-discovery/README.md).

## Source code

| File | Role |
|---|---|
| [`examples/hardware-discovery/sysfs_inventory.py`](../../examples/hardware-discovery/sysfs_inventory.py) | Inventory from sysfs, text or JSON |
| [`examples/hardware-discovery/hw_chain.c`](../../examples/hardware-discovery/hw_chain.c) | From a node to the hardware |
| [`labs/LAB-HW-01/run.sh`](../../labs/LAB-HW-01/run.sh) | Runs and compares |

## Procedure

```bash
tests/run.sh labs/LAB-HW-01/run.sh
python3 examples/hardware-discovery/sysfs_inventory.py | less      # directly on the host
```

1. Run the script. In a container, `/sys` shows the hardware of the host.
2. Open `results/hw/inventory.json`. Find the audio controller and its driver.
3. List the devices without a driver: `jq '.pci[] | select(.driver == null)' results/hw/inventory.json`.
4. Find your webcam in the USB list. Count its interfaces, and find its speed.
5. Compile `hw_chain.c` and run it on `/dev/video0` and `/dev/snd/controlC0`.

## Expected results

```console
PCI
  0000:00:02.0 8086:a7a0 VGA controller       driver=i915 iommu=0 irqs=1 active
  0000:00:1f.3 8086:51ca HDA audio            driver=snd_hda_intel iommu=15 irqs=1 suspended
  0000:02:00.0 10de:25bb 3D controller        driver=nvidia iommu=17 irqs=1 active
--- the two methods must agree
lspci: 25, sysfs: 25
PASS
```

## Validation

The number of PCI devices is the same with both methods, and it is not zero. Each multimedia device that you use has a driver.

## Troubleshooting

| Problem | Cause | Solution |
|---|---|---|
| `lsusb` prints nothing | No `/dev/bus/usb` in the container | The sysfs part is sufficient; or run on the host |
| Names are missing, only numbers | Old database of names | `sudo update-pciids`; the numbers are right |
| `driver=NONE` on a GPU | Module absent or blocked | `dmesg`, `lsmod`, Secure Boot |
| `Unable to load libkmod resources` | No modules directory in the container | Ignore |
