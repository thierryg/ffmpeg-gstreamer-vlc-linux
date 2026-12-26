# make                                        libraries of the distribution
# make PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig BIN=bin9      another installation
BIN    ?= bin
LIBS    = libavdevice libavfilter libavformat libavcodec libswscale libswresample libavutil
CFLAGS ?= -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
CFLAGS += -std=gnu17 $(shell PKG_CONFIG_PATH=$(PKG_CONFIG_PATH) pkg-config --cflags $(LIBS))
LDLIBS  = $(shell PKG_CONFIG_PATH=$(PKG_CONFIG_PATH) pkg-config --libs $(LIBS)) -lm -lpthread
RPATH   = -Wl,-rpath,$(shell PKG_CONFIG_PATH=$(PKG_CONFIG_PATH) pkg-config --variable=libdir libavutil)
SRC     = $(wildcard *.c)

all: $(SRC:%.c=$(BIN)/%)
$(BIN)/%: %.c ff.h
	@mkdir -p $(BIN)
	$(CC) $(CFLAGS) $< -o $@ $(RPATH) $(LDLIBS)
clean:
	rm -rf bin bin9
.PHONY: all clean
