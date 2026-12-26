#!/bin/bash
# Chapter 39: network diagnosis tools on a stream with loss, delay, and jitter. Run in the VM, with
# Internet access through QEMU to install the tools for the duration of the test:
#   VM_QEMU="-nic user,model=virtio-net-pci" LAB_TIMEOUT=500 tests/run.sh tests/proto-tools.vm.sh
# PART=tools|rtp|loss selects one part (use tests/run.sh -v -c "PART=rtp bash tests/...").
set -u; P=$PWD/examples/protocols
PART=${PART:-all}; want() { [ "$PART" = all ] || [ "$PART" = "$1" ]; }
# The root file system of the VM is slow and has no shared mmap: work in memory.
mkdir -p /mnt/m; mount -t tmpfs -o size=2g tmpfs /mnt/m; mkdir -p /mnt/m/{up,wk,lists/partial,cache/archives/partial,tmp}
mount -t overlay overlay -o lowerdir=/usr,upperdir=/mnt/m/up,workdir=/mnt/m/wk /usr
if [ "$PART" != loss ]; then
    dev=$(ls /sys/class/net | grep -m1 -E '^(en|eth)')
    ip link set "$dev" up; ip addr add 10.0.2.15/24 dev "$dev"; ip route add default via 10.0.2.2
    A=(-qq -o APT::Sandbox::User=root -o Dir::State::lists=/mnt/m/lists -o Dir::Cache=/mnt/m/cache)
    TMPDIR=/mnt/m/tmp apt-get "${A[@]}" update && TMPDIR=/mnt/m/tmp apt-get "${A[@]}" install -y --download-only \
        --no-install-recommends iputils-ping tshark tcpdump iperf3 mtr-tiny conntrack nftables iftop bmon nload > /dev/null
    for d in /mnt/m/cache/archives/*.deb; do dpkg -x "$d" /mnt/m/x; done
    cp -a /mnt/m/x/usr/. /usr/; ldconfig; echo "installed in ${SECONDS} s"
fi
. "$P/netns-lab.sh"; mkdir -p /mnt/m/w; cd /mnt/m/w; export TMPDIR=/mnt/m/tmp HOME=/mnt/m GOTMPDIR=/mnt/m/tmp
gcc -O2 "$P/c/srt_ts.c" -o srt_ts $(pkg-config --cflags --libs srt); g++ -std=c++23 -O2 "$P/cpp/rtp_h264.cpp" -o rtp; gcc -O2 "$P/c/udp_ts.c" -o udp_ts
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=30:duration=8 -c:v libx264 -preset veryfast -b:v 2M -bf 0 -g 30 -x264-params slices=1:sliced-threads=0 -pix_fmt yuv420p in.h264
ffmpeg -v error -i in.h264 -c copy -f mpegts in.ts
impair 20 3 1
if want tools; then
echo "### ping"; tx ping -c 20 -i .05 -q 10.0.0.2 | tail -2
echo "### tc"; tx tc -s qdisc show dev v0
echo "### mtr"; tx mtr -r -c 20 -i .1 -n 10.0.0.2 | tail -2
echo "### iperf3 udp"; rx iperf3 -s -1 -D; sleep .3; tx iperf3 -c 10.0.0.2 -u -b 5M -t 3 -l 1200 | grep -A2 'Jitter' | tail -2
echo "### iperf3 tcp + ss"; rx iperf3 -s -1 -D; sleep .3; tx iperf3 -c 10.0.0.2 -t 4 > ip3 & sleep 2.5; tx ss -tin dst 10.0.0.2 | tail -1; wait; grep -E 'sender|receiver' ip3
fi; if want rtp; then
echo "### rtp capture"; impair 20 0 1; rx timeout 14 tshark -q -i v1 -w r.pcap 2>/dev/null & sleep 1.5; rx ./rtp recv 5004 > /dev/null & sleep .3; tx ./rtp send 10.0.0.2 5004 30 < in.h264; sleep 3; wait
tshark -r r.pcap -d udp.port==5004,rtp -q -z rtp,streams 2>/dev/null
tshark -r r.pcap -d udp.port==5004,rtp -Y rtp -T fields -e rtp.seq -e rtp.timestamp -e rtp.marker -e frame.time_delta_displayed 2>/dev/null | head -4
echo "### jitter without reordering protection"; impair 20 3 0; rx ./rtp recv 5005 > /dev/null & sleep .3; tx ./rtp send 10.0.0.2 5005 30 < in.h264; wait; impair 20 0 1
echo "### tcpdump"; tcpdump -Z root -nr r.pcap -c 3 udp port 5004 2>/dev/null
echo "### small receive buffer"; rx sysctl -qw net.ipv4.udp_rmem_min=4096; tx tc qdisc del dev v0 root; rx tc qdisc del dev v1 root
rx nstat -n; (rx timeout 6 python3 -c "
import socket,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.setsockopt(1,8,65536); s.bind(('',5010)); time.sleep(3)") & sleep .5; tx ./udp_ts send 10.0.0.2 5010 20000 < in.ts
echo "sent $(( ($(stat -c %s in.ts) + 1315) / 1316 )) datagrams"; rx nstat -z UdpRcvbufErrors UdpInErrors UdpInDatagrams | tail -3; rx ss -uanm 'sport = :5010' | tail -2; wait
fi; if want loss; then
echo "### srt with loss"; impair 20 3 2; rx ./srt_ts recv 5008 160 2>srt.log | cat > out.ts & sleep .5; tx ./srt_ts send 10.0.0.2 5008 160 2300 < in.ts; wait; grep receiver srt.log | tail -2; cmp in.ts out.ts && echo identical
echo "### tcpframe"; cp "$P/go/tcpframe/main.go" m.go; go build -o tcpframe m.go
for l in 0 2; do impair 20 0 $l; rx ./tcpframe recv 10.0.0.2:9000 & sleep .3; echo "loss $l %"; tx ./tcpframe send 10.0.0.2:9000 -n 300 -lowat 16384; wait; done
echo "### fec"; rustc -O --edition 2021 "$P/rust/rtp_fec.rs" -o rtp_fec; impair 20 5 3; for k in 5 10; do rx ./rtp_fec recv 5012 $k 150 & sleep .3; tx ./rtp_fec send 10.0.0.2 5012 $k 0; wait; done
fi; if want tools; then
echo "### interface tools"; rx timeout 4 bmon -p v1 -o ascii:quitafter=2 2>/dev/null | tail -4; rx ip -s link show v1 | tail -4; rx ethtool -S v1 2>/dev/null | head -5
echo "### conntrack"; modprobe -a nf_conntrack nf_tables nft_ct 2>/dev/null
rx nft 'add table t; add chain t c { type filter hook input priority 0; }; add rule t c ct state new counter' || echo "nft failed"
rx ./udp_ts recv 0.0.0.0 5013 > /dev/null & sleep 1; head -c 400000 in.ts | tx ./udp_ts send 10.0.0.2 5013 2000 & sleep .7; rx conntrack -L -p udp 2>&1 | head -2; wait
echo "### dscp"; tx tcpdump -Z root -c1 -vni v0 udp port 5014 2>/dev/null & sleep 2; head -c 20000 in.ts | tx ./udp_ts send 10.0.0.2 5014 4000; wait
echo "### socket limits"; sysctl net.core.rmem_max net.core.rmem_default net.core.netdev_max_backlog net.ipv4.tcp_congestion_control
fi
