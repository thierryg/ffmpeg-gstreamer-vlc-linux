#!/bin/bash
# Chapter 22. VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" adds a USB card
rc=0
for l in LAB-HW-02 LAB-HW-03; do echo "=== $l"; bash labs/$l/run.vm.sh || rc=1; done
gcc -O2 -o /dev/shm/hw_chain examples/hardware-discovery/hw_chain.c $(pkg-config --cflags --libs libudev) &&
    /dev/shm/hw_chain /dev/snd/controlC0 /dev/snd/controlC1
echo "=== other tools"; aplay -l; cat /proc/asound/Loopback/pcm0p/info | head -4; amidi -l; aconnect -l | head -8
amixer -c Loopback contents | head -6; alsactl store -f /tmp/s Loopback && head -8 /tmp/s
speaker-test -D hw:Loopback,0 -c2 -r48000 -FS16_LE -l1 -t sine 2>&1 | tail -4
alsabat -P hw:Loopback,0 -C hw:Loopback,1 -c2 -r48000 -fS16_LE -F 1000 -n 48000 2>&1 | tail -6
exit $rc
