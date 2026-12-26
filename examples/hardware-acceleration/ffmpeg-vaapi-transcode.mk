# make -f ffmpeg-vaapi-transcode.mk
P = libavfilter libavformat libavcodec libavutil
bin/ffmpeg-vaapi-transcode: ffmpeg-vaapi-transcode.c ../ffmpeg/c/ff.h
	@mkdir -p bin
	$(CC) -O2 -Wall -std=gnu17 $< -o $@ $$(pkg-config --cflags --libs $(P))
