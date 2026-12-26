// rtp: RTP sender and receiver with the statistics of RFC 3550 (same contract as rtp.c).
//
//	rtp send HOST PORT PACKETS | rtp recv PORT [CLOCK_RATE]
package main

import (
	"fmt"
	"log"
	"math"
	"net"
	"os"
	"strconv"
	"time"

	"github.com/pion/rtp"
)

// BOOK:recv
func receive(port string, rate float64) error {
	c, err := net.ListenPacket("udp4", ":"+port)
	if err != nil {
		return err
	}
	defer c.Close()
	var first, high, received, reordered uint32
	var jitter, transit float64
	start, wait, b := time.Now(), 10*time.Second, make([]byte, 2048)
	for {
		_ = c.SetReadDeadline(time.Now().Add(wait))
		n, _, err := c.ReadFrom(b)
		at := time.Since(start).Seconds() * rate // Since uses the monotonic clock
		if err != nil {
			break // silence: the end of the stream
		}
		var p rtp.Packet
		if n < 2 || (b[1] >= 192 && b[1] < 224) || p.Unmarshal(b[:n]) != nil {
			continue // RTCP on the same port, or garbage
		}
		wait = time.Second
		if received++; received == 1 {
			first, high = uint32(p.SequenceNumber), uint32(p.SequenceNumber)
		} else {
			if step := int16(p.SequenceNumber - uint16(high)); step > 0 {
				high += uint32(step)
			} else {
				reordered++
			}
			d := math.Remainder(at-float64(p.Timestamp)-transit, 1<<32)
			jitter += (math.Abs(d) - jitter) / 16
		}
		transit = at - float64(p.Timestamp)
	}
	// BOOK:end
	if received == 0 {
		return fmt.Errorf("no packet")
	}
	expected := high - first + 1
	lost := int32(expected - received)
	fmt.Printf("received %d, lost %d (%.2f %%), reordered %d, jitter %.2f ms\n",
		received, lost, 100*float64(lost)/float64(expected), reordered, jitter/rate*1000)
	return nil
}

func send(host, port string, packets int) error {
	c, err := net.Dial("udp4", net.JoinHostPort(host, port))
	if err != nil {
		return err
	}
	defer c.Close()
	const samples = 480
	tick := time.NewTicker(10 * time.Millisecond)
	for i := range packets {
		pcm := make([]byte, samples*2)
		for k := range samples {
			v := int16(8000 * math.Sin(2*math.Pi*1000*float64(i*samples+k)/48000))
			pcm[2*k], pcm[2*k+1] = byte(uint16(v)>>8), byte(v)
		}
		p := rtp.Packet{Payload: pcm, Header: rtp.Header{Version: 2, PayloadType: 96,
			SequenceNumber: uint16(65500 + i), Timestamp: uint32(i * samples), SSRC: 0xC0DE}}
		b, err := p.Marshal()
		if err != nil {
			return err
		}
		<-tick.C
		_, _ = c.Write(b) // ECONNREFUSED only says that nobody listens now
	}
	return nil
}

func main() {
	a, err := os.Args, fmt.Errorf("usage: rtp send HOST PORT PACKETS | rtp recv PORT [RATE]")
	if len(a) == 5 {
		n, _ := strconv.Atoi(a[4])
		err = send(a[2], a[3], n)
	} else if len(a) >= 3 {
		rate := 48000.0
		if len(a) > 3 {
			rate, _ = strconv.ParseFloat(a[3], 64)
		}
		err = receive(a[2], rate)
	}
	if err != nil {
		log.Fatal(err)
	}
}
