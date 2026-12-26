// v4l2_diag.go: capture from a V4L2 device with its own mmap loop and report the fate of each
// frame: lost sequence numbers, intervals, age of the image, error flags. Standard library only.
// Build: go build -o v4l2_diag v4l2_diag.go
// Usage: ./v4l2_diag -d /dev/video0 -n 100 [-v debug] [-o report.json]
package main

import (
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"log/slog"
	"os"
	"path/filepath"
	"slices"
	"syscall"
	"time"
	"unsafe"
)

// BOOK:abi
// Structures of linux/videodev2.h for 64-bit systems. The size is a part of the ioctl number:
// a wrong layout gives ENOTTY, not a corrupted memory.
type capability struct {
	Driver           [16]byte
	Card, Bus        [32]byte
	Version          uint32
	Caps, DeviceCaps uint32
	_                [3]uint32
}
type format struct {
	Type                                                  uint32
	_                                                     uint32
	Width, Height, Pixfmt, Field, Bytesperline, Sizeimage uint32
	_                                                     [176]byte
}
type requestBuffers struct{ Count, Type, Memory, Caps, Flags uint32 }
type buffer struct {
	Index, Type, BytesUsed, Flags, Field uint32
	_                                    uint32
	Sec, Usec                            int64
	_                                    [16]byte // time code
	Sequence, Memory                     uint32
	Offset                               uint64 // union: offset, user pointer, or DMA-BUF descriptor
	Length, _, _, _                      uint32
}

func iowr(nr, size uintptr) uintptr { return 3<<30 | size<<16 | 'V'<<8 | nr }

var (
	querycap  = 2<<30 | unsafe.Sizeof(capability{})<<16 | 'V'<<8 | 0
	gFmt      = iowr(4, unsafe.Sizeof(format{}))
	reqbufs   = iowr(8, unsafe.Sizeof(requestBuffers{}))
	querybuf  = iowr(9, unsafe.Sizeof(buffer{}))
	qbuf      = iowr(15, unsafe.Sizeof(buffer{}))
	dqbuf     = iowr(17, unsafe.Sizeof(buffer{}))
	streamon  = uintptr(1<<30 | 4<<16 | 'V'<<8 | 18)
	streamoff = uintptr(1<<30 | 4<<16 | 'V'<<8 | 19)
)

func ioctl[T any](fd int, req uintptr, arg *T) error {
	for {
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, uintptr(fd), req, uintptr(unsafe.Pointer(arg)))
		if e == syscall.EINTR {
			continue
		}
		if e != 0 {
			return e
		}
		return nil
	}
}

// BOOK:end

func cstr(b []byte) string {
	if i := slices.Index(b, 0); i >= 0 {
		b = b[:i]
	}
	return string(b)
}

// BOOK:report
type device struct {
	Node, Driver, Card string
	Capture            bool
	Status             string `json:",omitempty"`
}
type report struct {
	Devices    []device
	Device     string
	Format     string
	Stride     uint32
	Buffers    uint32
	Frames     int
	Lost       uint32 // holes in the sequence numbers: dropped before the application
	Errors     int    // V4L2_BUF_FLAG_ERROR: the content is damaged
	Fps        float64
	IntervalMs [3]float64 // median, 99th percentile, maximum
	AgeMs      [2]float64 // median and maximum delay from the time stamp to the application
	QueuedMin  int        // buffers still in the driver when a frame arrived; 0 = danger of loss
	TimeSource string
}

func percentile(v []float64, p float64) float64 {
	if len(v) == 0 {
		return 0
	}
	s := slices.Sorted(slices.Values(v))
	return s[int(p*float64(len(s)-1))]
}

// BOOK:end

func enumerate() (out []device) {
	nodes, _ := filepath.Glob("/dev/video*")
	for _, n := range nodes {
		d := device{Node: n}
		fd, err := syscall.Open(n, syscall.O_RDWR|syscall.O_NONBLOCK|syscall.O_CLOEXEC, 0)
		if err != nil {
			d.Status = err.Error() // EACCES: group "video"; EBUSY: exclusive driver
			out = append(out, d)
			continue
		}
		var c capability
		if err = ioctl(fd, querycap, &c); err == nil {
			d.Driver, d.Card, d.Capture = cstr(c.Driver[:]), cstr(c.Card[:]), c.DeviceCaps&1 != 0
		} else {
			d.Status = err.Error()
		}
		syscall.Close(fd)
		out = append(out, d)
	}
	return
}

// BOOK:capture
func capture(path string, count int, log *slog.Logger) (r report, err error) {
	wrap := func(step string, e error) error { return fmt.Errorf("%s: %s: %w", path, step, e) }
	fd, err := syscall.Open(path, syscall.O_RDWR|syscall.O_NONBLOCK|syscall.O_CLOEXEC, 0)
	if err != nil {
		return r, wrap("open", err)
	}
	defer syscall.Close(fd)
	f := format{Type: 1}
	if err = ioctl(fd, gFmt, &f); err != nil {
		return r, wrap("VIDIOC_G_FMT", err)
	}
	fourcc := *(*[4]byte)(unsafe.Pointer(&f.Pixfmt))
	r.Device, r.Format = path, fmt.Sprintf("%s %dx%d", fourcc, f.Width, f.Height)
	r.Stride = f.Bytesperline
	rb := requestBuffers{Count: 4, Type: 1, Memory: 1}
	if err = ioctl(fd, reqbufs, &rb); err != nil {
		return r, wrap("VIDIOC_REQBUFS", err) // EBUSY: another application is streaming
	}
	r.Buffers = rb.Count
	for i := range rb.Count {
		b := buffer{Index: i, Type: 1, Memory: 1}
		if err = ioctl(fd, querybuf, &b); err != nil {
			return r, wrap("VIDIOC_QUERYBUF", err)
		}
		m, e := syscall.Mmap(fd, int64(b.Offset), int(b.Length), syscall.PROT_READ, syscall.MAP_SHARED)
		if e != nil {
			return r, wrap("mmap", e)
		}
		defer syscall.Munmap(m)
		if err = ioctl(fd, qbuf, &b); err != nil {
			return r, wrap("VIDIOC_QBUF", err)
		}
	}
	typ := uint32(1)
	if err = ioctl(fd, streamon, &typ); err != nil {
		return r, wrap("VIDIOC_STREAMON", err)
	}
	defer ioctl(fd, streamoff, &typ)
	ep, err := syscall.EpollCreate1(syscall.EPOLL_CLOEXEC)
	if err != nil {
		return r, wrap("epoll", err)
	}
	defer syscall.Close(ep)
	ev := syscall.EpollEvent{Events: syscall.EPOLLIN, Fd: int32(fd)}
	_ = syscall.EpollCtl(ep, syscall.EPOLL_CTL_ADD, fd, &ev)

	var last time.Duration
	var seq uint32
	var gaps, ages []float64
	r.QueuedMin = int(rb.Count)
	first, start := time.Duration(0), time.Now()
	for r.Frames < count {
		evs := make([]syscall.EpollEvent, 1)
		n, e := syscall.EpollWait(ep, evs, 2000)
		if e == syscall.EINTR {
			continue
		}
		if n == 0 {
			return r, wrap("wait", errors.New("no frame for 2 s"))
		}
		b := buffer{Type: 1, Memory: 1}
		if err = ioctl(fd, dqbuf, &b); errors.Is(err, syscall.EAGAIN) {
			continue
		} else if err != nil {
			return r, wrap("VIDIOC_DQBUF", err) // ENODEV: the camera was disconnected
		}
		var ts syscall.Timespec // the time stamps use CLOCK_MONOTONIC (flag 0x2000), not the wall clock
		_, _, _ = syscall.Syscall(syscall.SYS_CLOCK_GETTIME, 1, uintptr(unsafe.Pointer(&ts)), 0)
		now, stamp := time.Duration(ts.Nano()), time.Duration(b.Sec*1e9+b.Usec*1e3)
		if r.Frames == 0 {
			first = stamp
			log.Info("first frame", "after", time.Since(start), "sequence", b.Sequence)
			r.TimeSource = "end of frame"
			if b.Flags&0x10000 != 0 { // V4L2_BUF_FLAG_TSTAMP_SRC_SOE
				r.TimeSource = "start of exposure"
			}
		} else {
			if d := b.Sequence - seq; d > 1 {
				r.Lost += d - 1
				log.Warn("frames lost", "count", d-1, "sequence", b.Sequence)
			}
			gaps = append(gaps, (stamp-last).Seconds()*1e3)
		}
		if b.Flags&0x40 != 0 {
			r.Errors++
		}
		queued := 0 // ask the driver for the state of each buffer
		for i := range rb.Count {
			q := buffer{Index: i, Type: 1, Memory: 1}
			if ioctl(fd, querybuf, &q) == nil && q.Flags&2 != 0 {
				queued++
			}
		}
		r.QueuedMin = min(r.QueuedMin, queued)
		ages = append(ages, (now-stamp).Seconds()*1e3)
		log.Debug("frame", "sequence", b.Sequence, "bytes", b.BytesUsed, "queued", queued)
		seq, last = b.Sequence, stamp
		r.Frames++
		if err = ioctl(fd, qbuf, &b); err != nil {
			return r, wrap("VIDIOC_QBUF", err)
		}
	}
	if last > first {
		r.Fps = float64(r.Frames-1) / (last - first).Seconds()
	}
	r.IntervalMs = [3]float64{percentile(gaps, .5), percentile(gaps, .99), percentile(gaps, 1)}
	r.AgeMs = [2]float64{percentile(ages, .5), percentile(ages, 1)}
	return r, nil
}

// BOOK:end

func main() {
	dev := flag.String("d", "", "device to capture from; empty: list only")
	n := flag.Int("n", 100, "number of frames")
	out := flag.String("o", "", "report file")
	var level slog.Level
	flag.TextVar(&level, "v", slog.LevelInfo, "log level: debug, info, warn, error")
	flag.Parse()
	handler := slog.NewJSONHandler(os.Stderr, &slog.HandlerOptions{Level: level})
	log := slog.New(handler).With("component", "v4l2")
	var r report
	var err error
	if *dev != "" {
		if r, err = capture(*dev, *n, log); err != nil {
			log.Error("capture failed", "error", err, "disconnected", errors.Is(err, syscall.ENODEV))
		}
	}
	r.Devices = enumerate()
	js, _ := json.MarshalIndent(r, "", "  ")
	if *out != "" {
		_ = os.WriteFile(*out, js, 0o644)
	} else {
		fmt.Println(string(js))
	}
	if err != nil {
		os.Exit(1)
	}
}
