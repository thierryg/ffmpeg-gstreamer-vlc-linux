CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += $(shell pkg-config --cflags libva libdrm)
all: va_dmabuf udmabuf cam2enc
va_dmabuf: LDLIBS = $(shell pkg-config --libs libva libva-drm libdrm)
clean:
	rm -f va_dmabuf udmabuf cam2enc
