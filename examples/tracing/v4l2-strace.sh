#!/bin/bash
# v4l2-strace.sh COMMAND...: the V4L2 dialogue of a program, one line for each step.
exec 3>&1
strace -f -qq -T -e trace=openat,close,ioctl,mmap,munmap,poll,ppoll,select,pselect6,read \
    -e signal=none -o >(grep -E '/dev/(video|media|v4l)|VIDIOC|MAP_SHARED, [0-9]' |
        sed -E 's/^[0-9]+ +//; s/capabilities=[^,}]*, ?//; s/device_caps=[^,}]*/device_caps=.../' >&3) "$@" > /dev/null
