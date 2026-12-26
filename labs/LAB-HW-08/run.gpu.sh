#!/bin/bash
# VA-API profiles and entry points: vainfo and the C program must agree.
D=${D:-/dev/dri/renderD128}
[ -e "$D" ] || { echo "SKIP: no $D"; exit 0; }
make -s -C examples/gpu-detection va_enum || exit 1
examples/gpu-detection/va_enum "$D" | tee /tmp/enum.txt
a=$(LIBVA_MESSAGING_LEVEL=0 vainfo --display drm --device "$D" 2>/dev/null | grep -c 'VAEntrypointVLD')
b=$(grep -cE '^ +VLD ' /tmp/enum.txt)
echo "decoding profiles: vainfo $a, va_enum $b"
[ "$a" -gt 0 ] && [ "$a" = "$b" ] && echo PASS
