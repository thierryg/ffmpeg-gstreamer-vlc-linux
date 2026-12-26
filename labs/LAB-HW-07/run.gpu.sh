#!/bin/bash
# From the PCI bus to the APIs: what is each GPU, and who drives it?
python3 tools/hardware-inventory/hwinventory.py --only gpu || exit 1
echo "--- OpenGL and EGL, without a display"
eglinfo -B 2>/dev/null | grep -E 'core profile renderer' | sort -u
echo "--- Vulkan"; vulkaninfo --summary 2>/dev/null | grep -E 'deviceName|driverInfo|deviceType'
echo "--- OpenCL"; o=$(clinfo -l 2>/dev/null); echo "${o:-no OpenCL platform}"
echo "--- CPU"; make -s -C examples/gpu-detection cpu_features && examples/gpu-detection/cpu_features
