# GPU Setup: Packages and Activation

This appendix answers three practical questions for each GPU: **which** support can FFmpeg, GStreamer, VLC, and the other programs use, **which package** contains it, and **how to activate** it. The theory is in Chapters [24](../24-hardware-acceleration-discovery/README.md) to [28](../28-zero-copy-and-memory-management/README.md); what a given GPU really does is in [Chapter 34](../34-hardware-compatibility/README.md).

> [!NOTE]
> **Tested:** Intel Iris Xe and NVIDIA RTX A500 with the Debian 13 packages. The names of the other packages were checked in the package databases of Debian and Arch and in the RPM Fusion guide on December 26, 2026; the installation on Fedora, Arch, AMD GPUs, and ARM boards was **not** tested.

## The five layers

Video on a GPU works only when all five layers are present. Search the problem from the bottom to the top.

```mermaid
---
title: The layers and their packages
---
flowchart BT
  F["1. Firmware: firmware-*, linux-firmware"]:::hw --> K["2. Kernel driver: i915, xe, amdgpu, nvidia"]:::kernel
  K --> P["3. Permission: /dev/dri/renderD*, group render"]:::sec
  P --> U["4. User-space driver: iHD, radeonsi, libnvidia-encode, RADV"]:::kernel
  U --> A["5. Application compiled with this API"]:::user
```

| Layer | Check | Typical symptom |
|---|---|---|
| Firmware | `journalctl -k \| grep -iE 'firmware\|huc\|guc'` | Decoding works, encoding fails |
| Kernel | `lspci -k -d ::03xx`, `ls /dev/dri` | No `renderD128` |
| Permission | `test -w /dev/dri/renderD128; echo $?` | Works with `sudo` only |
| User-space driver | `vainfo --display drm --device /dev/dri/renderD128` | `vaInitialize failed` |
| Application | `ffmpeg -encoders`, `gst-inspect-1.0 va` | `Unknown encoder` |

## Start here: the assistant

`tools/gpu-setup/gpu-setup.sh` reads the computer, checks the layers, and names the packages. It installs nothing.

```bash
tools/gpu-setup/gpu-setup.sh                       # this computer
tools/gpu-setup/gpu-setup.sh -d fedora -v amd      # only the command for another one
```

```text
/dev/dri/renderD128: intel, kernel driver i915, PCI ID 0x8086:0xa7a0
  OK        you can open the device
  OK        package intel-media-va-driver-non-free
  OK        package libmfx-gen1.2
  OK        VA-API: 59 profile and entry point pairs
/dev/dri/renderD129: nvidia, kernel driver nvidia, PCI ID 0x10de:0x25bb
  OK        the NVIDIA driver answers
  OK        libnvidia-encode.so.1
Programs
  OK        GStreamer plug-in va: 18 elements
  OK        GStreamer plug-in nvcodec: 17 elements
```

```bash file=tools/gpu-setup/gpu-setup.sh tag=detect
for card in /sys/class/drm/renderD*; do
    [ -e "$card/device/vendor" ] || continue
    found=1; node=/dev/dri/${card##*/}
    driver=$(basename "$(readlink -f "$card/device/driver")")
    case $(<"$card/device/vendor") in
        0x8086) v=intel;; 0x1002) v=amd;; 0x10de) v=nvidia;; *) v=other;;
    esac
    echo "$node: $v, kernel driver $driver, PCI ID $(<"$card/device/vendor"):$(<"$card/device/device")"
```

## Which support for which program

● = supported, ○ = partial or by a detour, — = no.

| API | GPU | FFmpeg | GStreamer | VLC 3 | mpv | OBS | Browsers |
|---|---|:-:|:-:|:-:|:-:|:-:|:-:|
| VA-API | Intel, AMD; NVIDIA decode by a bridge | ● | ● `va` | ● | ● | ● | ● |
| NVDEC, NVENC | NVIDIA | ● | ● `nvcodec` | ○ encode by FFmpeg | ● | ● | ○ by the VA-API bridge |
| QSV (Intel VPL) | Intel | ● | ● `qsv` | — | — | ● | — |
| Vulkan Video | All, recent drivers | ● | ● `vulkan` | — | ● | — | ○ |
| VDPAU | NVIDIA, old AMD; X11 only | ● decode | — | ● | ● | — | ○ old |
| AMF | AMD | ● | — (Windows only) | — | — | ○ | — |
| V4L2 M2M, stateless | ARM SoCs | ● stateful | ● both | — | ○ | — | ○ |
| CUDA, OpenCL, Vulkan filters | NVIDIA; all; all | ● | ● CUDA, Vulkan | — | ● shaders | — | — |
| OpenGL | All | — | ● `opengl` | ● display | ● | ● | ● |

| GPU | Use first | Second choice | Avoid |
|---|---|---|---|
| Intel, Broadwell (2014) and later | VA-API with `iHD` | QSV for more rate control options | The old `i965` driver |
| Intel, before Broadwell | VA-API with `i965` | — | QSV |
| AMD | VA-API with Mesa | Vulkan Video | AMF, unless you need its quality options |
| NVIDIA, vendor driver | NVENC, NVDEC | Vulkan Video | VDPAU, `nouveau` |
| Raspberry Pi 4, 5 | V4L2 | — | — |
| NVIDIA Jetson | NVIDIA GStreamer elements, `nvv4l2` | `jetson-ffmpeg` | Desktop NVENC options |

## Intel

### Packages

| Function | Debian 13 | Ubuntu 24.04 and later | Fedora | Arch |
|---|---|---|---|---|
| VA-API, Broadwell and later | `intel-media-va-driver-non-free` (section non-free) | the same (multiverse) | `intel-media-driver` (RPM Fusion nonfree) | `intel-media-driver` |
| Same, free part: decoding, few encoders | `intel-media-va-driver` | the same | `libva-intel-media-driver` | — |
| VA-API, older GPUs | `i965-va-driver` | the same, `-shaders` | `libva-intel-driver` (RPM Fusion free) | `libva-intel-driver` |
| QSV, 11th generation and later | `libmfx-gen1.2`, `libvpl2` | `libmfx-gen1.2`, `libvpl2` | `intel-vpl-gpu-rt`, `libvpl` | `vpl-gpu-rt`, `libvpl` |
| QSV, older | — (removed) | `libmfx1` in older releases | — | `intel-media-sdk` |
| Vulkan | `mesa-vulkan-drivers` | the same | `mesa-vulkan-drivers` | `vulkan-intel` |
| OpenCL | `intel-opencl-icd` (not in Debian 13) | `intel-opencl-icd` | `intel-compute-runtime` | `intel-compute-runtime` |
| Firmware | `firmware-intel-graphics` (non-free-firmware) | `linux-firmware` | `intel-gpu-firmware` | `linux-firmware` |
| Tools | `vainfo`, `intel-gpu-tools`, `libvpl-tools` | the same | `libva-utils`, `igt-gpu-tools` | `libva-utils`, `intel-gpu-tools` |

### Activation

```bash
# Debian: add the sections, then install
sudo sed -i 's/^Components: main.*/Components: main contrib non-free non-free-firmware/' \
    /etc/apt/sources.list.d/debian.sources
sudo apt update
sudo apt install intel-media-va-driver-non-free libmfx-gen1.2 vainfo intel-gpu-tools
export LIBVA_DRIVER_NAME=iHD                     # only when the wrong driver is selected

# HuC firmware: needed by low-power encoders. 2 = HuC, 3 = GuC and HuC. Automatic since Gen 12
echo 'options i915 enable_guc=3' | sudo tee /etc/modprobe.d/i915.conf
sudo update-initramfs -u && sudo reboot
sudo dmesg | grep -i huc                         # "HuC: authenticated"
```

- Arc GPUs need kernel 6.2 or later; Battlemage needs the `xe` driver, 6.12 or later.
- `xe` replaces `i915` for new GPUs. The VA-API side is the same.

## AMD

### Packages

| Function | Debian 13 | Ubuntu | Fedora | Arch |
|---|---|---|---|---|
| VA-API | `mesa-va-drivers` | `mesa-va-drivers` | **`mesa-va-drivers-freeworld`** (RPM Fusion) | `mesa` |
| Vulkan, Vulkan Video (RADV) | `mesa-vulkan-drivers` | the same | `mesa-vulkan-drivers-freeworld` | `vulkan-radeon` |
| VDPAU (old) | `mesa-vdpau-drivers` | the same | — | — |
| OpenCL | `mesa-opencl-icd` (rusticl), `rocm-opencl-icd` | the same, or the AMD repository | `mesa-libOpenCL`, `rocm-opencl` | `opencl-mesa`, `rocm-opencl-runtime` |
| Firmware | `firmware-amd-graphics` (non-free-firmware) | `linux-firmware` | `amd-gpu-firmware` | `linux-firmware` |
| AMF | — | Packages of the AMD driver | — | `amf-headers` + AMD runtime |
| Tools | `vainfo`, `radeontop`, `nvtop` | the same | `libva-utils`, `radeontop` | `amdgpu_top` |

### Activation

```bash
# Fedora removes H.264, HEVC, and VC-1 from its own Mesa. Take the complete one from RPM Fusion:
sudo dnf install mesa-va-drivers-freeworld
sudo dnf swap mesa-vulkan-drivers{,-freeworld}

vainfo --display drm --device /dev/dri/renderD128 | grep -E 'H264|HEVC|AV1'
RADV_PERFTEST=video_decode,video_encode vulkaninfo | grep VIDEO      # only for older Mesa versions
RUSTICL_ENABLE=radeonsi clinfo -l                                     # OpenCL by Mesa
```

No VA-API line for H.264, although the GPU can decode it, means "Mesa without the patented codecs": Fedora, openSUSE, and some containers.

## NVIDIA

### Packages

| Function | Debian 13 (550) | Ubuntu | Fedora (RPM Fusion) | Arch |
|---|---|---|---|---|
| Kernel driver | `nvidia-driver`, or `nvidia-open-kernel-dkms` | `nvidia-driver-580`, `-open`, `-server` | `akmod-nvidia` | `nvidia-open`, `nvidia-open-dkms` |
| NVENC | `libnvidia-encode1` | `libnvidia-encode-580` | `xorg-x11-drv-nvidia-cuda-libs` | `nvidia-utils` |
| NVDEC | `libnvcuvid1` | `libnvidia-decode-580` | the same | `nvidia-utils` |
| Optical flow | `libnvidia-opticalflow1` | `libnvidia-extra-580` | the same | `nvidia-utils` |
| CUDA | `libcuda1` | `libnvidia-compute-580` | `xorg-x11-drv-nvidia-cuda` | `nvidia-utils`, `cuda` |
| VA-API bridge, decode only | `nvidia-vaapi-driver` | the same | `libva-nvidia-driver` | `libva-nvidia-driver` |
| Containers | `nvidia-container-toolkit`, from the NVIDIA repository | the same | the same | `nvidia-container-toolkit` |

### Activation

```bash
sudo apt install linux-headers-amd64 nvidia-driver libnvidia-encode1 libnvcuvid1     # Debian
sudo ubuntu-drivers install                                                          # Ubuntu
sudo dnf install akmod-nvidia xorg-x11-drv-nvidia-cuda                               # Fedora
nvidia-smi -q | grep -iE 'driver version|encoder|decoder'

# Secure Boot refuses unsigned modules: "Key was rejected by service"
mokutil --sb-state
sudo mokutil --import /var/lib/dkms/mok.pub      # reboot, "Enroll MOK", then the module loads

# Wayland and DRM: needed for zero-copy display
cat /sys/module/nvidia_drm/parameters/modeset    # Y. If not: options nvidia_drm modeset=1

# VA-API bridge: for VLC, Firefox, and other programs without NVDEC
LIBVA_DRIVER_NAME=nvidia NVD_BACKEND=direct vainfo
```

- **NVENC needs `nvidia_uvm`.** After a suspend, or on a server without a display, run `sudo nvidia-modprobe -u -c=0` when CUDA answers "unknown error".
- The version of `nv-codec-headers` used to compile FFmpeg must not be newer than the driver. FFmpeg says "Driver does not support the required nvenc API version": update the driver, or compile with older headers.
- Consumer GPUs limit the number of simultaneous encoding sessions. The number depends on the driver.
- `nouveau` has no usable NVENC or NVDEC.

## Laptops with two GPUs

| Need | Method |
|---|---|
| Which node is which GPU? | `ls -l /dev/dri/by-path`, `udevadm info /dev/dri/renderD129` |
| FFmpeg, VA-API | `-vaapi_device /dev/dri/renderD128`, or `-init_hw_device vaapi=va:,vendor_id=0x8086` |
| FFmpeg, NVIDIA | `-hwaccel_device 0`, `-gpu 0` |
| GStreamer | Each GPU has its elements: `varenderD129h264enc`, `nvh264device1enc` |
| OpenGL and Vulkan programs | `DRI_PRIME=1`, or `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia` |
| VLC | `--avcodec-hw=vaapi_drm`, `LIBVA_DRIVER_NAME` |
| Energy | Use the integrated GPU for video; it does not wake up the other one |

The numbers of `card*` and `renderD*` can change at each boot. Use the path or the PCI identifier in a service.

## ARM boards

| Board | Kernel and packages | FFmpeg | GStreamer |
|---|---|---|---|
| Raspberry Pi 4 | Raspberry Pi OS, `bcm2835-codec` | `h264_v4l2m2m` | `v4l2h264dec`, `v4l2h264enc` |
| Raspberry Pi 5 | HEVC decoder only (`rpi-hevc-dec`), no encoder | `-hwaccel drm`, version of the vendor | `v4l2slh265dec` |
| Rockchip RK3588 | Mainline: `rkvdec2`, `hantro`; vendor: MPP | `ffmpeg-rockchip` (vendor) | `v4l2sl*`; `mpph264enc` (vendor) |
| NVIDIA Jetson | JetPack, `nvidia-l4t-multimedia` | `jetson-ffmpeg` | `nvv4l2decoder`, `nvv4l2h264enc` |
| NXP i.MX 8 | `hantro`, `imx-vpu` | `v4l2m2m` | `v4l2*`, `v4l2sl*` |
| Qualcomm | `venus`, `iris`, firmware `qcom` | `v4l2m2m` | `v4l2*` |

## Activate in each program

### FFmpeg

```bash
ffmpeg -hide_banner -hwaccels
ffmpeg -hide_banner -encoders | grep -E 'vaapi|nvenc|qsv|vulkan|amf|v4l2m2m'
```

| Support | Debian, Ubuntu | Fedora | Compile option |
|---|---|---|---|
| VA-API, VDPAU | Included | `ffmpeg` of RPM Fusion (`ffmpeg-free` lacks H.264 and HEVC) | `--enable-vaapi`, automatic with `libva-dev` |
| NVENC, NVDEC, CUDA | Included | RPM Fusion | `nv-codec-headers`, automatic |
| QSV | Included | RPM Fusion | `--enable-libvpl` |
| Vulkan | Included | RPM Fusion | `--enable-vulkan`, `--enable-libshaderc` or `glslc` |
| AMF | — | — | `--enable-amf` with `amf-headers` |
| `scale_npp` | — | — | `--enable-nonfree --enable-libnpp`: the program cannot be distributed. `scale_cuda` does the same |

```bash
# One command for each API: H.264 input, HEVC output, everything on the GPU
ffmpeg -hwaccel vaapi -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720 \
    -c:v hevc_vaapi -qp 24 vaapi.mp4
ffmpeg -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 \
    -c:v hevc_nvenc -preset p5 -cq 24 nvenc.mp4
ffmpeg -hwaccel qsv -hwaccel_output_format qsv -i in.mp4 -vf scale_qsv=1280:720 \
    -c:v hevc_qsv -global_quality 24 qsv.mp4
ffmpeg -init_hw_device vulkan=vk -hwaccel vulkan -hwaccel_output_format vulkan -i in.mp4 \
    -vf scale_vulkan=1280:720 -c:v hevc_vulkan vulkan.mp4
```

### GStreamer

| Plug-in | Package Debian | Fedora | Arch | Appears when |
|---|---|---|---|---|
| `va` | `gstreamer1.0-plugins-bad` | `gstreamer1-plugins-bad-free` | `gst-plugin-va` | A VA-API driver works |
| `nvcodec` | the same | the same | `gst-plugins-bad` | `libnvcuvid` and `libnvidia-encode` are found |
| `qsv` | the same | the same | `gst-plugins-bad` | An Intel GPU is found |
| `vulkan` | the same | the same | `gst-plugins-bad` | A Vulkan driver works |
| `v4l2codecs` | the same | the same | `gst-plugins-bad` | A stateless decoder exists |
| `video4linux2` | `-good` | `-good` | `gst-plugins-good` | A stateful codec exists (`v4l2h264dec`) |
| `vaapi` (old) | `gstreamer1.0-vaapi` | `gstreamer1-vaapi` | — | **Removed in 1.28**: use `va` |

The registry remembers the result of the first scan. After a new driver or a new permission, delete it:

```bash
rm -f ~/.cache/gstreamer-1.0/registry.*.bin
gst-inspect-1.0 va; gst-inspect-1.0 nvcodec
# Encoders have rank 0: write them. Decoders: prefer the GPU for all programs of the session
export GST_PLUGIN_FEATURE_RANK=vah264dec:MAX,vah265dec:MAX,nvh264dec:MAX
gst-launch-1.0 filesrc location=in.mp4 ! qtdemux ! h264parse ! vah264dec ! vapostproc \
    ! 'video/x-raw(memory:VAMemory),width=1280,height=720' ! vah265enc ! h265parse ! mp4mux \
    ! filesink location=out.mp4
```

### VLC

| | Packages |
|---|---|
| Debian, Ubuntu | `vlc-plugin-base` contains VA-API and VDPAU; `vlc-plugin-video-output` the displays |
| Fedora | `vlc`, `vlc-plugin-ffmpeg`; complete FFmpeg of RPM Fusion |
| Arch | `vlc`, `vlc-plugin-ffmpeg`, or `vlc-plugins-all`: since 2025, plug-ins are separate packages |

```bash
vlc --avcodec-hw=any in.mp4                      # with a display
cvlc --avcodec-hw=vaapi_drm in.mp4               # without a display, server
vlc -vv --avcodec-hw=any in.mp4 2>&1 | grep -iE 'hw decoder|vaapi|vdpau'
```

In the interface: *Tools > Preferences > Input / Codecs > Hardware-accelerated decoding*. To encode: `venc=avcodec{codec=h264_nvenc}` in the `transcode` module ([Chapter 27](../27-vlc-hardware-acceleration/README.md)).

### Other programs

| Program | Activation |
|---|---|
| mpv | `hwdec=auto-safe` in `~/.config/mpv/mpv.conf`; `vaapi`, `nvdec`, `vulkan`; key **Ctrl+h** |
| OBS Studio | Output > Encoder: "FFmpeg VA-API", "NVIDIA NVENC", "QuickSync". Flatpak: extensions of the GPU driver |
| Firefox | `about:support` > "Hardware video decoding"; `media.ffmpeg.vaapi.enabled` |
| Chromium | `chrome://gpu`; `--enable-features=AcceleratedVideoDecodeLinuxGL` in recent versions |
| HandBrake | QSV, NVENC, and VCN depend on the build; the Flatpak has a plug-in for Intel |
| Jellyfin | Dashboard > Playback; its package contains its own FFmpeg |
| Blender, OpenCV | Compilation options: CUDA, FFmpeg |
| Flatpak programs | `org.freedesktop.Platform.GL.*`, `org.freedesktop.Platform.VAAPI.Intel`, `...ffmpeg-full` |

### Containers and services

```bash
# Intel, AMD: the device and its group number (the name does not exist in the container)
docker run --device /dev/dri/renderD128 --group-add "$(stat -c %g /dev/dri/renderD128)" IMAGE vainfo
# NVIDIA: the toolkit on the host, "video" for NVENC and NVDEC
sudo nvidia-ctk runtime configure --runtime=docker && sudo systemctl restart docker
docker run --gpus all -e NVIDIA_DRIVER_CAPABILITIES=compute,video,utility IMAGE nvidia-smi
```

The VA-API driver must be **in the image**; the NVIDIA libraries come from the **host**. For a systemd service: `SupplementaryGroups=render video`, and `DeviceAllow=/dev/dri/renderD128 rw` when `PrivateDevices` or `DevicePolicy=closed` is set.

## Prove it

An encoder in a list is not a working encoder. Encode one second:

```bash
for e in h264_vaapi hevc_vaapi av1_vaapi h264_nvenc hevc_nvenc av1_nvenc h264_qsv hevc_qsv; do
    case $e in *vaapi) o=(-vaapi_device /dev/dri/renderD128 -vf "format=nv12,hwupload");; *) o=();; esac
    ffmpeg -v error -f lavfi -i testsrc2=1280x720:d=1 "${o[@]}" -c:v "$e" -f null - 2>/dev/null \
        && echo "$e works" || echo "$e fails"
done
tools/capability-detector/capdetect.py          # complete matrix with evidence
```

Then look at the engine during a real job: `intel_gpu_top`, `nvtop`, `nvidia-smi dmon -s u`, `amdgpu_top`.

## Problems

| Message | Cause | Solution |
|---|---|---|
| `/dev/dri/renderD128: Permission denied` | Group | `sudo usermod -aG render,video $USER`, then a new login |
| No `/dev/dri` | Driver not loaded, virtual machine, `nomodeset` | `lspci -k`; remove `nomodeset`; passthrough |
| `vaInitialize failed with error code -1` | No driver for this GPU | Package of your vendor, `LIBVA_DRIVER_NAME` |
| `No VA display found` with two GPUs | Wrong node | `-vaapi_device /dev/dri/renderD129` |
| `Cannot load libnvidia-encode.so.1` | Encoding package missing | `libnvidia-encode1`; in a container, capability `video` |
| `No capable devices found` (NVENC) | Codec or format not supported, too many sessions | `-pix_fmt yuv420p`, fewer sessions |
| `Error creating a MFX session: -9` | No VPL runtime | `libmfx-gen1.2` or `vpl-gpu-rt` |
| `Unknown encoder 'h264_nvenc'` | FFmpeg without this API | Other package or compilation |
| `no element "vah264enc"` | Plug-in or driver missing, old registry | Install, then delete the registry |
| VA-API without H.264 | Mesa without patented codecs | `mesa-va-drivers-freeworld` |
| `Key was rejected by service` | Secure Boot | Enroll the MOK key |
| Fast, but the processor is at 100 % | Silent fallback to software | Check the log and the engine; [Chapter 25](../25-ffmpeg-hardware-acceleration/README.md) |

## Summary

- Five layers: firmware, kernel driver, permission, user-space driver, application.
- Intel: `intel-media-va-driver-non-free` and `libmfx-gen1.2`. AMD: Mesa, complete version. NVIDIA: vendor driver, plus the encoding and decoding libraries.
- Most distributions already compile the APIs in FFmpeg and GStreamer. The missing part is almost always the driver or the permission.
- Delete the GStreamer registry after each change of driver.
- Encode one second to prove the support.
