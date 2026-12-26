// bench: measure a command. bench [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"math"
	"os"
	"os/exec"
	"slices"
	"syscall"
	"time"
)

// BOOK:bench
type sample struct{ wall, cpu, rss float64 }

func run(argv []string) (s sample, err error) {
	c := exec.Command(argv[0], argv[1:]...) // standard output: /dev/null when it is nil
	c.Stderr = os.Stderr
	start := time.Now() // contains the monotonic clock
	if err = c.Run(); err != nil {
		return s, fmt.Errorf("%s: %w", argv[0], err)
	}
	s.wall = float64(time.Since(start).Microseconds()) / 1e3
	p := c.ProcessState
	s.cpu = float64((p.UserTime() + p.SystemTime()).Microseconds()) / 1e3
	s.rss = float64(p.SysUsage().(*syscall.Rusage).Maxrss) / 1024 // Linux: KiB. macOS: bytes
	return s, nil
}

// BOOK:end

func column(all []sample, f func(sample) float64) []float64 {
	v := make([]float64, len(all))
	for i, s := range all {
		v[i] = math.Round(f(s)*10) / 10
	}
	slices.Sort(v)
	return v
}

func main() {
	warm, runs := flag.Int("w", 1, "warm-up runs"), flag.Int("n", 10, "measured runs")
	flag.Parse() // stops at the first argument that is not an option
	var all []sample
	for i := range *warm + *runs {
		s, err := run(flag.Args())
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		if i >= *warm {
			all = append(all, s)
		}
	}
	wall := column(all, func(s sample) float64 { return s.wall })
	n := len(wall)
	_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"runs": n,
		"wall_ms": []float64{wall[0], wall[n/2], wall[n-1]},
		"cpu_ms":  column(all, func(s sample) float64 { return s.cpu })[n/2],
		"rss_mib": column(all, func(s sample) float64 { return s.rss })[n-1]})
}
