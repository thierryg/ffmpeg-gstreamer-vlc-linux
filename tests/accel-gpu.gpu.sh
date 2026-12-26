#!/bin/bash
# Compile and run the GPU detection and VA-API programs on the GPUs of the host.
cd examples/gpu-detection || exit 1
rc=0
make -s 2>&1 | grep -E 'error|warning' && rc=1
for p in "./va_enum -f" ./nvcaps ./vk_video ./vpl_caps ./cpu_features; do
    echo "--- $p"; $p 2>/dev/null; s=$?
    # a machine without this vendor is not a failure of the program
    [ $s = 0 ] && echo "PASS $p" || { echo "exit $s: $p"; case $p in ./cpu_features) rc=1;; esac; }
done
echo "--- ANV with its video options"; ANV_DEBUG=video-decode,video-encode ./vk_video 2>/dev/null | head -14
echo "--- NVIDIA Vulkan Video, without an X server"
printf '%s' '{"file_format_version":"1.0.0","ICD":{"library_path":"libEGL_nvidia.so.0","api_version":"1.4"}}' > /tmp/nv.json
if [ -e /dev/nvidia0 ]; then
    export VK_ICD_FILENAMES=/tmp/nv.json
    ./vk_video
    F="ffmpeg9 -hide_banner -v error -y -init_hw_device vulkan=v"
    $F -f lavfi -i testsrc2=s=1280x720:d=2 -vf format=nv12,hwupload -c:v h264_vulkan /tmp/a.mp4 &&
    $F -hwaccel vulkan -hwaccel_output_format vulkan -i /tmp/a.mp4 -f null - && echo "PASS Vulkan Video" || rc=1
    unset VK_ICD_FILENAMES
fi
if [ -e /dev/dri/renderD128 ]; then
    cd ../hardware-acceleration/vaapi || exit 1
    # shellcheck disable=SC2046
    gcc -O2 -Wall va_scale.c -o va_scale $(pkg-config --cflags --libs libva libva-drm) && ./va_scale || rc=1
    cd ../zero-copy && make -s va_dmabuf && ./va_dmabuf || rc=1
fi
exit $rc
