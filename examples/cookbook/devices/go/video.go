// video: capture devices of V4L2 with the standard library only, without cgo.
// CGO_ENABLED=0 go build -o video video.go
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"syscall"
	"unsafe"
)

// BOOK:video
// Each structure is a byte array; the size is a part of the number of the ioctl. A wrong size
// gives ENOTTY, never a corrupted memory.
const (
	queryCap      = 2<<30 | 104<<16 | 'V'<<8 | 0 // _IOR('V', 0, struct v4l2_capability)
	enumFmt       = 3<<30 | 64<<16 | 'V'<<8 | 2  // _IOWR('V', 2, struct v4l2_fmtdesc)
	enumSizes     = 3<<30 | 44<<16 | 'V'<<8 | 74
	enumIntervals = 3<<30 | 52<<16 | 'V'<<8 | 75
)

var le = binary.LittleEndian

// enumerate calls f with each answer, until EINVAL or until f returns false.
func enumerate(fd uintptr, request uintptr, b []byte, f func([]byte) bool) {
	for i := uint32(0); ; i++ {
		le.PutUint32(b, i)
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, fd, request, uintptr(unsafe.Pointer(&b[0])))
		if e != 0 || !f(b) {
			return
		}
	}
}

// BOOK:end

func best(fd uintptr, fourcc uint32) string {
	var w, h uint32
	fps, b := 0.0, make([]byte, 44)
	le.PutUint32(b[4:], fourcc)
	enumerate(fd, enumSizes, b, func(b []byte) bool {
		sw, sh := le.Uint32(b[12:]), le.Uint32(b[16:]) // discrete
		one := le.Uint32(b[8:]) == 1
		if !one {
			sw, sh = le.Uint32(b[16:]), le.Uint32(b[28:]) // stepwise: max_width, max_height
		}
		if uint64(sw)*uint64(sh) > uint64(w)*uint64(h) {
			w, h = sw, sh
		}
		return one
	})
	b = make([]byte, 52)
	le.PutUint32(b[4:], fourcc)
	le.PutUint32(b[8:], w)
	le.PutUint32(b[12:], h)
	enumerate(fd, enumIntervals, b, func(b []byte) bool {
		if n, d := le.Uint32(b[20:]), le.Uint32(b[24:]); n > 0 {
			fps = max(fps, float64(d)/float64(n)) // the first fraction is also stepwise.min
		}
		return le.Uint32(b[16:]) == 1
	})
	return fmt.Sprintf("%dx%d@%.2f", w, h, fps)
}

func text(b []byte) string { return string(bytes.TrimRight(b, "\x00")) }

func main() {
	nodes, _ := filepath.Glob("/dev/video*")
	for _, node := range nodes {
		fd, err := syscall.Open(node, syscall.O_RDWR|syscall.O_NONBLOCK|syscall.O_CLOEXEC, 0)
		if err != nil {
			continue
		}
		c := make([]byte, 104)
		_, _, e := syscall.Syscall(syscall.SYS_IOCTL, uintptr(fd), queryCap,
			uintptr(unsafe.Pointer(&c[0])))
		if caps := le.Uint32(c[88:]); e == 0 && caps&0x1001 != 0 { // capture, single or multi-planar
			f, formats := make([]byte, 64), map[string]string{}
			le.PutUint32(f[4:], map[bool]uint32{true: 1, false: 9}[caps&1 != 0])
			enumerate(uintptr(fd), enumFmt, f, func(b []byte) bool {
				code, name := le.Uint32(b[44:]), string(append(b[44:47:47], b[47]&127))
				if code>>31 == 1 { // big-endian variant
					name += "-BE"
				}
				formats[name] = best(uintptr(fd), code)
				return true
			})
			_ = json.NewEncoder(os.Stdout).Encode(map[string]any{"device": node, "driver": text(c[:16]),
				"card": text(c[16:48]), "formats": formats})
		}
		_ = syscall.Close(fd)
	}
}
