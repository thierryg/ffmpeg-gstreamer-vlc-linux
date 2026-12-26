// frames: video frames in a sealed memfd, passed through a Unix socket.
// frames send SOCKET COUNT FPS  |  frames recv SOCKET
package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"net"
	"os"
	"slices"
	"strconv"
	"time"

	"golang.org/x/sys/unix"
)

const (
	width, height, slots = 1920, 1080, 4
	size                 = width * height * 3 / 2
)

var le = binary.LittleEndian

func now() uint64 { // time.Now() hides the monotonic value: ask the kernel
	var t unix.Timespec
	_ = unix.ClockGettime(unix.CLOCK_MONOTONIC, &t)
	return uint64(t.Nano())
}

func create() (fd int, mem []byte, err error) {
	fd, err = unix.MemfdCreate("frames", unix.MFD_CLOEXEC|unix.MFD_ALLOW_SEALING)
	if err != nil {
		return
	}
	if err = unix.Ftruncate(fd, slots*size); err != nil {
		return
	}
	mem, err = unix.Mmap(fd, 0, slots*size, unix.PROT_READ|unix.PROT_WRITE, unix.MAP_SHARED)
	if err == nil {
		_, err = unix.FcntlInt(uintptr(fd), unix.F_ADD_SEALS, unix.F_SEAL_SHRINK|
			unix.F_SEAL_GROW|unix.F_SEAL_FUTURE_WRITE|unix.F_SEAL_SEAL)
	}
	return
}

// BOOK:frames
// open receives the description and the descriptor, and maps the frames read-only.
func open(c *net.UnixConn) (mem []byte, frame, n int, err error) {
	hello, oob := make([]byte, 20), make([]byte, unix.CmsgSpace(4))
	_, on, _, _, err := c.ReadMsgUnix(hello, oob)
	if err != nil {
		return
	}
	messages, err := unix.ParseSocketControlMessage(oob[:on])
	if err != nil || len(messages) == 0 {
		return nil, 0, 0, errors.New("no descriptor")
	}
	fds, err := unix.ParseUnixRights(&messages[0])
	if err != nil {
		return
	}
	defer unix.Close(fds[0]) // the mapping stays valid
	n, frame = int(le.Uint32(hello[12:])), int(le.Uint32(hello[16:]))
	seals, _ := unix.FcntlInt(uintptr(fds[0]), unix.F_GET_SEALS, 0)
	var st unix.Stat_t
	if unix.Fstat(fds[0], &st) != nil || string(hello[:4]) != "FRM1" ||
		seals&unix.F_SEAL_SHRINK == 0 || st.Size < int64(n)*int64(frame) {
		return nil, 0, 0, errors.New("bad hello")
	}
	mem, err = unix.Mmap(fds[0], 0, n*frame, unix.PROT_READ, unix.MAP_SHARED)
	return
}

// BOOK:end

func send(c *net.UnixConn, count, fps int) error {
	fd, mem, err := create()
	if err != nil {
		return err
	}
	hello := []byte("FRM1")
	for _, v := range []uint32{width, height, slots, size} {
		hello = le.AppendUint32(hello, v)
	}
	if _, _, err = c.WriteMsgUnix(hello, unix.UnixRights(fd), nil); err != nil {
		return err
	}
	start, back := time.Now(), make([]byte, 4)
	for q := range count {
		if q >= slots {
			if _, err := c.Read(back); err != nil {
				return err
			}
		}
		if fps > 0 {
			time.Sleep(time.Until(start.Add(time.Duration(q) * time.Second / time.Duration(fps))))
		}
		s := q % slots
		f := mem[s*size:][:size] // the "camera"; copy() is memmove(), a loop is 10 times slower
		f[0] = byte(q)
		for i := 1; i < size; i *= 2 {
			copy(f[i:], f[:i])
		}
		m := le.AppendUint32(le.AppendUint32(nil, uint32(s)), uint32(q))
		if _, err := c.Write(le.AppendUint64(m, now())); err != nil {
			return err
		}
	}
	// Read the last answers: close() with unread data gives ECONNRESET to the receiver.
	for range min(count, slots) {
		if _, err := c.Read(back); err != nil {
			return err
		}
	}
	return nil
}

func receive(c *net.UnixConn) error {
	mem, frame, n, err := open(c)
	if err != nil {
		return err
	}
	var late []uint64
	var first, last uint64
	bad, m := 0, make([]byte, 16)
	for {
		if k, err := c.Read(m); err != nil || k != 16 || int(le.Uint32(m)) >= n {
			break
		}
		last = now()
		if late == nil {
			first = last
		}
		late = append(late, last-le.Uint64(m[8:]))
		f := mem[int(le.Uint32(m))*frame:][:frame]
		for i := 0; i < frame; i += 4096 {
			if f[i] != m[4] {
				bad++
			}
		}
		_, _ = c.Write(m[:4])
	}
	if late == nil {
		return errors.New("no frame")
	}
	slices.Sort(late)
	k := len(late)
	fmt.Printf("{\"frames\":%d,\"errors\":%d,\"p50_us\":%d,\"p95_us\":%d,\"fps\":%.0f}\n", k, bad,
		late[k/2]/1000, late[k*95/100]/1000, float64(k-1)*1e9/float64(last-first+1))
	return nil
}

func run(a []string) error {
	addr := &net.UnixAddr{Name: a[2], Net: "unixpacket"} // SOCK_SEQPACKET
	if a[1] == "send" {
		_ = os.Remove(a[2])
		l, err := net.ListenUnix("unixpacket", addr)
		if err != nil {
			return err
		}
		c, err := l.AcceptUnix()
		if err != nil {
			return err
		}
		count, _ := strconv.Atoi(a[3])
		fps, _ := strconv.Atoi(a[4])
		return send(c, count, fps)
	}
	for range 200 {
		if c, err := net.DialUnix("unixpacket", nil, addr); err == nil {
			return receive(c)
		}
		time.Sleep(20 * time.Millisecond)
	}
	return errors.New("no sender")
}

func main() {
	if err := run(os.Args); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
