// record URI OUT.flac [LIMIT]: decodes at real speed and records. Ctrl-C or LIMIT stops cleanly.
package main

import (
	"context"
	"fmt"
	"os"
	"os/signal"
	"strconv"
	"time"

	"github.com/go-gst/go-gst/pkg/gst"
)

// BOOK:bus
// run returns after the end of stream, or with the error of an element.
func run(ctx context.Context, pipeline gst.Pipeline) error {
	defer pipeline.SetState(gst.StateNull) // waits for the streaming threads
	pipeline.SetState(gst.StatePlaying)
	bus, done := pipeline.GetBus(), ctx.Done()
	for {
		select {
		case <-done:
			fmt.Println("stop: end of stream sent")
			pipeline.SendEvent(gst.NewEventEOS())
			done = nil // a nil channel is never ready: only one event
		default:
		}
		msg := bus.TimedPopFiltered(gst.ClockTime(100*time.Millisecond),
			gst.MessageEOS|gst.MessageError|gst.MessageTag)
		if msg == nil {
			continue
		}
		switch msg.Type() {
		case gst.MessageEOS:
			return nil
		case gst.MessageError:
			debug, err := msg.ParseError()
			return fmt.Errorf("%w\n  %s", err, debug)
		case gst.MessageTag:
			if title, ok := msg.ParseTag().GetString("title"); ok {
				fmt.Println("title:", title)
			}
		}
	}
}

// BOOK:end

func main() {
	if len(os.Args) < 3 {
		fmt.Fprintln(os.Stderr, "usage: record URI OUT.flac [LIMIT]")
		os.Exit(2)
	}
	ctx, cancel := signal.NotifyContext(context.Background(), os.Interrupt)
	defer cancel()
	if len(os.Args) > 3 {
		s, _ := strconv.ParseFloat(os.Args[3], 64)
		ctx, cancel = context.WithTimeout(ctx, time.Duration(s*float64(time.Second)))
		defer cancel()
	}
	gst.Init()
	el, err := gst.ParseLaunch("uridecodebin3 name=in ! audioconvert ! clocksync" +
		" ! flacenc ! filesink name=out")
	if err == nil {
		pipeline := el.(gst.Pipeline)
		pipeline.GetByName("in").SetObjectProperty("uri", os.Args[1])
		pipeline.GetByName("out").SetObjectProperty("location", os.Args[2])
		err = run(ctx, pipeline)
	}
	if err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}
