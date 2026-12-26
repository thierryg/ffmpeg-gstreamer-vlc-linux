# A VLC module is a shared object named lib<name>_plugin.so
CFLAGS ?= -O2 -Wall -Wextra -Wno-unused-parameter
CFLAGS += -std=gnu11 -fPIC -fvisibility=hidden $(shell pkg-config --cflags vlc-plugin)
LDLIBS := $(shell pkg-config --libs vlc-plugin)
all: bin/liblumabar_plugin.so
bin/lib%_plugin.so: %.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -shared $< -o $@ -Wl,--no-undefined $(LDLIBS)
install: all
	install -D -m755 bin/liblumabar_plugin.so \
	  $(DESTDIR)$(shell pkg-config --variable=pluginsdir vlc-plugin)/video_filter/liblumabar_plugin.so
clean:
	rm -rf bin
