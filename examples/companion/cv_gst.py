#!/usr/bin/env python3
"""OpenCV reads a GStreamer pipeline, finds the moving ball, and writes H.264 through GStreamer."""
import sys

import cv2

SRC = ("videotestsrc pattern=ball num-buffers=90 ! video/x-raw,width=640,height=360,framerate=30/1"
       " ! videoconvert ! video/x-raw,format=BGR ! appsink max-buffers=2")
OUT = ("appsrc ! videoconvert ! x264enc tune=zerolatency ! h264parse ! mp4mux"
       f" ! filesink location={sys.argv[1] if len(sys.argv) > 1 else 'ball.mp4'}")
# BOOK:loop
cap = cv2.VideoCapture(SRC, cv2.CAP_GSTREAMER)
out = cv2.VideoWriter(OUT, cv2.CAP_GSTREAMER, 0, 30.0, (640, 360))
n = found = 0
while True:
    ok, img = cap.read()
    if not ok:
        break
    gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
    shapes, _ = cv2.findContours(cv2.threshold(gray, 128, 255, cv2.THRESH_BINARY)[1],
                                 cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    for x, y, w, h in map(cv2.boundingRect, shapes):
        cv2.rectangle(img, (x, y), (x + w, y + h), (0, 0, 255), 2)
        found += 1
    out.write(img)
    n += 1
out.release()
# BOOK:end
print(f"OpenCV {cv2.__version__}: {n} frames, ball found {found} times")
sys.exit(0 if n == 90 and found >= n - 2 else 1)
