#!/bin/bash
# all.sh [JOBS]: run all tests and laboratories, JOBS at the same time (default 3).
# The logs and the summary go to $OUT (default: a new temporary directory).
# Timing results are only comparable with JOBS=1 on an idle computer.
cd "$(dirname "$0")/.." || exit 1
export OUT=${OUT:-$(mktemp -d)} LAB_TIMEOUT=${LAB_TIMEOUT:-600}
one() {
    n=$(tr / - <<<"${1%.sh}"); t=$SECONDS
    case $1 in
        tests/companion*|tests/rtc-*) export IMAGE=${TOOLS_IMAGE:-multimedia-lab-tools};;
        labs/LAB-DBG-11/*|tests/hotplug*|tests/enum-audio*)      # a USB sound card
            VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0";;
        tests/enum-video*) VM_QEMU="-device virtio-gpu-pci,edid=on";;
        tests/accel-latency*|tests/proto-tools*) VM_QEMU="-nic user,model=virtio-net-pci";;
    esac
    export VM_QEMU
    tests/run.sh "$1" > "$OUT/$n.log" 2>&1 && r=PASS || r=FAIL
    echo "$r $((SECONDS - t))s $1" | tee -a "$OUT/summary.txt"
}
export -f one
find tests labs -name '*.sh' \( -path 'labs/*/run*' -o -path 'tests/*' \) \
    ! -name run.sh ! -name vm.sh ! -name all.sh ! -name '*-lib.sh' -print > "$OUT/list"
find labs -name run.sh >> "$OUT/list"
sort -u "$OUT/list" | xargs -P "${1:-3}" -I{} bash -c 'one {}'
echo "$(grep -c ^PASS "$OUT/summary.txt") passed, $(grep -c ^FAIL "$OUT/summary.txt") failed; logs in $OUT"
! grep -q ^FAIL "$OUT/summary.txt"
