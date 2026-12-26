CFLAGS ?= -O2 -Wall -Wextra
all: va_enum nvcaps vk_video vpl_caps cpu_features
va_enum: LDLIBS = $(shell pkg-config --libs libva libva-drm)
nvcaps: LDLIBS = -ldl
vk_video: LDLIBS = $(shell pkg-config --libs vulkan)
vpl_caps: LDLIBS = $(shell pkg-config --libs vpl)
cpu_features: CFLAGS = -O3 -Wall -Wextra
clean:
	rm -f va_enum nvcaps vk_video vpl_caps cpu_features
