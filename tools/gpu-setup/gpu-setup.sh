#!/bin/bash
# gpu-setup.sh: read-only assistant. Which GPU is here, which packages does it need for video, and
# what is missing? It installs nothing, needs no root, and loads no module.
#   gpu-setup.sh                     examine this computer
#   gpu-setup.sh -d debian|fedora|arch -v intel|intel-old|amd|nvidia     only print the packages
# Exit status: 0 everything necessary was found, 1 something is missing, 2 no GPU or wrong usage
set -u
distro='' vendor='' missing=0
while getopts d:v:h o; do
    case $o in d) distro=$OPTARG;; v) vendor=$OPTARG;; *) sed -n '2,7s/^# \{0,1\}//p' "$0"; exit 2;; esac
done
if [ -z "$distro" ]; then
    # shellcheck source=/dev/null
    . /etc/os-release
    case " ${ID:-} ${ID_LIKE:-} " in
        *" debian "*|*" ubuntu "*) distro=debian;; *" fedora "*|*" rhel "*) distro=fedora;;
        *" arch "*) distro=arch;; *) echo "unknown distribution, use -d"; exit 2;;
    esac
fi

# BOOK:packages
packages() {          # DISTRIBUTION VENDOR
    case $1-$2 in
        debian-intel)     echo intel-media-va-driver-non-free libmfx-gen1.2 libvpl2 mesa-vulkan-drivers \
                               firmware-intel-graphics;;
        debian-intel-old) echo i965-va-driver mesa-vulkan-drivers;;
        debian-amd)       echo mesa-va-drivers mesa-vulkan-drivers firmware-amd-graphics;;
        debian-nvidia)    echo nvidia-driver libnvidia-encode1 libnvcuvid1 nvidia-vaapi-driver;;
        fedora-intel)     echo intel-media-driver intel-vpl-gpu-rt mesa-vulkan-drivers;;
        fedora-intel-old) echo libva-intel-driver mesa-vulkan-drivers;;
        fedora-amd)       echo mesa-va-drivers-freeworld mesa-vulkan-drivers-freeworld;;
        fedora-nvidia)    echo akmod-nvidia xorg-x11-drv-nvidia-cuda libva-nvidia-driver;;
        arch-intel)       echo intel-media-driver vpl-gpu-rt vulkan-intel;;
        arch-intel-old)   echo libva-intel-driver vulkan-intel;;
        arch-amd)         echo mesa vulkan-radeon;;
        arch-nvidia)      echo nvidia-open nvidia-utils libva-nvidia-driver;;
        *) return 1;;
    esac
}
common() {
    case $1 in
        debian) echo vainfo vulkan-tools nvtop ffmpeg gstreamer1.0-plugins-bad vlc;;
        fedora) echo libva-utils vulkan-tools nvtop ffmpeg gstreamer1-plugins-bad-free vlc;;
        arch)   echo libva-utils vulkan-tools nvtop ffmpeg gst-plugins-bad gst-plugin-va vlc vlc-plugins-all;;
    esac
}
# BOOK:end
installer() { case $1 in debian) echo "sudo apt install";; fedora) echo "sudo dnf install";; arch) echo "sudo pacman -S";; esac; }
have() {
    case $distro in
        debian) dpkg-query -W -f '${Status}' "$1" 2>/dev/null | grep -q 'ok installed';;
        fedora) rpm -q "$1" >/dev/null 2>&1;; arch) pacman -Q "$1" >/dev/null 2>&1;;
    esac
}
if [ -n "$vendor" ]; then
    p=$(packages "$distro" "$vendor") || { echo "unknown combination: $distro $vendor"; exit 2; }
    echo "$(installer "$distro") $p $(common "$distro")"; exit 0
fi

row() { printf '  %-9s %s\n' "$1" "$2"; [ "$1" = MISSING ] && missing=1; return 0; }
found=0
# BOOK:detect
for card in /sys/class/drm/renderD*; do
    [ -e "$card/device/vendor" ] || continue
    found=1; node=/dev/dri/${card##*/}
    driver=$(basename "$(readlink -f "$card/device/driver")")
    case $(<"$card/device/vendor") in
        0x8086) v=intel;; 0x1002) v=amd;; 0x10de) v=nvidia;; *) v=other;;
    esac
    echo "$node: $v, kernel driver $driver, PCI ID $(<"$card/device/vendor"):$(<"$card/device/device")"
    # BOOK:end
    if [ -r "$node" ] && [ -w "$node" ]; then row OK "you can open the device"
    else row MISSING "no permission: sudo usermod -aG render,video \$USER, then log in again"; fi
    [ "$driver" = nouveau ] && row MISSING "nouveau has no usable video codecs: install the NVIDIA driver"
    [ "$v" = other ] && { row SKIP "use the V4L2 codecs of this SoC (chapter 24)"; continue; }
    for p in $(packages "$distro" "$v"); do
        if have "$p"; then row OK "package $p"; else row absent "package $p"; fi
    done
    if [ "$v" = nvidia ]; then
        if command -v nvidia-smi >/dev/null && nvidia-smi -L >/dev/null 2>&1; then row OK "the NVIDIA driver answers"
        else row MISSING "nvidia-smi does not answer: driver not loaded (Secure Boot? kernel headers?)"; fi
        for l in libnvidia-encode.so.1 libnvcuvid.so.1; do
            if ldconfig -p | grep -q "$l"; then row OK "$l"; else row MISSING "$l"; fi
        done
    elif command -v vainfo >/dev/null; then
        n=$(vainfo --display drm --device "$node" 2>/dev/null | grep -c VAEntrypoint)
        if [ "$n" -gt 2 ]; then row OK "VA-API: $n profile and entry point pairs"
        else row MISSING "VA-API driver for this GPU"; fi
    else row MISSING "vainfo, to test VA-API"; fi
done
[ $found = 0 ] && { echo "no render node in /dev/dri: no GPU, no kernel driver, or a container without --device"; exit 2; }
echo "Programs"
if command -v ffmpeg >/dev/null; then
    row OK "FFmpeg encoders: $(ffmpeg -hide_banner -encoders 2>/dev/null | grep -oE '[a-z0-9]+_(vaapi|nvenc|qsv|amf|vulkan)' | sort | tr '\n' ' ')"
else row MISSING ffmpeg; fi
if command -v gst-inspect-1.0 >/dev/null; then
    for p in va nvcodec qsv vulkan; do
        n=$(gst-inspect-1.0 "$p" 2>/dev/null | grep -cE '^  [a-z0-9]+: ')
        if [ "$n" -gt 0 ]; then row OK "GStreamer plug-in $p: $n elements"; else row absent "GStreamer plug-in $p: no element for this computer"; fi
    done
else row MISSING gst-inspect-1.0; fi
if command -v vlc >/dev/null; then
    row OK "VLC hardware modules: $(find /usr/lib* -path '*vlc/plugins*' \( -name '*vaapi*' -o -name '*vdpau*' -o -name '*nvdec*' \) -printf '%f ' 2>/dev/null)"
fi
echo "'absent' is information: another package can give the same function."
exit $missing
