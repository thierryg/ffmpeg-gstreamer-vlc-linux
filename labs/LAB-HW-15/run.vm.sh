#!/bin/bash
# The same proof without a GPU: memfd to DMA-BUF (udmabuf), dma_heap, and the list of buffers in debugfs.
modprobe udmabuf 2>/dev/null; mountpoint -q /sys/kernel/debug || mount -t debugfs none /sys/kernel/debug
make -s -C examples/hardware-acceleration/zero-copy udmabuf && examples/hardware-acceleration/zero-copy/udmabuf
