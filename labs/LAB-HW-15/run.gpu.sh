#!/bin/bash
# A VA-API surface shared through a DMA-BUF. No root needed.
[ -e /dev/dri/renderD128 ] || { echo "SKIP: no render node"; exit 0; }
make -s -C examples/hardware-acceleration/zero-copy va_dmabuf && examples/hardware-acceleration/zero-copy/va_dmabuf
