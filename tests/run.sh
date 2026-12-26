#!/bin/bash
# run.sh TEST...: run tests of tests/ (or of labs/) in the laboratory container.
#   *.vm.sh   as root inside a disposable virtual machine: test drivers, tracing, eBPF
#   *.gpu.sh  with the GPUs of the host (/dev/dri render nodes, NVIDIA runtime when present)
#   others    in the plain container, as an unprivileged user
# The tree is streamed with tar; only results/ comes back. No bind mount, no host module, no root.
#   run.sh -c 'COMMAND'       run one command in the plain container (-g: with the GPUs, -v: in the VM)
# Environment: VM_QEMU (options), VM_MEM, LAB_TIMEOUT (seconds, default 240)
set -u
cd "$(dirname "$0")/.." || exit 1
IMAGE=${IMAGE:-multimedia-lab}

gpu_options() {
    local n
    for n in /dev/dri/renderD*; do
        [ -e "$n" ] && printf -- '--device %s --group-add %s ' "$n" "$(stat -c %g "$n")"
    done
    if docker info 2>/dev/null | grep -q 'Runtimes:.*nvidia' && [ -e /dev/nvidia0 ]; then
        printf -- '--gpus all -e NVIDIA_DRIVER_CAPABILITIES=all '
    fi
}

in_container() {            # MODE COMMAND
    local mode=$1 cmd=$2 opt=(--user lab) pre=
    case $mode in
        vm) opt=(); [ -w /dev/kvm ] && opt=(--device /dev/kvm)
            pre=tests/vm.sh;;
        gpu) read -ra opt <<<"--user lab $(gpu_options)";;
    esac
    tar cf - --exclude=target --exclude=node_modules --exclude=__pycache__ --exclude='*/bin' \
        docs/img tests examples tools labs scripts 2>/dev/null |
    docker run --rm -i --init --shm-size=512m -e LC_ALL=C.UTF-8 -e VM_QEMU="${VM_QEMU:-}" -e VM_MEM="${VM_MEM:-2G}" \
        "${opt[@]}" "$IMAGE" bash -c '
            mkdir -p /tmp/w && cd /tmp/w && tar xf - && mkdir -p results
            timeout "'"${LAB_TIMEOUT:-240}"'" '"$pre"' bash -c "$1" </dev/null >&2; s=$?
            tar cf - results; exit $s' sh "$cmd" | tar xf -
    return "${PIPESTATUS[1]}"
}

mode=plain; rc=0
while [ $# -gt 0 ]; do
    case $1 in
        -g) mode=gpu;; -v) mode=vm;;
        -c) in_container "$mode" "$2"; exit;;
        *) m=plain; case $1 in *.vm.sh) m=vm;; *.gpu.sh) m=gpu;; esac
           echo "=== $1"; in_container "$m" "bash $1"; s=$?
           [ $s = 0 ] && echo "=== $1: PASS" || { echo "=== $1: FAIL ($s)"; rc=1; };;
    esac
    shift
done
exit $rc
