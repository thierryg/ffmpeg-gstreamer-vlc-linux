FF  = libavformat libavcodec libavutil
GST = gstreamer-app-1.0
CFLAGS = -std=gnu17 -O3 -Wall -Wextra $(shell pkg-config --cflags $(FF) $(GST))
B ?= bin
all: $(addprefix $(B)/,probe convert hwpick record frames)
$(B)/%: %.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ $< $(shell pkg-config --libs $(FF) $(GST)) -lm
clean:
	rm -rf bin
