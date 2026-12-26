#!/usr/bin/env python3
"""sysfs_inventory.py: hardware inventory for multimedia, read from sysfs only. No root, no
external command, no device opened: it is safe on a production machine.

    ./sysfs_inventory.py [--json] [--serials]      serial numbers are hidden by default
"""

import argparse
import json
import os
import re
from pathlib import Path

SYS = Path("/sys")
PCI_CLASSES = {
    "0x0300": "VGA controller",
    "0x0302": "3D controller",
    "0x0380": "display controller",
    "0x0400": "video device",
    "0x0401": "audio device",
    "0x0403": "HDA audio",
    "0x0480": "multimedia device",
    "0x0c03": "USB controller",
    "0x0280": "network",
    "0x0200": "ethernet",
    "0x0108": "NVMe",
    "0x1200": "accelerator",
}
USB_CLASSES = {
    "01": "audio",
    "02": "communication",
    "03": "HID",
    "08": "storage",
    "09": "hub",
    "0a": "CDC data",
    "0e": "video",
    "e0": "wireless",
    "ef": "miscellaneous",
    "ff": "vendor",
}


def read(path, default=None):
    try:
        return Path(path).read_text(errors="replace").strip()
    except OSError:  # absent, or readable by root only
        return default


def link(path):
    return os.path.basename(os.readlink(path)) if os.path.islink(path) else None


# BOOK:chain
def chain(device):
    """All the parents of a device, from the node up to the root: this is the physical path."""
    out, d = [], Path(device).resolve()
    while d != SYS / "devices" and d != d.parent:
        if (d / "uevent").exists():
            out.append(
                {"name": d.name, "bus": link(d / "subsystem"), "driver": link(d / "driver")}
            )
        d = d.parent
    return out


def media_nodes():
    found = []
    for cls, pattern in (
        ("sound", "card*"),
        ("video4linux", "*"),
        ("media", "*"),
        ("drm", "card*"),
        ("drm", "renderD*"),
        ("hidraw", "*"),
        ("cec", "*"),
    ):
        # the Media Controller is registered as a bus and not as a class
        base = SYS / "bus/media/devices" if cls == "media" else SYS / "class" / cls
        for d in sorted(base.glob(pattern)):
            if cls == "drm" and "-" in d.name:  # card1-HDMI-A-1: a connector
                continue
            uevent = dict(
                l.split("=", 1) for l in (read(d / "uevent") or "").splitlines() if "=" in l
            )
            levels = chain(d)
            driver = next((x["driver"] for x in levels if x["driver"]), None)
            found.append(
                {
                    "class": cls,
                    "name": d.name,
                    "node": uevent.get("DEVNAME"),
                    "label": read(d / "name") or read(d / "id"),
                    "driver": driver,
                    "path": levels,
                }
            )
    return found


# BOOK:end


# BOOK:pci
def pci():
    out = []
    for d in sorted((SYS / "bus/pci/devices").glob("*")):
        cls = (read(d / "class") or "")[:6]
        bars = []
        for i, line in enumerate((read(d / "resource") or "").splitlines()[:6]):
            start, end, flags = (int(x, 16) for x in line.split())
            if end:
                bars.append(
                    {
                        "bar": i,
                        "bytes": end - start + 1,
                        "type": (
                            "io"
                            if flags & 0x100
                            else "mem64-prefetch" if flags & 0x102000 == 0x102000 else "mem"
                        ),
                    }
                )
        out.append(
            {
                "address": d.name,
                "id": f"{(read(d / 'vendor') or '')[2:]}:{(read(d / 'device') or '')[2:]}",
                "subsystem": f"{(read(d / 'subsystem_vendor') or '')[2:]}:{(read(d / 'subsystem_device') or '')[2:]}",
                "class": PCI_CLASSES.get(cls, cls),
                "driver": link(d / "driver"),
                "link": f"{read(d / 'current_link_speed', '-')} x{read(d / 'current_link_width', '-')}",
                "iommu_group": link(d / "iommu_group"),
                "numa_node": read(d / "numa_node"),
                "irqs": len(list((d / "msi_irqs").glob("*"))) or (read(d / "irq") != "0") * 1,
                "power": read(d / "power/runtime_status"),
                "bars": bars,
            }
        )
    return out


# BOOK:end


# BOOK:usb
def usb(show_serial):
    out = []
    for d in sorted((SYS / "bus/usb/devices").glob("*")):
        if ":" in d.name:  # an interface, handled below
            continue
        interfaces = []
        for i in sorted(d.glob(f"{d.name}:*")):
            eps = [
                {
                    "address": e.name[3:],
                    "type": read(e / "type"),
                    "max_packet": read(e / "wMaxPacketSize"),
                    "interval": read(e / "interval"),
                }
                for e in sorted(i.glob("ep_*"))
            ]
            interfaces.append(
                {
                    "name": i.name,
                    "class": USB_CLASSES.get(read(i / "bInterfaceClass")),
                    "subclass": read(i / "bInterfaceSubClass"),
                    "driver": link(i / "driver"),
                    "active_alt_setting": (read(i / "bAlternateSetting") or "").strip(),
                    "endpoints": eps,
                }
            )
        serial = read(d / "serial")
        out.append(
            {
                "port": d.name,
                "id": f"{read(d / 'idVendor')}:{read(d / 'idProduct')}",
                "product": read(d / "product"),
                "speed_mbit": read(d / "speed"),
                "usb": read(d / "version"),
                "max_power": read(d / "bMaxPower"),
                "serial": serial if show_serial or not serial else "(hidden)",
                "autosuspend": read(d / "power/control"),
                "interfaces": interfaces,
            }
        )
    return out


# BOOK:end


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--serials", action="store_true")
    a = ap.parse_args()
    data = {
        "kernel": os.uname().release,
        "machine": os.uname().machine,
        "device_tree": read("/proc/device-tree/model"),
        "pci": pci(),
        "usb": usb(a.serials),
        "platform": sorted(p.name for p in (SYS / "bus/platform/devices").glob("*")),
        "i2c": sorted(
            f"{p.name} {read(p / 'name')}"
            for p in (SYS / "bus/i2c/devices").glob("*")
            if not re.match(r"i2c-\d+$", p.name)
        ),
        "nodes": media_nodes(),
    }
    if a.json:
        print(json.dumps(data, indent=1))
        return
    print(
        f"kernel {data['kernel']} {data['machine']}  board: {data['device_tree'] or 'ACPI or none'}"
    )
    print("\nPCI")
    for d in data["pci"]:
        print(
            f"  {d['address']} {d['id']} {d['class']:<20} driver={d['driver'] or 'NONE'} "
            f"iommu={d['iommu_group'] or '-'} irqs={d['irqs']} {d['power']}"
        )
    print("\nUSB")
    for d in data["usb"]:
        print(f"  {d['port']:<8} {d['id']} {d['speed_mbit']:>5} Mbit/s  {d['product']}")
        for i in d["interfaces"]:
            print(
                f"      {i['name']:<12} {i['class'] or '?':<8} driver={i['driver'] or 'NONE'} "
                f"alt={i['active_alt_setting']} endpoints={len(i['endpoints'])}"
            )
    print("\nNodes")
    for n in data["nodes"]:
        path = " < ".join(f"{x['name']}[{x['driver'] or x['bus'] or ''}]" for x in n["path"][1:5])
        print(
            f"  {'/dev/' + n['node'] if n['node'] else n['name']:<20} {n['label'] or '':<24} {path}"
        )


if __name__ == "__main__":
    main()
