# netns-lab.sh: two network namespaces joined by a virtual cable, to test protocols with loss and
# delay on one machine. Source it as root in the laboratory VM. The traffic control applies to the
# virtual cable only.
#   tx (10.0.0.1) ---- veth ---- rx (10.0.0.2)
modprobe sch_netem 2>/dev/null; modprobe veth 2>/dev/null
ip netns add tx; ip netns add rx
ip link add v0 netns tx type veth peer name v1 netns rx
for x in "tx v0 10.0.0.1" "rx v1 10.0.0.2"; do
    read -r ns dev ip <<<"$x"
    ip -n "$ns" addr add "$ip/24" dev "$dev"
    ip -n "$ns" link set "$dev" up; ip -n "$ns" link set lo up
    # Real packet sizes, without segmentation offload
    ip netns exec "$ns" ethtool -K "$dev" tso off gso off gro off >/dev/null 2>&1
    ip -n "$ns" route add default dev "$dev"
done
sysctl -qw net.core.rmem_max=8388608 net.core.wmem_max=8388608
tx() { ip netns exec tx "$@"; }
rx() { ip netns exec rx "$@"; }
# impair DELAY_MS JITTER_MS LOSS%: the same conditions in both directions; loss only from tx to rx
impair() {
    tx tc qdisc replace dev v0 root netem delay "$1ms" "$2ms" loss "$3%" limit 10000
    rx tc qdisc replace dev v1 root netem delay "$1ms" "$2ms" limit 10000
}
