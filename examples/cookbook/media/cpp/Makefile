FF  = libavformat libavcodec libavutil
GST = gstreamer-app-1.0
CXXFLAGS = -std=c++23 -O3 -Wall -Wextra -pthread $(shell pkg-config --cflags $(FF) $(GST))
B ?= bin
all: $(addprefix $(B)/,probe convert hwpick record frames)
$(B)/%: %.cpp
	@mkdir -p $(B)
	$(CXX) $(CXXFLAGS) -o $@ $< $(shell pkg-config --libs $(FF) $(GST))
clean:
	rm -rf bin
