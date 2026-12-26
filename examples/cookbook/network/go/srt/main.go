// srt: MPEG-TS over SRT with gosrt, an implementation in pure Go (same contract as srt.c).
//
//	srt listen PORT LATENCY_MS > out.ts | srt call HOST PORT LATENCY_MS < in.ts
package main

import (
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"strconv"
	"time"

	srt "github.com/datarhei/gosrt"
)

// BOOK:srt
func config(ms string) srt.Config {
	n, _ := strconv.Atoi(ms)
	c := srt.DefaultConfig()
	c.Latency = time.Duration(n) * time.Millisecond // sets the receiver and the peer latency
	c.Passphrase = os.Getenv("SRT_PASS")
	return c
}

// BOOK:end

func call(addr string, c srt.Config) error {
	conn, err := srt.Dial("srt", addr, c)
	if err != nil {
		return err
	}
	defer conn.Close()
	b := make([]byte, 1316)
	for {
		n, err := io.ReadFull(os.Stdin, b) // one Write = one SRT message
		if n > 0 {
			if _, err := conn.Write(b[:n]); err != nil {
				return err
			}
		}
		if err != nil {
			break
		}
	}
	time.Sleep(c.Latency + 200*time.Millisecond)
	var s srt.Statistics
	conn.Stats(&s)
	fmt.Fprintf(os.Stderr, "sent %d packets, retransmitted %d, rtt %.1f ms\n",
		s.Accumulated.PktSentUnique, s.Accumulated.PktRetrans, s.Instantaneous.MsRTT)
	return nil
}

// BOOK:listen
func listen(addr string, c srt.Config) error {
	l, err := srt.Listen("srt", addr, c)
	if err != nil {
		return err
	}
	defer l.Close()
	conn, _, err := l.Accept(func(r srt.ConnRequest) srt.ConnType {
		if r.IsEncrypted() && r.SetPassphrase(c.Passphrase) != nil {
			return srt.REJECT // also the place to check r.StreamId()
		}
		return srt.PUBLISH
	})
	if err != nil || conn == nil {
		return errors.Join(err, errors.New("no connection"))
	}
	_, err = io.Copy(os.Stdout, conn)
	return err
}

// BOOK:end

func main() {
	a, err := os.Args, errors.New("usage: srt listen PORT LATENCY | srt call HOST PORT LATENCY")
	if len(a) == 5 {
		err = call(net.JoinHostPort(a[2], a[3]), config(a[4]))
	} else if len(a) == 4 {
		err = listen("0.0.0.0:"+a[2], config(a[3]))
	}
	if err != nil {
		log.Fatal(err)
	}
}
