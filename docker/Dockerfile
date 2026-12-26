# Multimedia laboratory: every framework, compiler and inspection tool used by the encyclopedia,
# plus a Linux kernel booted in QEMU by virtme-ng, so that test drivers (vivid, vimc, vicodec,
# snd-aloop...) and kernel tracing never touch the host kernel.
#   docker build -t multimedia-lab docker
FROM debian:trixie-slim
ENV DEBIAN_FRONTEND=noninteractive
RUN sed -i 's/^Components: main$/Components: main contrib non-free non-free-firmware/' /etc/apt/sources.list.d/debian.sources \
 && apt-get update && apt-get install -y --no-install-recommends \
      ca-certificates curl git make cmake meson ninja-build nasm pkg-config xz-utils file procps psmisc jq bc \
      gcc g++ clang libclang-dev cargo rustc golang-go nodejs npm libnode-dev python3 python3-pip python3-venv \
      python3-numpy python3-gi python3-yaml python3-jsonschema python3-pytest python3-pyudev shellcheck \
      linux-image-amd64 linux-headers-amd64 kmod udev qemu-system-x86 virtme-ng busybox-static iproute2 \
      strace ltrace gdb trace-cmd bpftrace linux-perf valgrind sysstat htop rsyslog logrotate \
      pciutils usbutils lshw hwinfo inxi dmidecode lsb-release numactl ethtool lm-sensors acl cpuid \
      alsa-utils libasound2-dev libasound2-plugins pipewire pipewire-bin pipewire-alsa pipewire-pulse wireplumber \
      pulseaudio-utils dbus dbus-user-session libpipewire-0.3-dev libpulse-dev jackd2 jack-example-tools \
      v4l-utils yavta libv4l-dev libcamera-tools libcamera-dev libdrm-dev libdrm-tests drm-info libudev-dev \
      libgbm-dev libegl-dev libgles-dev mesa-utils vulkan-tools mesa-vulkan-drivers mesa-va-drivers clinfo ocl-icd-opencl-dev \
      vainfo vdpauinfo libva-dev intel-media-va-driver-non-free libvpl-dev libvpl-tools libmfx-gen1.2 intel-gpu-tools radeontop nvtop \
      graphviz imagemagick fonts-dejavu-core fonts-liberation xvfb \
 && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends \
      ffmpeg libavcodec-dev libavformat-dev libavutil-dev libavfilter-dev libavdevice-dev libswscale-dev libswresample-dev \
      gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad \
      gstreamer1.0-plugins-ugly gstreamer1.0-libav gstreamer1.0-alsa gstreamer1.0-pulseaudio gstreamer1.0-pipewire \
      gstreamer1.0-libcamera gstreamer1.0-gl gstreamer1.0-nice gstreamer1.0-rtsp gstreamer1.0-x gstreamer1.0-python3-plugin-loader \
      libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libgstreamer-plugins-bad1.0-dev libgstrtspserver-1.0-dev \
      gir1.2-gstreamer-1.0 gir1.2-gst-plugins-base-1.0 gir1.2-gst-plugins-bad-1.0 gir1.2-gst-rtsp-server-1.0 \
      vlc-bin vlc-plugin-base vlc-plugin-video-output vlc-plugin-access-extra libvlc-dev libvlccore-dev \
      sox mediainfo mkvtoolnix mpv x264 x265 opus-tools flac lame libimage-exiftool-perl srt-tools aom-tools vpx-tools \
      svt-av1 atomicparsley python3-vlc libx264-dev libx265-dev libvpx-dev libopus-dev libsvtav1enc-dev libdav1d-dev \
      libass-dev libfreetype-dev libharfbuzz-dev libfontconfig-dev libsrt-gnutls-dev libgnutls28-dev libvulkan-dev glslang-tools glslang-dev spirv-tools \
 && rm -rf /var/lib/apt/lists/*
# libvmaf (quality metric) is not packaged by Debian
RUN cd /usr/src && git clone -q --depth 1 https://github.com/Netflix/vmaf.git && cd vmaf/libvmaf \
 && meson setup build --buildtype release --prefix=/usr/local --libdir=lib -Denable_tests=false -Denable_docs=false > /dev/null \
 && ninja -C build install > /dev/null && ldconfig && cd / && rm -rf /usr/src/vmaf
# Current FFmpeg beside the distribution version (-print_graphs, Vulkan codecs), in /opt/ffmpeg9
ARG FFMPEG_VERSION=9.1
# Headers of the NVIDIA codec SDK: the driver must be at least as recent (13.0 needs 570, 13.1 needs 610)
ARG NV_SDK=13.0
RUN apt-get update && apt-get install -y --no-install-recommends glslc libshaderc-dev spirv-headers && rm -rf /var/lib/apt/lists/* \
 && mkdir -p /usr/src/ff && cd /usr/src/ff \
 && git clone -q --depth 1 -b sdk/$NV_SDK https://github.com/FFmpeg/nv-codec-headers.git && make -s -C nv-codec-headers install PREFIX=/usr \
 && curl -fsSL https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz | tar xJ --strip-components=1 \
 && ./configure --prefix=/opt/ffmpeg9 --enable-gpl --enable-shared --disable-static --disable-doc --disable-debug \
      --enable-libx264 --enable-libx265 --enable-libvpx --enable-libopus --enable-libsvtav1 --enable-libdav1d --enable-libvmaf --enable-libass --enable-libfreetype --enable-libharfbuzz --enable-libfontconfig \
      --enable-libsrt --enable-gnutls --enable-vaapi --enable-libdrm --enable-libvpl --enable-vulkan --enable-libpulse --enable-libv4l2 \
      --enable-nvenc --enable-nvdec --enable-cuvid --enable-ffnvcodec --extra-ldflags=-Wl,-rpath,/opt/ffmpeg9/lib > /tmp/configure.log 2>&1 || { tail -n 20 /tmp/configure.log; exit 1; } \
 && make -s -j"$(nproc)" && make -s install && cd / && rm -rf /usr/src/ff && ln -s /opt/ffmpeg9/bin/ffmpeg /usr/local/bin/ffmpeg9 && ln -s /opt/ffmpeg9/bin/ffprobe /usr/local/bin/ffprobe9
# Kernel test drivers that Debian does not build: vimc (camera topology), vicodec (memory-to-memory codec)
RUN apt-get update && apt-get install -y --no-install-recommends libcamera-ipa && rm -rf /var/lib/apt/lists/*
RUN set -e; K=$(basename /lib/modules/*-amd64); V=v$(echo "$K" | grep -oE '^[0-9]+\.[0-9]+\.[0-9]+'); cd /usr/src; \
    git clone -q --depth 1 --sparse -b "$V" https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git k; \
    cd k; git sparse-checkout set drivers/media/test-drivers drivers/media/v4l2-core; \
    cd drivers/media; mkdir m2m; cp v4l2-core/v4l2-mem2mem.c m2m/; echo 'obj-m := v4l2-mem2mem.o' > m2m/Kbuild; touch sym; \
    for m in m2m test-drivers/vimc test-drivers/vicodec; do \
        make -s -C "/lib/modules/$K/build" M="$PWD/$m" CONFIG_VIDEO_VIMC=m CONFIG_VIDEO_VICODEC=m \
             KBUILD_EXTRA_SYMBOLS="$PWD/sym" modules; \
        cat "$m/Module.symvers" >> sym; \
        install -D -m644 "$m"/*.ko -t "/lib/modules/$K/updates/"; done; \
    depmod "$K"; cd /usr/src; rm -rf k
RUN curl -fsSL --create-dirs -o /usr/local/share/model/vmaf_v0.6.1.json \
      https://raw.githubusercontent.com/Netflix/vmaf/master/model/vmaf_v0.6.1.json && chmod 755 /usr/local/share/model
RUN useradd -m -u 1000 lab && usermod -aG video,render,audio lab
WORKDIR /work

# Discoverer and player tools, headers for node-gtk (examples/gstreamer/nodejs)
RUN apt-get update && apt-get install -y --no-install-recommends gstreamer1.0-plugins-base-apps \
      libgirepository1.0-dev libcairo2-dev python3-setuptools \
 && rm -rf /var/lib/apt/lists/*
