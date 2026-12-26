P = libavformat libavcodec libswscale libavutil
CXXFLAGS ?= -O2 -g -Wall -Wextra
bin/scenecut: scenecut.cpp ffmpeg.hpp
	@mkdir -p bin
	$(CXX) -std=c++23 $(CXXFLAGS) $< -o $@ $$(pkg-config --cflags --libs $(P))
clean:
	rm -rf bin
