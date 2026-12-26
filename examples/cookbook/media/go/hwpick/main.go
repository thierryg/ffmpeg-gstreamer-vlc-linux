// hwpick OUT [ENCODER...]: tries the encoders at the same time, then uses the best one.
package main

import (
	"context"
	"fmt"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"sync"
	"time"
)

// BOOK:try
func command(ctx context.Context, name string, frames int, out ...string) *exec.Cmd {
	args := []string{"-nostdin", "-y", "-v", "error"}
	filter := "format=nv12"
	if strings.HasSuffix(name, "_vaapi") {
		dev := os.Getenv("VAAPI_DEVICE")
		if dev == "" {
			dev = "/dev/dri/renderD128"
		}
		args = append(args, "-vaapi_device", dev)
		filter += ",hwupload"
	}
	args = append(args, "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30",
		"-frames:v", strconv.Itoa(frames), "-vf", filter, "-c:v", name, "-b:v", "2M")
	return exec.CommandContext(ctx, "ffmpeg", append(args, out...)...)
}

// pick returns the first name whose test encoding works. Reasons are kept for the log.
func pick(names []string) (best string, report []string) {
	ctx, cancel := context.WithTimeout(context.Background(), 15*time.Second) // a driver can hang
	defer cancel()
	report = make([]string, len(names))
	var wg sync.WaitGroup
	for i, name := range names {
		wg.Add(1)
		go func() {
			defer wg.Done()
			report[i] = "OK"
			text, err := command(ctx, name, 5, "-f", "null", "-").CombinedOutput()
			if err != nil {
				first, _, _ := strings.Cut(strings.TrimSpace(string(text)), "\n")
				report[i] = fmt.Sprintf("%v: %s", err, first)
			}
		}()
	}
	wg.Wait()
	for i, r := range report {
		if r == "OK" {
			return names[i], report
		}
	}
	return "", report
}

// BOOK:end

func main() {
	if len(os.Args) < 2 {
		fmt.Fprintln(os.Stderr, "usage: hwpick OUT [ENCODER...]")
		os.Exit(2)
	}
	names := os.Args[2:]
	if len(names) == 0 {
		names = []string{"h264_nvenc", "h264_vaapi", "h264_qsv", "libx264"}
	}
	best, report := pick(names)
	for i, r := range report {
		fmt.Printf("%-12s %.110s\n", names[i], r)
	}
	if best == "" {
		os.Exit(1)
	}
	fmt.Println("selected", best)
	text, err := command(context.Background(), best, 90, os.Args[1]).CombinedOutput()
	if err != nil {
		fmt.Fprintf(os.Stderr, "%v\n%s", err, text)
		os.Exit(1)
	}
}
