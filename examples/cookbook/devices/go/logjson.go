// logjson: runs ffmpeg and gst-launch, and gives one JSON stream with log/slog.
// JOB=id go run logjson.go FILE
package main

import (
	"bufio"
	"context"
	"fmt"
	"log/slog"
	"os"
	"os/exec"
	"regexp"
	"strings"
	"sync"
	"time"
)

// BOOK:log
var (
	reAV  = regexp.MustCompile(`^(?:\[([^\]]+?) @ [^\]]+\] )*\[(\w+)\] (.*)`)
	reGst = regexp.MustCompile(`^\d+:\d\d:\d\d\.\d+ +\d+ +\S+ +(\w+) +(\S+) +\S+ ?(.*)`)
)

func newLogger(job string) *slog.Logger {
	h := slog.NewJSONHandler(os.Stdout, &slog.HandlerOptions{
		ReplaceAttr: func(_ []string, a slog.Attr) slog.Attr {
			if a.Key == slog.TimeKey { // the common schema: "ts", seconds
				return slog.Float64("ts", float64(a.Value.Time().UnixMicro())/1e6)
			}
			return a
		}})
	return slog.New(h).With("job", job) // on all records
}

type parser func(line string) (level slog.Level, component, msg string, ok bool)

// follow runs a child and converts each line of its error output.
func follow(ctx context.Context, log *slog.Logger, parse parser, env []string,
	name string, args ...string) error {
	c := exec.CommandContext(ctx, name, args...)
	c.Env = append(os.Environ(), env...)
	pipe, err := c.StderrPipe()
	if err != nil {
		return err
	}
	if err := c.Start(); err != nil {
		return err
	}
	for s := bufio.NewScanner(pipe); s.Scan(); { // read until the end, then Wait
		if level, component, msg, ok := parse(s.Text()); ok {
			log.Log(ctx, level, msg, "component", component)
		}
	}
	return c.Wait()
}

// BOOK:end

func level(s string) slog.Level {
	switch strings.ToLower(s) {
	case "error", "fatal", "panic":
		return slog.LevelError
	case "warn", "warning", "fixme":
		return slog.LevelWarn
	}
	return slog.LevelInfo
}

func main() {
	file, log := os.Args[1], newLogger(os.Getenv("JOB"))
	app := log.With("source", "app", "component", "main")
	app.Info("start")
	ctx, cancel := context.WithTimeout(context.Background(), time.Minute)
	defer cancel()
	var wg sync.WaitGroup
	wg.Add(2)
	go func() {
		defer wg.Done()
		err := follow(ctx, log.With("source", "ffmpeg"), func(l string) (
			slog.Level, string, string, bool) {
			m := reAV.FindStringSubmatch(l)
			if m == nil {
				return 0, "", "", false
			}
			return level(m[2]), m[1], m[3], true
		}, nil, "ffmpeg", "-hide_banner", "-nostdin", "-loglevel", "repeat+level+warning",
			"-i", file, "-f", "null", "-")
		app.Info(fmt.Sprintf("ffmpeg finished: %v", err))
	}()
	go func() {
		defer wg.Done()
		err := follow(ctx, log.With("source", "gst"), func(l string) (
			slog.Level, string, string, bool) {
			m := reGst.FindStringSubmatch(l)
			if m == nil {
				return 0, "", "", false
			}
			return level(m[1]), m[2], m[3], true
		}, []string{"GST_DEBUG=2", "GST_DEBUG_NO_COLOR=1"}, "gst-launch-1.0", "-q",
			"filesrc", "location="+file,
			"!", "qtdemux", "!", "h264parse", "!", "avdec_h264", "!", "fakesink", "sync=false")
		app.Info(fmt.Sprintf("gst-launch finished: %v", err))
	}()
	wg.Wait()
}
