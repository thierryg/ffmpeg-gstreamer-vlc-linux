#!/bin/bash
# Scheduling latency, idle and under load: cyclictest, oslat, rtla. Root, in the virtual machine.
# The tools are installed at run time and need a network card in the VM:
#   VM_QEMU="-nic user,model=virtio-net-pci" LAB_TIMEOUT=400 tests/run.sh tests/accel-latency.vm.sh
D=${D:-10}
command -v cyclictest >/dev/null || {
    modprobe virtio_net; sleep 1
    n=$(basename "$(ls -d /sys/class/net/e* | head -1)")
    ip link set "$n" up; ip addr add 10.0.2.15/24 dev "$n"; ip route add default via 10.0.2.2
    cp /etc/resolv.conf /tmp/resolv 2>/dev/null; echo nameserver 10.0.2.3 > /tmp/r; mount --bind /tmp/r /etc/resolv.conf || cp /tmp/r /etc/resolv.conf
    O="-o APT::Sandbox::User=root"; apt-get $O update -qq && apt-get $O install -y -qq rt-tests stress-ng rtla; } >/tmp/apt.log 2>&1 || tail -5 /tmp/apt.log
for t in cyclictest oslat stress-ng rtla; do command -v $t || echo "missing: $t"; done
uname -r; nproc; cat /sys/kernel/realtime 2>/dev/null || grep -o 'PREEMPT[A-Z_]*' /proc/version
run() {
    echo "--- $1: cyclictest, priority 80"; cyclictest -q -m -p 80 -i 1000 -t 1 -D "$D" | tail -1
    echo "--- $1: cyclictest, normal scheduler"; cyclictest -q --policy=other -i 1000 -t 1 -D "$D" | tail -1
}
run idle
stress-ng --cpu "$(nproc)" --io 1 --vm 1 --vm-bytes 128M -t $((3 * D + 25)) >/dev/null 2>&1 &
sleep 1; run load
echo "--- rtla timerlat (load)"; rtla timerlat top -q -d 5s 2>&1 | tail -12
wait
echo "--- oslat"; oslat -D 5s -c 1 2>&1 | grep -E 'Maximum|Minimum|Average|Core' 
echo "--- rtla osnoise"; rtla osnoise top -q -d 5s 2>&1 | tail -6
command -v cyclictest >/dev/null
