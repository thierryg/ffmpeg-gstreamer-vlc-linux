// convert IN OUT [LIMIT]: H.264 + AAC with progress. Ctrl-C, or LIMIT seconds, cancels.
package main

import (
	"bufio"
	"bytes"
	"context"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// BOOK:run
func convert(ctx context.Context, in, out string, progress func(us float64)) error {
	tmp := filepath.Join(filepath.Dir(out), ".part-"+filepath.Base(out))
	defer os.Remove(tmp) // no effect after the rename
	cmd := exec.CommandContext(ctx, "ffmpeg", "-nostdin", "-y", "-v", "error",
		"-progress", "pipe:1", "-i", in, "-c:v", "libx264", "-c:a", "aac", tmp)
	cmd.Cancel = func() error { return cmd.Process.Signal(syscall.SIGINT) } // default: SIGKILL
	cmd.WaitDelay = 10 * time.Second                                        // then SIGKILL
	var stderr bytes.Buffer // a goroutine of os/exec reads it: no deadlock
	cmd.Stderr = &stderr
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		return err
	}
	if err := cmd.Start(); err != nil {
		return err
	}
	for sc := bufio.NewScanner(stdout); sc.Scan(); { // read to the end before Wait
		if v, ok := strings.CutPrefix(sc.Text(), "out_time_us="); ok {
			if us, err := strconv.ParseFloat(v, 64); err == nil { // "N/A" at the start
				progress(us)
			}
		}
	}
	err = cmd.Wait()
	if ctx.Err() != nil {
		return ctx.Err()
	}
	if err != nil {
		lines := strings.Split(strings.TrimSpace(stderr.String()), "\n")
		return fmt.Errorf("ffmpeg failed (%w): %s", err, lines[len(lines)-1])
	}
	return os.Rename(tmp, out)
}

// BOOK:end

func duration(ctx context.Context, in string) float64 {
	b, _ := exec.CommandContext(ctx, "ffprobe", "-v", "error", "-show_entries", "format=duration",
		"-of", "csv=p=0", in).Output()
	d, _ := strconv.ParseFloat(strings.TrimSpace(string(b)), 64)
	return d
}

func main() {
	if len(os.Args) < 3 {
		fmt.Fprintln(os.Stderr, "usage: convert IN OUT [LIMIT]")
		os.Exit(2)
	}
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	if len(os.Args) > 3 {
		n, _ := strconv.Atoi(os.Args[3])
		ctx, stop = context.WithTimeout(ctx, time.Duration(n)*time.Second)
		defer stop()
	}
	total := duration(ctx, os.Args[1])
	err := convert(ctx, os.Args[1], os.Args[2], func(us float64) {
		if total > 0 {
			fmt.Fprintf(os.Stderr, "\r%3.0f %%", us/1e4/total)
		}
	})
	switch {
	case err == nil:
		fmt.Fprintln(os.Stderr, "\rdone ")
	case errors.Is(err, context.Canceled), errors.Is(err, context.DeadlineExceeded):
		fmt.Fprintln(os.Stderr, "\rcanceled")
		os.Exit(130)
	default:
		fmt.Fprintln(os.Stderr, "\r"+err.Error())
		os.Exit(1)
	}
}
