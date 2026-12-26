# make            build all the programs and the plug-in in ./bin
CFLAGS ?= -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
PC = gstreamer-1.0 gstreamer-app-1.0 gstreamer-video-1.0 gstreamer-pbutils-1.0 \
     gstreamer-controller-1.0 gstreamer-rtsp-server-1.0 gstreamer-rtsp-1.0 gstreamer-sdp-1.0 gstreamer-webrtc-1.0 \
     gstreamer-allocators-1.0
C != pkg-config --cflags $(PC)
L != pkg-config --libs $(PC)
PROGS = play transcode appsrc_appsink record_branch inspect_run devices discover rtsp_server \
        mosaic logging webrtc_loopback pool

all: $(PROGS:%=bin/%) bin/libgstlumastat.so
bin/%: %.c | bin
	$(CC) $(CFLAGS) $(C) -o $@ $< $(L) -lm
bin/libgstlumastat.so: gstlumastat.c | bin
	$(CC) $(CFLAGS) $(C) -fPIC -shared -o $@ $< $(L)
bin:
	mkdir -p $@
clean:
	rm -rf bin
.PHONY: all clean
