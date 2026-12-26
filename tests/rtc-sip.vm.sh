#!/bin/bash
# SIP: SIPp load and message trace, a baresip call, STUN/TURN with coturn. Root in the VM.
#   IMAGE=multimedia-lab-tools tests/run.sh tests/rtc-sip.vm.sh
set -u
export HOME=/root; rc=0; SRC=$PWD
ip link set lo up; modprobe dummy; ip link add d0 type dummy; ip addr add 10.9.9.1/24 dev d0; ip link set d0 up
cd /tmp; mkdir -p sip; cd sip
echo "== SIPp: 20 calls, 10 per second"
sipp -sn uas -i 127.0.0.1 -p 5060 -bg > /dev/null 2>&1
tcpdump -Z root -q -i lo -w sip.pcap udp 2>/dev/null & T=$!
sleep 1
sipp -sn uac -i 127.0.0.1 -p 5062 127.0.0.1:5060 -m 20 -r 10 -d 300 -trace_msg -message_file msg.log -trace_stat -stf stat.csv > uac.log 2>&1 || rc=1
sleep .5; kill $T; sleep .5; echo "-- statistics of the capture"; tshark -r sip.pcap -q -z sip,stat 2>/dev/null | grep -E "INVITE|BYE|OK|Ringing|setup"
grep -aE 'Successful call|Failed call|Response Time 1' uac.log | tail -3
echo "-- first call"; awk '/^----/{n++} n<=7' msg.log | tr -d '\r' | head -78
echo "== baresip: a call with audio"
C=$SRC/examples/rtc/baresip/config
for p in 5070 5080; do mkdir -p b$p; { cat "$C"; echo "sip_listen 10.9.9.1:$p"; } > b$p/config
    echo "<sip:u$p@10.9.9.1:$p>;regint=0;answermode=auto;audio_codecs=opus/48000/2" > b$p/accounts; done
(timeout 9 baresip -f b5070 -v > b5070.log 2>&1) &
sleep 1; timeout 7 baresip -f b5080 -e '/dial sip:u5070@10.9.9.1:5070' -t 5 > b5080.log 2>&1
grep -aiE 'established|opus|audio|packets|jitter|rtt|terminated|error' b5080.log | sed 's/\x1b\[;*[0-9]*m//g' | grep -av 'bit.s' | head -26
grep -aqi established b5080.log || { rc=1; tail -20 b5080.log; }
echo "== coturn: relay test"
turnserver -L 127.0.0.1 -E 127.0.0.1 -a -u user:secret -r example.org --allow-loopback-peers --cli-password x -n > turn.log 2>&1 & sleep 1.5
turnutils_stunclient 127.0.0.1 | tail -3
turnutils_uclient -u user -w secret -n 50 -m 1 -y -e 127.0.0.1 127.0.0.1 2>&1 | tail -6 | tee u.log
grep -q 'Total lost packets 0' u.log || rc=1
exit $rc
