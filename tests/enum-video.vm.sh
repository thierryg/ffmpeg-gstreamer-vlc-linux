#!/bin/bash
# Chapter 23. VM_QEMU="-device virtio-gpu-pci,edid=on" adds a DRM device
rc=0
for l in LAB-HW-04 LAB-HW-05 LAB-HW-06; do echo "=== $l"; bash labs/$l/run.vm.sh || rc=1; done
if [ -e /dev/dri ]; then
    gcc -O2 -Wall -o /dev/shm/drm examples/video-enumeration/drm_enum.c $(pkg-config --cflags --libs libdrm) && /dev/shm/drm || rc=1
fi
echo "=== other tools"; D=$(v4l2-ctl --list-devices | grep -A1 '^vivid' | tail -1 | tr -d '\t ')
v4l2-compliance -d "$D" 2>&1 | tail -3; v4l2-sysfs-path | head -5; v4l2-ctl -d "$D" --get-fmt-video --get-parm | head -20
exit $rc
