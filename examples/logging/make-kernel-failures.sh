#!/bin/bash
# make-kernel-failures.sh DIR: device failures in the virtual machine (root). Never run on a host.
set -u
grep -q hypervisor /proc/cpuinfo || { echo "virtual machine only"; exit 1; }
D=$1; mkdir -p "$D"
modprobe vivid; modprobe snd-aloop; modprobe snd-usb-audio
V=/dev/$(basename "$(grep -l vivid-000-vid-cap /sys/class/video4linux/*/name | xargs -n1 dirname)")
{
    echo "--- capture, then the driver reports a disconnection"
    (sleep 1.5; v4l2-ctl -d "$V" --set-ctrl=disconnect=1) &
    timeout 6 ffmpeg -nostdin -hide_banner -v level+info -f v4l2 -i "$V" -t 5 -f null -
    echo "--- the sound programs are stopped for 0.3 s"
    timeout 4 arecord -D hw:Loopback,1 -f S16_LE -r 48000 -c 2 --buffer-size=1024 --period-size=256 /dev/null & P=$!
    timeout 5 aplay -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 --buffer-size=1024 --period-size=256 /dev/zero & Q=$!
    sleep 1; R=$(pgrep -x aplay; pgrep -x arecord); kill -STOP $R; sleep .3; kill -CONT $R; wait $P $Q
} > "$D/devices.log" 2>&1
# a GStreamer pipeline plays on the USB sound card when the card disappears
C=$(sed -n "s/^ *[0-9]* \[\([^ ]*\) *\]: USB-Audio.*/\1/p" /proc/asound/cards | head -1)
gst-inspect-1.0 alsasink > /dev/null        # fill the plug-in registry before the measurement
date +%s.%N > "$D/usb-unplug.start"
GST_DEBUG=2 GST_DEBUG_NO_COLOR=1 timeout 8 gst-launch-1.0 audiotestsrc ! audioconvert ! audioresample \
    ! alsasink device="hw:$C" > "$D/usb-unplug.log" 2>&1 &
sleep 4
for d in /sys/bus/usb/devices/[0-9]*-[0-9]*; do [ -w "$d/remove" ] && [ -e "$d/product" ] && echo 1 > "$d/remove"; done
wait
modprobe test_firmware && echo -n missing-codec.bin > /sys/devices/virtual/misc/test_firmware/trigger_request
sleep .5; dmesg --time-format=iso | tail -60 > "$D/kernel.log"
dmesg | grep -iE 'usb 1-|firmware' | tail -20 > "$D/kernel-mono.log"
cat "$D/devices.log"; tail -20 "$D/kernel.log"
