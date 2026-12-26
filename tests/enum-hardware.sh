#!/bin/bash
# Chapter 21: LAB-HW-01 and hw_chain, in the plain container (read-only view of the hardware)
bash labs/LAB-HW-01/run.sh || exit 1
gcc -O2 -Wall -Werror -o /tmp/hw_chain examples/hardware-discovery/hw_chain.c $(pkg-config --cflags --libs libudev) || exit 1
/tmp/hw_chain /dev/null; exit 0
