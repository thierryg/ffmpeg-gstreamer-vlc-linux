// frames URI OUT.mkv: appsink -> negative of the luma plane -> appsrc. OUT "-": no encoder.
package main

import (
	"errors"
	"fmt"
	"os"
	"time"

	"github.com/go-gst/go-gst/pkg/gst"
	"github.com/go-gst/go-gst/pkg/gstapp"
)

// BOOK:loop
func process(bus gst.Bus, in gstapp.AppSink, out gstapp.AppSrc) (n int, err error) {
	defer out.EndOfStream()
	for {
		s := in.TryPullSample(gst.ClockTime(100 * time.Millisecond))
		if s == nil { // nothing now: the end, an error, or a slow source
			if in.IsEOS() {
				return n, nil
			}
			if m := bus.PopFiltered(gst.MessageError); m != nil {
				_, err := m.ParseError()
				return n, err // after an error, EOS never arrives
			}
			continue
		}
		caps := s.GetCaps()
		w, _ := caps.GetStructure(0).GetInt("width")
		h, _ := caps.GetStructure(0).GetInt("height")
		out.SetCaps(caps)
		b := s.GetBuffer().Copy() // new metadata; the memory is copied when it is mapped
		m, ok := b.Map(gst.MapRead | gst.MapWrite)
		if !ok {
			return n, errors.New("memory not accessible")
		}
		luma := m.Uint8Data()[:w*h] // a view on the C memory: invalid after Unmap
		for i, v := range luma {
			luma[i] = 255 - v
		}
		m.Unmap()
		if r := out.PushBuffer(b); r != gst.FlowOK {
			return n, fmt.Errorf("appsrc: %v", r)
		}
		n++
	}
}

// BOOK:end

func wait(p gst.Pipeline) error {
	m := p.GetBus().TimedPopFiltered(gst.ClockTime(10*time.Second),
		gst.MessageEOS|gst.MessageError)
	if m == nil {
		return errors.New("timeout")
	}
	if m.Type() == gst.MessageError {
		_, err := m.ParseError()
		return err
	}
	return nil
}

func run(input, output string) error {
	sink := "x264enc speed-preset=ultrafast ! h264parse ! matroskamux ! filesink name=file"
	if output == "-" {
		sink = "fakesink"
	}
	var p [2]gst.Pipeline
	for i, d := range []string{"uridecodebin3 name=file ! videoconvert" +
		" ! video/x-raw,format=I420 ! appsink name=in sync=false max-buffers=4",
		"appsrc name=out format=time block=true max-buffers=4 ! " + sink} {
		el, err := gst.ParseLaunch(d)
		if err != nil {
			return err
		}
		p[i] = el.(gst.Pipeline)
		defer p[i].SetState(gst.StateNull)
	}
	p[0].GetByName("file").SetObjectProperty("uri", input)
	if output != "-" {
		p[1].GetByName("file").SetObjectProperty("location", output)
	}
	p[0].SetState(gst.StatePlaying)
	p[1].SetState(gst.StatePlaying)
	t := time.Now()
	n, err := process(p[0].GetBus(), p[0].GetByName("in").(gstapp.AppSink),
		p[1].GetByName("out").(gstapp.AppSrc))
	if err == nil {
		err = errors.Join(wait(p[0]), wait(p[1]))
	}
	if err != nil {
		return err
	}
	fmt.Printf("%d frames, %.0f frames/s\n", n, float64(n)/time.Since(t).Seconds())
	return nil
}

func main() {
	if len(os.Args) != 3 {
		fmt.Fprintln(os.Stderr, "usage: frames URI OUT.mkv")
		os.Exit(2)
	}
	gst.Init()
	if err := run(os.Args[1], os.Args[2]); err != nil {
		fmt.Fprintln(os.Stderr, "error:", err)
		os.Exit(1)
	}
}
