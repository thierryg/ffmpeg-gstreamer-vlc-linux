# LAB-HW-07: Discover GPU Capabilities

## Objective

List the GPUs of a machine, the driver that controls each of them, their engines, and the graphics and compute APIs that answer. At the end, you can explain why two tools show different lists.

## Prerequisites

- The laboratory image, or `eglinfo` and `vulkaninfo` (packages `mesa-utils`, `vulkan-tools`), `clinfo`, `gcc`.
- [Chapter 24](../../docs/24-hardware-acceleration-discovery/README.md).

## Source code

- `run.gpu.sh` in this directory.
- `tools/hardware-inventory/hwinventory.py`: reads sysfs.
- `examples/gpu-detection/cpu_features.c`: run-time choice of a SIMD version.

## Procedure

1. Run the laboratory:

```bash
tests/run.sh labs/LAB-HW-07/run.gpu.sh
```

2. For each GPU, write the PCI identifiers, the kernel driver, and the render node.
3. Compare the list of the inventory with the list of Vulkan. Which entry is not a GPU?
4. On the host, start a video in a player and run `intel_gpu_top` or `nvidia-smi dmon`. Which engine works?

## Expected results

```text
[gpu] /dev/dri/renderD128 Intel Corporation Raptor Lake-P [Iris Xe Graphics]
    driver: i915
    id: 8086:a7a0
    node: /dev/dri/renderD128
    engines: bcs0 rcs0 vcs0 vcs1 vecs0
[gpu] /dev/dri/renderD129 NVIDIA Corporation GA107GLM [RTX A500 Laptop GPU]
    driver: nvidia
    id: 10de:25bb
    node: /dev/dri/renderD129
OpenGL core profile renderer: Mesa Intel(R) Iris(R) Xe Graphics (RPL-P)
OpenGL core profile renderer: llvmpipe (LLVM 19.1.7, 256 bits)
  deviceName         = Intel(R) Iris(R) Xe Graphics (RPL-P)
  driverInfo         = Mesa 25.0.7-2+deb13u1
  deviceName         = llvmpipe (LLVM 19.1.7, 256 bits)
  driverInfo         = Mesa 25.0.7-2+deb13u1 (LLVM 19.1.7)
--- OpenCL
no OpenCL platform
blend of a 1920x1080 plane: scalar 1.43 ms, dispatched 0.51 ms, x2.8, identical: yes
```

`llvmpipe` is a Vulkan and OpenGL driver that runs on the CPU. An application that takes the first device without reading its type can use it by accident.

## Validation

- Each GPU of `lspci -nn` appears one time in the inventory with a driver.
- `cpu_features` prints `identical: yes`.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| No render node in the container | The device was not given | `--device /dev/dri/renderD128` and the group of the node |
| NVIDIA absent from the Vulkan list | The ICD needs X11 libraries | Use a manifest with `libEGL_nvidia.so.0`; see `tests/accel-gpu.gpu.sh` |
| `driver: None` | No module bound | `lspci -nnk`, then `dmesg` for the firmware |
| `clinfo: no platform` | No OpenCL driver installed | `intel-opencl-icd`, `mesa-opencl-icd`, or the NVIDIA driver |
