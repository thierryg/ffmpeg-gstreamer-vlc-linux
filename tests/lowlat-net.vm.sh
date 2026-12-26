#!/bin/bash
# Chapter 43 in the VM: ARQ, seamless protection, SCTP, DCCP, SO_TXTIME, 802.1Q queues, AVTP.
# PART=1 (ARQ, 2022-7), PART=2 (SCTP, DCCP, etf, taprio, AVTP); default: both.
set -u; P=$PWD/examples/low-latency-protocols; . examples/protocols/netns-lab.sh; rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
W=$(mktemp -d); mount -t tmpfs tmpfs "$W"; cd "$W" || exit 1; export HOME=$W GOCACHE=$W/go TMPDIR=$W
PART=${PART:-12}
gst-inspect-1.0 avtpsrc > /dev/null 2>&1       # fills the registry: the first run is slow
if [[ $PART = *1* ]]; then
    (cd "$P/go" && go build -o "$W/arq" .) || exit 1
    rustc --edition 2021 -O -o seamless "$P/rust/src/main.rs" || exit 1
    echo "--- ARQ: round trip 40 ms, latency as a multiple of the round trip"
    for loss in 1 5 10; do
        impair 20 1 $loss
        w=()
        for ms in 20 60 120 200; do            # 4 light streams of 10 Mbit/s at the same time
            rx ./arq recv 0.0.0.0:$((7000+ms)) $ms 4000 > r$ms & w+=($!)
            (sleep .3; tx ./arq send 10.0.0.2:$((7000+ms)) $ms 4000 > s$ms) & w+=($!)
        done
        wait "${w[@]}"
        for ms in 20 60 120 200; do echo "loss $loss %: $(cat r$ms); $(cat s$ms)"; done
        [ $loss = 1 ] && keep=$(awk '{print $6}' r200)
    done
    [ "${keep:-99}" -le 2 ]; ok $? "5 round trips repair 1 % of loss"
    echo "--- ST 2022-7: two paths, 5 % of loss on each one"
    ip link add w0 netns tx type veth peer name w1 netns rx
    tx ip addr add 10.0.1.1/24 dev w0; rx ip addr add 10.0.1.2/24 dev w1; tx ip link set w0 up; rx ip link set w1 up
    tx tc qdisc replace dev w0 root netem delay 12ms 1ms loss 5% limit 10000; impair 5 1 5
    rx ./seamless merge 7101 7102 127.0.0.1:7103 30 > m & p=$!
    tx ./seamless split 7100 10.0.0.2:7101 10.0.1.2:7102 & s=$!; sleep .4
    tx gst-launch-1.0 -q audiotestsrc num-buffers=8000 samplesperbuffer=48 is-live=true ! audio/x-raw,rate=48000,channels=2 \
        ! audioconvert ! rtpL24pay ! udpsink host=127.0.0.1 port=7100 sync=true
    wait $p; kill $s; cat m; l=$(sed 's/.*both: //' m); [ "$l" -lt 60 ]; ok $? "ST 2022-7: loss on both paths only"
fi
if [[ $PART = *2* ]]; then
    gcc -std=gnu17 -O2 -Wall -Wextra -o txtime "$P/c/txtime.c" || exit 1
    modprobe sctp; modprobe dccp_ipv4; modprobe sch_etf; modprobe sch_taprio; modprobe sch_mqprio; modprobe sch_cbs
    impair 20 0 3
    for k in sctp sctp-pr dccp; do
        rx python3 "$P/python/sctp_dccp.py" $k recv 7200 1000 & p=$!; sleep .5
        tx python3 "$P/python/sctp_dccp.py" $k send 10.0.0.2 7200 1000; wait $p; ok $? "$k"
    done
    echo "--- SO_TXTIME"
    tc -n tx qdisc del dev v0 root; tc -n rx qdisc del dev v1 root
    rx ./txtime listen 7300 2000 1000 & p=$!; sleep .3; tx ./txtime 10.0.0.2 7300 2000 1000 sleep; wait $p; ok $? "clock_nanosleep"
    tx tc qdisc replace dev v0 root etf clockid CLOCK_TAI delta 500000 skip_sock_check; tx tc qdisc show dev v0
    rx ./txtime listen 7300 2000 1000 & p=$!; sleep .3; tx ./txtime 10.0.0.2 7300 2000 1000; wait $p; ok $? "etf qdisc"
    echo "--- taprio: time slots (802.1Qbv)"
    ip link add q0 numtxqueues 4 numrxqueues 4 netns tx type veth peer name q1 numtxqueues 4 numrxqueues 4 netns rx
    tx ip addr add 10.0.2.1/24 dev q0; rx ip addr add 10.0.2.2/24 dev q1; tx ip link set q0 up; rx ip link set q1 up
    tx tc qdisc replace dev q0 parent root handle 100 taprio num_tc 2 map 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 0 \
        queues 1@0 1@1 base-time 0 sched-entry S 02 300000 sched-entry S 01 700000 clockid CLOCK_TAI
    ok $? "taprio schedule accepted"; tx tc qdisc show dev q0 | head -12
    rx ./txtime listen 7301 1000 1000 & p=$!; sleep .3
    tx ./txtime 10.0.2.2 7301 1000 1000 sleep; wait $p; ok $? "traffic in the reserved slot"
    echo "--- AVTP (IEEE 1722) over a virtual cable"
    mac=$(rx cat /sys/class/net/v1/address); tx tc qdisc del dev v0 root 2>/dev/null
    rx timeout 8 gst-launch-1.0 -v avtpsrc ifname=v1 address="$mac" ! queue ! avtpaafdepay ! fakesink silent=false 2>&1 | tee av.log | grep -c chain > av & p=$!; sleep 2
    tx timeout 4 gst-launch-1.0 -q audiotestsrc is-live=true samplesperbuffer=48 num-buffers=2000 ! audio/x-raw,format=S24BE,rate=48000,channels=2 \
        ! avtpaafpay mtt=2000000 ! avtpsink ifname=v0 address="$mac" priority=3; wait $p; echo "AVTP packets received: $(cat av)"
    [ "$(cat av)" -gt 1500 ]; ok $? "AVTP audio"
fi
exit $rc
