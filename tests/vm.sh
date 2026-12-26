#!/bin/bash
# vm.sh COMMAND [ARG...]: run a command as root in a virtual machine that boots the kernel of the
# image on the container's own root file system. Called inside the container by tests/run.sh.
set -eu
kver=$(basename /lib/modules/*-amd64)
kvm=--disable-kvm; [ -w /dev/kvm ] && kvm=
printf 'cd %q\n' "$PWD" > /tmp/vm-cmd.sh
printf '%q ' "$@" >> /tmp/vm-cmd.sh
printf '\n' >> /tmp/vm-cmd.sh
# shellcheck disable=SC2086
exec vng --run "/boot/vmlinuz-$kver" $kvm --cpus "${VM_CPUS:-4}" --memory "$VM_MEM" \
    --rw --user root ${VM_QEMU:+--qemu-opts="$VM_QEMU"} --exec "bash /tmp/vm-cmd.sh"
