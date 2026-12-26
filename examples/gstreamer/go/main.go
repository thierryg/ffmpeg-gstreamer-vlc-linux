// Level meter: decodes any URI and prints the RMS and peak level of each half second.
//
//	go run . file:///tmp/demo.mkv
package main

import (
	"encoding/binary"
	"fmt"
	"math"
	"os"
	"strings"
	"time"

	"github.com/go-gst/go-gst/pkg/gst"
	"github.com/go-gst/go-gst/pkg/gstapp"
)

// BOOK:meter
type meter struct {
	sum  float64
	peak float64
	n    int
}

func (m *meter) add(s []int16) {
	for _, v := range s {
		x := float64(v) / 32768
		m.sum += x * x
		m.peak = math.Max(m.peak, math.Abs(x))
	}
	m.n += len(s)
}

func db(x float64) float64 { return 20 * math.Log10(math.Max(x, 1e-6)) }

// onSample runs in the streaming thread of GStreamer: it must return quickly.
func (m *meter) onSample(sink gstapp.AppSink) gst.FlowReturn {
	sample := sink.PullSample()
	if sample == nil {
		return gst.FlowEOS
	}
	info, ok := sample.GetBuffer().Map(gst.MapRead)
	if !ok {
		return gst.FlowError
	}
	defer info.Unmap()
	m.add(info.Int16Data(binary.LittleEndian))
	if m.n >= 24000 {
		rms := db(math.Sqrt(m.sum / float64(m.n)))
		bar := strings.Repeat("#", max(0, int(rms+60)/2))
		fmt.Printf("RMS %6.1f dBFS  peak %6.1f dBFS %s\n", rms, db(m.peak), bar)
		*m = meter{}
	}
	return gst.FlowOK
}

// BOOK:end

func run(uri string) error {
	gst.Init()
	// BOOK:main
	desc := "uridecodebin3 name=dec ! audioconvert ! audioresample" +
		" ! appsink name=out sync=false caps=audio/x-raw,format=S16LE,channels=1,rate=48000"
	el, err := gst.ParseLaunch(desc)
	if err != nil {
		return err
	}
	pipeline := el.(gst.Pipeline)
	defer pipeline.SetState(gst.StateNull)
	pipeline.GetByName("dec").SetObjectProperty("uri", uri)
	sink := pipeline.GetByName("out").(gstapp.AppSink)
	m := &meter{}
	sink.SetCallbacks(&gstapp.AppSinkCallbacks{NewSample: m.onSample})

	pipeline.SetState(gst.StatePlaying)
	msg := pipeline.GetBus().TimedPopFiltered(
		gst.ClockTime(30*time.Second), gst.MessageEOS|gst.MessageError)
	switch {
	case msg == nil:
		return fmt.Errorf("timeout")
	case msg.Type() == gst.MessageError:
		debug, gerr := msg.ParseError()
		return fmt.Errorf("%w (%s)", gerr, debug)
	}
	return nil
	// BOOK:end
}

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "usage: meter URI")
		os.Exit(2)
	}
	if err := run(os.Args[1]); err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}
