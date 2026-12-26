#!/usr/bin/env python3
"""logjson.py: GStreamer in process, ffmpeg in a child, one JSON stream with "logging".

    JOB=id logjson.py FILE
"""
import json
import logging
import os
import re
import subprocess
import sys
import threading
import time

import gi
gi.require_version("Gst", "1.0")
from gi.repository import Gst

AV = re.compile(r"^(?:\[([^\]]+?) @ [^\]]+\] )*\[(\w+)\] (.*)")
LEVELS = {"error": 40, "fatal": 40, "panic": 40, "warning": 30}


# BOOK:log
class JsonLines(logging.Formatter):
    job = os.environ.get("JOB", "-")

    def format(self, r):
        source, _, component = r.name.partition(".")      # logger "gst.qtdemux"
        level = "WARN" if r.levelname == "WARNING" else r.levelname
        # r.created is older than the lock of the handler: lines would not be sorted
        return json.dumps({"ts": round(time.time(), 6), "level": level, "source": source,
                           "component": component or "main", "job": self.job,
                           "msg": r.getMessage()},
                          ensure_ascii=False)


def on_gst(category, level, file, function, line, obj, message, _):
    """Called from the streaming threads, with the GIL: keep the threshold at WARNING."""
    if level <= category.get_threshold():
        n = logging.ERROR if level == Gst.DebugLevel.ERROR else logging.WARNING
        logging.getLogger(f"gst.{category.get_name()}").log(n, "%s", message.get())


def ffmpeg(file):
    p = subprocess.Popen(["ffmpeg", "-hide_banner", "-nostdin", "-loglevel",
                          "repeat+level+warning", "-i", file, "-f", "null", "-"],
                         stderr=subprocess.PIPE, text=True, errors="replace")
    for line in p.stderr:
        if m := AV.match(line):
            component = (m[1] or "main").replace(".", "_")
            logging.getLogger(f"ffmpeg.{component}").log(LEVELS.get(m[2], 20), "%s", m[3])
    logging.getLogger("app").info("ffmpeg finished: %d", p.wait())
# BOOK:end


def main(file):
    out = logging.StreamHandler(sys.stdout)
    out.setFormatter(JsonLines())
    logging.basicConfig(level=logging.INFO, handlers=[out])
    logging.getLogger("app").info("start")
    Gst.init(None)
    Gst.debug_set_active(True)
    Gst.debug_set_default_threshold(Gst.DebugLevel.WARNING)
    Gst.debug_remove_log_function(None)                   # the default output on stderr
    Gst.debug_add_log_function(on_gst, None)
    t = threading.Thread(target=ffmpeg, args=(file,))
    t.start()
    pipe = Gst.parse_launch(f'filesrc location="{file}" ! qtdemux ! h264parse ! avdec_h264 '
                            '! fakesink sync=false')
    pipe.set_state(Gst.State.PLAYING)
    m = pipe.get_bus().timed_pop_filtered(20 * Gst.SECOND,
                                      Gst.MessageType.EOS | Gst.MessageType.ERROR)
    logging.getLogger("app").info("GStreamer finished: %s",
                                  m.type.first_value_nick if m else "timeout")
    pipe.set_state(Gst.State.NULL)
    t.join()


if __name__ == "__main__":
    main(sys.argv[1])
