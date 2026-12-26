#!/bin/bash
# Data and program of tools/toolcheck, and existence of each Debian package that it names.
set -eu
python3 -m pytest -q -p no:cacheprovider tools/toolcheck/tests
python3 tools/toolcheck/toolcheck.py
python3 tools/toolcheck/toolcheck.py --missing | tail -3 | cut -c1-300
U=https://deb.debian.org/debian/dists/trixie
for c in main contrib non-free; do curl -fsS $U/$c/binary-amd64/Packages.gz | zcat; done |
    sed -n 's/^Package: //p' | sort -u > /tmp/pkgs
python3 tools/toolcheck/toolcheck.py --json --family debian |
    jq -r '.[] | select(.debian != "-") | .debian' | sort -u > /tmp/used
bad=$(comm -23 /tmp/used /tmp/pkgs)
echo "$(wc -l < /tmp/used) Debian packages named, unknown: ${bad:-none}"
[ -z "$bad" ]
