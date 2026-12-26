#!/bin/bash
# alsa-strace.sh COMMAND...: the ALSA dialogue of a program, summarized by request.
F=$(mktemp); trap 'rm -f "$F"' EXIT
strace -f -qq -e trace=openat,ioctl,mmap,ppoll,poll,write -e signal=none \
    -o "$F" "$@" > /dev/null 2>&1
echo "== first use of each request"
grep -E '/dev/snd|SNDRV' "$F" | sed -E 's/^[0-9]+ +//' |
    awk -F'[(,]' '{k=$1 $3} !s[k]++' | cut -c1-120
echo "== number of calls"
grep -oE 'SNDRV_[A-Z_]+|^[0-9]+ +(poll|ppoll|write)' "$F" | sed -E 's/^[0-9]+ +//' |
    sort | uniq -c | sort -rn
