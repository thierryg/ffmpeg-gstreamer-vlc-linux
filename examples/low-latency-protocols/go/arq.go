// arq: the principle of SRT and RIST in one file. Retransmission on demand, with a deadline.
//
//	arq recv ADDR LATENCY_MS COUNT        receiver, then a report
//	arq send ADDR LATENCY_MS COUNT        1000 packets of 1200 bytes per second
package main

import (
	"encoding/binary"
	"fmt"
	"net"
	"os"
	"strconv"
	"sync"
	"time"
)

const (
	data = iota
	nak
)

const (
	size    = 1200
	reorder = 3                     // packets, like SRTO_LOSSMAXTTL
	repeat  = 45 * time.Millisecond // round trip of the laboratory: 40 ms
)

func send(addr string, latency time.Duration, count int) error {
	c, err := net.Dial("udp", addr)
	if err != nil {
		return err
	}
	defer c.Close()
	// BOOK:sender
	var mu sync.Mutex
	history := make(map[uint32][]byte) // what can still be useful to the receiver
	resent := 0
	go func() { // negative acknowledgments: send again, if there is still time
		b := make([]byte, 1500)
		for {
			n, err := c.Read(b)
			if err != nil {
				return
			}
			mu.Lock()
			for i := 1; b[0] == nak && i+4 <= n; i += 4 {
				if p, ok := history[binary.BigEndian.Uint32(b[i:])]; ok {
					_, _ = c.Write(p)
					resent++
				}
			}
			mu.Unlock()
		}
	}()
	keep := uint32(latency/time.Millisecond) + 1 // older packets are too late: forget them
	tick := time.NewTicker(time.Millisecond)
	for seq := uint32(0); seq < uint32(count); seq++ {
		<-tick.C
		p := make([]byte, size)
		p[0] = data
		binary.BigEndian.PutUint32(p[1:], seq)
		binary.BigEndian.PutUint64(p[5:], uint64(time.Now().UnixNano()))
		mu.Lock()
		history[seq] = p
		delete(history, seq-keep)
		mu.Unlock()
		_, _ = c.Write(p)
	}
	// BOOK:end
	time.Sleep(latency + 200*time.Millisecond)
	fmt.Printf("sent %d, retransmitted %d (%.1f %%)\n", count, resent, 100*float64(resent)/float64(count))
	return nil
}

func recv(addr string, latency time.Duration, count int) error {
	pc, err := net.ListenPacket("udp", addr)
	if err != nil {
		return err
	}
	defer pc.Close()
	_ = pc.(*net.UDPConn).SetReadBuffer(4 << 20)
	// BOOK:receiver
	type packet struct{ sent time.Time }
	buffer := map[uint32]packet{}
	asked := map[uint32]time.Time{}
	var next, highest uint32 // next to deliver, highest received
	var base time.Duration   // smallest observed transit time: aligns the two clocks
	var origin time.Time     // sending time of packet 0 (1 packet per millisecond)
	var peer net.Addr
	first := true
	delivered, dropped, late := 0, 0, 0
	b := make([]byte, 1500)
	for int(next) < count {
		_ = pc.SetReadDeadline(time.Now().Add(time.Millisecond))
		n, from, err := pc.ReadFrom(b)
		now := time.Now()
		if err == nil && n >= 13 && b[0] == data {
			seq := binary.BigEndian.Uint32(b[1:])
			sent := time.Unix(0, int64(binary.BigEndian.Uint64(b[5:])))
			if transit := now.Sub(sent); first || transit < base {
				base = transit
			}
			if first {
				origin, first = sent.Add(-time.Duration(seq)*time.Millisecond), false
			}
			if seq < next {
				late++ // arrived after its time: useless
			} else {
				buffer[seq] = packet{sent}
			}
			highest, peer = max(highest, seq), from
		} else if first {
			continue
		}
		// Ask for the holes, but tolerate packets that are only in disorder. Repeat after a bit
		// more than one round trip (a real protocol measures it) until the deadline.
		req := []byte{nak}
		for s := next; s+reorder < highest && len(req) < 1200; s++ {
			if _, ok := buffer[s]; !ok && now.Sub(asked[s]) > repeat {
				req = binary.BigEndian.AppendUint32(req, s)
				asked[s] = now
			}
		}
		if len(req) > 1 {
			_, _ = pc.WriteTo(req, peer)
		}
		// Deliver at sending time + transit + latency: a constant delay. Never wait longer.
		for int(next) < count {
			p, ok := buffer[next]
			t := p.sent
			if !ok {
				t = origin.Add(time.Duration(next) * time.Millisecond)
			}
			if now.Before(t.Add(base + latency)) {
				break
			}
			if ok {
				delivered++
			} else {
				dropped++ // "too-late packet drop" in SRT
			}
			delete(buffer, next)
			delete(asked, next)
			next++
		}
	}
	// BOOK:end
	fmt.Printf("latency %v: delivered %d, dropped %d (%.2f %%), arrived too late %d\n",
		latency, delivered, dropped, 100*float64(dropped)/float64(count), late)
	return nil
}

func main() {
	if len(os.Args) != 5 {
		fmt.Fprintln(os.Stderr, "usage: arq send|recv ADDR LATENCY_MS COUNT")
		os.Exit(2)
	}
	ms, _ := strconv.Atoi(os.Args[3])
	n, _ := strconv.Atoi(os.Args[4])
	run := recv
	if os.Args[1] == "send" {
		run = send
	}
	if err := run(os.Args[2], time.Duration(ms)*time.Millisecond, n); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
