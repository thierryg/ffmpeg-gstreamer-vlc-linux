// tcpframe: frames over TCP. TCP carries a stream of bytes without boundaries: the program adds a
// header (length, time stamp) and measures the delivery delay, with and without TCP_NODELAY,
// and with a write queue that drops old frames instead of growing.
//
//	tcpframe recv :9000
//	tcpframe send HOST:9000 [-nodelay=false] [-lowat BYTES] [-fps N] [-size BYTES] [-n FRAMES]
package main

import (
	"bufio"
	"encoding/binary"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"slices"
	"syscall"
	"time"
)

// BOOK:frame
// writeFrame sends header and payload in one system call (writev): one segment, not two.
func writeFrame(c net.Conn, payload []byte) error {
	h := make([]byte, 12)
	binary.BigEndian.PutUint32(h, uint32(len(payload)))
	binary.BigEndian.PutUint64(h[4:], uint64(time.Now().UnixNano()))
	b := net.Buffers{h, payload}
	_, err := b.WriteTo(c)
	return err
}

func readFrame(r *bufio.Reader, buf []byte) ([]byte, time.Duration, error) {
	var h [12]byte
	if _, err := io.ReadFull(r, h[:]); err != nil { // never a bare Read: it can return less
		return nil, 0, err
	}
	n := binary.BigEndian.Uint32(h[:])
	if n > 16<<20 {
		return nil, 0, fmt.Errorf("frame of %d bytes refused", n) // protects the memory
	}
	buf = slices.Grow(buf[:0], int(n))[:n]
	_, err := io.ReadFull(r, buf)
	sent := time.Unix(0, int64(binary.BigEndian.Uint64(h[4:])))
	return buf, time.Since(sent), err // both clocks must be the same or synchronized
}

// BOOK:end

func recv(addr string) error {
	l, err := net.Listen("tcp", addr)
	if err != nil {
		return err
	}
	c, err := l.Accept()
	if err != nil {
		return err
	}
	defer c.Close()
	var d []time.Duration
	var buf []byte
	r := bufio.NewReaderSize(c, 1<<16)
	for {
		var t time.Duration
		if buf, t, err = readFrame(r, buf); err != nil {
			break
		}
		d = append(d, t)
	}
	if len(d) == 0 {
		return err
	}
	slices.Sort(d)
	q := func(p float64) time.Duration {
		return d[int(p*float64(len(d)-1))].Round(10 * time.Microsecond)
	}
	fmt.Printf("%d frames, delay p50 %v, p95 %v, max %v\n", len(d), q(.5), q(.95), q(1))
	return nil
}

// BOOK:send
func send(addr string, nodelay bool, lowat, fps, size, frames int) error {
	c, err := net.Dial("tcp", addr)
	if err != nil {
		return err
	}
	defer c.Close()
	t := c.(*net.TCPConn)
	t.SetNoDelay(nodelay) // Go sets TCP_NODELAY by default, C programs do not
	if lowat > 0 {        // keep unsent data in the application, where it can still be dropped
		raw, _ := t.SyscallConn()
		raw.Control(func(fd uintptr) {
			const tcpNotSentLowat = 25
			err = syscall.SetsockoptInt(int(fd), syscall.IPPROTO_TCP, tcpNotSentLowat, lowat)
		})
		if err != nil {
			return err
		}
	}
	queue := make(chan []byte, 2) // two frames, never more
	dropped := 0
	done := make(chan error, 1)
	go func() {
		for f := range queue {
			if err := writeFrame(c, f); err != nil {
				done <- err
				return
			}
		}
		done <- nil
	}()
	tick := time.NewTicker(time.Second / time.Duration(fps))
	for i := 0; i < frames; i++ {
		<-tick.C
		select {
		case queue <- make([]byte, size):
		default:
			dropped++ // the network is late: a video sender must then request a key frame
		}
	}
	close(queue)
	err = <-done
	fmt.Fprintf(os.Stderr, "sender: %d frames, %d dropped before the socket\n", frames, dropped)
	return err
}

// BOOK:end

func main() {
	log.SetFlags(0)
	if len(os.Args) < 3 {
		log.Fatal("usage: tcpframe recv ADDR | send ADDR [options]")
	}
	fs := flag.NewFlagSet("send", flag.ExitOnError)
	nodelay := fs.Bool("nodelay", true, "TCP_NODELAY")
	lowat := fs.Int("lowat", 0, "TCP_NOTSENT_LOWAT in bytes")
	fps := fs.Int("fps", 60, "frames per second")
	size := fs.Int("size", 10000, "bytes per frame")
	n := fs.Int("n", 300, "frames")
	fs.Parse(os.Args[3:])
	var err error
	if os.Args[1] == "recv" {
		err = recv(os.Args[2])
	} else {
		err = send(os.Args[2], *nodelay, *lowat, *fps, *size, *n)
	}
	if err != nil && err != io.EOF {
		log.Fatal(err)
	}
}
