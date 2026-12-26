CFLAGS ?= -O2 -Wall -Wextra
CFLAGS += $(shell pkg-config --cflags libvlc) -pthread
LDLIBS := $(shell pkg-config --libs libvlc) -lm -pthread
P := vlc_play vlc_probe vlc_frames vlc_log vlc_devices vlc_memory
all: $(P:%=bin/%)
bin/%: %.c
	@mkdir -p bin
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)
clean:
	rm -rf bin
