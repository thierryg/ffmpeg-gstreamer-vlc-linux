// latency: one-way delay and clock offset with four time stamps (same contract as latency.c).
//
//	latency serve PORT | latency probe HOST PORT COUNT
package main

import (
	"encoding/binary"
	"fmt"
	"log"
	"net"
	"os"
	"slices"
	"strconv"
	"time"
)

type message struct {
	Magic      [4]byte
	Seq        uint32
	T1, T2, T3 int64
}

var skew int64

func now() int64 { return time.Now().UnixNano() + skew }

// BOOK:probe
func probe(addr string, count int) error {
	c, err := net.Dial("udp4", addr)
	if err != nil {
		return err
	}
	defer c.Close()
	var forward []int64 // one-way delay + clock offset
	best, offset := int64(1<<62), int64(0)
	b := make([]byte, 32)
	for i := range count {
		m := message{Magic: [4]byte{'L', 'A', 'T', '1'}, Seq: uint32(i), T1: now()}
		_, _ = binary.Encode(b, binary.BigEndian, m) // a structure of fixed size
		_, _ = c.Write(b)
		_ = c.SetReadDeadline(time.Now().Add(200 * time.Millisecond))
		if n, err := c.Read(b); err == nil && n == 32 {
			t4 := now()
			_, _ = binary.Decode(b, binary.BigEndian, &m)
			if rtt := (t4 - m.T1) - (m.T3 - m.T2); m.Seq == uint32(i) {
				if rtt < best {
					best, offset = rtt, ((m.T2-m.T1)+(m.T3-t4))/2
				}
				forward = append(forward, m.T2-m.T1)
			}
		}
		time.Sleep(5 * time.Millisecond)
	}
	// BOOK:end
	if len(forward) == 0 {
		return fmt.Errorf("no answer")
	}
	slices.Sort(forward)
	p := func(q int) float64 { return float64(forward[(len(forward)-1)*q/100]-offset) / 1e6 }
	fmt.Printf("answers %d/%d, rtt min %.3f ms, clock offset %.3f ms\n",
		len(forward), count, float64(best)/1e6, float64(offset)/1e6)
	fmt.Printf("one-way p50 %.3f ms, p95 %.3f ms, p99 %.3f ms, max %.3f ms\n",
		p(50), p(95), p(99), p(100))
	return nil
}

func serve(port string) error {
	c, err := net.ListenPacket("udp4", ":"+port)
	if err != nil {
		return err
	}
	b := make([]byte, 64)
	for {
		n, from, err := c.ReadFrom(b)
		t2 := now()
		if err != nil {
			return err
		}
		if n == 32 && string(b[:4]) == "LAT1" {
			binary.BigEndian.PutUint64(b[16:], uint64(t2))
			binary.BigEndian.PutUint64(b[24:], uint64(now()))
			_, _ = c.WriteTo(b[:n], from)
		}
	}
}

func main() {
	ms, _ := strconv.ParseFloat(os.Getenv("CLOCK_SKEW_MS"), 64)
	skew = int64(ms * 1e6)
	a, err := os.Args, fmt.Errorf("usage: latency serve PORT | latency probe HOST PORT COUNT")
	if len(a) == 5 {
		n, _ := strconv.Atoi(a[4])
		err = probe(net.JoinHostPort(a[2], a[3]), n)
	} else if len(a) == 3 {
		err = serve(a[2])
	}
	if err != nil {
		log.Fatal(err)
	}
}
